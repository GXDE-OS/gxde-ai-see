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
 * Handler for the process lock.
 */

package top.gxde.ai.mem.mgr.utils;

import java.io.IOException;
import java.nio.channels.FileChannel;
import java.nio.channels.FileLock;
import java.nio.channels.OverlappingFileLockException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardOpenOption;

/**
 * Exclusive lock on a lock file that makes sure only one instance of the program runs at a time.
 * The lock is held by the operating system, so it also works across processes, and it is released
 * automatically when the process dies.
 */
public class ProcessLock implements AutoCloseable {
  private final FileChannel channel;
  private final FileLock lock;

  /**
   * Acquires the exclusive lock of the given file.
   *
   * @param lockFile The file to lock.
   * @throws IOException If the file cannot be created or is already locked.
   */
  public ProcessLock(Path lockFile) throws IOException {
    if (lockFile.getParent() != null) {
      Files.createDirectories(lockFile.getParent());
    }
    channel = FileChannel.open(lockFile, StandardOpenOption.CREATE, StandardOpenOption.WRITE);
    try {
      lock = channel.tryLock();
    } catch (OverlappingFileLockException e) {
      channel.close();
      throw new IOException(
          "Another instance is already running (locked by \"" + lockFile + "\").");
    }
    if (lock == null) {
      channel.close();
      throw new IOException(
          "Another instance is already running (locked by \"" + lockFile + "\").");
    }
  }

  /**
   * Releases the lock and closes the lock file.
   *
   * @throws IOException If the lock file cannot be closed.
   */
  @Override
  public void close() throws IOException {
    lock.release();
    channel.close();
  }
}
