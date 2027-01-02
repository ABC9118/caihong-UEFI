package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Test

/** 分区表解析 + 推荐布局（app 分区管理 / 一键布局用）。 */
class GptTableParserTest {

    private val sample = """
        Disk /dev/block/sda: 123786240 sectors, 472.2 GiB
        Sector size (logical/physical): 4096/4096 bytes
        First usable sector is 6, last usable sector is 123786234
        Number  Start (sector)    End (sector)  Size       Code  Name
           14         3769068        84205339   306.8 GiB   A03A  userdata
           15        84205568        84640767   1.7 GiB     EF00  esp
           16        84640768        84644863   16.0 MiB    0C01  msr
           17        84644864       108057594   89.3 GiB    0700  windows
    """.trimIndent()

    @Test fun parses_lines_and_disk() {
        assertEquals("/dev/block/sda", GptTableParser.diskPath(sample))
        assertEquals(123786234L, GptTableParser.lastUsable(sample))
        val lines = GptTableParser.lines(sample)
        assertEquals(4, lines.size)
        assertEquals("windows", lines.last().name)
        assertEquals("0700", lines.last().code)
    }

    @Test fun finds_by_name_and_device_node() {
        assertEquals(17, GptTableParser.findByName(sample, "windows")!!.index)
        assertEquals("/dev/block/sda17", GptTableParser.deviceNode("/dev/block/sda", 17))
        assertEquals("/dev/block/mmcblk0p17", GptTableParser.deviceNode("/dev/block/mmcblk0", 17))
    }

    @Test fun free_gap_after_userdata() {
        val gap = GptTableParser.freeGapAfter(sample)
        assertNotNull(gap)
        assertEquals(84205340L, gap!!.first)
        assertEquals(84205567L, gap.last)
    }

    @Test fun recommended_layout_spans() {
        val span = GptTableParser.recommended(84205340L, 123786234L)
        assertNotNull(span)
        assertEquals(435200L, span!!.esp.last - span.esp.first + 1)
        assertEquals(4096L, span.msr.last - span.msr.first + 1)
        assertEquals(15728640L, span.free!!.last - span.free.first + 1)
        assertTrue(span.windows.first > span.msr.last)
    }

    private fun assertTrue(v: Boolean) = org.junit.Assert.assertTrue(v)

    @Test fun rejects_when_no_room() {
        assertNull(GptTableParser.recommended(123786234L - 1000, 123786234L))
    }
}
