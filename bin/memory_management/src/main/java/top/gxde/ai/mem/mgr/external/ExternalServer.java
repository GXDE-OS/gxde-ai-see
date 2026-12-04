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
 * Server for external processes.
 */

package top.gxde.ai.mem.mgr.external;

import java.io.IOException;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import top.gxde.ai.mem.mgr.proto.MemoryProtocol;

/**
 * TCP server for external processes such as GXDE AI See. It binds an ephemeral port on the loopback
 * address, prints the port to the standard output, and serves length delimited protobuf requests
 * and responses.
 */
public class ExternalServer {
  private final ServerSocket serverSocket;
  private final RequestDispatcher requestDispatcher;

  /**
   * The constructor that binds an ephemeral port on the loopback address.
   *
   * @throws IOException If the port cannot be bound.
   */
  public ExternalServer() throws IOException {
    serverSocket = new ServerSocket(0, 50, InetAddress.getLoopbackAddress());
    requestDispatcher = new RequestDispatcher(this::stop);
  }

  /**
   * Gets the port that the server listens on.
   *
   * @return The local port of the server.
   */
  public int getPort() {
    return serverSocket.getLocalPort();
  }

  /**
   * Starts serving until the server is stopped, printing the port to the standard output first.
   *
   * @throws IOException If the serving loop fails.
   */
  public void start() throws IOException {
    System.out.println(serverSocket.getLocalPort());
    System.out.flush();
    while (!serverSocket.isClosed()) {
      try {
        Socket clientSocket = serverSocket.accept();
        Thread.ofVirtual().start(() -> handleConnection(clientSocket));
      } catch (IOException e) {
        if (serverSocket.isClosed()) {
          return;
        }
        System.err.println("Failed to accept an external connection: " + e.getMessage());
      }
    }
  }

  /** Stops the server by closing the server socket. */
  private void stop() {
    try {
      serverSocket.close();
    } catch (IOException e) {
      System.err.println("Failed to close the server socket: " + e.getMessage());
    }
  }

  /**
   * Handles one connection, answering every request in order until it ends.
   *
   * @param clientSocket The socket of the connection.
   */
  private void handleConnection(Socket clientSocket) {
    try (Socket socket = clientSocket) {
      while (!socket.isClosed()) {
        MemoryProtocol.Request request =
            MemoryProtocol.Request.parseDelimitedFrom(socket.getInputStream());
        if (request == null) {
          return;
        }
        requestDispatcher.dispatch(request).writeDelimitedTo(socket.getOutputStream());
        socket.getOutputStream().flush();
      }
    } catch (IOException e) {
      System.err.println("Failed to serve an external connection: " + e.getMessage());
    }
  }
}
