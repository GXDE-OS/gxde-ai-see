#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Exercise the real Wrapper with connection failures and a corrupt distribution.

Usage: JAVA_HOME=/path/to/jdk python3 tests/memory/wrapper.py gradle-9.6.0-bin.zip
The archive is verified against the project's pinned checksum before testing.
"""
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import threading

project = Path(__file__).resolve().parents[2] / 'bin/memory_management'
archive = Path(sys.argv[1]).resolve()
properties = (project / 'gradle/wrapper/gradle-wrapper.properties').read_text()
expected = next(line.split('=', 1)[1] for line in properties.splitlines()
                if line.startswith('distributionSha256Sum='))
with archive.open('rb') as stream:
    assert hashlib.file_digest(stream, 'sha256').hexdigest() == expected


class DownloadServer(BaseHTTPRequestHandler):
    def do_GET(self):
        self.server.requests += 1
        # HttpURLConnection itself may reconnect once. Four failed connections
        # force the Wrapper's own retry loop to run, too.
        if not self.server.corrupt and self.server.requests <= 4:
            self.connection.shutdown(socket.SHUT_RDWR)
            self.connection.close()
            return
        self.send_response(200)
        size = len(b'corrupt archive') if self.server.corrupt else archive.stat().st_size
        self.send_header('Content-Length', str(size))
        self.end_headers()
        if self.server.corrupt:
            self.wfile.write(b'corrupt archive')
        else:
            with archive.open('rb') as stream:
                shutil.copyfileobj(stream, self.wfile)

    def log_message(self, *args):
        pass


def exercise(corrupt):
    server = ThreadingHTTPServer(('127.0.0.1', 0), DownloadServer)
    server.requests = 0
    server.corrupt = corrupt
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        with tempfile.TemporaryDirectory(prefix='gxde-wrapper-test-') as temporary:
            root = Path(temporary)
            shutil.copy2(project / 'gradlew', root / 'gradlew')
            target = root / 'gradle/wrapper'
            target.mkdir(parents=True)
            shutil.copy2(project / 'gradle/wrapper/gradle-wrapper.jar', target)
            lines = []
            for line in properties.splitlines():
                if line.startswith('distributionUrl='):
                    line = f'distributionUrl=http://127.0.0.1:{server.server_port}/gradle-9.6.0-bin.zip'
                elif line.startswith('retryBackOffMs='):
                    line = 'retryBackOffMs=10'
                lines.append(line)
            (target / 'gradle-wrapper.properties').write_text('\n'.join(lines) + '\n')
            env = dict(os.environ, GRADLE_USER_HOME=str(root / 'cache'))
            result = subprocess.run([root / 'gradlew', '--version'], cwd=root, env=env,
                                    text=True, capture_output=True, timeout=180)
            output = result.stdout + result.stderr
            if corrupt:
                assert result.returncode != 0, output
                assert 'Verification of Gradle distribution failed' in output, output
                assert not list((root / 'cache').rglob('*.zip.ok'))
                print('PASS corrupt Gradle distribution rejected by SHA-256')
            else:
                assert result.returncode == 0 and 'Gradle 9.6.0' in output, output
                assert server.requests >= 5, output
                print('PASS fresh Wrapper download recovers after four broken connections')
    finally:
        server.shutdown()
        server.server_close()
        thread.join()


exercise(False)
exercise(True)
