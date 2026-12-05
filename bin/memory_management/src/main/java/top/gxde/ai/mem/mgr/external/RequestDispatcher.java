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
 * Dispatcher of external requests.
 */

package top.gxde.ai.mem.mgr.external;

import java.io.IOException;
import java.sql.SQLException;
import java.util.Map;
import top.gxde.ai.mem.mgr.backend.DataBaseHandler;
import top.gxde.ai.mem.mgr.backend.GlobalMemoryDatabaseFactory;
import top.gxde.ai.mem.mgr.backend.MemoryRecord;
import top.gxde.ai.mem.mgr.backend.ProjectMemoryDatabaseFactory;
import top.gxde.ai.mem.mgr.proto.MemoryProtocol;

/** Dispatches the requests of external processes to the memory database. */
public class RequestDispatcher {
  private final Runnable shutdownHook;
  private final GlobalMemoryDatabaseFactory globalMemoryDatabaseFactory;
  private final ProjectMemoryDatabaseFactory projectMemoryDatabaseFactory;

  /**
   * The constructor with the hook that is run to shut the server down.
   *
   * @param shutdownHook The hook that stops the server.
   * @throws IOException If the data directory cannot be resolved or created.
   */
  public RequestDispatcher(Runnable shutdownHook) throws IOException {
    this(shutdownHook, new GlobalMemoryDatabaseFactory(), new ProjectMemoryDatabaseFactory());
  }

  /**
   * The constructor with the given factories, for tests.
   *
   * @param shutdownHook The hook that stops the server.
   * @param globalMemoryDatabaseFactory The factory of the global memory database.
   * @param projectMemoryDatabaseFactory The factory of the project memory database.
   */
  RequestDispatcher(
      Runnable shutdownHook,
      GlobalMemoryDatabaseFactory globalMemoryDatabaseFactory,
      ProjectMemoryDatabaseFactory projectMemoryDatabaseFactory) {
    this.shutdownHook = shutdownHook;
    this.globalMemoryDatabaseFactory = globalMemoryDatabaseFactory;
    this.projectMemoryDatabaseFactory = projectMemoryDatabaseFactory;
  }

  /**
   * Updates one memory through the existing database factories.
   *
   * @param workspace The bound workspace, or null for global memory.
   * @param id The record ID.
   * @param content The replacement content.
   * @return True if the record exists.
   * @throws IOException If the database cannot be opened.
   * @throws SQLException If the update fails.
   */
  boolean update(String workspace, long id, String content) throws IOException, SQLException {
    try (DataBaseHandler handler =
        workspace == null
            ? globalMemoryDatabaseFactory.create()
            : projectMemoryDatabaseFactory.createWorkspaceMemory(workspace)) {
      return handler.updateMemory(id, content);
    }
  }

  /**
   * Dispatches the request to the memory database.
   *
   * @param request The request to dispatch.
   * @return The response of the request.
   */
  public MemoryProtocol.Response dispatch(MemoryProtocol.Request request) {
    MemoryProtocol.Response.Builder response =
        MemoryProtocol.Response.newBuilder().setSeq(request.getSeq());
    try {
      dispatchCommand(request, response);
      response.setOk(true);
    } catch (IOException | SQLException | RuntimeException e) {
      response.setOk(false).setError(String.valueOf(e.getMessage()));
    }
    return response.build();
  }

  /**
   * Dispatches the command of the request to the memory database.
   *
   * @param request The request to dispatch.
   * @param response The builder of the response to fill.
   * @throws IOException If the database file cannot be created.
   * @throws SQLException If the records cannot be read or written.
   */
  private void dispatchCommand(
      MemoryProtocol.Request request, MemoryProtocol.Response.Builder response)
      throws IOException, SQLException {
    switch (request.getCommandCase()) {
      case ADD_GLOBAL ->
          response.setAddedId(
              globalMemoryDatabaseFactory.addMemory(
                  request.getAddGlobal().getContent(), request.getAddGlobal().getCreatedBy()));
      case ADD_PROJECT ->
          response.setAddedId(
              projectMemoryDatabaseFactory.addMemory(
                  request.getAddProject().getWorkspace(),
                  request.getAddProject().getContent(),
                  request.getAddProject().getCreatedBy()));
      case REMOVE_GLOBAL ->
          response.setRemoved(
              globalMemoryDatabaseFactory.removeMemory(request.getRemoveGlobal().getId()));
      case REMOVE_PROJECT ->
          response.setRemoved(
              projectMemoryDatabaseFactory.removeMemory(
                  request.getRemoveProject().getWorkspace(), request.getRemoveProject().getId()));
      case SEARCH_GLOBAL ->
          addRecords(
              response,
              globalMemoryDatabaseFactory.searchMemory(request.getSearchGlobal().getKeyword()));
      case SEARCH_PROJECT ->
          addRecords(
              response,
              projectMemoryDatabaseFactory.searchMemory(
                  request.getSearchProject().getWorkspace(),
                  request.getSearchProject().getKeyword()));
      case DUMP_GLOBAL -> addRecords(response, globalMemoryDatabaseFactory.dump());
      case DUMP_PROJECT ->
          addRecords(
              response, projectMemoryDatabaseFactory.dump(request.getDumpProject().getWorkspace()));
      case LIST_WORKSPACES ->
          addWorkspaces(response, projectMemoryDatabaseFactory.listWorkspaces());
      case SHUTDOWN -> shutdownHook.run();
      default -> throw new IOException("The request has no command.");
    }
  }

  /**
   * Adds the records to the response.
   *
   * @param response The builder of the response to fill.
   * @param records The records to add.
   */
  private static void addRecords(
      MemoryProtocol.Response.Builder response, Iterable<MemoryRecord> records) {
    for (MemoryRecord record : records) {
      response.addRecords(
          MemoryProtocol.Record.newBuilder()
              .setId(record.id())
              .setContent(record.content())
              .setCreationTime(record.creationTime())
              .setCreatedBy(record.createdBy()));
    }
  }

  /**
   * Adds the workspaces to the response.
   *
   * @param response The builder of the response to fill.
   * @param workspaces The mapping of workspace directories to UUIDs to add.
   */
  private static void addWorkspaces(
      MemoryProtocol.Response.Builder response, Map<String, String> workspaces) {
    for (Map.Entry<String, String> workspace : workspaces.entrySet()) {
      response.addWorkspaces(
          MemoryProtocol.Workspace.newBuilder()
              .setDir(workspace.getKey())
              .setUuid(workspace.getValue()));
    }
  }
}
