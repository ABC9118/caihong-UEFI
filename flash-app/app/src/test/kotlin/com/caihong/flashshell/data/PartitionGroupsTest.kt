package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

/**
 * PartitionGroups 纯函数测试（BC 批：分区页主体迁移；JVM 无 compose/android 依赖）。
 */
class PartitionGroupsTest {

    @Test
    fun groupRows_fixtureSeventeenRows_fourGroupsInOrder() {
        val groups = PartitionGroups.groupRows(PartitionFixture.PARTITIONS)
        assertEquals(
            listOf(
                HomeMath.PartitionTypeGroup.Esp,
                HomeMath.PartitionTypeGroup.Windows,
                HomeMath.PartitionTypeGroup.Android,
                HomeMath.PartitionTypeGroup.Other,
            ),
            groups.map { it.group },
        )
        // 组内 fixture 索引序保持；oem01-12 名称未核归 Other
        assertEquals(listOf(15), groups[0].rows.map { it.index })
        assertEquals(listOf(16, 17), groups[1].rows.map { it.index })
        assertEquals(listOf(13, 14), groups[2].rows.map { it.index })
        assertEquals((1..12).toList(), groups[3].rows.map { it.index })
    }

    @Test
    fun groupRows_emptyInput_emptyOutput() {
        assertEquals(
            emptyList<PartitionGroups.RowGroup>(),
            PartitionGroups.groupRows(emptyList()),
        )
    }

    @Test
    fun detailKey_roundTrip() {
        assertEquals("Partition#15", PartitionGroups.detailKeyOf(15))
        assertEquals(15, PartitionGroups.partitionIndexOf("Partition#15"))
        assertEquals(1, PartitionGroups.partitionIndexOf("Home#1")) // 数字解析不夹带根判定（根归属由壳 rootOf 已判）
        assertNull(PartitionGroups.partitionIndexOf("Partition"))
        assertNull(PartitionGroups.partitionIndexOf("Partition#"))
        assertNull(PartitionGroups.partitionIndexOf("Partition#abc"))
    }

    @Test
    fun lineSegments_gptRealSectors_firstGapAndTailFreeGray() {
        val rows = listOf(
            PartitionRow(1, "sda1", 1024L, "EF00", "esp", null),
            PartitionRow(2, "sda2", 2048L, "0700", "windows", null),
        )
        val gpt = LivePartitionSource.GptSummary(
            "16 GiB", "4096", 2, "4096 sectors",
            listOf(
                LivePartitionSource.GptEntry(1, 2048L, 4095L, "1 MiB", "EF00", "esp"),
                LivePartitionSource.GptEntry(2, 4096L, 8191L, "2 MiB", "0700", "windows"),
            ),
        )
        val segs = PartitionGroups.lineSegments(
            rows = rows,
            gpt = gpt,
            diskTotalSectors = 16384L,
            tailFreeSectors = 4096L,
            firstUsable = 6L,
        )
        assertEquals(4, segs.size)
        // 首 usable 隙=灰段
        assertEquals(null, segs[0].group)
        assertEquals(6L, segs[0].startSector)
        assertEquals(2047L, segs[0].endSector)
        // 两行真实扇区区间（gpt 优先于尺寸映射）
        assertEquals(HomeMath.PartitionTypeGroup.Esp, segs[1].group)
        assertEquals(PartRole.Esp, segs[1].role)
        assertEquals(1, segs[1].partitionIndex)
        assertEquals(2048L, segs[1].startSector)
        assertEquals(4095L, segs[1].endSector)
        assertEquals(HomeMath.PartitionTypeGroup.Windows, segs[2].group)
        assertEquals(4096L, segs[2].startSector)
        assertEquals(8191L, segs[2].endSector)
        // 盘尾闲=灰段
        assertEquals(null, segs[3].group)
        assertEquals(8192L, segs[3].startSector)
        assertEquals(12287L, segs[3].endSector)
    }

    @Test
    fun lineSegments_fallbackLinear_coversUsableRangeWithoutOverlap() {
        val rows = listOf(
            PartitionRow(1, "sda1", PartitionMath.GiB, "EF00", "esp", null),
            PartitionRow(2, "sda2", PartitionMath.GiB, "0700", "windows", null),
        )
        val segs = PartitionGroups.lineSegments(
            rows = rows,
            gpt = null,
            diskTotalSectors = 12288L,
            tailFreeSectors = 1024L,
            firstUsable = 0L,
        )
        // usable=11264；两行等尺寸→各 5632 扇区连续铺满；末段尾端=lastUsable-1 无尾闲段
        assertEquals(2, segs.size)
        assertEquals(HomeMath.PartitionTypeGroup.Esp, segs[0].group)
        assertEquals(PartRole.Esp, segs[0].role)
        assertEquals(0L, segs[0].startSector)
        assertEquals(5631L, segs[0].endSector)
        assertEquals(HomeMath.PartitionTypeGroup.Windows, segs[1].group)
        assertEquals(5632L, segs[1].startSector)
        assertEquals(11263L, segs[1].endSector)
    }

    @Test
    fun lineSegments_guards() {
        assertEquals(
            emptyList<PartitionGroups.LineSegment>(),
            PartitionGroups.lineSegments(emptyList(), null, 12288L, 0L),
        )
        // 尾闲吞没可用区
        assertEquals(
            emptyList<PartitionGroups.LineSegment>(),
            PartitionGroups.lineSegments(
                PartitionFixture.PARTITIONS.subList(0, 1), null,
                diskTotalSectors = 6L, tailFreeSectors = 0L,
            ),
        )
        // 回落形态零总尺寸
        val zero = listOf(PartitionRow(1, "sda1", 0L, "EF00", "esp", null))
        assertEquals(
            emptyList<PartitionGroups.LineSegment>(),
            PartitionGroups.lineSegments(zero, null, 12288L, 0L),
        )
    }
}
