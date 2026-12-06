#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
case "${1:-}" in
    --probe|--connect) [ "$#" -eq 1 ] || exit 2 ;;
    *) echo 'Usage: input-client.sh --probe|--connect' >&2; exit 2 ;;
esac
skill_dir=$(CDPATH= cd -P -- "$(dirname -- "$0")/.." && pwd -P)
# Distribution packages provide the compiled client; source checkouts can build it.
packaged_client="$skill_dir/../../../../libexec/gxde-ai-see/input_client"
if [ -x "$packaged_client" ]; then
    exec "$packaged_client" "$1"
fi
for tool in cc c++ pkg-config wayland-scanner; do
    command -v "$tool" >/dev/null 2>&1 || { echo "Missing dependency: $tool" >&2; exit 2; }
done
pkg-config --exists wayland-client || { echo 'Missing development library: wayland-client' >&2; exit 2; }
build_dir=$(mktemp -d "${TMPDIR:-/tmp}/gxde-ai-input.XXXXXXXX")
child_pid=
cleanup() {
    if [ -n "$child_pid" ]; then
        kill "$child_pid" 2>/dev/null || true
        wait "$child_pid" 2>/dev/null || true
    fi
    rm -rf -- "$build_dir"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
mkdir -p "$build_dir/generated"
wayland-scanner client-header "$skill_dir/references/gxde-ai-input-use-v1.xml" "$build_dir/generated/gxde_ai_input_client.h"
wayland-scanner private-code "$skill_dir/references/gxde-ai-input-use-v1.xml" "$build_dir/gxde-ai-input-protocol.c"
# wayland-scanner generates C; compile its bindings as C, then link with C++.
# pkg-config emits compiler arguments, deliberately word-split here.
cc -std=c11 -Wall -Wextra -Werror \
    $(pkg-config --cflags wayland-client) \
    -c "$build_dir/gxde-ai-input-protocol.c" -o "$build_dir/protocol.o"
c++ -std=c++20 -Wall -Wextra -Werror -pedantic -I"$build_dir" \
    "$skill_dir/scripts/input_client.cc" "$build_dir/protocol.o" \
    $(pkg-config --cflags --libs wayland-client) -o "$build_dir/input-client"
"$build_dir/input-client" "$1" <&0 &
child_pid=$!
result=0
wait "$child_pid" || result=$?
child_pid=
exit "$result"
