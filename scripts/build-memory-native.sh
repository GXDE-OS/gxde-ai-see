#!/bin/sh
# SPDX-FileCopyrightText: 2026 GXDE OS Team
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
: "${GRAALVM_HOME:?Set GRAALVM_HOME to a patched GraalVM Community JDK with native-image}"
repo_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repo_dir/bin/memory_management"
JAVA_HOME="$GRAALVM_HOME" ./gradlew --no-daemon check nativeCompile
