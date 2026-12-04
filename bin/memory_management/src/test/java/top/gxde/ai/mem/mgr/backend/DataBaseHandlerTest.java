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
 * Tests for {@link DataBaseHandler}.
 */

package top.gxde.ai.mem.mgr.backend;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.nio.file.Files;
import java.nio.file.Path;
import java.sql.Connection;
import java.sql.DriverManager;
import java.sql.ResultSet;
import java.sql.SQLException;
import java.sql.Statement;
import java.util.ArrayList;
import java.util.List;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.CopyOnWriteArrayList;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

/** Tests for {@link DataBaseHandler} created by the global memory database factory. */
public class DataBaseHandlerTest {
  /** Ensures the factory creates the database file and the memory table. */
  @Test
  public void createCreatesDatabaseFileAndTable(@TempDir Path tempDir) throws Exception {
    Path databaseFile = tempDir.resolve("global_memory.db");
    try (DataBaseHandler handler = new GlobalMemoryDatabaseFactory(tempDir).create()) {
      assertTrue(Files.exists(databaseFile), "The database file should exist.");
      List<String> columns = new ArrayList<>();
      try (Statement statement = handler.getConnection().createStatement();
          ResultSet resultSet = statement.executeQuery("PRAGMA table_info(memory)")) {
        while (resultSet.next()) {
          columns.add(resultSet.getString("name"));
        }
      }
      assertEquals(List.of("id", "content", "creation_time", "created_by"), columns);
    }
  }

  /** Ensures the ID column auto-increments and creation_time gets a default value. */
  @Test
  public void addMemoryAutoIncrementsId(@TempDir Path tempDir) throws Exception {
    try (DataBaseHandler handler = new GlobalMemoryDatabaseFactory(tempDir).create()) {
      assertEquals(1, handler.addMemory("first memory", "tester"));
      assertEquals(2, handler.addMemory("second memory", "tester"));
      try (Statement statement = handler.getConnection().createStatement();
          ResultSet resultSet =
              statement.executeQuery(
                  "SELECT content, creation_time, created_by FROM memory WHERE id = 1")) {
        assertTrue(resultSet.next(), "The first record should exist.");
        assertEquals("first memory", resultSet.getString("content"));
        assertEquals("tester", resultSet.getString("created_by"));
        assertTrue(
            resultSet.getString("creation_time") != null
                && !resultSet.getString("creation_time").isEmpty());
      }
    }
  }

  /** Ensures an existing database with a consistent structure is accepted and reused. */
  @Test
  public void reopensExistingDatabaseWithConsistentStructure(@TempDir Path tempDir)
      throws Exception {
    try (DataBaseHandler handler = new GlobalMemoryDatabaseFactory(tempDir).create()) {
      assertEquals(1, handler.addMemory("first memory", "tester"));
    }
    try (DataBaseHandler handler = new GlobalMemoryDatabaseFactory(tempDir).create()) {
      assertEquals(2, handler.addMemory("second memory", "tester"));
      try (Statement statement = handler.getConnection().createStatement();
          ResultSet resultSet = statement.executeQuery("SELECT COUNT(*) FROM memory")) {
        assertTrue(resultSet.next(), "The table should contain rows.");
        assertEquals(2, resultSet.getInt(1));
      }
    }
  }

  /** Ensures the factory adds a memory record to the global memory table. */
  @Test
  public void addMemoryInsertsRecord(@TempDir Path tempDir) throws Exception {
    GlobalMemoryDatabaseFactory factory = new GlobalMemoryDatabaseFactory(tempDir);
    assertEquals(1, factory.addMemory("first memory", "tester"));
    assertEquals(2, factory.addMemory("second memory", "tester"));
    List<MemoryRecord> records = factory.dump();
    assertEquals(2, records.size());
    assertEquals("first memory", records.get(0).content());
  }

  /** Ensures searchMemory finds the records that contain the keyword, ignoring the case. */
  @Test
  public void searchMemoryMatchesKeyword(@TempDir Path tempDir) throws Exception {
    GlobalMemoryDatabaseFactory factory = new GlobalMemoryDatabaseFactory(tempDir);
    factory.addMemory("first memory", "tester");
    factory.addMemory("second MEMORY", "tester");
    factory.addMemory("third note", "tester");
    List<MemoryRecord> records = factory.searchMemory("memory");
    assertEquals(2, records.size());
    assertEquals("first memory", records.get(0).content());
    assertEquals("second MEMORY", records.get(1).content());
    assertEquals(0, factory.searchMemory("missing").size());
  }

  /** Ensures searchMemory matches Chinese keywords and keywords with LIKE wildcards. */
  @Test
  public void searchMemoryMatchesChineseAndWildcardKeywords(@TempDir Path tempDir)
      throws Exception {
    GlobalMemoryDatabaseFactory factory = new GlobalMemoryDatabaseFactory(tempDir);
    factory.addMemory("GXDE " + fromCodePoints("8BB0 5FC6 7BA1 7406 5DE5 5177"), "tester");
    List<MemoryRecord> records = factory.searchMemory(fromCodePoints("8BB0 5FC6 7BA1 7406"));
    assertEquals(1, records.size());
    assertEquals(
        "GXDE " + fromCodePoints("8BB0 5FC6 7BA1 7406 5DE5 5177"), records.get(0).content());
    assertEquals(0, factory.searchMemory(fromCodePoints("522B 7684")).size());
    assertEquals(0, factory.searchMemory("%").size());
  }

  /** Ensures the search index stays synced when records are removed. */
  @Test
  public void searchIndexStaysSyncedAfterRemoval(@TempDir Path tempDir) throws Exception {
    GlobalMemoryDatabaseFactory factory = new GlobalMemoryDatabaseFactory(tempDir);
    factory.addMemory("first memory", "tester");
    factory.addMemory("second memory", "tester");
    assertTrue(factory.removeMemory(1));
    List<MemoryRecord> records = factory.searchMemory("memory");
    assertEquals(1, records.size());
    assertEquals("second memory", records.get(0).content());
  }

  /** Ensures removeMemory removes the record with the given ID. */
  @Test
  public void removeMemoryRemovesRecord(@TempDir Path tempDir) throws Exception {
    GlobalMemoryDatabaseFactory factory = new GlobalMemoryDatabaseFactory(tempDir);
    factory.addMemory("first memory", "tester");
    factory.addMemory("second memory", "tester");
    assertTrue(factory.removeMemory(1));
    List<MemoryRecord> records = factory.dump();
    assertEquals(1, records.size());
    assertEquals("second memory", records.get(0).content());
    assertFalse(factory.removeMemory(1));
  }

  /** Ensures concurrent inserts from many threads all land with unique IDs. */
  @Test
  public void concurrentInsertsAreAllKept(@TempDir Path tempDir) throws Exception {
    final int threadCount = 4;
    final int insertCount = 5;
    GlobalMemoryDatabaseFactory factory = new GlobalMemoryDatabaseFactory(tempDir);
    Set<Long> ids = ConcurrentHashMap.newKeySet();
    List<Throwable> failures = new CopyOnWriteArrayList<>();
    List<Thread> workers = new ArrayList<>();
    for (int i = 0; i < threadCount; i++) {
      final int worker = i;
      workers.add(
          Thread.ofVirtual()
              .start(() -> {
                for (int j = 0; j < insertCount; j++) {
                  try {
                    ids.add(factory.addMemory("memory " + worker + " " + j, "tester"));
                  } catch (Throwable t) {
                    failures.add(t);
                  }
                }
              }));
    }
    for (Thread worker : workers) {
      worker.join(10000);
    }
    assertTrue(failures.isEmpty(), "No insert should fail: " + failures);
    assertEquals(threadCount * insertCount, ids.size(), "Every insert should get a unique ID.");
    assertEquals(threadCount * insertCount, factory.dump().size());
  }

  /** Ensures a memory table with incompatible columns is rejected. */
  @Test
  public void rejectsTableWithIncompatibleColumns(@TempDir Path tempDir) throws Exception {
    createTable(
        tempDir,
        "CREATE TABLE memory (id INTEGER PRIMARY KEY AUTOINCREMENT, "
            + "content TEXT NOT NULL, owner TEXT NOT NULL)");
    GlobalMemoryDatabaseFactory factory = new GlobalMemoryDatabaseFactory(tempDir);
    SQLException exception = assertThrows(SQLException.class, factory::create);
    assertTrue(
        exception.getMessage().contains("does not match the expected structure"),
        "The error should describe the mismatch: " + exception.getMessage());
  }

  /** Ensures a memory table whose id column lacks AUTOINCREMENT is rejected. */
  @Test
  public void rejectsTableWithoutAutoIncrement(@TempDir Path tempDir) throws Exception {
    createTable(
        tempDir,
        "CREATE TABLE memory (id INTEGER PRIMARY KEY, content TEXT NOT NULL, "
            + "creation_time TEXT NOT NULL, created_by TEXT NOT NULL)");
    GlobalMemoryDatabaseFactory factory = new GlobalMemoryDatabaseFactory(tempDir);
    SQLException exception = assertThrows(SQLException.class, factory::create);
    assertTrue(
        exception.getMessage().contains("AUTOINCREMENT"),
        "The error should mention AUTOINCREMENT: " + exception.getMessage());
  }

  /** Ensures dump exports all records of the memory table. */
  @Test
  public void dumpExportsAllRecords(@TempDir Path tempDir) throws Exception {
    try (DataBaseHandler handler = new GlobalMemoryDatabaseFactory(tempDir).create();
        Statement statement = handler.getConnection().createStatement()) {
      statement.execute(
          "INSERT INTO memory (content, creation_time, created_by) "
              + "VALUES ('first memory', '2026-12-03 20:00:00', 'tester')");
      statement.execute(
          "INSERT INTO memory (content, creation_time, created_by) "
              + "VALUES ('second memory', '2026-12-03 20:01:00', 'tester')");
      assertEquals(
          List.of(
              new MemoryRecord(1, "first memory", "2026-12-03 20:00:00", "tester"),
              new MemoryRecord(2, "second memory", "2026-12-03 20:01:00", "tester")),
          handler.dump());
    }
  }

  /** Ensures dump of an empty table is an empty list. */
  @Test
  public void dumpOfEmptyTableIsEmptyList(@TempDir Path tempDir) throws Exception {
    try (DataBaseHandler handler = new GlobalMemoryDatabaseFactory(tempDir).create()) {
      assertEquals(List.of(), handler.dump());
    }
  }

  /**
   * Creates the memory table with the given SQL.
   *
   * @param tempDir The temporary directory holding the database file.
   * @param createTableSql The SQL to create the table.
   * @throws SQLException If the table cannot be created.
   */
  private static void createTable(Path tempDir, String createTableSql) throws SQLException {
    try (Connection connection =
        DriverManager.getConnection("jdbc:sqlite:" + tempDir.resolve("global_memory.db"))) {
      try (Statement statement = connection.createStatement()) {
        statement.execute(createTableSql);
      }
    }
  }

  /**
   * Builds a string from the hexadecimal code points, to keep the source ASCII only.
   *
   * @param codePoints The space separated hexadecimal code points.
   * @return The built string.
   */
  private static String fromCodePoints(String codePoints) {
    StringBuilder text = new StringBuilder();
    for (String codePoint : codePoints.split(" ")) {
      text.appendCodePoint(Integer.parseInt(codePoint, 16));
    }
    return text.toString();
  }
}
