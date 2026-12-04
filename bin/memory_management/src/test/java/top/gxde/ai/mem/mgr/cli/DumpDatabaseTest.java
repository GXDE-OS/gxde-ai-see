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
 * Tests for {@link DumpDatabase}.
 */

package top.gxde.ai.mem.mgr.cli;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;
import static org.mockito.ArgumentMatchers.anyString;
import static org.mockito.Mockito.mockConstruction;
import static org.mockito.Mockito.when;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;
import org.mockito.MockedConstruction;
import top.gxde.ai.mem.mgr.OutputCapture;
import top.gxde.ai.mem.mgr.backend.GlobalMemoryDatabaseFactory;
import top.gxde.ai.mem.mgr.backend.MemoryRecord;
import top.gxde.ai.mem.mgr.backend.ProjectMemoryDatabaseFactory;

/** Tests for {@link DumpDatabase} with mocked factories. */
public class DumpDatabaseTest {
  /** The records that the mocked factories return. */
  private static final List<MemoryRecord> RECORDS =
      List.of(new MemoryRecord(1, "first memory", "2026-12-04 00:00:00", "tester"));

  /** Ensures the global dump prints the records. */
  @Test
  public void dumpGlobalDatabasePrintsRecords() throws Exception {
    try (MockedConstruction<GlobalMemoryDatabaseFactory> mocked =
        mockConstruction(
            GlobalMemoryDatabaseFactory.class,
            (factory, context) -> when(factory.dump()).thenReturn(RECORDS))) {
      String output = OutputCapture.capture(DumpDatabase::dumpGlobalDatabase);
      assertEquals(1, mocked.constructed().size(), "The factory should be used.");
      assertTrue(output.contains("first memory"), "The records should be printed: " + output);
    }
  }

  /** Ensures the project dump by UUID prints the records. */
  @Test
  public void dumpProjectDatabaseFromUuidPrintsRecords() throws Exception {
    try (MockedConstruction<ProjectMemoryDatabaseFactory> mocked =
        mockConstruction(
            ProjectMemoryDatabaseFactory.class,
            (factory, context) -> when(factory.dump(anyString())).thenReturn(RECORDS))) {
      String output = OutputCapture.capture(() -> DumpDatabase.dumpProjectDatabaseFromUuid("uuid"));
      assertEquals(1, mocked.constructed().size(), "The factory should be used.");
      assertTrue(output.contains("first memory"), "The records should be printed: " + output);
    }
  }

  /** Ensures the project dump by DIR prints the records. */
  @Test
  public void dumpProjectDatabaseFromDirPrintsRecords() throws Exception {
    try (MockedConstruction<ProjectMemoryDatabaseFactory> mocked =
        mockConstruction(
            ProjectMemoryDatabaseFactory.class,
            (factory, context) -> {
              when(factory.getUuidFromDir(anyString())).thenReturn("uuid");
              when(factory.dump("uuid")).thenReturn(RECORDS);
            })) {
      String output = OutputCapture.capture(() -> DumpDatabase.dumpProjectDatabaseFromDir("/ws"));
      assertEquals(1, mocked.constructed().size(), "The factory should be used.");
      assertTrue(output.contains("first memory"), "The records should be printed: " + output);
    }
  }

  /** Ensures the dumps to file persist the records as JSON. */
  @Test
  public void dumpsToFileSaveJson(@TempDir Path tempDir) throws Exception {
    Path outputFile = tempDir.resolve("dump.json");
    try (MockedConstruction<GlobalMemoryDatabaseFactory> mockedGlobal =
            mockConstruction(
                GlobalMemoryDatabaseFactory.class,
                (factory, context) -> when(factory.dump()).thenReturn(RECORDS));
        MockedConstruction<ProjectMemoryDatabaseFactory> mockedProject =
            mockConstruction(
                ProjectMemoryDatabaseFactory.class,
                (factory, context) -> {
                  when(factory.getUuidFromDir(anyString())).thenReturn("uuid");
                  when(factory.dump(anyString())).thenReturn(RECORDS);
                })) {
      DumpDatabase.dumpGlobalDatabaseToFile(outputFile);
      assertEquals(
          MemoryRecord.toJson(RECORDS),
          Files.readString(outputFile),
          "The global dump should be saved as JSON.");
      DumpDatabase.dumpProjectDatabaseFromUuidToFile("uuid", outputFile);
      assertEquals(
          MemoryRecord.toJson(RECORDS),
          Files.readString(outputFile),
          "The project dump should be saved as JSON.");
      assertEquals(1, mockedGlobal.constructed().size());
      assertEquals(1, mockedProject.constructed().size());
    }
  }
}
