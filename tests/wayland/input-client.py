#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Run with python3 tests/wayland/input-client.py.

Requires c++ (C++20), cc, pkg-config, wayland-scanner, wayland-client and wayland-server
development libraries. Uses private sockets; never connects to the desktop.
"""
from pathlib import Path
import os, subprocess, tempfile, json, select, sys
root = Path(__file__).resolve().parents[2]
skill = root / 'skills/gxde-wayland-computer-control'
with tempfile.TemporaryDirectory(prefix='gxde-input-test-') as tmp:
    d = Path(tmp)
    xml = str(skill / 'references/gxde-ai-input-use-v1.xml')
    for option, out in [('server-header', 'gxde-ai-input-server.h'), ('private-code', 'protocol.c')]:
        subprocess.run(['wayland-scanner', option, xml, str(d / out)], check=True)
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-I' + tmp, str(root / 'tests/wayland/fixtures/gxde-input-server.c'), str(d / 'protocol.c'), *subprocess.check_output(['pkg-config', '--cflags', '--libs', 'wayland-server'], text=True).split(), '-o', str(d / 'mock')], check=True)

    def event(p):
        ready, _, _ = select.select([p.stdout], [], [], 5)
        assert ready, 'client event timeout'
        line = p.stdout.readline()
        assert line, 'client exited ' + p.stderr.read().decode()
        return json.loads(line)
    for mode in ['absent', 'normal', 'pending', 'deny', 'revoke', 'fifo', 'terminate']:
        env = {**os.environ, 'XDG_RUNTIME_DIR': tmp, 'TMPDIR': tmp}
        env.pop('WAYLAND_SOCKET', None)
        server = subprocess.Popen([str(d / 'mock'), mode], env=env, stdout=subprocess.PIPE, text=True)
        env['WAYLAND_DISPLAY'] = server.stdout.readline().strip()
        log = ''
        wrapper = os.environ.get('GXDE_TEST_INPUT_CLIENT', str(skill / 'scripts/input-client.sh'))
        try:
            probe = subprocess.run([wrapper, '--probe'], env=env, text=True, capture_output=True, check=False)
            assert probe.returncode == 0, (mode, probe.stdout, probe.stderr)
            assert json.loads(probe.stdout)['available'] == (mode != 'absent')
            fifo = d / 'input.fifo'
            if mode == 'fifo':
                os.mkfifo(fifo, 0o600)
                input_fd = os.open(fifo, os.O_RDWR)
            else:
                input_fd = subprocess.PIPE
            p = subprocess.Popen([wrapper, '--connect'], env=env, stdin=input_fd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, bufsize=0)
            if mode == 'fifo':
                os.close(input_fd)

            def send(data):
                if mode == 'fifo':
                    with fifo.open('wb', buffering=0) as stream:
                        stream.write(data)
                else:
                    p.stdin.write(data)
                    p.stdin.flush()
            try:
                first = event(p)
                if mode == 'absent':
                    assert first['code'] == 'protocol_unavailable'
                    assert p.wait(timeout=5) == 1
                    continue
                assert first['event'] == 'awaiting_approval'
                if mode == 'deny':
                    assert event(p)['name'] == 'denied'
                    assert p.wait(timeout=5) == 3
                    continue
                if mode == 'pending':
                    # Nothing comes back in this mode. Leaving before the compositor
                    # has read the request would make it drop the request unseen.
                    ready, _, _ = select.select([server.stdout], [], [], 5)
                    assert ready, 'compositor saw no session request'
                    log = server.stdout.readline()
                    send(b'key 30 pressed\nquit\n')
                    assert event(p)['code'] == 'not_ready'
                    assert p.wait(timeout=5) == 0
                    continue
                assert event(p)['event'] == 'ready'
                assert event(p)['x'] == -50
                if mode == 'terminate':
                    p.terminate()
                    assert p.wait(timeout=5) == 143
                    assert not list(d.glob('gxde-ai-input.*')), 'wrapper left its client build behind'
                    continue
                send(b'move -125.5 42.25\n')
                assert event(p)['command'] == 'move'
                answer = event(p)
                if mode == 'revoke':
                    assert answer['name'] == 'revoked'
                    assert p.wait(timeout=5) == 3
                    continue
                assert answer['x'] == -125.5 and answer['y'] == 42.25
                send(b'button 272 pressed\nbutton 272 released\nkey 29 pressed\nkey 30 pressed\nkey 30 released\nkey 29 released\nscroll horizontal -120\nmove nan 2\nbutton 1 pressed\nkey 30 pressed junk\n')
                assert [event(p)['event'] for _ in range(10)] == ['sent'] * 7 + ['error'] * 3
                # The final position is a server-side barrier: verify that prior
                # requests reached the compositor before terminating the fixture.
                send(b'move -8388608 8388607.99609375\n')
                assert event(p)['command'] == 'move'
                final_position = event(p)
                assert final_position['x'] == -8388608
                assert final_position['y'] == 8388607.99609375
                send(b'quit\n')
                assert p.wait(timeout=5) == 0
            finally:
                if p.poll() is None:
                    p.terminate()
                    p.wait(timeout=5)
        finally:
            server.terminate()
            server.wait(timeout=5)
            log += server.stdout.read()
            if mode in ['absent', 'pending', 'deny']:
                assert 'key ' not in log and 'move' not in log, log
            if mode != 'absent':
                assert log.count('create_session') == 1, log
            if mode in ['normal', 'fifo']:
                inputs = [line for line in log.splitlines() if line.startswith(('button ', 'key ', 'scroll '))]
                assert inputs == [
                    'button 272 1', 'button 272 0', 'key 29 1', 'key 30 1',
                    'key 30 0', 'key 29 0', 'scroll 1 -120.00',
                ], inputs
            if sys.exc_info()[0] is None:
                print('PASS', mode)
