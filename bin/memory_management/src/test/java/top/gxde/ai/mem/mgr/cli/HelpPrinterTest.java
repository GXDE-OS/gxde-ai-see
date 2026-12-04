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
 * Tests for {@link HelpPrinter}.
 */

package top.gxde.ai.mem.mgr.cli;

import static org.junit.jupiter.api.Assertions.assertTrue;

import org.junit.jupiter.api.Test;
import top.gxde.ai.mem.mgr.OutputCapture;

/** Tests for {@link HelpPrinter}. */
public class HelpPrinterTest {
  /** Ensures the help lists the commands. */
  @Test
  public void printHelpListsCommands() throws Exception {
    String output = OutputCapture.capture(HelpPrinter::printHelp);
    assertTrue(output.contains("dump"), "The help should list dump: " + output);
    assertTrue(output.contains("add global"), "The help should list add: " + output);
    assertTrue(output.contains("remove global"), "The help should list remove: " + output);
    assertTrue(output.contains("search global"), "The help should list search: " + output);
  }

  /** Ensures the namespaces are listed. */
  @Test
  public void printNamespacesListsNamespaces() throws Exception {
    String output = OutputCapture.capture(HelpPrinter::printNamespaces);
    assertTrue(output.contains("global"), "The namespaces should include global: " + output);
    assertTrue(output.contains("project"), "The namespaces should include project: " + output);
  }
}
