# Persistent memory

AI See uses the memory management program in `bin/memory_management/`. Its Java
code is compiled into a native ELF with GraalVM Native Image. Users do not need a
JVM, Java installation, or Java libraries. This is a native runtime image rather
than a JAR launcher; the Linux build still links system libc, libm and zlib, and
SQLite JDBC extracts its bundled native library at runtime.

## Injection and tools

- A newly created or rebuilt chat session receives **all global records**.
- Coding sessions also receive **all records from their current workspace**.
  Code without a workspace receives only global records.
- Each prompt, including manual retries, receives a fresh reminder to proactively
  add, remove and fuzzy-search memory with the `gxde_memory` MCP server's `memory`
  tool. Later turns omit the initial full snapshot. `dump` can refresh it.
- Text is appended through Core's turn-scoped `context_injector` metadata, outside
  the visible user message and stored transcript. It is not a persistent system
  prompt setting. Responses quoting memory remain ordinary history.
- The model chooses `action: add|remove|search|dump` and `scope: global|project`.
  `content` is required for add, `keyword` for search and a string `id` for remove.
  Existing Core tool permission policy applies.
- Project access is bound in the native server's startup arguments. Chat cannot
  request project scope, and a coding model cannot supply another workspace path
  or UUID. Moving to another folder creates a server with the appropriate scope.

Memory uses the original XDG data directory (`gxde-ai-mem-mgr`), global/project
SQLite databases and path-to-UUID mapping. No data is written to the project
folder. CLI REPL and protobuf TCP `--external` remain available. They keep their
exclusive lifetime lock; MCP and context readers acquire the same lock per
operation so multiple chat sessions can coexist. If a legacy instance holds the
lock, memory requests time out rather than bypassing it.

## Availability

AI See looks for executable `gxde-ai-mem-mgr` next to its own binary and then in
`PATH`. `GXDE_AI_MEMORY_PROGRAM` can explicitly select an absolute ELF path; an
empty or nonexistent override disables memory. Executable scripts and JARs do not
qualify. There is no JVM fallback or automatic toolchain download.

Before sending a turn, AI See validates the ELF and reads its snapshot with a
seven-second timeout. Missing ELF, failed execution, malformed output and database
errors disable memory injection and built-in server registration for that turn;
normal conversation continues. For an existing interrupted session, retry keeps
its completed work and omits unavailable memory context.

## Build and install

Install a patched **GraalVM Community** JDK matching the security baseline in
`build.gradle`, plus a C compiler and zlib development files. The verified
x86-64 toolchain is GraalVM Community 25.6.5.1 / JDK 25.0.5.1.

```sh
export GRAALVM_HOME=/path/to/graalvm
scripts/build-memory-native.sh
python3 tests/memory/native.py bin/memory_management/build/native/nativeCompile/gxde-ai-mem-mgr
cmake -S . -B build
cmake --build build
cmake --install build
```

The ELF is produced at
`bin/memory_management/build/native/nativeCompile/gxde-ai-mem-mgr`. CMake copies
it alongside the development app and installs it to `bin`, with its notices under
`share/doc/gxde-ai-see/memory/`. Keep the accompanying `notices/` directory with
standalone distributions; see [third-party details](../bin/memory_management/THIRD_PARTY.md).

Alternatively configure `-DGXDE_BUILD_MEMORY=ON` to run the native build from
CMake. `-DGXDE_MEMORY_EXECUTABLE=/path/to/gxde-ai-mem-mgr` selects an existing
prebuilt artifact (with adjacent `notices/`). The normal Qt build does not require
Java/GraalVM and succeeds without memory. In particular, architectures without a
usable Native Image toolchain, including current RISC-V builds, ship without that
ELF and therefore keep memory disabled. Never ship another architecture's ELF as
a fallback.

The native GitHub Actions workflow builds x86-64 and AArch64 artifacts with pinned
toolchain checksums and tests storage, concurrency and protobuf without Java in
`PATH`. The Qt integration test is `build/gxde-ai-see-memorytest`; it exercises the
real Core against the fake provider and uses only temporary databases.
