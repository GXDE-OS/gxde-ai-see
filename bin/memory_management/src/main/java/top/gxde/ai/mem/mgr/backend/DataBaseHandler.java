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
 * Handler for the global memory SQLite database.
 */

package top.gxde.ai.mem.mgr.backend;

import java.io.IOException;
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
import top.gxde.ai.mem.mgr.utils.PathHandler;

/**
 * Handler for the SQLite database that stores global memories. On construction it makes sure that
 * DATA_DIR/global_memory.db exists (creating the file and the memory table if needed) and keeps an
 * open connection to it. If the database already exists, the structure of the memory table is
 * strictly validated against the expected schema, and construction fails with an {@link
 * SQLException} when the actual structure does not match.
 */
public class DataBaseHandler implements AutoCloseable {
  private static final String DATABASE_FILE_NAME = "global_memory.db";
  private static final String MEMORY_TABLE_NAME = "memory";
  private static final String CREATE_MEMORY_TABLE_SQL =
      "CREATE TABLE IF NOT EXISTS "
          + MEMORY_TABLE_NAME
          + " ("
          + "id INTEGER PRIMARY KEY AUTOINCREMENT, "
          + "content TEXT NOT NULL, "
          + "creation_time TEXT NOT NULL DEFAULT (datetime('now')), "
          + "created_by TEXT NOT NULL)";

  /** The expected structure of one column of the memory table. */
  private record ExpectedColumn(String name, String type, boolean notNull, int primaryKey) {}

  private static final List<ExpectedColumn> EXPECTED_COLUMNS =
      List.of(
          new ExpectedColumn("id", "INTEGER", false, 1),
          new ExpectedColumn("content", "TEXT", true, 0),
          new ExpectedColumn("creation_time", "TEXT", true, 0),
          new ExpectedColumn("created_by", "TEXT", true, 0));

  private final Path databasePath;
  private final Connection connection;

  /**
   * Constructs the handler with the default data directory (DATA_DIR). The database file
   * DATA_DIR/global_memory.db is created if it does not exist yet, and the memory table is created
   * if it is missing. If the memory table already exists, its structure is strictly validated.
   *
   * @throws IOException If the data directory or the database file cannot be created.
   * @throws SQLException If the database cannot be opened or initialized.
   */
  public DataBaseHandler() throws IOException, SQLException {
    this(resolveDefaultDataDir());
  }

  /**
   * Constructs the handler with the given data directory. The file dataDir/global_memory.db is
   * created if it does not exist yet, and the memory table is created if it is missing. If the
   * memory table already exists, its structure is strictly validated.
   *
   * @param dataDir The directory that holds the database file.
   * @throws IOException If the data directory or the database file cannot be created.
   * @throws SQLException If the database cannot be opened or initialized.
   */
  public DataBaseHandler(Path dataDir) throws IOException, SQLException {
    databasePath = dataDir.resolve(DATABASE_FILE_NAME);
    Files.createDirectories(dataDir);
    if (!Files.exists(databasePath)) {
      Files.createFile(databasePath);
    }
    connection = DriverManager.getConnection("jdbc:sqlite:" + databasePath);
    try {
      ensureTableStructure();
    } catch (SQLException e) {
      connection.close();
      throw e;
    }
  }

  /**
   * Gets the path of the database file.
   *
   * @return The path of DATA_DIR/global_memory.db.
   */
  public Path getDatabasePath() {
    return databasePath;
  }

  /**
   * Gets the open connection to the database. The connection is owned by this handler and is closed
   * by {@link #close()}.
   *
   * @return The open JDBC connection.
   */
  public Connection getConnection() {
    return connection;
  }

  /**
   * Inserts a memory record into the memory table.
   *
   * @param content The content of the memory.
   * @param createdBy The name of the creator of the memory.
   * @return The auto-generated ID of the new record.
   * @throws SQLException If the record cannot be inserted.
   */
  public long addMemory(String content, String createdBy) throws SQLException {
    final String insertSql =
        "INSERT INTO " + MEMORY_TABLE_NAME + " (content, created_by) VALUES (?, ?)";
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
  }

  @Override
  public void close() throws SQLException {
    connection.close();
  }

  /**
   * Makes sure that the memory table exists with the expected structure. If the table is missing it
   * is created; if it already exists its structure is strictly validated and any mismatch results
   * in an {@link SQLException}.
   *
   * @throws SQLException If the table cannot be created or its structure does not match.
   */
  private void ensureTableStructure() throws SQLException {
    if (!isTablePresent()) {
      try (Statement statement = connection.createStatement()) {
        statement.execute(CREATE_MEMORY_TABLE_SQL);
      }
      return;
    }
    validateTableStructure();
  }

  private boolean isTablePresent() throws SQLException {
    final String sql =
        "SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = '" + MEMORY_TABLE_NAME + "'";
    try (Statement statement = connection.createStatement();
        ResultSet resultSet = statement.executeQuery(sql)) {
      return resultSet.next();
    }
  }

  private void validateTableStructure() throws SQLException {
    List<ExpectedColumn> actualColumns = new ArrayList<>();
    final String pragmaSql = "PRAGMA table_info(" + MEMORY_TABLE_NAME + ")";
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
              + MEMORY_TABLE_NAME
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

  private boolean isAutoIncrementDeclared() throws SQLException {
    final String sql =
        "SELECT sql FROM sqlite_master WHERE type = 'table' AND name = '" + MEMORY_TABLE_NAME + "'";
    try (Statement statement = connection.createStatement();
        ResultSet resultSet = statement.executeQuery(sql)) {
      return resultSet.next()
          && resultSet.getString(1) != null
          && resultSet.getString(1).toUpperCase(Locale.ROOT).contains("AUTOINCREMENT");
    }
  }

  private static String describeColumn(ExpectedColumn column) {
    return column.name()
        + " "
        + column.type()
        + (column.notNull() ? " NOT NULL" : "")
        + (column.primaryKey() > 0 ? " PRIMARY KEY" : "");
  }

  private static String describeColumns(List<ExpectedColumn> columns) {
    List<String> descriptions = new ArrayList<>();
    for (ExpectedColumn column : columns) {
      descriptions.add(describeColumn(column));
    }
    return String.join(", ", descriptions);
  }

  private static Path resolveDefaultDataDir() throws IOException {
    String dataDir = new PathHandler().getDataDir();
    if (dataDir == null) {
      throw new IOException("Failed to resolve or create the data directory.");
    }
    return Path.of(dataDir);
  }
}
