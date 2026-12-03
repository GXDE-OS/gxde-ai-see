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

/**
 * Entry point of GXDE AI memory management program.
 */
public class Main {
  /**
   * Prints out help information for this program.
   */
  public static void printHelp() {
    System.out.println("GXDE AI Memory Management REL 1.0.0");
    System.out.println("====================================");
    System.out.println("Usage: gxde-ai-mem <Options>");
    System.out.println("Options: ");
    System.out.println("\t-h, --help: Prints out this message.");
  }

  /**
   * Handles single argument.
   * @param curArg The current argument.
   */
  public static void handleArg(String curArg) {
    if (curArg.equals("-h") || curArg.equals("--help")) {
      printHelp();
    }
  }

  /**
   * The main entry point of program that prints help, runs the CLI REPL main loop, and handles
   * SDK calls.
   *
   * @param args The arguments passed in to the program.
   */
  public static void main(String[] args) {
    if (args.length > 0) {
      for (String curArg : args) {
        handleArg(curArg);
      }
    }
  }
}
