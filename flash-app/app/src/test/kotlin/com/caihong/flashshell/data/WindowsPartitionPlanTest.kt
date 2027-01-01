package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * Windows 四步向导分区分配（批4）：ESP / Windows 边界与 1 MiB 对齐的 LBA 计算。
 */
class WindowsPartitionPlanTest {

    private val gib = 1L shl 30
    private val mib = 1L shl 20

    @Test
    fun verify_accepts_typical_layout() {
        val v = WindowsPartitionPlan.verify(
            allocatableBytes = 120 * gib,
            espBytes = 512 * mib,
            windowsBytes = 100 * gib,
        )
        assertTrue(v is WindowsPartitionPlan.Verdict.Ok)
        val layout = (v as WindowsPartitionPlan.Verdict.Ok).layout
        assertEquals(120 * gib - 512 * mib - 100 * gib, layout.unallocatedBytes)
    }

    @Test
    fun verify_rejects_below_minimums() {
        assertTrue(WindowsPartitionPlan.verify(120 * gib, 200 * mib, 100 * gib) is WindowsPartitionPlan.Verdict.Rejected)
        assertTrue(WindowsPartitionPlan.verify(120 * gib, 512 * mib, 40 * gib) is WindowsPartitionPlan.Verdict.Rejected)
        assertTrue(WindowsPartitionPlan.verify(120 * gib, 2 * 1024 * mib, 100 * gib) is WindowsPartitionPlan.Verdict.Rejected)
        assertTrue(WindowsPartitionPlan.verify(120 * gib, 512 * mib, 121 * gib) is WindowsPartitionPlan.Verdict.Rejected)
    }

    @Test
    fun verify_rejects_when_allocatable_too_small() {
        val v = WindowsPartitionPlan.verify(50 * gib, 512 * mib, 80 * gib)
        assertTrue(v is WindowsPartitionPlan.Verdict.Rejected)
    }

    @Test
    fun spans_align_to_1mib_and_keep_remainder_unallocated() {
        val layout = WindowsPartitionPlan.Layout(
            allocatableBytes = 101 * gib,
            espBytes = 512 * mib,
            windowsBytes = 100 * gib,
        )
        val first = 1000L // 未对齐的起始 LBA
        val lastUsable = first + layout.allocatableBytes / 512L - 1
        val spans = WindowsPartitionPlan.spans(first, lastUsable, layout)
        assertNotNull(spans)
        spans!!
        assertEquals(2048L, spans.espFirstLba)
        assertEquals(spans.espFirstLba + 512 * mib / 512 - 1, spans.espLastLba)
        assertEquals(0L, spans.windowsFirstLba % 2048L)
        assertEquals(spans.windowsFirstLba + 100 * gib / 512 - 1, spans.windowsLastLba)
        assertTrue(spans.unallocatedBytes > 0L)
        assertTrue(spans.windowsLastLba <= lastUsable)
    }

    @Test
    fun spans_reject_when_alignment_overflows() {
        val layout = WindowsPartitionPlan.Layout(
            allocatableBytes = 900 * mib,
            espBytes = 850 * mib,
            windowsBytes = 50 * mib,
        )
        assertNull(WindowsPartitionPlan.spans(1L, 900 * mib / 512, layout))
    }
}
