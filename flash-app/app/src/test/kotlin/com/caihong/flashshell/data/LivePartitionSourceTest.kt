package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** 分区 live 二级通道（/sys/block/sda）解析纯函数测试 + 分区名形态守卫。 */
class LivePartitionSourceTest {
    @Test
    fun sda_name_regex_requires_disk_letter() {
        val re = LivePartitionSource.SDA_NAME_RE
        assertTrue(re.matches("sda1"))
        assertTrue(re.matches("sda17"))
        assertFalse(re.matches("sda")) // 盘行（不含分区号）
        assertFalse(re.matches("sd1")) // 缺盘字母位=旧 regex 形态（CI 轮 2 实证零匹配根因）
        assertFalse(re.matches("dm-0"))
        assertFalse(re.matches("loop0"))
    }
    @Test
    fun parse_sysfs_maps_sectors_x_512() {
        val rows = LivePartitionSource.parseSysfsSda(
            listOf("sda1", "sda17"),
            { n -> if (n == "sda1") "2048" else "39059455" },
        )
        assertEquals(2, rows.size)
        assertEquals("sda1", rows[0].name)
        assertEquals(2048L * 512L, rows[0].sizeBytes)
        assertEquals("sda17", rows[1].name)
        assertEquals(39059455L * 512L, rows[1].sizeBytes)
    }

    @Test
    fun parse_sysfs_filters_non_sda_children() {
        val rows = LivePartitionSource.parseSysfsSda(listOf("sda", "sda1", "dm-0", "loop0")) { "100" }
        assertEquals(listOf("sda1"), rows.map { it.name })
    }

    @Test
    fun parse_sysfs_skips_unreadable_size() {
        val rows = LivePartitionSource.parseSysfsSda(listOf("sda1", "sda2")) { n ->
            if (n == "sda1") "abc" else null
        }
        assertEquals(emptyList<LivePartitionSource.ProcRow>(), rows)
    }

    @Test
    fun parse_proc_partitions_keeps_sda_rows_and_maps_blocks_to_bytes() {
        val sample = """
            major minor  #blocks  name
             259        0  974325504 sda
             259        1      16384 sda1
             259       17 3905945600 sda17
             253        0    1048576 dm-0
        """.trimIndent()
        val rows = LivePartitionSource.parseSdaPartitions(sample)
        assertEquals(listOf("sda1", "sda17"), rows.map { it.name })
        assertEquals(16384L * 1024L, rows[0].sizeBytes)
        assertEquals(3905945600L * 1024L, rows[1].sizeBytes)
    }

    @Test
    fun parse_proc_partitions_skips_malformed_lines() {
        val rows = LivePartitionSource.parseProcPartitions(
            "major minor #blocks name\n259 1 nope sda1\n259 2 1024 sda2\n",
        )
        assertEquals(listOf("sda2"), rows.map { it.name })
    }
}
