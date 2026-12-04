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
 * Captures the standard output in tests.
 */

package top.gxde.ai.mem.mgr;

import java.io.ByteArrayOutputStream;
import java.io.PrintStream;
import java.nio.charset.StandardCharsets;

/** Captures the standard output while an action runs. */
public class OutputCapture {
  /** The default constructor. */
  public OutputCapture() {}

  /** An action that may throw a checked exception. */
  @FunctionalInterface
  public interface CheckedAction {
    /**
     * Runs the action.
     *
     * @throws Exception If the action fails.
     */
    void run() throws Exception;
  }

  /**
   * Captures the standard output of the action.
   *
   * @param action The action to run.
   * @return The captured output.
   * @throws Exception If the action fails.
   */
  public static String capture(CheckedAction action) throws Exception {
    PrintStream original = System.out;
    ByteArrayOutputStream output = new ByteArrayOutputStream();
    System.setOut(new PrintStream(output, true, StandardCharsets.UTF_8));
    try {
      action.run();
    } finally {
      System.setOut(original);
    }
    return output.toString(StandardCharsets.UTF_8);
  }
}
