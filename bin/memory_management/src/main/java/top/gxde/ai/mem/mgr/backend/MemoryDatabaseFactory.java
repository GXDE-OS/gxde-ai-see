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
 * The factory of memory databases.
 */

package top.gxde.ai.mem.mgr.backend;

import java.io.IOException;
import java.sql.SQLException;

/** The factory that creates the handler of a memory database. */
public interface MemoryDatabaseFactory {
  /**
   * Creates the handler of the memory database.
   *
   * @return The handler of the database.
   * @throws IOException If the database file cannot be created.
   * @throws SQLException If the database cannot be opened or the table structure mismatches.
   */
  DataBaseHandler create() throws IOException, SQLException;
}
