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
 * The factory of the project memory database.
 */

package top.gxde.ai.mem.mgr.backend;

import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.sql.SQLException;
import java.util.Properties;
import java.util.UUID;
import top.gxde.ai.mem.mgr.utils.PathHandler;

/**
 * The factory of the project memory database. Every workspace has its own table named by the UUID
 * of the workspace, and the mapping of workspace paths to UUIDs is stored in a mapping file.
 */
public class ProjectMemoryDatabaseFactory implements MemoryDatabaseFactory {
  private static final String DATABASE_FILE_NAME = "project_memory.db";
  private static final String MAPPING_FILE_NAME = "workspace_map.properties";
  private final Path dataDir;
  private final Path workspacePath;

  /**
   * The default constructor that uses DATA_DIR.
   *
   * @param workspacePath The path of the workspace.
   * @throws IOException If the data directory cannot be resolved or created.
   */
  public ProjectMemoryDatabaseFactory(Path workspacePath) throws IOException {
    this(resolveDefaultDataDir(), workspacePath);
  }

  /**
   * The constructor with the given data directory.
   *
   * @param dataDir The directory that holds the database file and the mapping file.
   * @param workspacePath The path of the workspace.
   */
  public ProjectMemoryDatabaseFactory(Path dataDir, Path workspacePath) {
    this.dataDir = dataDir;
    this.workspacePath = workspacePath;
  }

  /**
   * Creates the handler of the project memory database. A UUID is generated for the workspace if it
   * is missing in the mapping file.
   *
   * @return The handler of the database.
   * @throws IOException If the mapping file or the database file cannot be created.
   * @throws SQLException If the database cannot be opened or the table structure mismatches.
   */
  @Override
  public DataBaseHandler create() throws IOException, SQLException {
    String workspaceId = resolveWorkspaceId();
    return new DataBaseHandler(dataDir, DATABASE_FILE_NAME, workspaceId);
  }

  /**
   * Resolves the UUID of the workspace from the mapping file, generating one if missing.
   *
   * @return The UUID of the workspace.
   * @throws IOException If the mapping file cannot be read or written.
   */
  private String resolveWorkspaceId() throws IOException {
    Properties mapping = new Properties();
    Path mappingFile = dataDir.resolve(MAPPING_FILE_NAME);
    if (Files.exists(mappingFile)) {
      try (InputStream stream = Files.newInputStream(mappingFile)) {
        mapping.load(stream);
      }
    }
    String key = workspacePath.toAbsolutePath().normalize().toString();
    String workspaceId = mapping.getProperty(key);
    if (workspaceId == null) {
      workspaceId = UUID.randomUUID().toString();
      mapping.setProperty(key, workspaceId);
      try (OutputStream stream = Files.newOutputStream(mappingFile)) {
        mapping.store(stream, "Workspace path to UUID mapping.");
      }
    } else if (!isUuid(workspaceId)) {
      throw new IOException("The workspace id \"" + workspaceId + "\" is not a UUID.");
    }
    return workspaceId;
  }

  /**
   * Checks whether the value is a UUID.
   *
   * @param value The value to check.
   * @return True if the value is a UUID.
   */
  private static boolean isUuid(String value) {
    try {
      UUID.fromString(value);
      return true;
    } catch (IllegalArgumentException e) {
      return false;
    }
  }

  /**
   * Resolves the default data directory (DATA_DIR).
   *
   * @return The default data directory.
   * @throws IOException If the data directory cannot be resolved or created.
   */
  private static Path resolveDefaultDataDir() throws IOException {
    String dataDir = new PathHandler().getDataDir();
    if (dataDir == null) {
      throw new IOException("Failed to resolve or create the data directory.");
    }
    return Path.of(dataDir);
  }
}
