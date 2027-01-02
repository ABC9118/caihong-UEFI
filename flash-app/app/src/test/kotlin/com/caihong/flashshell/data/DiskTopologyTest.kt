package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** 整盘拓扑 + 文件系统魔数 + 分区队列校验。 */
class DiskTopologyTest {

    private fun summary() = LivePartitionSource.GptSummary(
        diskSizeText = "472.2 GiB",
        sectorSizeText = "4096/4096 bytes",
        totalEntries = 128,
        freeTailText = "0 sectors",
        entries = listOf(
            LivePartitionSource.GptEntry(14, 3769068, 84205339, "306.8 GiB", "A03A", "userdata"),
            LivePartitionSource.GptEntry(15, 84205568, 84640767, "1.7 GiB", "EF00", "esp"),
            LivePartitionSource.GptEntry(16, 84640768, 84644863, "16.0 MiB", "0C01", "msr"),
            LivePartitionSource.GptEntry(17, 84644864, 108057594, "89.3 GiB", "0700", "windows"),
        ),
        diskName = "sda",
        totalSectors = 123786240,
        sectorBytes = 4096,
        firstUsableSector = 6,
        lastUsableSector = 123786234,
        freeSectors = 0,
    )

    private fun topology() = DiskTopologyBuilder.build(
        summary(),
        "/dev/block/sda",
        mapOf(14 to FsKind.Ext4, 15 to FsKind.Fat32, 17 to FsKind.Ntfs),
    )

    @Test fun userdata_and_earlier_are_locked() {
        val t = topology()
        assertEquals(84205339L, t.lockedThroughLba)
        assertTrue(t.partitionAt(14)!!.locked)
        assertFalse(t.partitionAt(15)!!.locked)
        assertFalse(t.partitionAt(17)!!.locked)
        assertTrue(t.writable)
    }

    @Test fun gaps_and_writable_gaps() {
        val t = topology()
        assertEquals(3, t.gaps.size)
        assertEquals(DiskGap(6, 3769067), t.gaps[0])
        assertEquals(DiskGap(84205340, 84205567), t.gaps[1])
        assertEquals(DiskGap(108057595, 123786234), t.gaps[2])
        assertEquals(2, t.writableGaps().size)
        assertTrue(t.writableGaps().none { it.endLba <= t.lockedThroughLba })
    }

    @Test fun visible_partitions_skip_everything_before_userdata() {
        val t = topology()
        assertEquals(listOf(14, 15, 16, 17), t.visiblePartitions.map { it.index })
        assertEquals(3769068L, t.mapStartLba)
    }

    @Test fun bytes_and_next_free_index() {
        val t = topology()
        val win = t.partitionAt(17)!!
        assertEquals((win.endLba - win.startLba + 1) * 4096L, t.bytesOf(win))
        assertEquals(1, t.nextFreeIndex())
    }

    @Test fun no_userdata_locks_whole_disk() {
        val noUserdata = LivePartitionSource.GptSummary(
            diskSizeText = "1 GiB", sectorSizeText = "4096", totalEntries = 128, freeTailText = "0",
            entries = listOf(LivePartitionSource.GptEntry(1, 6, 100, "1 MiB", "0700", "data")),
            totalSectors = 1000, sectorBytes = 4096, firstUsableSector = 6, lastUsableSector = 994,
        )
        val t = DiskTopologyBuilder.build(noUserdata, "/dev/block/sda", emptyMap())
        assertFalse(t.writable)
        assertTrue(t.partitions.all { it.locked })
        assertTrue(t.writableGaps().isEmpty())
    }

    @Test fun fs_magic_detection() {
        val ntfs = "00".repeat(3) + "4e54534653202020" + "00".repeat(100)
        assertEquals(FsKind.Ntfs, PartitionFs.fromHex(ntfs))
        val fatHead = "00".repeat(82) + "4641543332" + "00".repeat(20)
        assertEquals(FsKind.Fat32, PartitionFs.fromHex(fatHead))
        val ext = "00".repeat(0x438) + "53ef" + "00".repeat(10)
        assertEquals(FsKind.Ext4, PartitionFs.fromHex(ext))
        assertEquals(FsKind.Raw, PartitionFs.fromHex("00".repeat(64)))
        assertEquals(FsKind.Unknown, PartitionFs.fromHex(""))
    }

    @Test fun queue_validation_rejects_locked_and_overlap() {
        val t = topology()
        val ok = PartitionPlan.validate(
            t,
            listOf(PartitionOp.Create(18, 108057600, 108057600 + 65536, "8300", "linux")),
        )
        assertTrue(ok.isEmpty())

        val lockedDelete = PartitionPlan.validate(t, listOf(PartitionOp.Delete(14, "userdata")))
        assertTrue(lockedDelete.any { it.contains("系统分区") })

        val lockedRename = PartitionPlan.validate(t, listOf(PartitionOp.Rename(17, "windows", "win2")))
        assertTrue(lockedRename.isEmpty())

        val outOfGap = PartitionPlan.validate(t, listOf(PartitionOp.Create(18, 5, 100, "0700", "x")))
        assertTrue(outOfGap.any { it.contains("未分配空间") })

        val overlap = PartitionPlan.validate(
            t,
            listOf(
                PartitionOp.Create(18, 108057600, 108060000, "0700", "a"),
                PartitionOp.Create(19, 108059000, 108070000, "0700", "b"),
            ),
        )
        assertTrue(overlap.any { it.contains("重叠") })

        val badName = PartitionPlan.validate(t, listOf(PartitionOp.Rename(17, "windows", "bad name!")))
        assertTrue(badName.any { it.contains("分区名非法") })
    }

    @Test fun parted_fs_mapping() {
        assertEquals("fat32", PartitionPlan.partedFsForType("EF00"))
        assertEquals("ext4", PartitionPlan.partedFsForType("8300"))
        assertEquals("ntfs", PartitionPlan.partedFsForType("0700"))
    }
}
