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
        assertTrue(result[0] >= 0.03f)
    }

    @Test
    fun emptyAndZeroInputsRemainSafe() {
        assertTrue(HomeBandMath.displayFractions(emptyList()).isEmpty())
        assertEquals(listOf(0.25f, 0.25f, 0.25f, 0.25f), HomeBandMath.displayFractions(listOf(0L, 0L, 0L, 0L)))
    }
}
