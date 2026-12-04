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
 * Helper to dump database.
 */

package top.gxde.ai.mem.mgr.cli;

import java.io.IOException;
import java.nio.file.Path;
import java.sql.SQLException;
import top.gxde.ai.mem.mgr.backend.GlobalMemoryDatabaseFactory;
import top.gxde.ai.mem.mgr.backend.MemoryRecord;
import top.gxde.ai.mem.mgr.backend.ProjectMemoryDatabaseFactory;

/** Helper class that dumps database out. */
public class DumpDatabase {
  /** The default constructor. */
  public DumpDatabase() {}

  /**
   * Dumps the global memory database out.
   *
   * @throws IOException If the database file cannot be created.
   * @throws SQLException If the records cannot be read.
   */
  public static void dumpGlobalDatabase() throws IOException, SQLException {
    GlobalMemoryDatabaseFactory globalMemoryFactory = new GlobalMemoryDatabaseFactory();
    MemoryRecord.batchPrint(globalMemoryFactory.dump());
  }

  /**
   * Dumps the global memory database out to the given file.
   *
   * @param outputFile The file to save the dump to.
   * @throws IOException If the database file cannot be created or the output file cannot be
   *     written.
   * @throws SQLException If the records cannot be read.
   */
  public static void dumpGlobalDatabaseToFile(Path outputFile) throws IOException, SQLException {
    GlobalMemoryDatabaseFactory globalMemoryFactory = new GlobalMemoryDatabaseFactory();
    MemoryRecord.batchSave(globalMemoryFactory.dump(), outputFile);
  }

  /**
   * Dumps the project-specific memory database out based on workspace UUID.
   *
   * @param workspaceUuid The UUID of target workspace.
   * @throws IOException If the database file cannot be created.
   * @throws SQLException If the records cannot be read.
   */
  public static void dumpProjectDatabaseFromUuid(String workspaceUuid)
      throws IOException, SQLException {
    ProjectMemoryDatabaseFactory projectMemoryDatabaseFactory = new ProjectMemoryDatabaseFactory();
    MemoryRecord.batchPrint(projectMemoryDatabaseFactory.dump(workspaceUuid));
  }

  /**
   * Dumps the project-specific memory database out based on workspace directory.
   *
   * @param workspaceDir The directory of target workspace.
   * @throws IOException If the workspace is not in the mapping file.
   * @throws SQLException If the records cannot be read.
   */
  public static void dumpProjectDatabaseFromDir(String workspaceDir)
      throws IOException, SQLException {
    ProjectMemoryDatabaseFactory projectMemoryDatabaseFactory = new ProjectMemoryDatabaseFactory();
    String workspaceUuid = projectMemoryDatabaseFactory.getUuidFromDir(workspaceDir);
    if (workspaceUuid == null) {
      throw new IOException("The workspace \"" + workspaceDir + "\" is not in the mapping file.");
    }
    MemoryRecord.batchPrint(projectMemoryDatabaseFactory.dump(workspaceUuid));
  }

  /**
   * Dumps the project-specific memory database to the given file based on workspace UUID.
   *
   * @param workspaceUuid The UUID of target workspace.
   * @param outputFile The file to save the dump to.
   * @throws IOException If the database file cannot be created or the output file cannot be
   *     written.
   * @throws SQLException If the records cannot be read.
   */
  public static void dumpProjectDatabaseFromUuidToFile(String workspaceUuid, Path outputFile)
      throws IOException, SQLException {
    ProjectMemoryDatabaseFactory projectMemoryDatabaseFactory = new ProjectMemoryDatabaseFactory();
    MemoryRecord.batchSave(projectMemoryDatabaseFactory.dump(workspaceUuid), outputFile);
  }
}
