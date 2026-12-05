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
 * Handler for a memory SQLite database.
 */

package top.gxde.ai.mem.mgr.backend;

import java.io.IOException;
import java.nio.file.FileAlreadyExistsException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.sql.Connection;
import java.sql.DriverManager;
import java.sql.PreparedStatement;
import java.sql.ResultSet;
import java.sql.SQLException;
import java.sql.Statement;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.locks.ReentrantLock;

/** Handler for a memory SQLite database created by a {@link MemoryDatabaseFactory}. */
public class DataBaseHandler implements AutoCloseable {
  /** The expected structure of one column of the memory table. */
  private record ExpectedColumn(String name, String type, boolean notNull, int primaryKey) {}

  private static final List<ExpectedColumn> EXPECTED_COLUMNS =
      List.of(
          new ExpectedColumn("id", "INTEGER", false, 1),
          new ExpectedColumn("content", "TEXT", true, 0),
          new ExpectedColumn("creation_time", "TEXT", true, 0),
          new ExpectedColumn("created_by", "TEXT", true, 0));

  private static final String SELECT_COLUMNS_SQL =
      "SELECT id, content, creation_time, created_by FROM ";

  /**
   * The lock that serializes the write operations of all handlers in this process, so that threads
   * never fight over the database file in between.
   */
  private static final ReentrantLock WRITE_LOCK = new ReentrantLock();

  private final Path databasePath;
  private final Connection connection;
  private final String tableName;

  /**
   * The constructor with the given database file and table name.
   *
   * @param dataDir The directory that holds the database file.
   * @param databaseFileName The name of the database file.
   * @param tableName The name of the memory table.
   * @throws IOException If the data directory or the database file cannot be created.
   * @throws SQLException If the database cannot be opened or the table structure mismatches.
   */
  DataBaseHandler(Path dataDir, String databaseFileName, String tableName)
      throws IOException, SQLException {
    databasePath = dataDir.resolve(databaseFileName);
    this.tableName = tableName;
    Files.createDirectories(dataDir);
    if (!Files.exists(databasePath)) {
      try {
        Files.createFile(databasePath);
      } catch (FileAlreadyExistsException e) {
        // Another thread or process created the file in between, which is fine.
      }
    }
    connection = DriverManager.getConnection("jdbc:sqlite:" + databasePath);
    try {
      // The initialization is serialized like the write operations, so that threads never race
      // over the journal mode switch or the first time table and index creation.
      WRITE_LOCK.lock();
      try {
        enableConcurrency();
        ensureTableStructure();
      } finally {
        WRITE_LOCK.unlock();
      }
    } catch (SQLException e) {
      connection.close();
      throw e;
    }
  }

  /**
   * Gets the path of the database file.
   *
   * @return The path of the database file.
   */
  public Path getDatabasePath() {
    return databasePath;
  }

  /**
   * Gets the connection to the database.
   *
   * @return The JDBC connection.
   */
  public Connection getConnection() {
    return connection;
  }

  /**
   * Enables safe concurrent access: WAL lets readers and one writer work at the same time, and the
   * busy timeout makes a writer wait for another process instead of failing at once.
   *
   * @throws SQLException If the pragmas cannot be applied.
   */
  private void enableConcurrency() throws SQLException {
    try (Statement statement = connection.createStatement()) {
      statement.execute("PRAGMA journal_mode=WAL");
      statement.execute("PRAGMA busy_timeout=5000");
    }
  }

  /**
   * Inserts a memory record into the memory table.
   *
   * @param content The content of the memory.
   * @param createdBy The creator of the memory.
   * @return The auto-generated ID of the new record.
   * @throws SQLException If the record cannot be inserted.
   */
  public long addMemory(String content, String createdBy) throws SQLException {
    WRITE_LOCK.lock();
    try {
      final String insertSql =
          "INSERT INTO " + quotedTableName() + " (content, created_by) VALUES (?, ?)";
      try (PreparedStatement statement =
          connection.prepareStatement(insertSql, Statement.RETURN_GENERATED_KEYS)) {
        statement.setString(1, content);
        statement.setString(2, createdBy);
        statement.executeUpdate();
        try (ResultSet generatedKeys = statement.getGeneratedKeys()) {
          if (!generatedKeys.next()) {
            throw new SQLException("Inserting the memory record generated no ID.");
          }
          return generatedKeys.getLong(1);
        }
      }
    } finally {
      WRITE_LOCK.unlock();
    }
  }

  /**
   * Removes the memory record with the given ID.
   *
   * @param id The ID of the memory.
   * @return True if the record was removed.
   * @throws SQLException If the record cannot be removed.
   */
  public boolean removeMemory(long id) throws SQLException {
    WRITE_LOCK.lock();
    try {
      final String deleteSql = "DELETE FROM " + quotedTableName() + " WHERE id = ?";
      try (PreparedStatement statement = connection.prepareStatement(deleteSql)) {
        statement.setLong(1, id);
        return statement.executeUpdate() > 0;
      }
    } finally {
      WRITE_LOCK.unlock();
    }
  }

  /**
   * Updates content while preserving the record ID, creator and creation time.
   *
   * @param id The record ID.
   * @param content The replacement content.
   * @return True if a record was updated.
   * @throws SQLException If the record cannot be updated.
   */
  public boolean updateMemory(long id, String content) throws SQLException {
    WRITE_LOCK.lock();
    try (PreparedStatement statement =
        connection.prepareStatement(
            "UPDATE " + quotedTableName() + " SET content = ? WHERE id = ?")) {
      statement.setString(1, content);
      statement.setLong(2, id);
      return statement.executeUpdate() > 0;
    } finally {
      WRITE_LOCK.unlock();
    }
  }

  /**
   * Dumps all records of the memory table.
   *
   * @return All records of the table, ordered by ID.
   * @throws SQLException If the records cannot be read.
   */
  public List<MemoryRecord> dump() throws SQLException {
    return queryRecords(SELECT_COLUMNS_SQL + quotedTableName() + " ORDER BY id", null);
  }

  /**
   * Searches the memory records whose content contains the keyword, using the FTS5 trigram index
   * and ignoring the case. Keywords with a token shorter than three characters fall back to a LIKE
   * query, because the trigram index cannot match them.
   *
   * @param keyword The keyword to search.
   * @return The matched records, ordered by ID.
   * @throws SQLException If the records cannot be read.
   */
  public List<MemoryRecord> searchMemory(String keyword) throws SQLException {
    if (keyword == null || keyword.isBlank()) {
      return dump();
    }
    if (needsLikeFallback(keyword)) {
      return queryRecords(
          SELECT_COLUMNS_SQL + quotedTableName() + " WHERE content LIKE ? ESCAPE '\\' ORDER BY id",
          "%" + escapeLike(keyword) + "%");
    }
    return queryRecords(
        SELECT_COLUMNS_SQL
            + quotedTableName()
            + " WHERE id IN (SELECT rowid FROM "
            + quotedSearchIndexName()
            + " WHERE "
            + quotedSearchIndexName()
            + " MATCH ?) ORDER BY id",
        toMatchQuery(keyword));
  }

  /**
   * Queries the memory records with the given SQL.
   *
   * @param querySql The SQL to query the records.
   * @param parameter The value of the parameter of the SQL, or null if the SQL has no parameter.
   * @return The matched records.
   * @throws SQLException If the records cannot be read.
   */
  private List<MemoryRecord> queryRecords(String querySql, String parameter) throws SQLException {
    List<MemoryRecord> records = new ArrayList<>();
    try (PreparedStatement statement = connection.prepareStatement(querySql)) {
      if (parameter != null) {
        statement.setString(1, parameter);
      }
      try (ResultSet resultSet = statement.executeQuery()) {
        while (resultSet.next()) {
          records.add(
              new MemoryRecord(
                  resultSet.getLong("id"),
                  resultSet.getString("content"),
                  resultSet.getString("creation_time"),
                  resultSet.getString("created_by")));
        }
      }
    }
    return records;
  }

  /**
   * Builds the FTS5 match query of the keyword, quoting every token so that it is matched
   * literally.
   *
   * @param keyword The keyword to build the query for.
   * @return The FTS5 match query of the keyword.
   */
  private static String toMatchQuery(String keyword) {
    StringBuilder query = new StringBuilder();
    for (String token : keyword.trim().split("\\s+")) {
      if (query.length() > 0) {
        query.append(' ');
      }
      query.append('"').append(token.replace("\"", "\"\"")).append('"');
    }
    return query.toString();
  }

  /**
   * Checks whether the keyword needs the LIKE fallback.
   *
   * @param keyword The keyword to check.
   * @return True if any token of the keyword is shorter than three characters.
   */
  private static boolean needsLikeFallback(String keyword) {
    for (String token : keyword.trim().split("\\s+")) {
      if (token.length() < 3) {
        return true;
      }
    }
    return false;
  }

  /**
   * Escapes the LIKE wildcards in the keyword so that they are matched literally.
   *
   * @param keyword The keyword to escape.
   * @return The escaped keyword.
   */
  private static String escapeLike(String keyword) {
    return keyword.replace("\\", "\\\\").replace("%", "\\%").replace("_", "\\_");
  }

  /**
   * Closes the connection to the database.
   *
   * @throws SQLException If the connection cannot be closed.
   */
  @Override
  public void close() throws SQLException {
    connection.close();
  }

  /**
   * Ensures the memory table exists with the expected structure, and the FTS5 search index exists
   * and is synced.
   *
   * @throws SQLException If the table cannot be created or the structure mismatches.
   */
  private void ensureTableStructure() throws SQLException {
    if (!isObjectPresent(tableName, "table")) {
      try (Statement statement = connection.createStatement()) {
        statement.execute(createTableSql());
      }
    } else {
      validateTableStructure();
    }
    ensureSearchIndex();
  }

  /**
   * Ensures the FTS5 search index of the memory table exists and is synced, creating it together
   * with the sync triggers and rebuilding it if any of them was missing.
   *
   * @throws SQLException If the search index cannot be created or rebuilt.
   */
  private void ensureSearchIndex() throws SQLException {
    boolean indexExisted = isObjectPresent(searchIndexName(), "table");
    boolean triggersExisted =
        isObjectPresent(triggerName("ai"), "trigger")
            && isObjectPresent(triggerName("ad"), "trigger")
            && isObjectPresent(triggerName("au"), "trigger");
    try (Statement statement = connection.createStatement()) {
      statement.execute(
          "CREATE VIRTUAL TABLE IF NOT EXISTS "
              + quotedSearchIndexName()
              + " USING fts5(content, tokenize='trigram')");
      statement.execute(
          "CREATE TRIGGER IF NOT EXISTS "
              + quotedName(triggerName("ai"))
              + " AFTER INSERT ON "
              + quotedTableName()
              + " BEGIN INSERT INTO "
              + quotedSearchIndexName()
              + "(rowid, content) VALUES (new.id, new.content); END");
      statement.execute(
          "CREATE TRIGGER IF NOT EXISTS "
              + quotedName(triggerName("ad"))
              + " AFTER DELETE ON "
              + quotedTableName()
              + " BEGIN DELETE FROM "
              + quotedSearchIndexName()
              + " WHERE rowid = old.id; END");
      statement.execute(
          "CREATE TRIGGER IF NOT EXISTS "
              + quotedName(triggerName("au"))
              + " AFTER UPDATE ON "
              + quotedTableName()
              + " BEGIN DELETE FROM "
              + quotedSearchIndexName()
              + " WHERE rowid = old.id; INSERT INTO "
              + quotedSearchIndexName()
              + "(rowid, content) VALUES (new.id, new.content); END");
    }
    if (!indexExisted || !triggersExisted) {
      rebuildSearchIndex();
    }
  }

  /**
   * Rebuilds the FTS5 search index from the memory table.
   *
   * @throws SQLException If the search index cannot be rebuilt.
   */
  private void rebuildSearchIndex() throws SQLException {
    try (Statement statement = connection.createStatement()) {
      statement.execute("DELETE FROM " + quotedSearchIndexName());
      statement.execute(
          "INSERT INTO "
              + quotedSearchIndexName()
              + "(rowid, content) SELECT id, content FROM "
              + quotedTableName());
    }
  }

  /**
   * Creates the SQL that creates the memory table.
   *
   * @return The SQL to create the table.
   */
  private String createTableSql() {
    return "CREATE TABLE IF NOT EXISTS "
        + quotedTableName()
        + " ("
        + "id INTEGER PRIMARY KEY AUTOINCREMENT, "
        + "content TEXT NOT NULL, "
        + "creation_time TEXT NOT NULL DEFAULT (datetime('now')), "
        + "created_by TEXT NOT NULL)";
  }

  /**
   * Quotes the table name for SQL statements.
   *
   * @return The quoted name of the table.
   */
  private String quotedTableName() {
    return quotedName(tableName);
  }

  /**
   * Quotes the given name for SQL statements.
   *
   * @param name The name to quote.
   * @return The quoted name.
   */
  private static String quotedName(String name) {
    return "\"" + name + "\"";
  }

  /**
   * Gets the name of the FTS5 search index of the memory table.
   *
   * @return The name of the search index.
   */
  private String searchIndexName() {
    return tableName + "_fts";
  }

  /**
   * Gets the quoted name of the FTS5 search index of the memory table.
   *
   * @return The quoted name of the search index.
   */
  private String quotedSearchIndexName() {
    return quotedName(searchIndexName());
  }

  /**
   * Gets the name of the trigger of the memory table with the given action.
   *
   * @param action The action of the trigger.
   * @return The name of the trigger.
   */
  private String triggerName(String action) {
    return tableName + "_" + action;
  }

  /**
   * Checks whether the object with the given name and type exists.
   *
   * @param name The name of the object.
   * @param type The type of the object.
   * @return True if the object exists.
   * @throws SQLException If the check failed.
   */
  private boolean isObjectPresent(String name, String type) throws SQLException {
    try (PreparedStatement statement =
        connection.prepareStatement("SELECT 1 FROM sqlite_master WHERE type = ? AND name = ?")) {
      statement.setString(1, type);
      statement.setString(2, name);
      try (ResultSet resultSet = statement.executeQuery()) {
        return resultSet.next();
      }
    }
  }

  /**
   * Validates the structure of the existing memory table.
   *
   * @throws SQLException If the actual structure mismatches the expected one.
   */
  private void validateTableStructure() throws SQLException {
    List<ExpectedColumn> actualColumns = new ArrayList<>();
    final String pragmaSql = "PRAGMA table_info(" + quotedTableName() + ")";
    try (Statement statement = connection.createStatement();
        ResultSet resultSet = statement.executeQuery(pragmaSql)) {
      while (resultSet.next()) {
        actualColumns.add(
            new ExpectedColumn(
                resultSet.getString("name"),
                resultSet.getString("type"),
                resultSet.getInt("notnull") != 0,
                resultSet.getInt("pk")));
      }
    }

    List<String> problems = new ArrayList<>();
    int commonCount = Math.min(EXPECTED_COLUMNS.size(), actualColumns.size());
    for (int i = 0; i < commonCount; i++) {
      ExpectedColumn expected = EXPECTED_COLUMNS.get(i);
      ExpectedColumn actual = actualColumns.get(i);
      if (!expected.name().equals(actual.name())
          || !expected.type().equalsIgnoreCase(actual.type())
          || expected.notNull() != actual.notNull()
          || expected.primaryKey() != actual.primaryKey()) {
        problems.add(
            "column "
                + (i + 1)
                + " should be '"
                + describeColumn(expected)
                + "' but is '"
                + describeColumn(actual)
                + "'");
      }
    }
    if (actualColumns.size() != EXPECTED_COLUMNS.size()) {
      problems.add(
          "expected " + EXPECTED_COLUMNS.size() + " columns but found " + actualColumns.size());
    }
    if (!isAutoIncrementDeclared()) {
      problems.add("the id column must be declared as INTEGER PRIMARY KEY AUTOINCREMENT");
    }
    if (!problems.isEmpty()) {
      throw new SQLException(
          "The existing table '"
              + tableName
              + "' in '"
              + databasePath
              + "' does not match the expected structure: "
              + String.join("; ", problems)
              + ". Expected columns: "
              + describeColumns(EXPECTED_COLUMNS)
              + ", but found: "
              + describeColumns(actualColumns));
    }
  }

  /**
   * Checks whether the id column is declared as AUTOINCREMENT.
   *
   * @return True if AUTOINCREMENT is declared.
   * @throws SQLException If the check failed.
   */
  private boolean isAutoIncrementDeclared() throws SQLException {
    try (PreparedStatement statement =
        connection.prepareStatement(
            "SELECT sql FROM sqlite_master WHERE type = 'table' AND name = ?")) {
      statement.setString(1, tableName);
      try (ResultSet resultSet = statement.executeQuery()) {
        return resultSet.next()
            && resultSet.getString(1) != null
            && resultSet.getString(1).toUpperCase(Locale.ROOT).contains("AUTOINCREMENT");
      }
    }
  }

  /**
   * Describes a column for error messages.
   *
   * @param column The column to describe.
   * @return The description of the column.
   */
  private static String describeColumn(ExpectedColumn column) {
    return column.name()
        + " "
        + column.type()
        + (column.notNull() ? " NOT NULL" : "")
        + (column.primaryKey() > 0 ? " PRIMARY KEY" : "");
  }

  /**
   * Describes columns for error messages.
   *
   * @param columns The columns to describe.
   * @return The description of the columns.
   */
  private static String describeColumns(List<ExpectedColumn> columns) {
    List<String> descriptions = new ArrayList<>();
    for (ExpectedColumn column : columns) {
      descriptions.add(describeColumn(column));
    }
    return String.join(", ", descriptions);
  }
}
