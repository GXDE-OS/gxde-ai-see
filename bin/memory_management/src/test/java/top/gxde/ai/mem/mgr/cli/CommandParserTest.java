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
 * Tests for {@link CommandParser}.
 */

package top.gxde.ai.mem.mgr.cli;

import static org.junit.jupiter.api.Assertions.assertDoesNotThrow;

import org.junit.jupiter.api.Test;

/** Tests for {@link CommandParser}. */
public class CommandParserTest {
  /** Ensures incomplete or unknown commands only print errors instead of throwing. */
  @Test
  public void invalidCommandsOnlyPrintErrors() {
    CommandParser commandParser = new CommandParser();
    assertDoesNotThrow(() -> commandParser.parseCommand(""));
    assertDoesNotThrow(() -> commandParser.parseCommand("bogus"));
    assertDoesNotThrow(() -> commandParser.parseCommand("dump"));
    assertDoesNotThrow(() -> commandParser.parseCommand("dump project"));
    assertDoesNotThrow(() -> commandParser.parseCommand("dump nonsense"));
    assertDoesNotThrow(() -> commandParser.parseCommand("add"));
    assertDoesNotThrow(() -> commandParser.parseCommand("add global"));
    assertDoesNotThrow(() -> commandParser.parseCommand("add project"));
    assertDoesNotThrow(() -> commandParser.parseCommand("add nonsense message"));
    assertDoesNotThrow(() -> commandParser.parseCommand("list"));
    assertDoesNotThrow(() -> commandParser.parseCommand("remove"));
    assertDoesNotThrow(() -> commandParser.parseCommand("remove global"));
    assertDoesNotThrow(() -> commandParser.parseCommand("remove global abc"));
    assertDoesNotThrow(() -> commandParser.parseCommand("remove project"));
    assertDoesNotThrow(() -> commandParser.parseCommand("remove project /tmp"));
    assertDoesNotThrow(() -> commandParser.parseCommand("remove nonsense 1"));
    assertDoesNotThrow(() -> commandParser.parseCommand("search"));
    assertDoesNotThrow(() -> commandParser.parseCommand("search global"));
    assertDoesNotThrow(() -> commandParser.parseCommand("search project"));
    assertDoesNotThrow(() -> commandParser.parseCommand("search project /tmp"));
    assertDoesNotThrow(() -> commandParser.parseCommand("search nonsense keyword"));
  }
}
