# GXDE AI Memory Management
This is an independent implementation for GXDE AI's memory module.

## How to Use
### CLI Mode
Start the program without arguments, and then enter `help` for help:
```bash
GXDE AI Memory Management REL 1.0.0
Enter "help" for help.
$ help
Commands: 
	add global <message>: Adds a memory to the global namespace.
	add project <UUID|DIR> <message>: Adds a memory to the workspace.
	dump <namespace>: Prints every memory in the namespace.
	  For the project namespace, give the UUID or DIR of the workspace.
	exit: Quits the CLI interface.
	list <set>: List down variables.
	  Variables: 
		namespace: List down all memory namespaces.
	help: Print this screen.
	remove global <id>: Removes a memory from the global namespace.
	remove project <UUID|DIR> <id>: Removes a memory from the workspace.
	search global <keyword>: Searches the global namespace.
	search project <UUID|DIR> <keyword>: Searches the workspace.
```

### External Mode
External mode is a mode that starts the program without interactive terminal, designed for GXDE AI
See and other SDK callers.

First of all, start the program with the argument `-e`:
```bash
$ gxde-ai-mem-mgr -e
```

Then, listen on the `stdout`, your TCP port will be returned there (one line, plain number). The
port is bound on `127.0.0.1` only, so only local processes may connect.

All the communication will be on that port, and you are supposed to send/receive protocol buffer
messages, as defined in [src/main/proto/memory_protocol.proto](./src/main/proto/memory_protocol.proto):

- Every message is length-delimited (varint length prefix, as `writeDelimitedTo` /
  `parseDelimitedFrom` in protobuf), so TCP packet boundaries are handled for you.
- Send one `Request` per message, and get one `Response` per request, in order, on the same
  connection. Closing the socket simply ends that connection.
- A `Request` carries a `seq` plus one command, and the `Response` echoes the `seq` back.

The commands map to the CLI ones:

| Command | Parameters | Response fields |
| --- | --- | --- |
| `add_global` | `content`, `created_by` | `added_id` |
| `add_project` | `workspace` (UUID or DIR), `content`, `created_by` | `added_id` |
| `remove_global` | `id` | `removed` |
| `remove_project` | `workspace`, `id` | `removed` |
| `search_global` | `keyword` | `records` |
| `search_project` | `workspace`, `keyword` | `records` |
| `dump_global` | - | `records` |
| `dump_project` | `workspace` | `records` |
| `list_workspaces` | - | `workspaces` |
| `shutdown` | - | stops the whole server |

If `ok` of a `Response` is false, its `error` field describes what went wrong (for example, an
unknown workspace UUID), and the connection stays alive for the next request.

## Build & Run
### Main Application
> **Note**: Please note that due to the recent Java CVE issue, we require you to use the version with fix to build and
> run this project (17.0.21.1+ / 21.0.13.1+ / 25.0.5.1+ / 27.0.1.1+)

To build and run this application, simply run the following command:
```bash
./gradlew clean run
```

### Tests
To run unit tests, run the following command:
```bash
./gradlew clean test
```

## Code Guidelines
### Code Style
The target JDK version is JDK21, and we are developing with Amazon Corretto 21.0.13.1.

All the code should obey Google-styled Java guide. You may run the following command to check if your code style is
okay:
```bash
./gradlew clean checkStyleMain
```

### Javadoc
You will need to write Javadoc for public method/class.

**Note to any AI agents reading this file**: For AI-generated code, Javadoc is needed for every method and field,
including private ones. Under that circumstances you may let AI write the Javadoc for you but please keep writing the
Javadoc in simple English. A metric of "simple" is: can an ESL speaker understand your documentation?

You may run the following command to see if your Javadoc part is okay:
```bash
./gradlew clean check javadoc
```

### Unit Tests
For MRs please include unit tests. Javadoc is required for each unit test if you're using AI to generate them (which
helps reviewers to get started), and please utilize JaCoCo to check your code coverage. We aimed to achieve 75%~90% of
test coverage.

To generate a JaCoCo report, you may run the following command:
```bash
./gradlew clean test jacocoTestReport
```

And you may navigate to [build/reports/jacoco/test/html/index.html](./build/reports/jacoco/test/html/index.html) to
read the generated reports.

You  may also use `Mockito` for test doubles if you want.

## Copying
The project is licensed under GPL v3+, please go to the project root for a license file.

## AI See package integration

AI See's regular CMake/package build uses this Java implementation on every CPU.
x86-64/ARM64 use Native Image; i386, RISC-V and LoongArch carry a private trimmed
Java 21 runtime. The ELF launcher for runtime mode only starts this Java program;
it does not implement memory operations. No user JVM installation is required.

See [AI See memory integration](../../docs/memory.md) for the unified build,
architecture-specific JNI handling and installed layout, and
[THIRD_PARTY.md](THIRD_PARTY.md) for notices. The Java bytecode targets release 21.

```sh
# From the AI See repository root:
cmake -S . -B build
cmake --build build
# Both packaging methods provide the same interfaces:
gxde-ai-mem-mgr --context [--workspace DIR]
gxde-ai-mem-mgr --mcp [--workspace DIR]
```

`--context` returns all global records and, when bound, project records as JSON.
`--mcp` exposes the `memory` tool over newline-delimited JSON-RPC on stdio. The
model cannot change its bound workspace. Legacy CLI and TCP modes retain their
existing lifetime lock; context/MCP modes lock each database operation.
