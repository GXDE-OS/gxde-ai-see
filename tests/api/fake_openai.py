#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Fake OpenAI compatible streaming endpoint used by tests/aicoretest.cpp.

GXDE AI Core talks to it like to a real provider.  The answer depends on the
last message:

* "socket retry"           -> terminate SSE once, then recover
* "interrupt after tool"   -> complete a tool, then repeatedly truncate SSE
* "resume interrupted"     -> report retained tool history
* a request for a title    -> a decorated title naming the model, or a tool call
  when the conversation says "use a tool"
* a tool result            -> "完成：<tool output>"
* user text with "shell"   -> a run_shell_command call that creates a file
* user text with "mcp"     -> a call of the MCP ``echo`` tool
* user text with "think"   -> reasoning_content first, then "想好了"
* anything else            -> "users=<n> replay=<yes|no> model=<model>", which
  tells the test whether the session was reused (n grows) or rebuilt from a
  replay, and which model answered.
"""

import json
import socket
import time
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


def text_of(message):
    content = message.get("content")
    if isinstance(content, list):
        return "".join(part.get("text", "") for part in content if isinstance(part, dict))
    return content or ""


def chunk(delta, finish=None):
    return {"choices": [{"index": 0, "delta": delta, "finish_reason": finish}]}


def tool_call(name, arguments):
    return chunk({"role": "assistant", "tool_calls": [{
        "index": 0, "id": "call_1", "type": "function",
        "function": {"name": name, "arguments": json.dumps(arguments)},
    }]}, "tool_calls")


stream_attempts = {}
parallel_start = threading.Barrier(2)
subagent_start = threading.Barrier(2)


class Handler(BaseHTTPRequestHandler):
    def do_POST(self):
        length = int(self.headers.get("Content-Length", 0))
        body = json.loads(self.rfile.read(length) or b"{}")
        messages = body.get("messages", [])
        tools = [tool.get("function", {}).get("name", "") for tool in body.get("tools", [])]
        last = messages[-1] if messages else {}
        users = [m for m in messages if m.get("role") == "user"]
        last_text = text_of(last)
        # a rebuilt session gets the old conversation in front of the new
        # message: only the final line is what the user just asked
        asked = last_text.strip().splitlines()[-1] if last_text.strip() else ""

        # Hold each pair until both provider requests are in flight.
        if asked in ("parallel left", "parallel right"):
            parallel_start.wait(timeout=20)

        if asked == "parallel error":
            self.send_response(400)
            self.end_headers()
            return
        # Simulate a real Undici socket termination after one valid SSE chunk.
        if asked == "socket retry":
            attempt = stream_attempts.get(asked, 0) + 1
            stream_attempts[asked] = attempt
            if attempt == 1:
                self.send_response(200)
                self.send_header("Content-Type", "text/event-stream")
                self.send_header("Content-Length", "999999")
                self.end_headers()
                self.wfile.write(("data: " + json.dumps(chunk({"content": "DISCARD"})) + "\n\n").encode())
                self.wfile.flush()
                self.connection.shutdown(socket.SHUT_RDWR)
                self.close_connection = True
                return
            chunks = [chunk({"content": "recovered attempts=%d" % attempt}, "stop")]
        elif asked == "resume interrupted":
            results = [m for m in messages if m.get("role") == "tool"]
            chunks = [chunk({"content": "retained tools=%d" % len(results)}, "stop")]
        elif asked == "interrupt after tool":
            chunks = [tool_call("run_shell_command", {"command": "echo retained-tool-context"})]
        elif last.get("role") == "tool" and any(text_of(m).strip().endswith("interrupt after tool") for m in users):
            # Exhaust automatic retries, then let a manual in-place retry succeed.
            stream_attempts["interrupted"] = stream_attempts.get("interrupted", 0) + 1
            if stream_attempts["interrupted"] > 4:
                results = [m for m in messages if m.get("role") == "tool"]
                data = chunk({"content": "recovered in place tools=%d users=%d" % (len(results), len(users))}, "stop")
                self.send_response(200)
                self.send_header("Content-Type", "text/event-stream")
                self.end_headers()
                self.wfile.write(("data: " + json.dumps(data) + "\n\ndata: [DONE]\n\n").encode())
                self.wfile.flush()
                return
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.end_headers()
            self.wfile.write(("data: " + json.dumps(chunk({"content": "incomplete"})) + "\n\n").encode())
            self.wfile.flush()
            return
        elif "简短的标题" in last_text:
            if "use a tool" in last_text:
                chunks = [tool_call("run_shell_command",
                                    {"command": "touch touched_by_title",
                                     "description": "must not run"})]
            else:
                chunks = [chunk({"role": "assistant",
                                 "content": "<think>嗯</think>\n\n**标题：《%s 的对话》**\n多余的一行"
                                            % body.get("model", "")}, "stop")]
        elif any("switch during question" in text_of(m) for m in users):
            results = [m for m in messages if m.get("role") == "tool"]
            if not results:
                chunks = [tool_call("ask_user", {"questions": [
                    {"type": "text", "header": "Continue", "question": "Ready?"}
                ]})]
            elif len(results) == 1:
                chunks = [tool_call("run_shell_command", {"command": "touch live_mode_marker",
                                                          "description": "verify live approval mode"})]
            else:
                chunks = [chunk({"content": body.get("reasoning_effort", "unset")}, "stop")]
        elif "complete_task" in tools and any("SUBAGENT_READ_TEST" in text_of(m) for m in users):
            subagent_start.wait(timeout=20)
            chunks = [tool_call("complete_task", {"report": {
                "SummaryOfFindings": "parallel investigation model=" + body.get("model", ""),
                "ExplorationTrace": [], "RelevantLocations": [],
            }})]
        elif asked == "delegate read parallel":
            calls = [{"index": index, "id": "child_" + side, "type": "function", "function": {
                "name": "invoke_agent", "arguments": json.dumps({"agent_name": "codebase_investigator", "prompt": "SUBAGENT_READ_TEST " + side}),
            }} for index, side in enumerate(["left", "right"])]
            chunks = [chunk({"role": "assistant", "tool_calls": calls}, "tool_calls")]
        elif last.get("role") == "tool" and any(text_of(m).strip().endswith("delegate read parallel") for m in users):
            results = [m for m in messages if m.get("role") == "tool"]
            chunks = [chunk({"content": "read agent reports=" + str(len(results))}, "stop")]
        elif "complete_task" in tools and any("SUBAGENT_TEST" in text_of(m) for m in users):
            results = [m for m in messages if m.get("role") == "tool"]
            if not results:
                chunks = [tool_call("run_shell_command", {"command": "printf 'subagent-output\\n' > subagent-marker; cat subagent-marker", "description": "subagent writes a marker"})]
            else:
                chunks = [tool_call("complete_task", {"result": {"response": "child successful model=" + body.get("model", "")}})]
        elif asked == "delegate test":
            chunks = [tool_call("invoke_agent", {"agent_name": "generalist", "prompt": "SUBAGENT_TEST: write the requested marker and return a concise result."})]
        elif any(text_of(m).strip().endswith("task board") for m in users):
            results = [m for m in messages if m.get("role") == "tool"]
            if len(results) < 2:
                todos = [
                    {"description": "Read requirements", "status": "completed" if results else "in_progress"},
                    {"description": "Implement changes", "status": "completed" if results else "pending"},
                    {"description": "Verify tests", "status": "completed" if results else "blocked"},
                ]
                chunks = [tool_call("write_todos", {"todos": todos})]
            else:
                chunks = [chunk({"content": "task board complete"}, "stop")]
        elif asked.startswith("parallel permission "):
            chunks = [tool_call("ask_user", {"questions": [
                {"type": "text", "header": "Name", "question": "Which answer?"}
            ]})]
        elif asked.startswith("parallel "):
            chunks = [chunk({"content": asked + " model=" + body.get("model", "") + " "}),
                      chunk({"content": "chunk two"}), chunk({"content": " done"}, "stop")]
        elif last.get("role") == "user" and "skills inspect" in last_text:
            system = "\n".join(text_of(m) for m in messages if m.get("role") in ("system", "developer"))
            marker = "Initial available skills for this conversation (JSON reference data):\n"
            catalog = json.JSONDecoder().raw_decode(system.split(marker, 1)[1])[0] if marker in system else None
            activation = next((t.get("function", {}) for t in body.get("tools", []) if t.get("function", {}).get("name") == "activate_skill"), {})
            report = {"catalog": catalog, "hint": "Call list_skills" in system,
                      "query_tool": "list_skills" in tools,
                      "visible_leak": any(marker in text_of(m) for m in messages if m.get("role") not in ("system", "developer")),
                      "activation_repeats_names": "SKILL_MARKER" in json.dumps(activation)}
            chunks = [chunk({"content": json.dumps(report)}, "stop")]
        elif (last.get("role") == "user" and "skills query" in last_text) or (last.get("role") == "tool" and any("skills query" in text_of(m) for m in users)):
            if last.get("role") == "tool":
                chunks = [chunk({"content": text_of(last)}, "stop")]
            else:
                chunks = [tool_call("list_skills", {"query": "SKILL_MARKER"})]
        elif asked.startswith("memory inspect"):
            system = "\n".join(text_of(m) for m in messages if m.get("role") in ("system", "developer"))
            memory_tool = next((t.get("function", {}) for t in body.get("tools", [])
                                if "gxde_memory" in t.get("function", {}).get("name", "")), {})
            report = {
                "global": "MEMORY_GLOBAL_MARKER" in system,
                "left": "WORKSPACE_LEFT_MARKER" in system,
                "right": "WORKSPACE_RIGHT_MARKER" in system,
                "saved": "MODEL_SAVED_MARKER" in system,
                "snapshot": "Complete initial memory snapshot" in system,
                "reminder": "Proactively save useful long-term" in system,
                "creator_hint": "created_by is required and must contain your model name" in system and
                                'Current selected model for created_by (JSON array): ["fake-model"]' in system,
                "scopes": memory_tool.get("parameters", {}).get("properties", {}).get("scope", {}).get("enum", []),
            }
            chunks = [chunk({"content": json.dumps(report)}, "stop")]
        elif asked == "memory add global":
            memory_tool = next((name for name in tools if "gxde_memory" in name), None)
            chunks = [tool_call(memory_tool, {"action": "add", "scope": "global", "content": "MODEL_SAVED_MARKER", "created_by": "fake-model"})] if memory_tool else [chunk({"content": "missing memory tool"}, "stop")]
        elif last.get("role") == "tool":
            chunks = [chunk({"role": "assistant", "content": "完成："}),
                      chunk({"content": last_text if any("parallel permission" in text_of(m) for m in users) else last_text[:200]}, "stop")]
        elif asked == "ask a question":
            chunks = [tool_call("ask_user", {"questions": [
                {"type": "text", "header": "Name", "question": "Which name?"},
                {"type": "yesno", "header": "Confirm", "question": "Proceed?"},
            ]})]
        elif asked == "which context":
            chunks = [chunk({"content": "ok"}, "stop"),
                      {"choices": [], "usage": {"prompt_tokens": 3000, "completion_tokens": 72}}]
        elif asked == "which effort":
            chunks = [chunk({"content": body.get("reasoning_effort", "unset")}, "stop")]
        elif asked == "shell details":
            chunks = [tool_call("run_shell_command", {
                "command": "printf 'first\\nsecond\\n'; printf 'stderr\\n' >&2",
                "description": "Shell output details"
            })]
        elif "shell" in asked:
            chunks = [tool_call("run_shell_command",
                                {"command": "touch touched_by_aicoretest",
                                 "description": "create a marker file"})]
        elif "mcp" in asked:
            echo = next((name for name in tools if name.endswith("echo")), None)
            if echo:
                chunks = [tool_call(echo, {"text": "hello"})]
            else:
                chunks = [chunk({"role": "assistant",
                                 "content": "no echo tool: " + ",".join(tools)}, "stop")]
        elif "think" in asked:
            chunks = [chunk({"role": "assistant", "reasoning_content": "先想一想"}),
                      chunk({"reasoning_content": "……"}),
                      chunk({"content": "想好了"}, "stop")]
        else:
            replay = any("此前的记录" in text_of(m) for m in users)
            chunks = [chunk({"role": "assistant",
                             "content": "users=%d replay=%s model=%s" % (
                                 len(users), "yes" if replay else "no", body.get("model", ""))},
                            "stop")]

        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.end_headers()
        for item in chunks:
            if asked.startswith("parallel "):
                time.sleep(0.25)
            self.wfile.write(("data: " + json.dumps(item, ensure_ascii=False) + "\n\n").encode())
            self.wfile.flush()
        self.wfile.write(b"data: [DONE]\n\n")
        self.wfile.flush()

    def do_GET(self):
        self.send_response(404)
        self.end_headers()

    def log_message(self, *args):
        pass


server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
print("PORT", server.server_port, flush=True)
server.serve_forever()
