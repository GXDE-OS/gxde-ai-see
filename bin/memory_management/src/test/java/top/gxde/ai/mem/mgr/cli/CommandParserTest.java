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
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;
import static org.mockito.ArgumentMatchers.anyLong;
import static org.mockito.ArgumentMatchers.anyString;
import static org.mockito.ArgumentMatchers.eq;
import static org.mockito.Mockito.mockConstruction;
import static org.mockito.Mockito.mockStatic;
import static org.mockito.Mockito.verify;
import static org.mockito.Mockito.when;

import java.util.List;
import java.util.UUID;
import org.junit.jupiter.api.Test;
import org.mockito.MockedConstruction;
import org.mockito.MockedStatic;
import top.gxde.ai.mem.mgr.OutputCapture;
import top.gxde.ai.mem.mgr.backend.GlobalMemoryDatabaseFactory;
import top.gxde.ai.mem.mgr.backend.MemoryRecord;
import top.gxde.ai.mem.mgr.backend.ProjectMemoryDatabaseFactory;

/** Tests for {@link CommandParser}. */
public class CommandParserTest {
  /** The parser under test. */
  private final CommandParser commandParser = new CommandParser();

  /** Ensures incomplete or unknown commands only print errors instead of throwing. */
  @Test
  public void invalidCommandsOnlyPrintErrors() {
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

  /** Ensures the list command prints the namespaces. */
  @Test
  public void listCommandPrintsNamespaces() throws Exception {
    String output = OutputCapture.capture(() -> commandParser.parseCommand("list namespace"));
    assertTrue(output.contains("global"), "The namespaces should be listed: " + output);
  }

  /** Ensures the add command inserts into the global namespace. */
  @Test
  public void addGlobalInsertsMemory() throws Exception {
    try (MockedConstruction<GlobalMemoryDatabaseFactory> mocked =
        mockConstruction(
            GlobalMemoryDatabaseFactory.class,
            (factory, context) ->
                when(factory.addMemory(anyString(), anyString())).thenReturn(1L))) {
      commandParser.parseCommand("add global hello world");
      assertEquals(1, mocked.constructed().size(), "The factory should be used.");
      verify(mocked.constructed().get(0)).addMemory(eq("hello world"), anyString());
    }
  }

  /** Ensures the add command inserts into the workspace. */
  @Test
  public void addProjectInsertsMemory() throws Exception {
    try (MockedConstruction<ProjectMemoryDatabaseFactory> mocked =
        mockConstruction(
            ProjectMemoryDatabaseFactory.class,
            (factory, context) ->
                when(factory.addMemory(anyString(), anyString(), anyString())).thenReturn(2L))) {
      commandParser.parseCommand("add project /tmp/ws hello world");
      assertEquals(1, mocked.constructed().size(), "The factory should be used.");
      verify(mocked.constructed().get(0)).addMemory(eq("/tmp/ws"), eq("hello world"), anyString());
    }
  }

  /** Ensures the remove command removes from the global namespace. */
  @Test
  public void removeGlobalRemovesMemory() throws Exception {
    try (MockedConstruction<GlobalMemoryDatabaseFactory> mocked =
        mockConstruction(
            GlobalMemoryDatabaseFactory.class,
            (factory, context) -> when(factory.removeMemory(anyLong())).thenReturn(true))) {
      commandParser.parseCommand("remove global 1");
      verify(mocked.constructed().get(0)).removeMemory(1L);
    }
  }

  /** Ensures the remove command removes from the workspace. */
  @Test
  public void removeProjectRemovesMemory() throws Exception {
    try (MockedConstruction<ProjectMemoryDatabaseFactory> mocked =
        mockConstruction(
            ProjectMemoryDatabaseFactory.class,
            (factory, context) ->
                when(factory.removeMemory(anyString(), anyLong())).thenReturn(false))) {
      commandParser.parseCommand("remove project /tmp/ws 3");
      verify(mocked.constructed().get(0)).removeMemory("/tmp/ws", 3L);
    }
  }

  /** Ensures the search command searches the global namespace and prints the results. */
  @Test
  public void searchGlobalPrintsResults() throws Exception {
    try (MockedConstruction<GlobalMemoryDatabaseFactory> mocked =
        mockConstruction(
            GlobalMemoryDatabaseFactory.class,
            (factory, context) ->
                when(factory.searchMemory(anyString()))
                    .thenReturn(
                        List.of(new MemoryRecord(1, "first memory", "2026-12-04", "tester"))))) {
      String output =
          OutputCapture.capture(() -> commandParser.parseCommand("search global memory"));
      assertEquals(1, mocked.constructed().size(), "The factory should be used.");
      assertTrue(output.contains("first memory"), "The result should be printed: " + output);
    }
  }

  /** Ensures the search command searches the workspace. */
  @Test
  public void searchProjectPrintsResults() throws Exception {
    try (MockedConstruction<ProjectMemoryDatabaseFactory> mocked =
        mockConstruction(
            ProjectMemoryDatabaseFactory.class,
            (factory, context) ->
                when(factory.searchMemory(anyString(), anyString()))
                    .thenReturn(
                        List.of(new MemoryRecord(1, "first memory", "2026-12-04", "tester"))))) {
      String output =
          OutputCapture.capture(() -> commandParser.parseCommand("search project /tmp/ws memory"));
      assertEquals(1, mocked.constructed().size(), "The factory should be used.");
      assertTrue(output.contains("first memory"), "The result should be printed: " + output);
    }
  }

  /** Ensures the dump command dumps the global namespace through the dump helper. */
  @Test
  public void dumpGlobalUsesDumpHelper() throws Exception {
    try (MockedStatic<DumpDatabase> mocked = mockStatic(DumpDatabase.class)) {
      commandParser.parseCommand("dump global");
      mocked.verify(DumpDatabase::dumpGlobalDatabase);
    }
  }

  /** Ensures the dump command dumps a workspace by UUID or DIR through the dump helper. */
  @Test
  public void dumpProjectUsesDumpHelper() throws Exception {
    String workspaceUuid = UUID.randomUUID().toString();
    try (MockedStatic<DumpDatabase> mocked = mockStatic(DumpDatabase.class)) {
      commandParser.parseCommand("dump project " + workspaceUuid);
      mocked.verify(() -> DumpDatabase.dumpProjectDatabaseFromUuid(workspaceUuid));
      commandParser.parseCommand("dump project /tmp/ws");
      mocked.verify(() -> DumpDatabase.dumpProjectDatabaseFromDir("/tmp/ws"));
    }
  }
}
