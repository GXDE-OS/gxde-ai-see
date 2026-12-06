#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Stage just the Skills installation component; no root or real desktop input."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

build = Path(sys.argv[1]).resolve()
source = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix="gxde-skill-package-") as directory:
    stage = Path(directory)
    subprocess.run(["cmake", "--install", str(build), "--prefix", "/usr", "--component", "Skills"],
                   env={**os.environ, "DESTDIR": directory}, check=True, capture_output=True)
    data = stage / "usr/share"
    skill = data / "gxde-ai-see/skills/gxde-wayland-computer-control"
    for relative in ["SKILL.md", "scripts/input_client.cc",
                     "references/gxde-ai-input-use-v1.xml", "references/shell-session.md",
                     "licenses/Apache-2.0.txt", "licenses/MIT.txt"]:
        assert (skill / relative).is_file(), relative
    assert os.access(stage / "usr/libexec/gxde-ai-see/input_client", os.X_OK)
    # Keep ordinary shell utilities but remove every compiler/scanner from PATH.
    tools = stage / "tools"
    tools.mkdir()
    (tools / "dirname").symlink_to(shutil.which("dirname"))
    runtime = stage / "runtime"
    runtime.mkdir(mode=0o700)
    env = {**os.environ, "PATH": str(tools), "XDG_RUNTIME_DIR": str(runtime),
           "WAYLAND_DISPLAY": "no-test-compositor"}
    env.pop("WAYLAND_SOCKET", None)
    probe = subprocess.run([str(skill / "scripts/input-client.sh"), "--probe"],
                           env=env, text=True, capture_output=True)
    assert probe.returncode == 1 and 'wayland_connect_failed' in probe.stdout, probe
    print("PASS package: installed Skill, executable client, notices; no runtime compiler needed", flush=True)
    subprocess.run([sys.executable, str(source / "tests/wayland/input-client.py")], check=True,
                   env={**os.environ, "GXDE_TEST_INPUT_CLIENT": str(skill / "scripts/input-client.sh")})
    if os.environ.get("GXDE_AI_SEE_AICORE") or shutil.which("gxde-ai-core"):
        subprocess.run([str(build / "gxde-ai-see-bundledskilltest"), str(data)], check=True)
    else:
        print("SKIP real Core auto-registration: gxde-ai-core is not installed", flush=True)
