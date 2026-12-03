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
 * The main entry of CLI REPL mode.
 */

package top.gxde.ai.mem.mgr.cli;

import java.util.Scanner;

/**
 * Handler for REPL mode.
 */
public class ReplHandler {
  private CommandParser commandParser;
  private Scanner scanner;

  /**
   * The default constructor of REPL handler.
   */
  public ReplHandler() {
    commandParser = new CommandParser();
    scanner = new Scanner(System.in);
  }

  /**
   * Kick-starts REPL mode.
   */
  public void startREPL() {
    System.out.println("GXDE AI Memory Management REL 1.0.0");
    System.out.println("Enter \"help\" for help.");
    while (true) {
      System.out.print("$ ");
      String commandIn = scanner.nextLine();
      commandParser.parseCommand(commandIn);
    }
  }
}
