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
 * Tests for {@link UuidHandler}.
 */

package top.gxde.ai.mem.mgr.utils;

import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.util.UUID;
import org.junit.jupiter.api.Test;

/** Tests for {@link UuidHandler}. */
public class UuidHandlerTest {
  /** Ensures isUuid accepts a UUID. */
  @Test
  public void isUuidAcceptsUuid() {
    assertTrue(UuidHandler.isUuid(UUID.randomUUID().toString()));
  }

  /** Ensures isUuid rejects values that are not UUIDs. */
  @Test
  public void isUuidRejectsNonUuid() {
    assertFalse(UuidHandler.isUuid("not-a-uuid"));
    assertFalse(UuidHandler.isUuid(""));
    assertFalse(UuidHandler.isUuid(null));
  }
}
