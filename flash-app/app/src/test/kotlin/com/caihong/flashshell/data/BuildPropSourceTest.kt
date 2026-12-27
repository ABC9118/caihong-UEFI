package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Test

/** build.prop 解析纯函数测试（读数口径通道：ro.build.display.id / ro.vendor.product.oem）。 */
class BuildPropSourceTest {
    private val sample = """
        # comment line
        ro.build.display.id=caihong-user 17 API36

        ro.vendor.product.oem=OP5D77L1
        ro.build.display.id=duplicate-wins
    """.trimIndent()

    @Test
    fun parse_skips_comments_and_blanks() {
        assertEquals(2, BuildPropSource.parse(sample).size)
    }

    @Test
    fun parse_last_value_wins() {
        assertEquals("duplicate-wins", BuildPropSource.parse(sample)["ro.build.display.id"])
        assertEquals("OP5D77L1", BuildPropSource.parse(sample)["ro.vendor.product.oem"])
    }

    @Test
    fun parse_trims_and_ignores_malformed() {
        val m = BuildPropSource.parse("  ro.x = y  \nnoequal\n=z\nkey=\n")
        assertEquals("y", m["ro.x"])
        assertFalse(m.containsKey("noequal")) // 无 '='
        assertFalse(m.containsKey(""))        // 空 key
        assertEquals("", m["key"])          // 空值允许
    }
}
