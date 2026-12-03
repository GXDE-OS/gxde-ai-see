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
 * handler class for paths.
 */

package top.gxde.ai.mem.mgr.utils;

import dev.dirs.ProjectDirectories;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;

/**
 * Handles paths across different systems.
 */
public class PathHandler {
  private static final String ORGANIZATION_NAME = "gxde";
  private static final String APPLICATION_NAME = "gxde-ai-mem-mgr";
  private static final ProjectDirectories BASE_DIR = ProjectDirectories.from(null,
      ORGANIZATION_NAME, APPLICATION_NAME);

  /**
   * The default handler.
   */
  public PathHandler() {}

  /**
   * Ensure that the directory exists. If not then create it.
   *
   * @param path The target path.
   * @return The target path if the path existed (or created), or null otherwise.
   * @throws IOException If path creation failed.
   */
  public String ensureDir(String path) throws IOException {
    Path targetPath = Path.of(path);
    try {
      Files.createDirectories(targetPath);
      return path;
    } catch (IOException e) {
      System.err.println("Failed to create path \"" + path + "\"" + e.getMessage());
      return null;
    }
  }

  /**
   * Gets the configuration directory.
   *
   * @return The configuration directory.
   * @throws IOException If path creation failed.
   */
  public String getConfigDir() throws IOException {
    return ensureDir(BASE_DIR.configDir);
  }

  /**
   * Gets the data directory.
   *
   * @return The data directory.
   * @throws IOException If path creation failed.
   */
  public String getDataDir() throws IOException {
    return ensureDir(BASE_DIR.dataDir);
  }

  /**
   * Gets the cache directory.
   *
   * @return The cache directory.
   * @throws IOException If path creation failed.
   */
  public String getCacheDir() throws IOException {
    return ensureDir(BASE_DIR.cacheDir);
  }
}
