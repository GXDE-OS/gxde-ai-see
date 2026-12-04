/* Copyright (C) 2026 CharOfString <root@charofstring.cc>
 *
 * This program is free software: you can redistribute it and/or modify it under the terms of the
 * GNU General Public License as published by the Free Software Foundation, either version 3 of the
 * License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
 * without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See
 * the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along with this program.
 * If not, see <https://www.gnu.org/licenses/>.
 * ------------------------------------------------------------------------------------------------
 * The main entry of memory management program.
 */

package top.gxde.ai.mem.mgr;

import java.io.IOException;
import java.nio.file.Path;
import java.sql.SQLException;
import top.gxde.ai.mem.mgr.backend.DataBaseHandler;
import top.gxde.ai.mem.mgr.backend.GlobalMemoryDatabaseFactory;
import top.gxde.ai.mem.mgr.cli.ReplHandler;
import top.gxde.ai.mem.mgr.external.ExternalServer;
import top.gxde.ai.mem.mgr.external.MemoryMcpServer;
import top.gxde.ai.mem.mgr.utils.PathHandler;
import top.gxde.ai.mem.mgr.utils.ProcessLock;

/** Entry point of GXDE AI memory management program. */
public class Main {
  private static boolean isExternalModeSet = false;

  /** Prints out help information for this program. */
  public static void printHelp() {
    System.out.println("GXDE AI Memory Management REL 1.0.0");
    System.out.println("====================================");
    System.out.println("Usage: gxde-ai-mem <Options>");
    System.out.println("Options: ");
    System.out.println("\t-h, --help: Prints out this message.");
    System.out.println("\t-e, --external: Starts protobuf TCP server, port printed to stdout.");
    System.out.println("\t--mcp [--workspace DIR]: Starts the scoped MCP stdio server.");
    System.out.println(
        "\t--context [--workspace DIR]: Prints the complete memory snapshot as JSON.");
  }

  /**
   * Handles single argument.
   *
   * @param curArg The current argument.
   */
  public static void handleArg(String curArg) {
    if (curArg.equals("-h") || curArg.equals("--help")) {
      printHelp();
    } else if (curArg.equals("-e") || curArg.equals("--external")) {
      isExternalModeSet = true;
    } else {
      System.err.println("Skipping unknown argument: \"" + curArg + "\"...");
    }
  }

  /**
   * The main entry point of program that prints help, runs the CLI REPL main loop, and handles SDK
   * calls. Only one instance runs at a time, guarded by a process lock.
   *
   * @param args The arguments passed in to the program.
   */
  public static void main(String[] args) {
    try {
      if (args.length > 0 && (args[0].equals("--mcp") || args[0].equals("--context"))) {
        String workspace = null;
        if (args.length == 3 && args[1].equals("--workspace")) {
          workspace = args[2];
        } else if (args.length != 1) {
          throw new IOException("Expected --mcp|--context [--workspace DIR]");
        }
        MemoryMcpServer server = new MemoryMcpServer(workspace);
        if (args[0].equals("--context")) {
          System.out.println(server.snapshot());
        } else {
          server.run(System.in, System.out);
        }
        return;
      }
      runLegacy(args);
    } catch (IOException | SQLException e) {
      System.err.println("Failed to start GXDE AI memory management: " + e.getMessage());
      System.exit(1);
    }
  }

  /**
   * Runs the existing CLI or TCP server with its lifetime lock.
   *
   * @param args The CLI arguments.
   * @throws IOException If startup fails.
   * @throws SQLException If the database cannot be opened.
   */
  private static void runLegacy(String[] args) throws IOException, SQLException {
    try (ProcessLock processLock = acquireProcessLock();
        DataBaseHandler dataBaseHandler = new GlobalMemoryDatabaseFactory().create()) {

      if (args.length > 0) {
        for (String curArg : args) {
          handleArg(curArg);
        }
      }

      if (isExternalModeSet) {
        ExternalServer externalServer = new ExternalServer();
        externalServer.start();
      } else {
        ReplHandler replHandler = new ReplHandler();
        replHandler.startRepl();
      }
    }
  }

  /**
   * Acquires the process lock in the data directory.
   *
   * @return The lock that is held while the program runs.
   * @throws IOException If the data directory cannot be resolved or the lock is already held.
   */
  private static ProcessLock acquireProcessLock() throws IOException {
    String dataDir = new PathHandler().getDataDir();
    if (dataDir == null) {
      throw new IOException("Failed to resolve or create the data directory.");
    }
    return new ProcessLock(Path.of(dataDir).resolve("process.lock"));
  }
}
