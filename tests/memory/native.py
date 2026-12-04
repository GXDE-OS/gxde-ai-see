#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify the required memory ELF with no Java in PATH and isolated databases."""
import concurrent.futures
import json
import os
from pathlib import Path
import socket
import sqlite3
import subprocess
import sys
import tempfile

binary = str(Path(sys.argv[1]).resolve())
assert Path(binary).read_bytes()[:4] == b"\x7fELF", "Expected a native ELF"


class Client:
    def __init__(self, env, workspace=None, executable=binary):
        args = [executable, "--mcp"]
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
        assert len(chat.tool("search", "global", keyword="中文")["records"]) == 1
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

    # Optional developer check against the original Java Native Image. This is
    # never needed to build a package; production only uses the C++ executable.
    if len(sys.argv) > 2:
        java_binary = str(Path(sys.argv[2]).resolve())
        workspace = directory + "/兼容 workspace:=# back\\slash"
        java = Client(env, workspace, java_binary)
        native = Client(env, workspace)
        try:
            java.tool("add", "global", content="JAVA_REFERENCE_MARKER")
            java.tool("add", "project", content="written by Java: 中文")
            assert native.tool("dump", "project")["records"][0]["content"] == "written by Java: 中文"
            native.tool("add", "project", content="written by C++: 中文")
            assert java.tool("dump", "project") == native.tool("dump", "project")
            java.tool("add", "global", content="literal %_ token and searchable phrase")
            for keyword in ["JAVA_REFERENCE", "中文", "%_", "searchable phrase", '"quoted"', "GXDE"]:
                assert java.tool("search", "global", keyword=keyword) == native.tool("search", "global", keyword=keyword)
            # C++ writes a new escaped mapping; Java must read it unchanged.
            second_workspace = directory + "/新建 workspace:=#"
            second = Client(env, second_workspace)
            try:
                second.tool("add", "project", content="native mapping survives Java")
            finally:
                second.close()
            for folder in [workspace, second_workspace]:
                args = ["--context", "--workspace", folder]
                old = json.loads(subprocess.check_output([java_binary, *args], env=env, text=True))
                new = json.loads(subprocess.check_output([binary, *args], env=env, text=True))
                assert old == new, (old, new)
            print("PASS Java/C++ database, FTS and escaped workspace mapping compatibility")
        finally:
            java.close()
            native.close()

    # A reference Java legacy server holds a lifetime FileChannel lock. Native
    # requests must respect that same OS lock, without modifying its databases.
    if len(sys.argv) > 2:
        legacy = subprocess.Popen([java_binary, "--external"], env=env,
                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        try:
            assert int(legacy.stdout.readline()) > 0
            blocked = subprocess.run([binary, "--context"], env=env, capture_output=True,
                                     text=True, timeout=10)
            assert blocked.returncode != 0 and "busy" in blocked.stderr, blocked
            print("PASS native operations respect the Java process lock")
        finally:
            legacy.terminate()
            legacy.wait(timeout=10)
            legacy.stdout.close()
            legacy.stderr.close()

    # Exercise the original protobuf protocol, fragmented length prefixes and
    # recovery after a backend error on the same TCP connection.
    def varint(value):
        output = bytearray()
        while value > 127:
            output.append((value & 127) | 128)
            value >>= 7
        output.append(value)
        return bytes(output)

    def field(number, value):
        if isinstance(value, str):
            value = value.encode()
        if isinstance(value, int):
            return varint(number << 3) + varint(value)
        return varint((number << 3) | 2) + varint(len(value)) + value

    def decode(data):
        position = 0

        def read_varint():
            nonlocal position
            value, shift = 0, 0
            while True:
                byte = data[position]
                position += 1
                value |= (byte & 127) << shift
                if not byte & 128:
                    return value
                shift += 7

        result = {}
        while position < len(data):
            tag = read_varint()
            wire = tag & 7
            if wire == 0:
                value = read_varint()
            else:
                assert wire == 2, tag
                length = read_varint()
                value = data[position:position + length]
                position += length
            result.setdefault(tag >> 3, []).append(value)
        return result

    server = subprocess.Popen([binary, "--external"], env=env, stdin=subprocess.DEVNULL,
                              stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    try:
        port = int(server.stdout.readline().strip())
        with socket.create_connection(("127.0.0.1", port), timeout=5) as connection:
            def request(command, payload=b"", fragmented=False, ok=True):
                # Sequence belongs to the test process, no protocol state in the server.
                sequence = request.sequence = getattr(request, "sequence", 0) + 1
                body = field(1, sequence) + field(command, payload)
                packet = varint(len(body)) + body
                if fragmented:
                    for byte in packet:
                        connection.sendall(bytes([byte]))
                else:
                    connection.sendall(packet)
                size, shift = 0, 0
                while True:
                    byte = connection.recv(1)[0]
                    size |= (byte & 127) << shift
                    if not byte & 128:
                        break
                    shift += 7
                response = b""
                while len(response) < size:
                    response += connection.recv(size - len(response))
                result = decode(response)
                assert result[1] == [sequence], result
                assert bool(result.get(2, [0])[0]) == ok, result
                return result

            response = request(16)
            assert any(b"parallel 0/0" in record for record in response[10])
            added = request(10, field(1, "TCP " + "x" * 300) + field(2, "test"), fragmented=True)[11][0]
            assert request(14, field(1, "TCP"))[10]
            assert request(12, field(1, added))[12] == [1]
            assert not request(12, field(1, added)).get(12)
            workspace = directory + "/TCP project 中文"
            added = request(11, field(1, workspace) + field(2, "TCP project record") + field(3, "test"))[11][0]
            records = request(17, field(1, workspace))[10]
            assert decode(records[0])[1] == [added]
            assert request(15, field(1, workspace) + field(2, "record"))[10]
            assert request(13, field(1, workspace) + field(2, added))[12] == [1]
            assert any(workspace.encode() in item for item in request(18)[13])
            assert request(17, field(1, "00000000-0000-0000-0000-000000000000"), ok=False)[3]
            assert request(16)[10]
            request(19)
        assert server.wait(timeout=10) == 0
    finally:
        if server.poll() is None:
            server.terminate()
            server.wait(timeout=10)
        server.stdout.close()
        server.stderr.close()
# Reject incompatible/corrupted databases instead of replacing user data.
with tempfile.TemporaryDirectory(prefix="gxde-memory-schema-") as directory:
    data = Path(directory) / "gxde-ai-mem-mgr"
    data.mkdir()
    env = dict(os.environ, XDG_DATA_HOME=directory)
    database = data / "global_memory.db"
    with sqlite3.connect(database) as connection:
        connection.execute("CREATE TABLE memory (unexpected TEXT)")
        connection.execute("INSERT INTO memory VALUES ('retain me')")
    failed = subprocess.run([binary, "--context"], env=env, capture_output=True, timeout=10)
    assert failed.returncode != 0
    with sqlite3.connect(database) as connection:
        assert connection.execute("SELECT unexpected FROM memory").fetchone() == ("retain me",)
    for child in data.iterdir():
        child.unlink()
    database.write_bytes(b"not a sqlite database")
    assert subprocess.run([binary, "--context"], env=env, capture_output=True, timeout=10).returncode != 0
print("PASS native ELF: no JVM, Unicode, global/project isolation, concurrent clients, protobuf TCP")
