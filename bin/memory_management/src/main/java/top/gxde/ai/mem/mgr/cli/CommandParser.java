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

import top.gxde.ai.mem.mgr.utils.UuidHandler;

import java.io.IOException;
import java.sql.SQLException;
import java.util.Arrays;
import java.util.List;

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
      if (commandList.size() < 2) {
        System.err.println("Please specify the namespace to dump.");
      } else if (commandList.get(1).equalsIgnoreCase("global")) {
        DumpDatabase.dumpGlobalDatabase();
      } else if (commandList.get(1).equalsIgnoreCase("project")) {
        if (commandList.size() < 3) {
          System.err.println("Please specify the project to dump by either giving UUID or DIR.");
        }
        if (UuidHandler.isUuid(commandList.get(2))) {
          DumpDatabase.dumpProjectDatabaseFromUuid(commandList.get(2));
        } else {
          DumpDatabase.dumpProjectDatabaseFromDir(commandList.get(2));
        }
      } else {
        System.err.println("Unknown variable.");
      }
    } else {
      System.out.println("Unknown command: " + command + ".");
    }
  }
}
