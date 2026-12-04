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
 * Tests for {@link Main}.
 */

package top.gxde.ai.mem.mgr;

import static org.junit.jupiter.api.Assertions.assertDoesNotThrow;
import static org.junit.jupiter.api.Assertions.assertTrue;

import org.junit.jupiter.api.Test;

/** Tests for {@link Main}. */
public class MainTest {
  /** Ensures the help argument prints the usage. */
  @Test
  public void helpArgumentPrintsUsage() throws Exception {
    String output = OutputCapture.capture(() -> Main.handleArg("-h"));
    assertTrue(output.contains("Usage: gxde-ai-mem"), "The help should print the usage: " + output);
    assertTrue(output.contains("-e, --external"), "The help should list -e: " + output);
  }

  /** Ensures the external argument is accepted. */
  @Test
  public void externalArgumentIsAccepted() {
    assertDoesNotThrow(() -> Main.handleArg("-e"));
    assertDoesNotThrow(() -> Main.handleArg("--external"));
  }

  /** Ensures unknown arguments are skipped. */
  @Test
  public void unknownArgumentIsSkipped() {
    assertDoesNotThrow(() -> Main.handleArg("--nonsense"));
  }
}
