# Native memory distribution notices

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
