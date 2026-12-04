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
 * Tests for {@link MemoryRecord}.
 */

package top.gxde.ai.mem.mgr.backend;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;
import top.gxde.ai.mem.mgr.OutputCapture;

/** Tests for {@link MemoryRecord}. */
public class MemoryRecordTest {
  /** Ensures toJson converts the records to a JSON array. */
  @Test
  public void toJsonConvertsRecordsToJson() {
    assertEquals(
        """
        [
          {
            "id": 1,
            "content": "first memory",
            "creation_time": "2026-12-03 20:00:00",
            "created_by": "tester"
          },
          {
            "id": 2,
            "content": "second memory",
            "creation_time": "2026-12-03 20:01:00",
            "created_by": "tester"
          }
        ]\
        """,
        MemoryRecord.toJson(
            List.of(
                new MemoryRecord(1, "first memory", "2026-12-03 20:00:00", "tester"),
                new MemoryRecord(2, "second memory", "2026-12-03 20:01:00", "tester"))));
  }

  /** Ensures toJson of an empty list is an empty JSON array. */
  @Test
  public void toJsonOfEmptyListIsEmptyArray() {
    assertEquals("[]", MemoryRecord.toJson(List.of()));
  }

  /** Ensures batchSave saves the JSON of the records to the file. */
  @Test
  public void batchSaveWritesJsonToFile(@TempDir Path tempDir) throws Exception {
    Path file = tempDir.resolve("dump.json");
    List<MemoryRecord> records =
        List.of(new MemoryRecord(1, "first memory", "2026-12-03 20:00:00", "tester"));
    MemoryRecord.batchSave(records, file);
    assertEquals(MemoryRecord.toJson(records), Files.readString(file));
  }

  /** Ensures toJson escapes special characters. */
  @Test
  public void toJsonEscapesSpecialCharacters() {
    String json =
        MemoryRecord.toJson(
            List.of(
                new MemoryRecord(
                    1, "quote \" backslash \\ line\nnext", "2026-12-03 20:00:00", "tester")));
    assertTrue(
        json.contains("\"content\": \"quote \\\" backslash \\\\ line\\nnext\""),
        "The content should be escaped: " + json);
  }

  /** Ensures print and batchPrint print the records. */
  @Test
  public void printPrintsRecords() throws Exception {
    MemoryRecord record = new MemoryRecord(1, "first memory", "2026-12-04 00:00:00", "tester");
    String single = OutputCapture.capture(() -> MemoryRecord.print(record));
    assertTrue(single.contains("Memory #1"), "The ID should be printed: " + single);
    assertTrue(
        single.contains("Payload: first memory"), "The content should be printed: " + single);
    String batch = OutputCapture.capture(() -> MemoryRecord.batchPrint(List.of(record)));
    assertTrue(batch.contains("Batch dump size: 1"), "The size should be printed: " + batch);
    assertTrue(batch.contains("Dump ends"), "The end mark should be printed: " + batch);
  }

  /** Ensures toJson escapes control characters. */
  @Test
  public void toJsonEscapesControlCharacters() {
    String controlCharacter = String.valueOf((char) 1);
    String json =
        MemoryRecord.toJson(
            List.of(new MemoryRecord(1, controlCharacter, "2026-12-04 00:00:00", "tester")));
    assertTrue(json.contains("\\u0001"), "The control character should be escaped: " + json);
  }
}
