package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Test

class HomeMathTest {
    private fun row(index: Int, name: String, size: Long, code: String, byName: String? = null) =
        PartitionRow(index, name, size, code, byName, null)

    @Test
    fun typeGroup esp by code and byName() {
        assertEquals(HomeMath.PartitionTypeGroup.Esp, HomeMath.typeGroup("esp", "esp", "EF00"))
        assertEquals(HomeMath.PartitionTypeGroup.Esp, HomeMath.typeGroup("sda15（未核）", "sda15", "EF00"))
    }

    @Test
    fun typeGroup windows family() {
        assertEquals(HomeMath.PartitionTypeGroup.Windows, HomeMath.typeGroup("windows", "windows", "0700"))
        assertEquals(HomeMath.PartitionTypeGroup.Windows, HomeMath.typeGroup("msr", "msr", "FFFF"))
        assertEquals(HomeMath.PartitionTypeGroup.Windows, HomeMath.typeGroup("x", "x", "0700"))
    }

    @Test
    fun typeGroup android family() {
        assertEquals(HomeMath.PartitionTypeGroup.Android, HomeMath.typeGroup("super", "super", "FFFF"))
        assertEquals(HomeMath.PartitionTypeGroup.Android, HomeMath.typeGroup("userdata", "userdata", "A03A"))
    }

    @Test
    fun typeGroup unverified oem falls to Other() {
        assertEquals(HomeMath.PartitionTypeGroup.Other, HomeMath.typeGroup("oem01（名称未核）", "oem01", "—"))
    }

    @Test
    fun donutSegments aggregates four groups() {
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
        assertEquals(116 * PartitionMath.GiB, byGroup[HomeMath.PartitionTypeGroup.Windows]!!.bytes)
        assertEquals(14 * PartitionMath.GiB, byGroup[HomeMath.PartitionTypeGroup.Android]!!.bytes)
        assertEquals(8 * PartitionMath.MiB, byGroup[HomeMath.PartitionTypeGroup.Other]!!.bytes)
    }

    @Test
    fun alignLiveSizes replaces by index with name guard() {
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
    fun alignLiveSizes falls back under 13 rows() {
        val fixture = listOf(row(1, "oem01", 8 * PartitionMath.MiB, "—"))
        val live = listOf(LivePartitionSource.ProcRow("sda1", 16 * PartitionMath.MiB))
        val aligned = HomeMath.alignLiveSizes(fixture, live)
        assertEquals(8 * PartitionMath.MiB, aligned[0].sizeBytes)
    }

    @Test
    fun fraction guards zero total() {
        assertEquals(0f, HomeMath.fraction(5, 0))
        assertEquals(1f, HomeMath.fraction(5, 5))
    }
}
