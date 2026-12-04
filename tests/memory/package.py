#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify the actual packaged image remains usable after installation/relocation."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

image = Path(sys.argv[1]).resolve()
metadata = json.loads((image / 'notices/package.json').read_text())
assert metadata['implementation'] == 'Java'
assert metadata['mode'] in ('native', 'runtime')
for entry in [image, *image.rglob('*')]:
    if not entry.is_symlink():
        assert entry.stat().st_mode & 0o004, f'Ordinary users cannot read {entry}'
        if entry.is_dir():
            assert entry.stat().st_mode & 0o001, f'Ordinary users cannot traverse {entry}'
if metadata['mode'] == 'runtime':
    assert (image / 'lib/runtime/bin/java').is_file()
    assert (image / 'lib/app/memory.jar').is_file()
with tempfile.TemporaryDirectory(prefix='gxde-memory-relocate-') as directory:
    relocated = Path(directory) / 'relocated image 中文'
    shutil.copytree(image, relocated, symlinks=True)
    executable = Path(directory) / 'gxde-ai-mem-mgr'
    executable.symlink_to(relocated / 'bin/gxde-ai-mem-mgr')
    env = dict(os.environ, HOME=directory, XDG_DATA_HOME=directory + '/data',
               XDG_CONFIG_HOME=directory + '/config', XDG_CACHE_HOME=directory + '/cache',
               JAVA_HOME='/missing-java', PATH='/missing-java')
    result = subprocess.run([str(executable), '--context'], env=env, capture_output=True,
                            text=True, check=True, timeout=15)
    assert json.loads(result.stdout) == {'global': []}
    assert 'pure virtual' not in result.stderr and 'Fatal' not in result.stderr, result.stderr
print('PASS Java package permissions, relocation and ELF symlink without system Java')
