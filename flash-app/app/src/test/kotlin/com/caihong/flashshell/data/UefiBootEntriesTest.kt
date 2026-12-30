package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

/** UEFI 启动项解析守卫（批 5）：属性头跳过、u16 LE 启动序、UTF-16LE ASCII 名。 */
class UefiBootEntriesTest {
    private fun utf16AsciiName(name: String): String =
        name.map { "$it\u0000" }.joinToString("")

    @Test
    fun parse_no_efivars_marker_returns_null() {
        assertNull(UefiBootEntries.parse("NOEFIVARS\n"))
        assertNull(UefiBootEntries.parse("   "))
    }

    @Test
    fun parse_order_and_entries() {
        val output = "===BootOrder\n" +
            "\u0007\u0000\u0000\u0000\u0001\u0000\u0002\u0000\n" +
            "===Boot0001\n" +
            "\u0007\u0000\u0000\u0000" + utf16AsciiName("Windows Boot Manager") + "\n" +
            "===Boot0002\n" +
            "\u0007\u0000\u0000\u0000" + utf16AsciiName("Linux Boot Manager") + "\n"
        val snapshot = UefiBootEntries.parse(output)
        assertEquals(listOf(1, 2), snapshot?.order)
        assertEquals(2, snapshot?.entries?.size)
        assertEquals(
            "Windows Boot Manager",
            snapshot?.entries?.firstOrNull { it.label == "Boot0001" }?.name,
        )
    }

    @Test
    fun parse_without_boot_order_yields_entries_only() {
        val output = "===Boot0001\n\u0007\u0000\u0000\u0000" + utf16AsciiName("Android") + "\n"
        val snapshot = UefiBootEntries.parse(output)
        assertEquals(emptyList<Int>(), snapshot?.order)
        assertEquals(listOf("Android"), snapshot?.entries?.map { it.name })
    }

    @Test
    fun parse_malformed_order_keeps_entries() {
        // BootOrder 数据段奇长 = 乱码 → 空序，条目不受影响。
        val output = "===BootOrder\n\u0007\u0000\u0000\u0000\u0001\u0000\u0002\n" +
            "===Boot0001\n\u0007\u0000\u0000\u0000" + utf16AsciiName("X") + "\n"
        val snapshot = UefiBootEntries.parse(output)
        assertEquals(emptyList<Int>(), snapshot?.order)
        assertEquals(1, snapshot?.entries?.size)
    }

    @Test
    fun parse_efivars_without_boot_variables_yields_empty_snapshot() {
        val snapshot = UefiBootEntries.parse("===SomethingElse\njunk\n")
        assertEquals(UefiBootEntries.Snapshot(emptyList(), emptyList()), snapshot)
    }
}
