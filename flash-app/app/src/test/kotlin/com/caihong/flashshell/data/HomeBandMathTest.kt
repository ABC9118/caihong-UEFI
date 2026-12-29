package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class HomeBandMathTest {
    @Test
    fun tinyPartitionsKeepVisibleShareWithoutChangingCount() {
        val result = HomeBandMath.displayFractions(listOf(1L, 14L, 307L, 150L))

        assertEquals(4, result.size)
        assertEquals(1f, result.sum(), 0.0001f)
        assertTrue(result[0] >= 0.003f)
        assertTrue(result[2] > result[0] * 30f)
    }

    @Test
    fun emptyAndZeroInputsRemainSafe() {
        assertTrue(HomeBandMath.displayFractions(emptyList()).isEmpty())
        assertEquals(listOf(0.25f, 0.25f, 0.25f, 0.25f), HomeBandMath.displayFractions(listOf(0L, 0L, 0L, 0L)))
    }

    @Test
    fun dense_by_name_band_keeps_unknown_segments_visible() {
        val weights = buildList {
            repeat(140) { add(0L) }
            add(14L * PartitionMath.GiB)
            add(300L * PartitionMath.GiB)
            add(150L * PartitionMath.GiB)
        }
        val result = HomeBandMath.displayFractions(weights)

        assertEquals(143, result.size)
        assertEquals(1f, result.sum(), 0.001f)
        assertTrue(result.first() >= 0.0025f)
        assertTrue(result[141] > result[0] * 80f)
    }
}
