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
 * Tests for {@link RequestDispatcher}.
 */

package top.gxde.ai.mem.mgr.external;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;
import static org.mockito.Mockito.mock;
import static org.mockito.Mockito.verify;
import static org.mockito.Mockito.when;

import java.sql.SQLException;
import java.util.List;
import java.util.Map;
import java.util.concurrent.atomic.AtomicBoolean;
import org.junit.jupiter.api.Test;
import org.mockito.Mockito;
import top.gxde.ai.mem.mgr.backend.GlobalMemoryDatabaseFactory;
import top.gxde.ai.mem.mgr.backend.MemoryRecord;
import top.gxde.ai.mem.mgr.backend.ProjectMemoryDatabaseFactory;
import top.gxde.ai.mem.mgr.proto.MemoryProtocol;

/** Tests for {@link RequestDispatcher} with mocked factories. */
public class RequestDispatcherTest {
  /** The mocked factory of the global memory database. */
  private final GlobalMemoryDatabaseFactory globalFactory = mock(GlobalMemoryDatabaseFactory.class);

  /** The mocked factory of the project memory database. */
  private final ProjectMemoryDatabaseFactory projectFactory =
      mock(ProjectMemoryDatabaseFactory.class);

  /** Ensures the add_global command is dispatched and the ID is echoed. */
  @Test
  public void dispatchesAddGlobal() throws Exception {
    when(globalFactory.addMemory("content", "see")).thenReturn(7L);
    RequestDispatcher dispatcher = new RequestDispatcher(() -> {}, globalFactory, projectFactory);
    MemoryProtocol.Response response =
        dispatcher.dispatch(
            MemoryProtocol.Request.newBuilder()
                .setSeq(3)
                .setAddGlobal(
                    MemoryProtocol.AddGlobal.newBuilder().setContent("content").setCreatedBy("see"))
                .build());
    assertTrue(response.getOk(), "The add_global command should succeed.");
    assertEquals(3, response.getSeq(), "The sequence number should be echoed.");
    assertEquals(7, response.getAddedId(), "The added ID should be echoed.");
    verify(globalFactory).addMemory("content", "see");
  }

  /** Ensures the dump_project command fills the records. */
  @Test
  public void dispatchesDumpProject() throws Exception {
    when(projectFactory.dump("workspace"))
        .thenReturn(List.of(new MemoryRecord(1, "memory", "2026-12-04 00:00:00", "tester")));
    RequestDispatcher dispatcher = new RequestDispatcher(() -> {}, globalFactory, projectFactory);
    MemoryProtocol.Response response =
        dispatcher.dispatch(
            MemoryProtocol.Request.newBuilder()
                .setSeq(1)
                .setDumpProject(MemoryProtocol.DumpProject.newBuilder().setWorkspace("workspace"))
                .build());
    assertTrue(response.getOk());
    assertEquals(1, response.getRecordsCount());
    assertEquals("memory", response.getRecords(0).getContent());
  }

  /** Ensures errors are reported in the response instead of being thrown. */
  @Test
  public void reportsErrors() throws Exception {
    when(globalFactory.dump()).thenThrow(new SQLException("boom"));
    RequestDispatcher dispatcher = new RequestDispatcher(() -> {}, globalFactory, projectFactory);
    MemoryProtocol.Response response =
        dispatcher.dispatch(
            MemoryProtocol.Request.newBuilder()
                .setSeq(1)
                .setDumpGlobal(MemoryProtocol.DumpGlobal.getDefaultInstance())
                .build());
    assertFalse(response.getOk(), "The failed dump should be reported.");
    assertTrue(
        response.getError().contains("boom"),
        "The error should describe the cause: " + response.getError());
  }

  /** Ensures the shutdown command runs the shutdown hook. */
  @Test
  public void runsShutdownHook() {
    AtomicBoolean called = new AtomicBoolean(false);
    RequestDispatcher dispatcher =
        new RequestDispatcher(() -> called.set(true), globalFactory, projectFactory);
    MemoryProtocol.Response response =
        dispatcher.dispatch(
            MemoryProtocol.Request.newBuilder()
                .setSeq(1)
                .setShutdown(MemoryProtocol.Shutdown.getDefaultInstance())
                .build());
    assertTrue(response.getOk());
    assertTrue(called.get(), "The shutdown hook should run.");
    Mockito.verifyNoInteractions(globalFactory, projectFactory);
  }

  /** Ensures the add_project command is dispatched. */
  @Test
  public void dispatchesAddProject() throws Exception {
    when(projectFactory.addMemory("ws", "content", "see")).thenReturn(2L);
    RequestDispatcher dispatcher = new RequestDispatcher(() -> {}, globalFactory, projectFactory);
    MemoryProtocol.Response response =
        dispatcher.dispatch(
            MemoryProtocol.Request.newBuilder()
                .setSeq(1)
                .setAddProject(
                    MemoryProtocol.AddProject.newBuilder()
                        .setWorkspace("ws")
                        .setContent("content")
                        .setCreatedBy("see"))
                .build());
    assertTrue(response.getOk());
    assertEquals(2, response.getAddedId());
  }

  /** Ensures the remove commands are dispatched. */
  @Test
  public void dispatchesRemoves() throws Exception {
    when(globalFactory.removeMemory(5L)).thenReturn(true);
    when(projectFactory.removeMemory("ws", 6L)).thenReturn(false);
    RequestDispatcher dispatcher = new RequestDispatcher(() -> {}, globalFactory, projectFactory);
    assertTrue(
        dispatcher
            .dispatch(
                MemoryProtocol.Request.newBuilder()
                    .setRemoveGlobal(MemoryProtocol.RemoveGlobal.newBuilder().setId(5))
                    .build())
            .getRemoved());
    assertFalse(
        dispatcher
            .dispatch(
                MemoryProtocol.Request.newBuilder()
                    .setRemoveProject(
                        MemoryProtocol.RemoveProject.newBuilder().setWorkspace("ws").setId(6))
                    .build())
            .getRemoved());
  }

  /** Ensures the search commands are dispatched. */
  @Test
  public void dispatchesSearches() throws Exception {
    when(globalFactory.searchMemory("kw"))
        .thenReturn(List.of(new MemoryRecord(1, "memory", "2026-12-04 00:00:00", "tester")));
    when(projectFactory.searchMemory("ws", "kw")).thenReturn(List.of());
    RequestDispatcher dispatcher = new RequestDispatcher(() -> {}, globalFactory, projectFactory);
    assertEquals(
        1,
        dispatcher
            .dispatch(
                MemoryProtocol.Request.newBuilder()
                    .setSearchGlobal(MemoryProtocol.SearchGlobal.newBuilder().setKeyword("kw"))
                    .build())
            .getRecordsCount());
    assertEquals(
        0,
        dispatcher
            .dispatch(
                MemoryProtocol.Request.newBuilder()
                    .setSearchProject(
                        MemoryProtocol.SearchProject.newBuilder()
                            .setWorkspace("ws")
                            .setKeyword("kw"))
                    .build())
            .getRecordsCount());
  }

  /** Ensures the dump_global and list_workspaces commands are dispatched. */
  @Test
  public void dispatchesDumpGlobalAndListWorkspaces() throws Exception {
    when(globalFactory.dump())
        .thenReturn(List.of(new MemoryRecord(1, "memory", "2026-12-04 00:00:00", "tester")));
    when(projectFactory.listWorkspaces()).thenReturn(Map.of("/ws", "uuid"));
    RequestDispatcher dispatcher = new RequestDispatcher(() -> {}, globalFactory, projectFactory);
    assertEquals(
        1,
        dispatcher
            .dispatch(
                MemoryProtocol.Request.newBuilder()
                    .setDumpGlobal(MemoryProtocol.DumpGlobal.getDefaultInstance())
                    .build())
            .getRecordsCount());
    MemoryProtocol.Response listResponse =
        dispatcher.dispatch(
            MemoryProtocol.Request.newBuilder()
                .setListWorkspaces(MemoryProtocol.ListWorkspaces.getDefaultInstance())
                .build());
    assertEquals(1, listResponse.getWorkspacesCount());
    assertEquals("/ws", listResponse.getWorkspaces(0).getDir());
    assertEquals("uuid", listResponse.getWorkspaces(0).getUuid());
  }

  /** Ensures a request without a command is rejected. */
  @Test
  public void rejectsRequestWithoutCommand() {
    RequestDispatcher dispatcher = new RequestDispatcher(() -> {}, globalFactory, projectFactory);
    MemoryProtocol.Response response =
        dispatcher.dispatch(MemoryProtocol.Request.newBuilder().setSeq(9).build());
    assertFalse(response.getOk(), "A request without a command should fail.");
    assertTrue(
        response.getError().contains("command"),
        "The error should mention the command: " + response.getError());
  }
}
