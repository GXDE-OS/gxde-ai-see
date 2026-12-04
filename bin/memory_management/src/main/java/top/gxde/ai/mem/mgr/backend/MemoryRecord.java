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
 * A record of a memory.
 */

package top.gxde.ai.mem.mgr.backend;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;

/**
 * A record of a memory in a memory table.
 *
 * @param id The ID of the memory.
 * @param content The content of the memory.
 * @param creationTime The creation time of the memory.
 * @param createdBy The creator of the memory.
 */
public record MemoryRecord(long id, String content, String creationTime, String createdBy) {
  /**
   * Converts the records to a JSON array.
   *
   * @param records The records to convert.
   * @return The JSON of the records.
   */
  public static String toJson(List<MemoryRecord> records) {
    if (records.isEmpty()) {
      return "[]";
    }
    StringBuilder json = new StringBuilder("[");
    for (MemoryRecord record : records) {
      json.append("\n  {\n    \"id\": ")
          .append(record.id)
          .append(",\n    \"content\": ")
          .append(jsonString(record.content))
          .append(",\n    \"creation_time\": ")
          .append(jsonString(record.creationTime))
          .append(",\n    \"created_by\": ")
          .append(jsonString(record.createdBy))
          .append("\n  },");
    }
    json.setLength(json.length() - 1);
    return json.append("\n]").toString();
  }

  /**
   * Prints the JSON of the records to the standard output.
   *
   * @param records The records to print.
   */
  public static void batchPrintJson(List<MemoryRecord> records) {
    System.out.println(toJson(records));
  }

  /**
   * Saves the JSON of the records to the file.
   *
   * @param records The records to save.
   * @param file The file to save the JSON to.
   * @throws IOException If the file cannot be written.
   */
  public static void batchSave(List<MemoryRecord> records, Path file) throws IOException {
    if (file.getParent() != null) {
      Files.createDirectories(file.getParent());
    }
    Files.writeString(file, toJson(records));
  }

  /**
   * Converts the value to a JSON string.
   *
   * @param value The value to convert.
   * @return The quoted JSON string of the value.
   */
  private static String jsonString(String value) {
    if (value == null) {
      return "null";
    }
    StringBuilder json = new StringBuilder("\"");
    for (int i = 0; i < value.length(); i++) {
      char c = value.charAt(i);
      switch (c) {
        case '"' -> json.append("\\\"");
        case '\\' -> json.append("\\\\");
        case '\n' -> json.append("\\n");
        case '\r' -> json.append("\\r");
        case '\t' -> json.append("\\t");
        default -> {
          if (c < 0x20) {
            json.append(String.format("\\u%04x", (int) c));
          } else {
            json.append(c);
          }
        }
      }
    }
    return json.append('"').toString();
  }

  /**
   * Prints the record to the standard output.
   *
   * @param record The record to print.
   */
  public static void print(MemoryRecord record) {
    System.out.println("Memory #" + record.id);
    System.out.println("\tCreation time: " + record.creationTime);
    System.out.println("\tCreated by: " + record.createdBy);
    System.out.println("\tPayload: " + record.content);
  }

  /**
   * Prints the records to the standard output.
   *
   * @param records The records to print.
   */
  public static void batchPrint(List<MemoryRecord> records) {
    System.out.println("Batch dump size: " + records.size());
    System.out.println(">>>>> Dump begins");
    for (int index = 0; index < records.size(); index++) {
      print(records.get(index));
      if (index < records.size() - 1) {
        System.out.print('\n');
      }
    }
    System.out.println("Dump ends <<<<<");
  }
}
