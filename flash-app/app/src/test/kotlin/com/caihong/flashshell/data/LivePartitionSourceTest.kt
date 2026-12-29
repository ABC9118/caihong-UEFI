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

    @Test
    fun physical_disk_regex_excludes_partition_nodes() {
        val re = LivePartitionSource.PHYSICAL_DISK_NAME_RE
        assertTrue(re.matches("sda"))
        assertTrue(re.matches("sdf"))
        assertTrue(re.matches("mmcblk0"))
        assertFalse(re.matches("sde13"))
        assertFalse(re.matches("dm-0"))
    }

    @Test
    fun byName_listing_maps_every_alias_to_canonical_partition() {
        val sample = """
            lrwxrwxrwx 1 root root 15 1970-01-06 10:20 abl_a -> /dev/block/sde10
            lrwxrwxrwx 1 root root 15 1970-01-06 10:20 boot_a -> /dev/block/sde13
            lrwxrwxrwx 1 root root 15 1970-01-06 10:20 sde -> /dev/block/sde
        """.trimIndent()
        val map = LivePartitionSource.parseByNameListing(sample)
        assertEquals(listOf("abl_a"), map["sde10"])
        assertEquals(listOf("boot_a"), map["sde13"])
        // 全盘节点也是 by-name 目录项；分区页必须逐条显示，不能把它过滤掉。
        assertEquals(listOf("sde"), map["sde"])
    }

    @Test
    fun byName_parser_keepsEveryAliasWithoutCollapsingTargets() {
        val sample = """
            lrwxrwxrwx 1 root root 15 1970-01-06 10:20 slot_a -> /dev/block/sde13
            lrwxrwxrwx 1 root root 15 1970-01-06 10:20 slot_b -> ../../sde13
            lrwxrwxrwx 1 root root 15 1970-01-06 10:20 super -> /dev/block/sda13
        """.trimIndent()
        val entries = LivePartitionSource.parseByNameEntries(sample)
        assertEquals(3, entries.size)
        assertEquals(listOf("slot_a", "slot_b"), entries.filter { it.target == "sde13" }.map { it.alias })
    }

    @Test
    fun byName_parser_returns_all_144_directory_entries() {
        val sample = (1..144).joinToString("\n") { index ->
            val disk = 'a' + ((index - 1) / 24)
            val number = ((index - 1) % 24) + 1
            "lrwxrwxrwx 1 root root 15 1970-01-06 10:20 node_$index -> /dev/block/sd$disk$number"
        }
        val entries = LivePartitionSource.parseByNameEntries(sample)
        assertEquals(144, entries.size)
        assertEquals(144, entries.map { it.alias }.distinct().size)
    }

    @Test
    fun sgdisk_parser_reads_all_geometry_fields_and_exact_bytes() {
        val sample = """
            Disk /dev/block/sde: 1013760 sectors, 3.9 GiB
            Sector size (logical/physical): 4096/4096 bytes
            Partition table holds up to 96 entries
            Main partition table begins at sector 2 and ends at sector 4
            First usable sector is 6, last usable sector is 1013754
            Total free space is 0 sectors (0 bytes)

            Number  Start (sector)    End (sector)  Size       Code  Name
               1               6            1285   5.0 MiB    FFFF  uefi_a
              13          121734          170885   192.0 MiB  FFFF  boot_a
        """.trimIndent()
        val table = LivePartitionSource.parseSgdiskPrint(sample)
        assertTrue(table != null)
        table!!
        assertEquals("sde", table.diskName)
        assertEquals(1013760L, table.totalSectors)
        assertEquals(4096L, table.sectorBytes)
        assertEquals(6L, table.firstUsableSector)
        assertEquals(1013754L, table.lastUsableSector)
        assertEquals(2, table.entries.size)
        assertEquals("boot_a", table.entries[1].name)
        assertEquals("FFFF", table.entries[1].code)
        assertEquals(49152L * 4096L, table.bytesOf(table.entries[1]))
    }

    @Test
    fun parse_block_sizes_reads_root_batch_output() {
        val sizes = LivePartitionSource.parseBlockSizes(
            """
            sda	507510784000
            sda17	161061273600
            bad/target	123
            sda18	not-a-number
            sda19	0
            """.trimIndent(),
        )
        assertEquals(
            mapOf(
                "sda" to 507510784000L,
                "sda17" to 161061273600L,
            ),
            sizes,
        )
    }

    @Test
    fun build_snapshot_joins_sizes_gpt_type_geometry_and_ntfs() {
        val table = LivePartitionSource.parseSgdiskPrint(
            """
            Disk /dev/block/sda: 100000 sectors, 390.6 GiB
            Sector size (logical/physical): 4096/4096 bytes
            First usable sector is 6, last usable sector is 99994
            Total free space is 0 sectors (0 bytes)

            Number  Start (sector)    End (sector)  Size       Code  Name
              17            2048           99999   374.9 GiB  0700  windows
            """.trimIndent(),
            "sda",
        )!!
        val base = listOf(
            LivePartitionSource.ByNameEntry("windows", "sda17", 0L),
            LivePartitionSource.ByNameEntry("esp", "sda15", 0L),
        )
        val snapshot = LivePartitionSource.buildPartitionSnapshot(
            base = base,
            sizesByTarget = mapOf(
                "sda17" to 150L * PartitionMath.GiB,
                "sda15" to PartitionMath.GiB,
            ),
            tables = listOf(table),
            ntfsTargets = setOf("sda17"),
        )
        val windows = snapshot.entries.first { it.alias == "windows" }
        assertEquals(150L * PartitionMath.GiB, windows.sizeBytes)
        assertEquals("0700", windows.typeCode)
        assertEquals(2048L, windows.gptStartSector)
        assertEquals(99999L, windows.gptEndSector)
        assertEquals(4096L, windows.sectorBytes)
        assertEquals("NTFS", windows.filesystem)
    }
}
