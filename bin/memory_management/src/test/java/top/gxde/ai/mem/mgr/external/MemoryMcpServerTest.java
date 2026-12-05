// SPDX-FileCopyrightText: 2026 GXDE OS Team
// SPDX-License-Identifier: GPL-3.0-or-later

package top.gxde.ai.mem.mgr.external;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertNull;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

import com.google.gson.JsonObject;
import com.google.gson.JsonParser;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

/** Tests real SQLite storage and MCP framing without using the user's databases. */
public class MemoryMcpServerTest {
  /** The isolated data directory. */
  @TempDir Path dataDir;

  /** Checks edits preserve identity, metadata and the live search index in both scopes. */
  @Test
  public void editsKeepMetadataAndRefreshSearch() throws Exception {
    MemoryMcpServer server = new MemoryMcpServer("/editable workspace", dataDir);
    for (String scope : new String[] {"global", "project"}) {
      JsonObject add = args("add", scope);
      add.addProperty("content", "old alpha fact");
      add.addProperty("created_by", scope.equals("global") ? "char" : "Claude Opus");
      String id = server.execute(add).get("added_id").getAsString();
      final JsonObject before =
          server.execute(args("dump", scope)).getAsJsonArray("records").get(0).getAsJsonObject();
      JsonObject update = args("update", scope);
      update.addProperty("id", id);
      update.addProperty("content", "new beta fact");
      assertTrue(server.execute(update).get("updated").getAsBoolean());
      JsonObject after =
          server.execute(args("dump", scope)).getAsJsonArray("records").get(0).getAsJsonObject();
      for (String field : new String[] {"id", "creation_time", "created_by"}) {
        assertEquals(before.get(field), after.get(field));
      }
      assertEquals(
          scope.equals("global") ? "char" : "Claude Opus", after.get("created_by").getAsString());
      assertEquals("new beta fact", after.get("content").getAsString());
      JsonObject search = args("search", scope);
      search.addProperty("keyword", "alpha");
      assertEquals(0, server.execute(search).getAsJsonArray("records").size());
      search.addProperty("keyword", "beta");
      assertEquals(1, server.execute(search).getAsJsonArray("records").size());
      update.addProperty("id", "99999");
      assertFalse(server.execute(update).get("updated").getAsBoolean());
      update.addProperty("id", "0");
      assertThrows(IOException.class, () -> server.execute(update));
    }
    JsonObject update = args("update", "project");
    update.addProperty("id", "1");
    update.addProperty("content", "wrong workspace");
    assertFalse(
        new MemoryMcpServer("/another workspace", dataDir)
            .execute(update)
            .get("updated")
            .getAsBoolean());
    assertThrows(IOException.class, () -> new MemoryMcpServer(null, dataDir).execute(update));
  }

  /** Exposes registered workspace metadata to the native manager without adding a model tool. */
  @Test
  public void listsWorkspacesForManager() throws Exception {
    MemoryMcpServer server = new MemoryMcpServer("/registered workspace", dataDir);
    server.snapshot();
    var workspaces =
        server
            .dispatch(request("gxde/workspaces", new JsonObject()))
            .getAsJsonObject("result")
            .getAsJsonArray("workspaces");
    assertEquals(1, workspaces.size());
    assertEquals(
        "/registered workspace", workspaces.get(0).getAsJsonObject().get("dir").getAsString());
  }

  /** Exercises add, fuzzy search, dump and remove through both allowed namespaces. */
  @Test
  public void storesAndRemovesBothNamespaces() throws Exception {
    MemoryMcpServer server = new MemoryMcpServer("/workspace with spaces", dataDir);
    for (String scope : new String[] {"global", "project"}) {
      JsonObject add = args("add", scope);
      add.addProperty("content", "GXDE memory");
      final String id = server.execute(add).get("added_id").getAsString();
      JsonObject search = args("search", scope);
      search.addProperty("keyword", "memory");
      assertEquals(1, server.execute(search).getAsJsonArray("records").size());
      assertEquals(1, server.execute(args("dump", scope)).getAsJsonArray("records").size());
      assertEquals(1, server.snapshot().getAsJsonArray(scope).size());
      JsonObject remove = args("remove", scope);
      remove.addProperty("id", id);
      assertTrue(server.execute(remove).get("removed").getAsBoolean());
      assertFalse(server.execute(remove).get("removed").getAsBoolean());
    }
  }

  /** Ensures chats cannot select projects, and coding sessions cannot supply another workspace. */
  @Test
  public void bindsProjectScopeAndValidatesArguments() throws Exception {
    MemoryMcpServer chat = new MemoryMcpServer(null, dataDir);
    assertThrows(IOException.class, () -> chat.execute(args("dump", "project")));
    assertFalse(chat.snapshot().has("project"));
    MemoryMcpServer left = new MemoryMcpServer("/left", dataDir);
    MemoryMcpServer right = new MemoryMcpServer("/right", dataDir);
    JsonObject add = args("add", "project");
    add.addProperty("content", "left only");
    left.execute(add);
    assertEquals(0, right.snapshot().getAsJsonArray("project").size());
    add.addProperty("workspace", "/right");
    assertThrows(IOException.class, () -> left.execute(add));
    assertThrows(IOException.class, () -> chat.execute(args("add", "global")));
    assertThrows(IOException.class, () -> chat.execute(args("search", "global")));
    assertThrows(IOException.class, () -> chat.execute(args("unknown", "global")));
    assertThrows(IOException.class, () -> chat.execute(args("dump", "unknown")));
    JsonObject remove = args("remove", "global");
    remove.addProperty("id", "-1");
    assertThrows(IOException.class, () -> chat.execute(remove));
    JsonObject invalid = args("add", "global");
    invalid.addProperty("content", "valid content");
    invalid.remove("created_by");
    assertThrows(IOException.class, () -> chat.execute(invalid));
    invalid.addProperty("created_by", " ");
    assertThrows(IOException.class, () -> chat.execute(invalid));
    invalid.addProperty("created_by", "test-model");
    invalid.addProperty("content", 123);
    assertThrows(IOException.class, () -> chat.execute(invalid));
  }

  /** Exercises the JSON-RPC handshake, tool schema, errors and notification behavior. */
  @Test
  public void speaksMcpAndSurvivesInvalidRequests() throws Exception {
    MemoryMcpServer chat = new MemoryMcpServer(null, dataDir);
    assertNull(chat.dispatch("{\"method\":\"notifications/initialized\"}"));
    assertTrue(chat.dispatch("broken json").has("error"));
    assertEquals(
        -32601,
        chat.dispatch(request("unknown", new JsonObject()))
            .getAsJsonObject("error")
            .get("code")
            .getAsInt());
    assertEquals(
        "gxde-memory",
        chat.dispatch(request("initialize", new JsonObject()))
            .getAsJsonObject("result")
            .getAsJsonObject("serverInfo")
            .get("name")
            .getAsString());
    assertTrue(chat.dispatch(request("ping", new JsonObject())).has("result"));
    String chatSchema = chat.dispatch(request("tools/list", new JsonObject())).toString();
    assertFalse(chatSchema.contains("\"global\",\"project\""));
    MemoryMcpServer code = new MemoryMcpServer("/left", dataDir);
    assertTrue(
        code.dispatch(request("tools/list", new JsonObject()))
            .toString()
            .contains("\"global\",\"project\""));
    JsonObject params = new JsonObject();
    params.addProperty("name", "memory");
    params.add("arguments", args("dump", "global"));
    assertFalse(
        chat.dispatch(request("tools/call", params)).getAsJsonObject("result").has("isError"));
    params.addProperty("name", "unknown");
    assertTrue(
        chat.dispatch(request("tools/call", params))
            .getAsJsonObject("result")
            .get("isError")
            .getAsBoolean());
    String input = request("ping", new JsonObject()) + "\n";
    ByteArrayOutputStream output = new ByteArrayOutputStream();
    chat.run(new ByteArrayInputStream(input.getBytes(StandardCharsets.UTF_8)), output);
    assertTrue(
        JsonParser.parseString(output.toString(StandardCharsets.UTF_8))
            .getAsJsonObject()
            .has("result"));
  }

  /**
   * Creates valid base arguments.
   *
   * @param action The memory action.
   * @param scope The memory scope.
   * @return The arguments.
   */
  private static JsonObject args(String action, String scope) {
    JsonObject args = new JsonObject();
    args.addProperty("action", action);
    args.addProperty("scope", scope);
    if (action.equals("add")) {
      args.addProperty("created_by", "test-model");
    }
    return args;
  }

  /**
   * Creates one JSON-RPC request.
   *
   * @param method The MCP method.
   * @param params The parameters.
   * @return The serialized request.
   */
  private static String request(String method, JsonObject params) {
    JsonObject request = new JsonObject();
    request.addProperty("jsonrpc", "2.0");
    request.addProperty("id", 1);
    request.addProperty("method", method);
    request.add("params", params);
    return request.toString();
  }
}
