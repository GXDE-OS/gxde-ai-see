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
 * Tests for {@link ExternalServer}.
 */

package top.gxde.ai.mem.mgr.external;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.io.IOException;
import java.net.InetAddress;
import java.net.Socket;
import org.junit.jupiter.api.Test;
import top.gxde.ai.mem.mgr.proto.MemoryProtocol;

/** Tests for {@link ExternalServer}. */
public class ExternalServerTest {
  /** Ensures the server answers requests over TCP and stops on the shutdown command. */
  @Test
  public void answersRequestsAndStopsOnShutdown() throws Exception {
    ExternalServer server = new ExternalServer();
    Thread serverThread =
        Thread.ofVirtual()
            .start(() -> {
              try {
                server.start();
              } catch (IOException e) {
                throw new RuntimeException(e);
              }
            });
    try (Socket socket = new Socket(InetAddress.getLoopbackAddress(), server.getPort())) {
      MemoryProtocol.Request.newBuilder()
          .setSeq(1)
          .build()
          .writeDelimitedTo(socket.getOutputStream());
      socket.getOutputStream().flush();
      MemoryProtocol.Response response =
          MemoryProtocol.Response.parseDelimitedFrom(socket.getInputStream());
      assertEquals(1, response.getSeq(), "The response should echo the sequence number.");
      assertFalse(response.getOk(), "A request without a command should fail.");
      assertTrue(
          response.getError().contains("command"),
          "The error should mention the missing command: " + response.getError());

      MemoryProtocol.Request.newBuilder()
          .setSeq(2)
          .setShutdown(MemoryProtocol.Shutdown.getDefaultInstance())
          .build()
          .writeDelimitedTo(socket.getOutputStream());
      socket.getOutputStream().flush();
      MemoryProtocol.Response shutdownResponse =
          MemoryProtocol.Response.parseDelimitedFrom(socket.getInputStream());
      assertEquals(2, shutdownResponse.getSeq());
      assertTrue(shutdownResponse.getOk(), "The shutdown command should succeed.");
    }
    serverThread.join(5000);
    assertFalse(serverThread.isAlive(), "The server should stop after the shutdown command.");
  }
}
