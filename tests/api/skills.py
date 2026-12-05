#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Real ACP + fake provider: skill context, discovery, workspace isolation and live changes.

Usage: python3 tests/api/skills.py /path/to/gxde-ai-core
All configuration, keys and installed fixtures live in a temporary HOME.
"""
import json
import os
from pathlib import Path
import select
import signal
import subprocess
import sys
import tempfile
import time

command = str(Path(sys.argv[1]).resolve())
with tempfile.TemporaryDirectory(prefix="gxde-skill-discovery-") as directory:
    home = Path(directory)
    env = dict(os.environ, HOME=directory, GEMINI_CLI_HOME=directory,
               XDG_CONFIG_HOME=directory + "/config", XDG_DATA_HOME=directory + "/data",
               XDG_CACHE_HOME=directory + "/cache", GEMINI_FORCE_FILE_STORAGE="true")
    env.pop("GXDE_AI_CORE_HOME", None)
    provider = subprocess.Popen([sys.executable, str(Path(__file__).with_name("fake_openai.py"))],
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    core = None
    try:
        banner = provider.stdout.readline()
        assert banner.startswith("PORT "), banner
        port = int(banner.split()[1])
        log = open(home / "core.log", "wb")
        core = subprocess.Popen([command, "--acp", "--skip-trust"], cwd=home, env=env,
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=log, start_new_session=True)
        sequence = 0
        buffered = b""
        permission_requests = []

        def call(method, params):
            global sequence, buffered
            sequence += 1
            request_id = sequence
            core.stdin.write((json.dumps({"jsonrpc": "2.0", "id": request_id, "method": method, "params": params}) + "\n").encode())
            core.stdin.flush()
            text = ""
            deadline = time.monotonic() + 40
            while True:
                while b"\n" not in buffered:
                    remaining = deadline - time.monotonic()
                    assert remaining > 0 and select.select([core.stdout], [], [], remaining)[0], (method, "timeout")
                    data = os.read(core.stdout.fileno(), 65536)
                    assert data, (method, (home / "core.log").read_text())
                    buffered += data
                line, buffered = buffered.split(b"\n", 1)
                message = json.loads(line)
                if message.get("method") == "session/update":
                    update = message["params"]["update"]
                    if update.get("sessionUpdate") == "agent_message_chunk":
                        text += update.get("content", {}).get("text", "")
                elif message.get("method") == "session/request_permission":
                    permission_requests.append(message["params"])
                    options = message["params"]["options"]
                    allowed = next(o for o in options if o["kind"] == "allow_once")
                    core.stdin.write((json.dumps({"jsonrpc": "2.0", "id": message["id"], "result": {"outcome": {"outcome": "selected", "optionId": allowed["optionId"]}}}) + "\n").encode())
                    core.stdin.flush()
                elif message.get("id") == request_id and "method" not in message:
                    assert "error" not in message, message
                    return message.get("result"), text

        call("initialize", {"protocolVersion": 1, "clientCapabilities": {}, "clientInfo": {"name": "skill-test", "version": "1"}})
        account, _ = call("gxde-ai-core/auth/providers/save", {"account": {
            "name": "skill-test", "providerId": "custom", "protocol": "openai",
            "baseUrl": f"http://127.0.0.1:{port}/v1", "models": [{"id": "fake-model"}], "model": "fake-model"}, "apiKey": "fake-key"})
        call("gxde-ai-core/auth/providers/activate", {"id": account["account"]["id"]})
        call("authenticate", {"methodId": "hachimi-provider-account"})
        left = home / "left"
        right = home / "right"
        left.mkdir(); right.mkdir()

        def register(name, workspace=None):
            source = home / ("source-" + name)
            source.mkdir()
            (source / "SKILL.md").write_text(f"---\nname: {name}\ndescription: SKILL_MARKER {name}\n---\nBODY_MUST_NOT_BE_ANNOUNCED\n")
            args = {"source": str(source)}
            if workspace:
                args.update(scope="workspace", workspace=str(workspace))
            call("gxde-ai-core/skills/install", args)

        def session(workspace):
            result, _ = call("session/new", {"cwd": str(workspace), "mcpServers": []})
            return result["sessionId"]

        def prompt(session_id, message):
            _, text = call("session/prompt", {"sessionId": session_id, "prompt": [{"type": "text", "text": message}]})
            return text

        register("global-skill")
        register("disabled-skill")
        call("gxde-ai-core/skills/setEnabled", {"name": "disabled-skill", "enabled": False})
        register("left-skill", left)
        first = session(left)
        report = json.loads(prompt(first, "skills inspect first"))
        names = {skill["name"] for skill in report["catalog"]}
        assert {"global-skill", "left-skill"} <= names and "disabled-skill" not in names, report
        assert report["hint"] and report["query_tool"] and not report["visible_leak"] and not report["activation_repeats_names"], report
        assert "BODY_MUST_NOT_BE_ANNOUNCED" not in json.dumps(report)
        report = json.loads(prompt(first, "skills inspect followup"))
        assert report["catalog"] is None and report["hint"] and not report["visible_leak"], report
        register("new-skill")
        queried = prompt(first, "skills query")
        assert "new-skill" in queried and "left-skill" in queried and "disabled-skill" not in queried, queried
        second = session(right)
        report = json.loads(prompt(second, "skills inspect another conversation"))
        names = {skill["name"] for skill in report["catalog"]}
        assert {"global-skill", "new-skill"} <= names and "left-skill" not in names, report
        assert not permission_requests, "Read-only discovery requested permission"
        print("PASS initial catalog, later system hint, real list_skills execution, live registrations, hidden context, and conversation/workspace isolation")
    finally:
        if core:
            try:
                os.killpg(core.pid, signal.SIGTERM)
            except ProcessLookupError:
                pass
            core.wait(timeout=10)
            log.close()
        provider.terminate()
        provider.wait(timeout=10)
