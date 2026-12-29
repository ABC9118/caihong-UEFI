package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

/**
 * PartitionGroups 纯函数测试（BC 批：分区页主体迁移；JVM 无 compose/android 依赖）。
 */
class PartitionGroupsTest {

    @Test
    fun groupRows_fixtureSeventeenRows_areCalibratedThreeGroups() {
        val groups = PartitionGroups.groupRows(PartitionFixture.PARTITIONS)
        assertEquals(
            listOf(
                HomeMath.PartitionTypeGroup.Esp,
                HomeMath.PartitionTypeGroup.Windows,
                HomeMath.PartitionTypeGroup.Android,
            ),
            groups.map { it.group },
        )
        // 真值校准后 1..12 是 Android/OEM 小分区，13/14 为 super/userdata。
        assertEquals(listOf(15), groups[0].rows.map { it.index })
        assertEquals(listOf(16, 17), groups[1].rows.map { it.index })
        // 分类内按名称首字母不区分大小写排序（组序仍为 ESP/Windows/Android）。
        assertEquals(
            listOf(
                "frp",
                "keystore",
                "metadata",
                "misc",
                "persist",
                "rawdump",
                "splash_odm",
                "ssd",
                "super",
                "userdata",
                "vbmeta_system_a",
                "vbmeta_system_b",
                "vbmeta_vendor_a",
                "vbmeta_vendor_b",
            ),
            groups[2].rows.map { it.name },
        )
        assertEquals(
            groups[2].rows.map { it.name }.sortedBy { it.lowercase() },
            groups[2].rows.map { it.name },
        )
    }

    @Test
    fun groupRows_byNameRows_keepAllRowsAndSortWithinEachGroup() {
        val rows = listOf(
            PartitionRow(1, "vendor_boot_a", 1L, "A000", "vendor_boot_a", null, idOverride = "vendor_boot_a"),
            PartitionRow(2, "esp", 1L, "", "esp", null, idOverride = "esp"),
            PartitionRow(3, "userdata", 1L, "A000", "userdata", null, idOverride = "userdata"),
            PartitionRow(4, "windows", 1L, "", "windows", null, idOverride = "windows"),
            PartitionRow(5, "boot_a", 1L, "A000", "boot_a", null, idOverride = "boot_a"),
            PartitionRow(6, "msr", 1L, "", "msr", null, idOverride = "msr"),
            PartitionRow(7, "super", 1L, "A000", "super", null, idOverride = "super"),
            PartitionRow(8, "system_a", 1L, "A000", "system_a", null, idOverride = "system_a"),
        )
        val groups = PartitionGroups.groupRows(rows)
        assertEquals(
            listOf(
                HomeMath.PartitionTypeGroup.Esp,
                HomeMath.PartitionTypeGroup.Windows,
                HomeMath.PartitionTypeGroup.Android,
            ),
            groups.map { it.group },
        )
        assertEquals(listOf("esp"), groups[0].rows.map { it.name })
        assertEquals(listOf("msr", "windows"), groups[1].rows.map { it.name })
        assertEquals(
            listOf("boot_a", "super", "system_a", "userdata", "vendor_boot_a"),
            groups[2].rows.map { it.name },
        )
        assertEquals(rows.size, groups.sumOf { it.rows.size })
        assertEquals(rows.size, groups.flatMap { it.rows }.map { it.id }.distinct().size)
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

    @Test
    fun byNameSegments_useRealBytesAndKeepUnknownVisible() {
        val rows = listOf(
            PartitionRow(1, "esp", PartitionMath.GiB, "EF00", "esp", null),
            PartitionRow(2, "windows", 150L * PartitionMath.GiB, "0700", "windows", null),
            PartitionRow(3, "userdata", 300L * PartitionMath.GiB, "A03A", "userdata", null),
            PartitionRow(4, "unknown", 0L, "", "unknown", null),
        )

        val segments = PartitionGroups.byNameSegments(rows)

        assertEquals(4, segments.size)
        assertEquals(0L, segments.first().startSector)
        assertEquals(PartitionMath.GiB - 1L, segments[0].endSector)
        assertEquals(PartitionMath.GiB, segments[1].startSector)
        assertEquals(151L * PartitionMath.GiB - 1L, segments[1].endSector)
        assertEquals(151L * PartitionMath.GiB, segments[2].startSector)
        assertEquals(451L * PartitionMath.GiB - 1L, segments[2].endSector)
        // 未知大小只占内部 1 单位，UI 仍用最小显示份额保底。
        assertEquals(451L * PartitionMath.GiB, segments[3].startSector)
        assertEquals(451L * PartitionMath.GiB, segments[3].endSector)
    }
}
