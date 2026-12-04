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
 * The factory of the global memory database.
 */

package top.gxde.ai.mem.mgr.backend;

import java.io.IOException;
import java.nio.file.Path;
import java.sql.SQLException;
import java.util.List;
import top.gxde.ai.mem.mgr.utils.PathHandler;

/** The factory of the global memory database that stores global memories. */
public class GlobalMemoryDatabaseFactory implements MemoryDatabaseFactory {
  private static final String DATABASE_FILE_NAME = "global_memory.db";
  private static final String TABLE_NAME = "memory";
  private final Path dataDir;

  /**
   * The default constructor that uses DATA_DIR.
   *
   * @throws IOException If the data directory cannot be resolved or created.
   */
  public GlobalMemoryDatabaseFactory() throws IOException {
    this(resolveDefaultDataDir());
  }

  /**
   * The constructor with the given data directory.
   *
   * @param dataDir The directory that holds the database file.
   */
  public GlobalMemoryDatabaseFactory(Path dataDir) {
    this.dataDir = dataDir;
  }

  /**
   * Creates the handler of the global memory database.
   *
   * @return The handler of the database.
   * @throws IOException If the database file cannot be created.
   * @throws SQLException If the database cannot be opened or the table structure mismatches.
   */
  @Override
  public DataBaseHandler create() throws IOException, SQLException {
    return new DataBaseHandler(dataDir, DATABASE_FILE_NAME, TABLE_NAME);
  }

  /**
   * Dumps all records of the global memory table.
   *
   * @return All records of the table.
   * @throws IOException If the database file cannot be created.
   * @throws SQLException If the records cannot be read.
   */
  public List<MemoryRecord> dump() throws IOException, SQLException {
    try (DataBaseHandler handler = create()) {
      return handler.dump();
    }
  }

  /**
   * Adds a memory record to the global memory table.
   *
   * @param content The content of the memory.
   * @param createdBy The creator of the memory.
   * @return The auto-generated ID of the new record.
   * @throws IOException If the database file cannot be created.
   * @throws SQLException If the record cannot be inserted.
   */
  public long addMemory(String content, String createdBy) throws IOException, SQLException {
    try (DataBaseHandler handler = create()) {
      return handler.addMemory(content, createdBy);
    }
  }

  /**
   * Removes the memory record with the given ID from the global memory table.
   *
   * @param id The ID of the memory.
   * @return True if the record was removed.
   * @throws IOException If the database file cannot be created.
   * @throws SQLException If the record cannot be removed.
   */
  public boolean removeMemory(long id) throws IOException, SQLException {
    try (DataBaseHandler handler = create()) {
      return handler.removeMemory(id);
    }
  }

  /**
   * Searches the global memory table for the records that contain the keyword.
   *
   * @param keyword The keyword to search.
   * @return The matched records.
   * @throws IOException If the database file cannot be created.
   * @throws SQLException If the records cannot be read.
   */
  public List<MemoryRecord> searchMemory(String keyword) throws IOException, SQLException {
    try (DataBaseHandler handler = create()) {
      return handler.searchMemory(keyword);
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
