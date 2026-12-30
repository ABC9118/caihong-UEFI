package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** 布局数学纯函数测试（BOOT-REPAIR §5.1：v1 即带 JVM 单元测试）。 */
class PartitionMathTest {
    // userdata 实测 321,745,088 KiB（/proc/partitions sda14）
    private val userdataBytes = 321745088L * 1024L

    @Test
    fun budget_ok() {
        val b = PartitionMath.budget(keepGb = 150, userdataBytes = userdataBytes)
        assertTrue(b.ok)
        assertEquals(150L * PartitionMath.GiB, b.keepBytes)
        assertEquals(PartitionMath.ESP_BYTES, b.espBytes)
        assertEquals(PartitionMath.MARGIN_BYTES, b.marginBytes)
        val expected = userdataBytes - 150L * PartitionMath.GiB - PartitionMath.ESP_BYTES - PartitionMath.MARGIN_BYTES
        assertEquals(expected, b.windowsBytes)
    }

    @Test
    fun budget_short() {
        val b = PartitionMath.budget(keepGb = 280, userdataBytes = userdataBytes)
        assertFalse(b.ok)
        // windows = 306.83 − 280 − 2(esp) − 2(margin) = 22.83 GiB < 64 GiB 下限
        assertTrue(b.windowsBytes < PartitionMath.WINDOWS_MIN_BYTES)
        assertEquals(PartitionMath.WINDOWS_MIN_BYTES - b.windowsBytes, b.shortageBytes)
    }

    @Test
    fun budget_boundary() {
        // keep = userdata − esp − margin − 64GiB 时恰好过线；+1 GB 即拒
        val keepGiB = (userdataBytes - PartitionMath.ESP_BYTES - PartitionMath.MARGIN_BYTES - PartitionMath.WINDOWS_MIN_BYTES) / PartitionMath.GiB
        assertTrue(PartitionMath.budget(keepGiB.toInt(), userdataBytes).ok)
        assertFalse(PartitionMath.budget(keepGiB.toInt() + 1, userdataBytes).ok)
    }

    @Test
    fun align_mib() {
        assertEquals(0L, PartitionMath.alignMiB(0L))
        assertEquals(PartitionMath.MiB, PartitionMath.alignMiB(1L))
        assertEquals(PartitionMath.MiB, PartitionMath.alignMiB(PartitionMath.MiB))
        assertEquals(2 * PartitionMath.MiB, PartitionMath.alignMiB(PartitionMath.MiB + 1))
    }

    @Test
    fun format_gib() {
        assertEquals("0.0 GiB", PartitionMath.formatGiB(0L))
        assertEquals("1.0 GiB", PartitionMath.formatGiB(PartitionMath.GiB))
        assertEquals("—", PartitionMath.formatGiB(-1L))
    }

    @Test
    fun format_partition_size_uses_512mb_boundary() {
        assertEquals("0 MB", PartitionMath.formatPartitionSize(0L))
        assertEquals("1 MB", PartitionMath.formatPartitionSize(1L))
        assertEquals("16 MB", PartitionMath.formatPartitionSize(16L * PartitionMath.MiB))
        assertEquals("512 MB", PartitionMath.formatPartitionSize(512L * PartitionMath.MiB))
        assertEquals(
            "0.50 GB",
            PartitionMath.formatPartitionSize(512L * PartitionMath.MiB + 1L),
        )
        assertEquals("1.00 GB", PartitionMath.formatPartitionSize(PartitionMath.GiB))
        assertEquals("14.00 GB", PartitionMath.formatPartitionSize(14L * PartitionMath.GiB))
    }
}
