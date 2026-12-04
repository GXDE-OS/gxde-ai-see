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
 * Prints help for CLI mode.
 */

package top.gxde.ai.mem.mgr.cli;

/** Class for printing help for CLI mode. */
public class HelpPrinter {
  /** The default constructor. */
  public HelpPrinter() {}

  /** Prints help for CLI mode. */
  public static void printHelp() {
    System.out.println("Commands: ");
    System.out.println("\tadd global <message>: Adds a memory to the global namespace.");
    System.out.println("\tadd project <UUID|DIR> <message>: Adds a memory to the workspace.");
    System.out.println("\tdump <namespace>: Prints every memory in the namespace.");
    System.out.println("\t  For the project namespace, give the UUID or DIR of the workspace.");
    System.out.println("\texit: Quits the CLI interface.");
    System.out.println("\tlist <set>: List down variables.");
    System.out.println("\t  Variables: ");
    System.out.println("\t\tnamespace: List down all memory namespaces.");
    System.out.println("\thelp: Print this screen.");
    System.out.println("\tremove global <id>: Removes a memory from the global namespace.");
    System.out.println("\tremove project <UUID|DIR> <id>: Removes a memory from the workspace.");
    System.out.println("\tsearch global <keyword>: Searches the global namespace.");
    System.out.println("\tsearch project <UUID|DIR> <keyword>: Searches the workspace.");
  }

  /** Prints namespace available. */
  public static void printNamespaces() {
    System.out.println("NAMESPACES: ");
    System.out.println("\tglobal: Global memory.");
    System.out.println("\tproject: Project-specific memory.");
  }
}
