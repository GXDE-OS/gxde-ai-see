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
 * Tests for {@link ProcessLock}.
 */

package top.gxde.ai.mem.mgr.utils;

import static org.junit.jupiter.api.Assertions.assertThrows;

import java.io.IOException;
import java.nio.file.Path;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

/** Tests for {@link ProcessLock}. */
public class ProcessLockTest {
  /** Ensures the lock fails while it is held and works again after it is released. */
  @Test
  public void lockIsExclusiveUntilReleased(@TempDir Path tempDir) throws Exception {
    Path lockFile = tempDir.resolve("process.lock");
    try (ProcessLock lock = new ProcessLock(lockFile)) {
      assertThrows(IOException.class, () -> new ProcessLock(lockFile));
    }
    try (ProcessLock lock = new ProcessLock(lockFile)) {
      // The lock should be acquired again after the release.
    }
  }
}
