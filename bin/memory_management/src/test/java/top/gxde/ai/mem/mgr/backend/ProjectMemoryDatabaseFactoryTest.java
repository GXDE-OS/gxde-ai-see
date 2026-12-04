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
 * Tests for {@link ProjectMemoryDatabaseFactory}.
 */

package top.gxde.ai.mem.mgr.backend;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertNotNull;
import static org.junit.jupiter.api.Assertions.assertNull;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.nio.file.Path;
import java.sql.Connection;
import java.sql.DriverManager;
import java.sql.ResultSet;
import java.sql.Statement;
import java.util.HashSet;
import java.util.List;
import java.util.Properties;
import java.util.Set;
import java.util.UUID;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

/** Tests for {@link ProjectMemoryDatabaseFactory}. */
public class ProjectMemoryDatabaseFactoryTest {
  /** Ensures each workspace gets its own UUID-named table in the project database. */
  @Test
  public void createGeneratesOneUuidTablePerWorkspace(@TempDir Path tempDir) throws Exception {
    Path workspaceA = tempDir.resolve("workspaceA");
    Path workspaceB = tempDir.resolve("workspaceB");
    try (DataBaseHandler handler = new ProjectMemoryDatabaseFactory(tempDir, workspaceA).create()) {
      assertEquals(1, handler.addMemory("memory of workspace A", "tester"));
    }
    try (DataBaseHandler handler = new ProjectMemoryDatabaseFactory(tempDir, workspaceB).create()) {
      assertEquals(1, handler.addMemory("memory of workspace B", "tester"));
    }

    Properties mapping = loadMapping(tempDir);
    assertEquals(2, mapping.size(), "Both workspaces should be in the mapping file.");
    String idA = mapping.getProperty(workspaceKey(workspaceA));
    String idB = mapping.getProperty(workspaceKey(workspaceB));
    assertNotNull(idA, "Workspace A should have an id.");
    assertNotNull(idB, "Workspace B should have an id.");
    UUID.fromString(idA);
    UUID.fromString(idB);

    Set<String> tables = new HashSet<>();
    try (Connection connection =
            DriverManager.getConnection("jdbc:sqlite:" + tempDir.resolve("project_memory.db"));
        Statement statement = connection.createStatement();
        ResultSet resultSet =
            statement.executeQuery("SELECT name FROM sqlite_master WHERE type = 'table'")) {
      while (resultSet.next()) {
        String table = resultSet.getString(1);
        if (!table.startsWith("sqlite_")) {
          tables.add(table);
        }
      }
    }
    assertTrue(
        tables.containsAll(Set.of(idA, idB, idA + "_fts", idB + "_fts")),
        "Each workspace should have its own table and search index: " + tables);
  }

  /** Ensures the UUID of an existing workspace is reused. */
  @Test
  public void reusesUuidOfExistingWorkspace(@TempDir Path tempDir) throws Exception {
    Path workspace = tempDir.resolve("workspace");
    try (DataBaseHandler handler = new ProjectMemoryDatabaseFactory(tempDir, workspace).create()) {
      assertEquals(1, handler.addMemory("first memory", "tester"));
    }
    try (DataBaseHandler handler = new ProjectMemoryDatabaseFactory(tempDir, workspace).create()) {
      assertEquals(2, handler.addMemory("second memory", "tester"));
    }
    assertEquals(1, loadMapping(tempDir).size(), "No new workspace id should be generated.");
  }

  /** Ensures a workspace id that is not a UUID is rejected. */
  @Test
  public void rejectsCorruptedWorkspaceId(@TempDir Path tempDir) throws Exception {
    Path workspace = tempDir.resolve("workspace");
    Properties mapping = new Properties();
    mapping.setProperty(workspaceKey(workspace), "not-a-uuid");
    try (OutputStream stream = Files.newOutputStream(tempDir.resolve("workspace_map.properties"))) {
      mapping.store(stream, null);
    }
    ProjectMemoryDatabaseFactory factory = new ProjectMemoryDatabaseFactory(tempDir, workspace);
    assertThrows(IOException.class, factory::create);
  }

  /** Ensures createWorkspaceMemory registers the directory and creates its table. */
  @Test
  public void createWorkspaceMemoryRegistersDirectory(@TempDir Path tempDir) throws Exception {
    Path workspace = tempDir.resolve("workspace");
    ProjectMemoryDatabaseFactory factory = new ProjectMemoryDatabaseFactory(tempDir, workspace);
    try (DataBaseHandler handler = factory.createWorkspaceMemory(workspace.toString())) {
      assertEquals(1, handler.addMemory("first memory", "tester"));
    }
    String workspaceId = factory.getUuidFromDir(workspace.toString());
    assertNotNull(workspaceId, "The workspace should be registered.");
    UUID.fromString(workspaceId);
    assertEquals(workspaceKey(workspace), factory.getDirFromUuid(workspaceId));
  }

  /** Ensures lookups return null for unknown workspaces. */
  @Test
  public void returnsNullForUnknownWorkspace(@TempDir Path tempDir) throws Exception {
    Path workspace = tempDir.resolve("workspace");
    ProjectMemoryDatabaseFactory factory = new ProjectMemoryDatabaseFactory(tempDir, workspace);
    assertNull(factory.getUuidFromDir(tempDir.resolve("unknown").toString()));
    assertNull(factory.getDirFromUuid(UUID.randomUUID().toString()));
  }

  /** Ensures dump exports the records of the workspace with the given UUID. */
  @Test
  public void dumpExportsWorkspaceRecords(@TempDir Path tempDir) throws Exception {
    Path workspace = tempDir.resolve("workspace");
    ProjectMemoryDatabaseFactory factory = new ProjectMemoryDatabaseFactory(tempDir, workspace);
    try (DataBaseHandler handler = factory.create()) {
      handler.addMemory("first memory", "tester");
    }
    String workspaceId = factory.getUuidFromDir(workspace.toString());
    List<MemoryRecord> records = factory.dump(workspaceId);
    assertEquals(1, records.size(), "The dump should contain one record.");
    assertEquals(1, records.get(0).id());
    assertEquals("first memory", records.get(0).content());
    assertEquals("tester", records.get(0).createdBy());
    assertTrue(records.get(0).creationTime() != null && !records.get(0).creationTime().isEmpty());
  }

  /** Ensures dump rejects a UUID that is not in the mapping file. */
  @Test
  public void dumpRejectsUnknownUuid(@TempDir Path tempDir) throws Exception {
    Path workspace = tempDir.resolve("workspace");
    ProjectMemoryDatabaseFactory factory = new ProjectMemoryDatabaseFactory(tempDir, workspace);
    assertThrows(IOException.class, () -> factory.dump(UUID.randomUUID().toString()));
  }

  /** Ensures addMemory registers the workspace and inserts the record. */
  @Test
  public void addMemoryRegistersWorkspaceAndInsertsRecord(@TempDir Path tempDir) throws Exception {
    Path workspace = tempDir.resolve("workspace");
    ProjectMemoryDatabaseFactory factory = new ProjectMemoryDatabaseFactory(tempDir, null);
    assertEquals(1, factory.addMemory(workspace.toString(), "first memory", "tester"));
    String workspaceId = factory.getUuidFromDir(workspace.toString());
    assertNotNull(workspaceId, "The workspace should be registered.");
    List<MemoryRecord> records = factory.dump(workspaceId);
    assertEquals(1, records.size());
    assertEquals("first memory", records.get(0).content());
  }

  /** Ensures addMemory accepts both the directory and the UUID of a workspace. */
  @Test
  public void addMemoryAcceptsDirectoryAndUuid(@TempDir Path tempDir) throws Exception {
    Path workspace = tempDir.resolve("workspace");
    ProjectMemoryDatabaseFactory factory = new ProjectMemoryDatabaseFactory(tempDir, null);
    assertEquals(1, factory.addMemory(workspace.toString(), "first memory", "tester"));
    String workspaceId = factory.getUuidFromDir(workspace.toString());
    assertEquals(2, factory.addMemory(workspaceId, "second memory", "tester"));
    assertEquals(2, factory.dump(workspaceId).size());
  }

  /** Ensures addMemory rejects a UUID that is not in the mapping file. */
  @Test
  public void addMemoryRejectsUnknownUuid(@TempDir Path tempDir) throws Exception {
    ProjectMemoryDatabaseFactory factory = new ProjectMemoryDatabaseFactory(tempDir, null);
    assertThrows(
        IOException.class,
        () -> factory.addMemory(UUID.randomUUID().toString(), "memory", "tester"));
  }

  /** Ensures removeMemory removes the record of the workspace. */
  @Test
  public void removeMemoryRemovesWorkspaceRecord(@TempDir Path tempDir) throws Exception {
    Path workspace = tempDir.resolve("workspace");
    ProjectMemoryDatabaseFactory factory = new ProjectMemoryDatabaseFactory(tempDir, null);
    factory.addMemory(workspace.toString(), "first memory", "tester");
    String workspaceId = factory.getUuidFromDir(workspace.toString());
    assertTrue(factory.removeMemory(workspaceId, 1));
    assertEquals(0, factory.dump(workspaceId).size());
    assertFalse(factory.removeMemory(workspaceId, 1));
  }

  /** Ensures searchMemory finds the records of the workspace. */
  @Test
  public void searchMemoryMatchesWorkspaceRecord(@TempDir Path tempDir) throws Exception {
    Path workspace = tempDir.resolve("workspace");
    ProjectMemoryDatabaseFactory factory = new ProjectMemoryDatabaseFactory(tempDir, null);
    factory.addMemory(
        workspace.toString(), fromCodePoints("8BB0 5FC6 7BA1 7406 5DE5 5177"), "tester");
    String workspaceId = factory.getUuidFromDir(workspace.toString());
    assertEquals(
        1, factory.searchMemory(workspaceId, fromCodePoints("8BB0 5FC6 7BA1 7406")).size());
    assertEquals(0, factory.searchMemory(workspaceId, "missing").size());
  }

  /** Ensures create fails when no workspace is bound to the factory. */
  @Test
  public void createFailsWithoutBoundWorkspace(@TempDir Path tempDir) throws Exception {
    ProjectMemoryDatabaseFactory factory = new ProjectMemoryDatabaseFactory(tempDir, null);
    assertThrows(IllegalStateException.class, factory::create);
  }

  /**
   * Loads the workspace mapping file.
   *
   * @param tempDir The temporary directory holding the mapping file.
   * @return The mapping of workspace paths to UUIDs.
   * @throws IOException If the mapping file cannot be read.
   */
  private static Properties loadMapping(Path tempDir) throws IOException {
    Properties mapping = new Properties();
    try (InputStream stream = Files.newInputStream(tempDir.resolve("workspace_map.properties"))) {
      mapping.load(stream);
    }
    return mapping;
  }

  /**
   * Gets the mapping key of the workspace path.
   *
   * @param workspace The path of the workspace.
   * @return The key of the workspace in the mapping file.
   */
  private static String workspaceKey(Path workspace) {
    return workspace.toAbsolutePath().normalize().toString();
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
