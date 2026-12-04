# Persistent memory

The `gxde-ai-mem-mgr` ELF is a required component of AI See. The normal CMake build
compiles it from `bin/memory_native/`, tests it and installs it with the app. There
is no separate memory CI, optional build switch or prebuilt artifact download.
A memory compile or conformance-test failure fails the complete package build.

The implementation ports the original Java backend in `bin/memory_management/`
to C++, sharing its protobuf schema and preserving its SQLite databases, FTS5
indexes/triggers and escaped Java-properties workspace mapping. Java remains in
the source tree as a reference; release packages use the C++ implementation. No
JVM, GraalVM, JNI library extraction or Java libraries are needed.

## Injection and tools

- A new or rebuilt chat session receives **all global records**.
- Coding sessions also receive **all records from their current workspace**.
  Code without a workspace receives only global records.
- Every prompt, including a manual retry, receives a reminder to proactively add,
  remove and fuzzy-search memory with the `gxde_memory` MCP server's `memory`
  tool. Subsequent turns omit the initial full snapshot. `dump` refreshes it.
- Core's turn-scoped `context_injector` appends the text outside the visible user
  message and stored transcript. It is not a persistent system-prompt setting.
  Responses quoting memory remain ordinary history.
- The tool accepts `action: add|remove|search|dump`, `scope: global|project`, plus
  `content` for add, `keyword` for search or string `id` for remove. Existing Core
  permission policy applies.
- Project scope is bound by the caller's server arguments. Chat cannot request
  project scope, and coding models cannot supply another workspace path or UUID.

The existing XDG data directory (`gxde-ai-mem-mgr`), global/project SQLite files
and `workspace_map.properties` are reused. No data is written into project folders.
The C++ backend uses the same POSIX record lock as Java FileChannel, held per
operation so multiple chats can coexist. A reference Java CLI/TCP process holding
its lifetime lock is respected; native requests time out instead of bypassing it.

## Unified build, CI and installation

Use the normal build commands:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build
```

Besides AI See's existing Qt dependencies, the builder requires SQLite development
files, Protobuf development files/compiler and Python 3 for conformance tests.
Debian `Build-Depends` and Arch `makedepends` contain them. The existing shared
package workflow builds Debian and Arch packages; its normal CMake invocation
now builds and tests memory automatically, without an artifact-transfer stage.

Both executables are installed in `bin`, and license notices in
`share/doc/gxde-ai-see/memory/`. Debian derives runtime library dependencies via
`${shlibs:Depends}`; Arch lists SQLite and Protobuf dependencies explicitly. A
package containing AI See without its memory ELF is incomplete.

The memory target uses portable C++17, the same compiler/sysroot as AI See and the
unchanged protobuf schema. There is no x86/ARM-only toolchain requirement: i386,
RISC-V and LoongArch take the same source build path as x86-64 and AArch64. Each
package uses its own distribution's libraries; Ubuntu runner binaries are not
copied into Debian or Arch root filesystems. Local execution has been verified on
x86-64; other architectures run the required tests in their package-build jobs.

## Runtime integrity fallback

Production packages always include the ELF. If it is manually deleted, damaged
or cannot run, AI See still avoids injecting unusable memory instructions and
continues normal chat. This runtime fallback is not a supported memory-free
package variant.

AI See looks for an executable ELF next to itself and then in `PATH`.
`GXDE_AI_MEMORY_PROGRAM` may select an explicit path for debugging; an empty or
nonexistent override disables memory at runtime. Scripts and JARs do not qualify.
Snapshot loading has a seven-second timeout. For an interrupted session, retry
retains completed work and omits context if memory is unavailable.

## Verification and reference compatibility

The build runs `tests/memory/native.py` against the produced ELF with Java absent
from `PATH`, using temporary databases. It covers Unicode, global/project
isolation, concurrent clients, all protobuf commands, fragmented frames and
recovery after backend errors. The test is also registered with CTest.

The Qt integration test `build/gxde-ai-see-memorytest` exercises the real Core and
fake provider, validating injection, model writes and missing/failed ELF fallback.
It writes only temporary databases.

A developer with the reference Java Native Image available can additionally run:

```sh
python3 tests/memory/native.py build/gxde-ai-mem-mgr /path/to/java-reference-elf
```

This alternates Java/C++ reads and writes in the same temporary databases,
including FTS queries and workspace paths containing Unicode, spaces and escaped
properties characters. The reference executable is not required for packaging.
