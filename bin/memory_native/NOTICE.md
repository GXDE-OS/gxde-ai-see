# GXDE native memory backend

Copyright 2026 CharOfString <root@charofstring.cc>
Copyright 2026 GXDE OS Team
License: GPL-3.0-or-later; see the accompanying LICENSE.

This executable ports the SQLite schema, FTS5 index/triggers, Java properties
workspace mapping and memory operations from `bin/memory_management/`. Its MCP
adapter follows that implementation's `MemoryMcpServer.java`. The original
`memory_protocol.proto` is shared directly, with C++ generated at build time.
The Java implementation remains in the source tree as the reference implementation.

The release executable is compiled with the rest of AI See for its target
architecture. It dynamically links the distribution's Qt Core/Network, SQLite
and Protobuf libraries. It contains no JVM, GraalVM runtime, JNI SQLite library,
Gson or directories-jvm code. Corresponding library packages supply their own
license notices and sources. The Protobuf BSD notice is also shipped here for
the generated protocol support.

Source and build scripts:
https://github.com/GXDE-OS/gxde-ai-see

Library sources:
- Qt: https://code.qt.io/cgit/qt/qtbase.git/
- SQLite (public domain): https://sqlite.org/src/
- Protobuf (BSD-3-Clause): https://github.com/protocolbuffers/protobuf
