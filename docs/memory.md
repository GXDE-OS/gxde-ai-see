# Java memory integration

AI See uses the original Java program in `bin/memory_management/`. Its Java
business code, SQLite schema, workspace mapping and protobuf protocol are shared
by every architecture. There is no rewritten C++ memory backend.

## One required package build

The existing Debian/Arch package workflow invokes normal CMake. CMake builds,
tests and installs Java memory together with AI See. Memory compilation or test
failure fails the complete package. There is no separate memory workflow,
artifact-transfer step, or option to release a package without memory.

Packaging depends on the target CPU:

| Target | Packaging |
| --- | --- |
| x86-64 / amd64 | GraalVM Native Image of the Java program |
| AArch64 / arm64 | GraalVM Native Image of the Java program |
| i386 | The Java program plus a private, trimmed Java 21 runtime |
| RISC-V 64 | The Java program plus a private, trimmed Java 21 runtime |
| LoongArch 64 | The Java program plus a private, trimmed Java 21 runtime and matching SQLite JNI library |

The private-runtime mode is **not pure AOT or a single-file static executable**.
Its ELF is a small launcher that only executes the bundled Java command with the
original program's classpath and arguments. It contains no memory logic and never
searches `PATH` for Java. Users do not install a JVM or register Java alternatives.

Java classes target release 21, avoiding Java 25 bytecode on the i386 JDK 21 port.
Native Image builders use a pinned GraalVM Community release. The CMake target
checks the actual ELF machine/class for the target CPU, so it cannot silently
ship an x86-64 executable in another architecture's package.

## SQLite JNI on LoongArch

The pinned `sqlite-jdbc:3.50.3.0` JAR contains Linux x86, x86-64, AArch64 and
RISC-V libraries, but no LoongArch library. For missing targets the builder
compiles **that same upstream JDBC driver's JNI library** using its Makefile and
SQLite 3.50.3 amalgamation, with pinned SHA-256 checksums. It does not replace the
Java backend or JDBC driver.

The matching JNI library is installed privately and selected with
`org.sqlite.lib.path`. Its complete pinned source archives, licenses and notices
are included with the image. A forward declaration for an upstream extension is
supplied at build time for modern C compilers; dependency Java/SQLite sources are
not edited. Builds and conformance tests fail if JNI cannot load or FTS5 is absent.

## Build and installation

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
cmake --install build
```

Build dependencies include Python 3.12+, a patched OpenJDK 21 JDK for private
runtime targets, and normal C build tools, zlib development files, Make, Perl and
Unzip. Native targets use `GRAALVM_HOME` when explicitly configured, otherwise the
builder downloads the pinned, checksum-verified target-architecture toolchain
into the build cache. No downloads occur when the installed application runs.

Debugging controls select a packaging method, never disable memory:

- `-DGXDE_MEMORY_BUILD_MODE=auto` is the normal default.
- `native` forces Native Image on a supported CPU.
- `runtime` allows testing the private runtime on x86-64/ARM64 too.
- `GXDE_MEMORY_JAVA_HOME` selects the patched JDK 21 used by runtime packaging.

The installed layout is:

```text
/usr/bin/gxde-ai-see
/usr/bin/gxde-ai-mem-mgr -> ../lib/gxde-ai-see/memory/bin/gxde-ai-mem-mgr
/usr/lib/gxde-ai-see/memory/bin/gxde-ai-mem-mgr
/usr/lib/gxde-ai-see/memory/lib/runtime/   # private-runtime mode
/usr/lib/gxde-ai-see/memory/lib/app/       # original Java/dependency JARs
/usr/lib/gxde-ai-see/memory/lib/jni/       # rebuilt JNI when required
/usr/share/doc/gxde-ai-see/memory/         # notices and package metadata
```

The private runtime is installed as part of the same AI See package. Debian's
`${shlibs:Depends}` collects its native library requirements; no runtime JRE
package dependency is added. All files are normalized for ordinary-user access.
The OpenJDK/GraalVM legal notices and exact runtime release information accompany
the image; see [third-party notices](../bin/memory_management/THIRD_PARTY.md).

## Memory manager

The sidebar **Memory** entry opens an embedded GXTK7 panel in the main window’s right content area. Select global memory
or a registered workspace, then search, add, edit or delete records. Deletion
requires confirmation; editing preserves the record ID, author and creation time
and updates its full-text search index. Failed saves retain the editor content.

The manager calls the original Java ELF over MCP. Its internal `gxde/workspaces`
RPC lists registered workspace directories for the UI; it is not a model-facing
tool and does not expand the model's workspace permissions. User-created records
store the current OS username in `created_by`. Model-created records must provide
the model name; each turn reminds the model of this requirement. The field accepts
arbitrary names rather than a fixed list of roles. Existing author values are
displayed as stored and are preserved when content is edited. All successful manual changes invalidate the in-process memory
snapshot for existing conversations without restarting Core.

## Turn context

- A new or rebuilt chat session receives all global memory records.
- Coding sessions additionally receive all memory from the caller-selected
  current workspace. Code without a workspace receives only global memory.
- Every prompt, including manual retries, receives a fresh reminder to proactively
  add, update, remove and fuzzy-search memory using `gxde_memory`'s `memory` MCP tool.
  Later turns omit the initial full snapshot unless the manager has changed
  records; the next turn then receives a fresh snapshot. `dump` also refreshes records.
- Core's turn-scoped `context_injector` appends the text outside visible user
  messages and stored transcripts. Responses quoting it remain normal history.
- Project tool scope is bound by the caller, so the model cannot supply another
  workspace path or UUID. Existing tool permission policy applies.

Production packages always include memory. If the ELF or its private runtime is
manually removed or damaged, AI See retains its runtime integrity fallback:
unavailable memory is omitted and ordinary chat continues. This is not a supported
memory-free package variant. `GXDE_AI_MEMORY_PROGRAM` remains an explicit debug
path override; scripts/JARs do not pass its ELF check.

## Validation

The project ships the official Gradle 9.6.0 Wrapper, with a pinned distribution
SHA-256, a 60-second network timeout and five download retries with exponential
backoff starting at two seconds. This also covers fresh chroots where the Gradle
distribution is not yet cached. Updating the distribution URL alone does not
update the Wrapper JAR; keep the generated JAR and scripts in sync when upgrading.
`tests/memory/wrapper.py /path/to/gradle-9.6.0-bin.zip` verifies fresh-cache
recovery after repeated dropped connections and rejection of a corrupt ZIP,
using a local HTTP server and temporary Gradle homes only.

LoongArch and RISC-V builds use the distribution's `protobuf-compiler` because
upstream does not publish protoc 4.29.3 executables for those CPUs. The builder
passes its absolute path as `GXDE_MEMORY_PROTOC`; other CPUs keep the pinned
upstream compiler unless that variable is explicitly supplied. The builder
accepts protoc 3.21.12 through 29.3 and rejects newer generators that require a
newer Java runtime. Debian 13's 3.21.12 generates Java code compatible with the
unchanged protobuf-java 4.29.3 dependency. This is a build dependency only;
installed users need neither protoc nor a system JVM.

When the SQLite JDBC JAR has no native library for the target CPU, the builder
first resolves the JARs, builds upstream JNI, then runs every Java check with that
library available to the test JVM. The same library goes into the final image.
`--force-jni` exercises this ordering on hosts already supported by the JAR.

Plugin resolution and Java dependencies both try the Google-hosted Maven Central
mirror first. The Gradle Plugin Portal and Maven Central remain the respective
fallbacks for artifacts absent from the mirror. This avoids Central's shared-IP
HTTP 429 limit for mirrored artifacts, including transitive Gradle plugin
dependencies. Versions and required build checks remain unchanged.

Linux builds require procfs at `/proc`. Some CI builders enter a plain directory
as a chroot without making its root a mount point. Gradle 9.6 then fails during
startup because Java's `Files.getFileStore` cannot find `/` in `/proc/self/mounts`.
AI See's memory build script detects this and recursively self-binds the chroot
root, preserving its existing submounts. This setup requires root and mount
privileges only in such broken chroots; normal developer builds do not mount
anything. Both Java packaging modes use the same setup, with no shared workflow
changes or skipped checks.

Both packaging methods run the Java tests/style/coverage checks and the same
`tests/memory/native.py` conformance test without system Java in `PATH`. The suite
checks Unicode, FTS, concurrent clients, namespace isolation and protobuf TCP.
`tests/memory/package.py` checks ordinary-user permissions, relocation and symlink
execution. CTest also runs these against the complete produced image.

The Qt integration test `build/gxde-ai-see-memorytest` exercises real Core and a
fake provider, checking initial/follow-up injection, coding workspaces, model
writes and unavailable-backend fallback. Tests use temporary databases only.

For a developer check of the JNI build on a host whose JAR already includes JNI:

```sh
python3 scripts/build-memory.py --output /tmp/memory-test/memory-image \
  --arch x86_64 --mode runtime --force-jni
```

Local validation covers x86-64 Native Image, private runtime and forced JNI
rebuild. Other CPU executions are checked by their existing per-architecture
package jobs; they have not been claimed as locally tested.

The Debian build dependencies include the GXTK7 QML runtime and the Qt Quick
Layouts/Window modules because `memory-manager` instantiates the real native UI
during `dh_auto_test`. Binary-package runtime dependencies alone are not
installed when building in a clean chroot; development headers do not provide
`QtQuick.Controls.Gxde`.

The memory panel shares the conversation background and page transition with
Skills. Returning to a conversation preserves its mounted view, scroll position
and draft. Add/edit and delete confirmations remain small GXTK7 dialogs.
