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
 * Tests for {@link ReplHandler}.
 */

package top.gxde.ai.mem.mgr.cli;

import static org.junit.jupiter.api.Assertions.assertDoesNotThrow;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.io.ByteArrayInputStream;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import org.junit.jupiter.api.Test;
import top.gxde.ai.mem.mgr.OutputCapture;

/** Tests for {@link ReplHandler}. */
public class ReplHandlerTest {
  /** Ensures the REPL handles commands and ends when the input ends. */
  @Test
  public void replRunsUntilInputEnds() throws Exception {
    InputStream original = System.in;
    System.setIn(new ByteArrayInputStream("help\nbogus\n".getBytes(StandardCharsets.UTF_8)));
    try {
      String output =
          OutputCapture.capture(() ->
              assertDoesNotThrow(() -> {
                ReplHandler replHandler = new ReplHandler();
                replHandler.startRepl();
              }));
      assertTrue(output.contains("Commands:"), "The help command should print help: " + output);
      assertTrue(output.contains("Unknown command: bogus."), output);
    } finally {
      System.setIn(original);
    }
  }
}
