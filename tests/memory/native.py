#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify the packaged Java program with no system Java in PATH and isolated databases."""
import concurrent.futures
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile

binary = str(Path(sys.argv[1]).resolve())
assert Path(binary).read_bytes()[:4] == b"\x7fELF", "Expected a native ELF"


class Client:
    def __init__(self, env, workspace=None):
        args = [binary, "--mcp"]
        if workspace:
            args += ["--workspace", workspace]
        self.process = subprocess.Popen(args, env=env, stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        self.seq = 0
        self.rpc("initialize", {"protocolVersion": "2024-11-05", "capabilities": {},
                                "clientInfo": {"name": "native-test", "version": "1"}})

    def rpc(self, method, params):
        self.seq += 1
        self.process.stdin.write(json.dumps({"jsonrpc": "2.0", "id": self.seq,
                                            "method": method, "params": params}) + "\n")
        self.process.stdin.flush()
        response = json.loads(self.process.stdout.readline())
        assert response["id"] == self.seq, response
        return response["result"]

    def tool(self, action, scope, **args):
        if action == "add":
            args.setdefault("created_by", "native-test-model")
        result = self.rpc("tools/call", {"name": "memory", "arguments": {
            "action": action, "scope": scope, **args}})
        assert not result.get("isError"), result
        return json.loads(result["content"][0]["text"])

    def close(self):
        self.process.stdin.close()
        assert self.process.wait(timeout=10) == 0
        self.process.stdout.close()
        self.process.stderr.close()


with tempfile.TemporaryDirectory(prefix="gxde-memory-native-") as directory:
    env = dict(os.environ, HOME=directory, XDG_DATA_HOME=directory + "/data",
               XDG_CONFIG_HOME=directory + "/config", XDG_CACHE_HOME=directory + "/cache",
               JAVA_HOME="/missing-java", PATH="/missing-java")
    left = Client(env, directory + "/workspace left")
    right = Client(env, directory + "/workspace right")
    chat = Client(env)
    try:
        record = chat.tool("add", "global", content='中文 GXDE\n"quoted" 🐈')
        found = chat.tool("search", "global", keyword="中文")["records"]
        assert len(found) == 1 and found[0]["created_by"] == "native-test-model"
        assert len(chat.tool("search", "global", keyword="GXDE")["records"]) == 1
        assert len(left.tool("dump", "global")["records"]) == 1
        left.tool("add", "project", content="left-only")
        assert not right.tool("dump", "project")["records"]
        blocked = chat.rpc("tools/call", {"name": "memory", "arguments": {
            "action": "dump", "scope": "project"}})
        assert blocked.get("isError"), blocked
        blocked = left.rpc("tools/call", {"name": "memory", "arguments": {
            "action": "dump", "scope": "project", "workspace": directory + "/workspace right"}})
        assert blocked.get("isError"), blocked
        context = subprocess.run([binary, "--context", "--workspace", directory + "/workspace left"],
                                 env=env, capture_output=True, text=True, timeout=10, check=True)
        snapshot = json.loads(context.stdout)
        assert snapshot["global"][0]["content"] == '中文 GXDE\n"quoted" 🐈'
        assert snapshot["project"][0]["content"] == "left-only"
        assert chat.tool("remove", "global", id=record["added_id"])["removed"]
        assert not chat.tool("remove", "global", id=record["added_id"])["removed"]

        def write(index):
            client = Client(env, directory + "/parallel workspace " + str(index))
            try:
                for item in range(4):
                    client.tool("add", "global", content=f"parallel {index}/{item}")
                    client.tool("add", "project", content=f"private {index}/{item}")
                assert len(client.tool("dump", "project")["records"]) == 4
            finally:
                client.close()

        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
            list(pool.map(write, range(4)))
        assert len(chat.tool("dump", "global")["records"]) == 16
    finally:
        left.close()
        right.close()
        chat.close()

    # Existing external protobuf mode must also work in the native executable.
    server = subprocess.Popen([binary, "--external"], env=env, stdin=subprocess.DEVNULL,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    try:
        port = int(server.stdout.readline().strip())
        with socket.create_connection(("127.0.0.1", port), timeout=5) as connection:
            # Request: seq=1, dump_global={} (field 16), length-delimited.
            connection.sendall(b"\x05\x08\x01\x82\x01\x00")
            size, shift = 0, 0
            while True:
                byte = connection.recv(1)[0]
                size |= (byte & 0x7f) << shift
                if not byte & 0x80:
                    break
                shift += 7
            response = b""
            while len(response) < size:
                response += connection.recv(size - len(response))
            assert b"parallel 0/0" in response, response
    finally:
        server.terminate()
        server.wait(timeout=10)
        server.stdout.close()
        server.stderr.close()
print("PASS Java ELF: no system JVM, Unicode, FTS, global/project isolation, concurrent clients, protobuf TCP")
