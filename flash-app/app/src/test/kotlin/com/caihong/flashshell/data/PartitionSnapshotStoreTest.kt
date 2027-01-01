package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import kotlin.io.path.createTempDirectory

/** 分区快照持久缓存编解码（批1；PLAN-01 §1）。 */
class PartitionSnapshotStoreTest {

    private fun sample(): PartitionSnapshotStore.Stamped {
        val entries = listOf(
            LivePartitionSource.ByNameEntry(
                alias = "userdata", target = "sda17", sizeBytes = 100L * 1024 * 1024,
                typeCode = "0700", gptStartSector = 1000L, gptEndSector = 2000L,
                sectorBytes = 4096L, filesystem = "NTFS",
            ),
            LivePartitionSource.ByNameEntry(
                alias = "esp", target = "sda15", sizeBytes = 2L * 1024 * 1024 * 1024,
            ),
        )
        val tables = listOf(
            LivePartitionSource.GptSummary(
                diskSizeText = "128 GiB", sectorSizeText = "4096 bytes", totalEntries = 1,
                freeTailText = "0 sectors (0 bytes)",
                entries = listOf(
                    LivePartitionSource.GptEntry(1, 1000L, 2000L, "4.0 MiB", "0700", "windows"),
                ),
                diskName = "sda", totalSectors = 10000L, sectorBytes = 4096L,
                firstUsableSector = 34L, lastUsableSector = 9999L, freeSectors = 0L,
            ),
        )
        return PartitionSnapshotStore.Stamped(
            LivePartitionSource.PartitionSnapshot(entries, tables), 123456789L,
        )
    }

    @Test
    fun roundTripPreservesAllFields() {
        val stamped = sample()
        val json = PartitionSnapshotStore.toJson(stamped)
        val back = PartitionSnapshotStore.fromJson(json)
        assertNotNull(back)
        assertEquals(stamped.atMillis, back!!.atMillis)
        assertEquals(stamped.snapshot.entries.size, back.snapshot.entries.size)
        val e0 = back.snapshot.entries[0]
        assertEquals("userdata", e0.alias)
        assertEquals("sda17", e0.target)
        assertEquals(100L * 1024 * 1024, e0.sizeBytes)
        assertEquals("0700", e0.typeCode)
        assertEquals(1000L, e0.gptStartSector)
        assertEquals(2000L, e0.gptEndSector)
        assertEquals(4096L, e0.sectorBytes)
        assertEquals("NTFS", e0.filesystem)
        val e1 = back.snapshot.entries[1]
        assertNull(e1.gptStartSector)
        assertNull(e1.filesystem)
        val t = back.snapshot.tables[0]
        assertEquals("sda", t.diskName)
        assertEquals(10000L, t.totalSectors)
        assertEquals(1, t.entries.size)
        assertEquals("windows", t.entries[0].name)
    }

    @Test
    fun encodeDecodeFileRoundTrip() {
        val dir = createTempDirectory().toFile()
        val file = File(dir, "partition-snapshot.json")
        try {
            val stamped = sample()
            PartitionSnapshotStore.encode(file, stamped)
            assertTrue(file.isFile)
            val back = PartitionSnapshotStore.decode(file)
            assertNotNull(back)
            assertEquals(stamped.atMillis, back!!.atMillis)
            assertEquals(2, back.snapshot.entries.size)
            assertEquals(1, back.snapshot.tables.size)
        } finally {
            dir.deleteRecursively()
        }
    }

    @Test
    fun decodeMissingFileReturnsNull() {
        val dir = createTempDirectory().toFile()
        try {
            assertNull(PartitionSnapshotStore.decode(File(dir, "nope.json")))
        } finally {
            dir.deleteRecursively()
        }
    }

    @Test
    fun decodeCorruptFileReturnsNull() {
        val dir = createTempDirectory().toFile()
        val file = File(dir, "partition-snapshot.json")
        try {
            file.writeText("{ not json")
            assertNull(PartitionSnapshotStore.decode(file))
        } finally {
            dir.deleteRecursively()
        }
    }
}
