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
 * Command parser for REPL mode.
 */

package top.gxde.ai.mem.mgr.cli;

import java.io.IOException;
import java.sql.SQLException;
import java.util.Arrays;
import java.util.List;
import top.gxde.ai.mem.mgr.backend.GlobalMemoryDatabaseFactory;
import top.gxde.ai.mem.mgr.backend.MemoryRecord;
import top.gxde.ai.mem.mgr.backend.ProjectMemoryDatabaseFactory;
import top.gxde.ai.mem.mgr.utils.UuidHandler;

/** The parser to parse commands. */
public class CommandParser {
  private HelpPrinter helpPrinter;

  /** The default constructor. */
  public CommandParser() {
    helpPrinter = new HelpPrinter();
  }

  /**
   * Gets actions for individual command.
   *
   * @param command The command input.
   * @throws IOException If the database file cannot be created.
   * @throws SQLException If the records cannot be read.
   */
  public void parseCommand(String command) throws SQLException, IOException {
    List<String> commandList = Arrays.asList(command.split(" "));

    if (commandList.get(0).equalsIgnoreCase("help")) {
      if (helpPrinter != null) {
        helpPrinter.printHelp();
      }
    } else if (commandList.get(0).equalsIgnoreCase("exit")) {
      System.out.println("GXDE AI memory management CLI interface shutting down... Bye!");
      System.exit(0);
    } else if (commandList.get(0).equalsIgnoreCase("list")) {
      if (commandList.size() < 2) {
        System.err.println("Please specify the variables to list down.");
      } else if (commandList.get(1).equalsIgnoreCase("namespace")) {
        helpPrinter.printNamespaces();
      } else {
        System.err.println("Unknown variable.");
      }
    } else if (commandList.get(0).equalsIgnoreCase("dump")) {
      handleDumpCommand(commandList);
    } else if (commandList.get(0).equalsIgnoreCase("add")) {
      handleAddCommand(command);
    } else if (commandList.get(0).equalsIgnoreCase("remove")) {
      handleRemoveCommand(command);
    } else if (commandList.get(0).equalsIgnoreCase("search")) {
      handleSearchCommand(command);
    } else {
      System.out.println("Unknown command: " + command + ".");
    }
  }

  /**
   * Handles the dump command.
   *
   * @param commandList The split command input.
   * @throws IOException If the database file cannot be created.
   * @throws SQLException If the records cannot be read.
   */
  private void handleDumpCommand(List<String> commandList) throws SQLException, IOException {
    if (commandList.size() < 2) {
      System.err.println("Please specify the namespace to dump.");
    } else if (commandList.get(1).equalsIgnoreCase("global")) {
      DumpDatabase.dumpGlobalDatabase();
    } else if (commandList.get(1).equalsIgnoreCase("project")) {
      if (commandList.size() < 3) {
        System.err.println("Please specify the project to dump by either giving UUID or DIR.");
      } else if (UuidHandler.isUuid(commandList.get(2))) {
        DumpDatabase.dumpProjectDatabaseFromUuid(commandList.get(2));
      } else {
        DumpDatabase.dumpProjectDatabaseFromDir(commandList.get(2));
      }
    } else {
      System.err.println("Unknown namespace.");
    }
  }

  /**
   * Handles the add command.
   *
   * @param command The command input.
   * @throws IOException If the database file cannot be created.
   * @throws SQLException If the record cannot be inserted.
   */
  private void handleAddCommand(String command) throws SQLException, IOException {
    String[] arguments = command.trim().split("\\s+", 3);
    if (arguments.length < 2) {
      System.err.println("Please specify the namespace that you would like to add memory to.");
    } else if (arguments[1].equalsIgnoreCase("global")) {
      if (arguments.length < 3 || arguments[2].isBlank()) {
        System.err.println("Please include the message that you wish to add.");
      } else {
        GlobalMemoryDatabaseFactory globalMemoryFactory = new GlobalMemoryDatabaseFactory();
        long id = globalMemoryFactory.addMemory(arguments[2], getCreator());
        System.out.println("Added memory #" + id + " to the global namespace.");
      }
    } else if (arguments[1].equalsIgnoreCase("project")) {
      String[] projectArguments = command.trim().split("\\s+", 4);
      if (projectArguments.length < 3) {
        System.err.println(
            "Please specify the project to add memory to by either giving UUID or DIR.");
      } else if (projectArguments.length < 4 || projectArguments[3].isBlank()) {
        System.err.println("Please include the message that you wish to add.");
      } else {
        ProjectMemoryDatabaseFactory projectMemoryDatabaseFactory =
            new ProjectMemoryDatabaseFactory();
        long id =
            projectMemoryDatabaseFactory.addMemory(
                projectArguments[2], projectArguments[3], getCreator());
        System.out.println("Added memory #" + id + " to the project namespace.");
      }
    } else {
      System.err.println("Unknown namespace.");
    }
  }

  /**
   * Gets the creator of memories added from the CLI.
   *
   * @return The name of the current user.
   */
  private static String getCreator() {
    return System.getProperty("user.name", "unknown");
  }

  /**
   * Handles the remove command.
   *
   * @param command The command input.
   * @throws IOException If the database file cannot be created.
   * @throws SQLException If the record cannot be removed.
   */
  private void handleRemoveCommand(String command) throws SQLException, IOException {
    String[] arguments = command.trim().split("\\s+", 4);
    if (arguments.length < 2) {
      System.err.println("Please specify the namespace that you would like to remove memory from.");
    } else if (arguments[1].equalsIgnoreCase("global")) {
      if (arguments.length < 3 || !isLong(arguments[2])) {
        System.err.println("Please include the ID of the memory that you wish to remove.");
      } else {
        GlobalMemoryDatabaseFactory globalMemoryFactory = new GlobalMemoryDatabaseFactory();
        if (globalMemoryFactory.removeMemory(Long.parseLong(arguments[2]))) {
          System.out.println("Removed memory #" + arguments[2] + " from the global namespace.");
        } else {
          System.err.println("No memory #" + arguments[2] + " in the global namespace.");
        }
      }
    } else if (arguments[1].equalsIgnoreCase("project")) {
      String[] projectArguments = command.trim().split("\\s+", 5);
      if (projectArguments.length < 3) {
        System.err.println(
            "Please specify the project to remove memory from by either giving UUID or DIR.");
      } else if (projectArguments.length < 4 || !isLong(projectArguments[3])) {
        System.err.println("Please include the ID of the memory that you wish to remove.");
      } else {
        ProjectMemoryDatabaseFactory projectMemoryDatabaseFactory =
            new ProjectMemoryDatabaseFactory();
        if (projectMemoryDatabaseFactory.removeMemory(
            projectArguments[2], Long.parseLong(projectArguments[3]))) {
          System.out.println(
              "Removed memory #" + projectArguments[3] + " from the project namespace.");
        } else {
          System.err.println("No memory #" + projectArguments[3] + " in the project namespace.");
        }
      }
    } else {
      System.err.println("Unknown namespace.");
    }
  }

  /**
   * Checks whether the value is a long.
   *
   * @param value The value to check.
   * @return True if the value is a long.
   */
  private static boolean isLong(String value) {
    if (value == null) {
      return false;
    }
    try {
      Long.parseLong(value);
      return true;
    } catch (NumberFormatException e) {
      return false;
    }
  }

  /**
   * Handles the search command.
   *
   * @param command The command input.
   * @throws IOException If the database file cannot be created.
   * @throws SQLException If the records cannot be read.
   */
  private void handleSearchCommand(String command) throws SQLException, IOException {
    String[] arguments = command.trim().split("\\s+", 3);
    if (arguments.length < 2) {
      System.err.println("Please specify the namespace to search.");
    } else if (arguments[1].equalsIgnoreCase("global")) {
      if (arguments.length < 3 || arguments[2].isBlank()) {
        System.err.println("Please include the keyword that you wish to search.");
      } else {
        GlobalMemoryDatabaseFactory globalMemoryFactory = new GlobalMemoryDatabaseFactory();
        printSearchResult(globalMemoryFactory.searchMemory(arguments[2]));
      }
    } else if (arguments[1].equalsIgnoreCase("project")) {
      String[] projectArguments = command.trim().split("\\s+", 4);
      if (projectArguments.length < 3) {
        System.err.println("Please specify the project to search by either giving UUID or DIR.");
      } else if (projectArguments.length < 4 || projectArguments[3].isBlank()) {
        System.err.println("Please include the keyword that you wish to search.");
      } else {
        ProjectMemoryDatabaseFactory projectMemoryDatabaseFactory =
            new ProjectMemoryDatabaseFactory();
        printSearchResult(
            projectMemoryDatabaseFactory.searchMemory(projectArguments[2], projectArguments[3]));
      }
    } else {
      System.err.println("Unknown namespace.");
    }
  }

  /**
   * Prints the result of a search.
   *
   * @param records The matched records.
   */
  private static void printSearchResult(List<MemoryRecord> records) {
    if (records.isEmpty()) {
      System.out.println("No memory matched the keyword.");
    } else {
      MemoryRecord.batchPrint(records);
    }
  }
}
