# Java memory distribution notices

The memory program remains GPL-3.0-or-later. Its source, Gradle build and Native
Image build script are in this repository. The MCP adapter reuses the existing
SQLite/protobuf backend without copying it into AI Core.

| Component | Version | License | Corresponding upstream source |
| --- | --- | --- | --- |
| directories-jvm | 26 | MPL-2.0 | https://repo.maven.apache.org/maven2/dev/dirs/directories/26/directories-26-sources.jar |
| sqlite-jdbc | 3.50.3.0 | Apache-2.0; original Zentus code BSD-2-Clause | https://github.com/xerial/sqlite-jdbc/tree/3.50.3.0 |
| SQLite bundled by sqlite-jdbc | 3.50.3 | Public domain | https://sqlite.org/2025/sqlite-src-3500300.zip |
| protobuf-java | 4.29.3 | BSD-3-Clause | https://github.com/protocolbuffers/protobuf/tree/v29.3 |
| Gson | 2.13.2 | Apache-2.0 | https://github.com/google/gson/tree/gson-parent-2.13.2 |
| Error Prone annotations | 2.41.0 | Apache-2.0 | https://github.com/google/error-prone/tree/v2.41.0 |

LoongArch/RISC-V source generation uses the distribution's `protobuf-compiler`
(build tool only, BSD-3-Clause), with sources and patches provided by the package
distribution: https://sources.debian.org/src/protobuf/ . Its supported version is
checked before generation; the shipped Java runtime dependency remains 4.29.3.

The build uses the unmodified official Gradle 9.6.0 Wrapper (Apache-2.0). Its
license is embedded in `gradle-wrapper.jar` and retained in the generated scripts;
matching source is https://github.com/gradle/gradle/tree/v9.6.0 . The Wrapper and
Gradle distribution are build tools and are not installed with the memory image.

`licenses/` contains the dependency license texts, including the original SQLite
JDBC notice. The unmodified MPL directories-jvm source JAR is included in the
native distribution's `notices/sources/` directory. No changes to that library
are made by this integration.

Native Image incorporates parts of GraalVM/OpenJDK into the executable. The build
copies the selected toolchain's top-level licenses, third-party notices, complete
`legal/` tree and `release` version information into `notices/graalvm/`. Redistribute
that directory with the ELF; it includes the applicable GPLv2 Classpath exception,
UPL and other runtime notices. The verified build uses GraalVM Community
25.6.5.1 / OpenJDK 25.0.5.1:

- https://github.com/graalvm/graalvm-ce-builds/releases/tag/graal-25.6.5.1
- https://github.com/oracle/graal/tree/graal-25.6.5.1
- https://github.com/openjdk/jdk25u/tree/jdk-25.0.5.1-ga

When changing the toolchain or dependency versions, update this table and ship the
new toolchain's matching notices and source references. Debian installation puts
these files under `/usr/share/doc/gxde-ai-see/memory/`. A release containing only
the ELF without its accompanying notices is incomplete.


## Private OpenJDK runtime images

On i386, RISC-V and LoongArch the package uses the original Java program with a
`jlink`-trimmed OpenJDK 21 runtime. The ELF launcher only calls that private Java
executable; it contains no memory backend implementation. The runtime's complete
legal tree is shipped in the image and copied to `notices/openjdk-legal/`.
`notices/openjdk-release` records the exact selected distribution/version, and
`notices/package.json` records architecture and packaging method.

Matching OpenJDK sources and distribution packaging are available from:

- https://github.com/openjdk/jdk21u (upstream OpenJDK 21 updates)
- https://github.com/loongson/jdk21u (LoongArch port)
- https://sources.debian.org/src/openjdk-21/ (Debian source and patches)
- https://gitlab.archlinux.org/archlinux/packaging/packages/java21-openjdk (Arch packaging)

Use sources matching `openjdk-release` when redistributing a particular runtime;
a reference to a different version is not corresponding source. Keep the runtime
legal information and distribution source/patch provenance with release artifacts.

For architectures missing from the SQLite JDBC JAR, the same upstream JNI driver
and SQLite 3.50.3 are built from SHA-256-pinned archives. The complete source
archives and their original notices are shipped under `notices/sources/`.
`sqlite-jni-ISC` preserves NativeDB.c's David Crawshaw ISC notice, and
`sqlite-extension-functions-notice` preserves the SQLite extension notice.
Dependency versions and the original Java program remain the same.

The entire image and these notices install with AI See under
`/usr/lib/gxde-ai-see/memory/` and `/usr/share/doc/gxde-ai-see/memory/`.
