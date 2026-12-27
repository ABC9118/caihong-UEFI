package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Test

class HomeMathTest {
    private fun row(index: Int, name: String, size: Long, code: String, byName: String? = null) =
        PartitionRow(index, name, size, code, byName, null)

    @Test
    fun typeGroup_esp_by_code_and_byName() {
        assertEquals(HomeMath.PartitionTypeGroup.Esp, HomeMath.typeGroup("esp", "esp", "EF00"))
        assertEquals(HomeMath.PartitionTypeGroup.Esp, HomeMath.typeGroup("sda15（未核）", "sda15", "EF00"))
    }

    @Test
    fun typeGroup_windows_family() {
        assertEquals(HomeMath.PartitionTypeGroup.Windows, HomeMath.typeGroup("windows", "windows", "0700"))
        assertEquals(HomeMath.PartitionTypeGroup.Windows, HomeMath.typeGroup("msr", "msr", "FFFF"))
        assertEquals(HomeMath.PartitionTypeGroup.Windows, HomeMath.typeGroup("x", "x", "0700"))
    }

    @Test
    fun typeGroup_android_family() {
        assertEquals(HomeMath.PartitionTypeGroup.Android, HomeMath.typeGroup("super", "super", "FFFF"))
        assertEquals(HomeMath.PartitionTypeGroup.Android, HomeMath.typeGroup("userdata", "userdata", "A03A"))
    }

    @Test
    fun typeGroup_unverified_oem_falls_to_Other() {
        assertEquals(HomeMath.PartitionTypeGroup.Other, HomeMath.typeGroup("oem01（名称未核）", "oem01", "—"))
    }

    @Test
    fun donutSegments_aggregates_four_groups() {
        val rows = listOf(
            row(14, "esp", 1 * PartitionMath.GiB, "EF00", "esp"),
            row(16, "msr", 16 * PartitionMath.MiB, "FFFF", "msr"),
            row(17, "windows", 100 * PartitionMath.GiB, "0700", "windows"),
            row(13, "super", 14 * PartitionMath.GiB, "FFFF", "super"),
            row(1, "oem01（名称未核）", 8 * PartitionMath.MiB, "—", null),
        )
        val segments = HomeMath.donutSegments(rows)
        assertEquals(4, segments.size)
        val byGroup = segments.associateBy { it.group }
        assertEquals(1 * PartitionMath.GiB, byGroup[HomeMath.PartitionTypeGroup.Esp]!!.bytes)
        assertEquals(100 * PartitionMath.GiB + 16 * PartitionMath.MiB, byGroup[HomeMath.PartitionTypeGroup.Windows]!!.bytes)
        assertEquals(14 * PartitionMath.GiB, byGroup[HomeMath.PartitionTypeGroup.Android]!!.bytes)
        assertEquals(8 * PartitionMath.MiB, byGroup[HomeMath.PartitionTypeGroup.Other]!!.bytes)
    }

    @Test
    fun alignLiveSizes_replaces_by_index_with_name_guard() {
        val fixture = listOf(row(1, "oem01", 8 * PartitionMath.MiB, "—"), row(14, "esp", 1 * PartitionMath.GiB, "EF00", "esp"))
        val live = listOf(
            LivePartitionSource.ProcRow("sda1", 16 * PartitionMath.MiB),
            LivePartitionSource.ProcRow("sda14", 2 * PartitionMath.GiB),
        )
        val aligned = HomeMath.alignLiveSizes(fixture, live)
        assertEquals(16 * PartitionMath.MiB, aligned[0].sizeBytes)
        assertEquals(2 * PartitionMath.GiB, aligned[1].sizeBytes)
    }

    @Test
    fun alignLiveSizes_empty_live_falls_back() {
        // 13 行宽松门已随轮 32 修复从 HomeMath 移除（通道判定归 LivePartitionSource
        // 单源）；本测试改为覆盖保留的 empty-live 回落守卫。
        val fixture = listOf(row(1, "oem01", 8 * PartitionMath.MiB, "—"))
        val aligned = HomeMath.alignLiveSizes(fixture, emptyList())
        assertEquals(8 * PartitionMath.MiB, aligned[0].sizeBytes)
    }

    @Test
    fun fraction_guards_zero_total() {
        assertEquals(0f, HomeMath.fraction(5, 0))
        assertEquals(1f, HomeMath.fraction(5, 5))
    }
}
