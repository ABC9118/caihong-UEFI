package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class PartitionByNameTest {
    private fun entries(): List<LivePartitionSource.ByNameEntry> = listOf(
        LivePartitionSource.ByNameEntry("sda", "sda", 472L * PartitionMath.GiB),
        LivePartitionSource.ByNameEntry("boot_a", "sde13", 96L * PartitionMath.MiB),
        LivePartitionSource.ByNameEntry("super", "sda13", 14L * PartitionMath.GiB),
        LivePartitionSource.ByNameEntry("userdata", "sda14", 300L * PartitionMath.GiB),
        LivePartitionSource.ByNameEntry("esp", "sda15", 1L * PartitionMath.GiB),
        LivePartitionSource.ByNameEntry("windows", "sda17", 150L * PartitionMath.GiB),
        LivePartitionSource.ByNameEntry("sdb", "sdb", 8L * PartitionMath.GiB),
    )

    @Test
    fun rows_keepAliasesAndDoNotMergeTargets() {
        val rows = PartitionByName.rows(entries())
        assertEquals(entries().map { it.alias }, rows.map { it.name })
        assertEquals(rows.size, rows.map { it.id }.distinct().size)
    }

    @Test
    fun partitionRows_dropWholeDiskNodesOnly() {
        val aliases = PartitionByName.partitionRows(entries()).map { it.name }
        assertEquals(
            listOf("boot_a", "super", "userdata", "esp", "windows"),
            aliases,
        )
        assertTrue(aliases.none { it == "sda" || it == "sdb" })
    }

    @Test
    fun physicalBytes_skipWholeDisksAndCountTargetsOnce() {
        val duplicated = entries() + LivePartitionSource.ByNameEntry(
            alias = "userdata_bak",
            target = "sda14",
            sizeBytes = 300L * PartitionMath.GiB,
        )
        val expected = (96L * PartitionMath.MiB) +
            (14L * PartitionMath.GiB) +
            (300L * PartitionMath.GiB) +
            (1L * PartitionMath.GiB) +
            (150L * PartitionMath.GiB)
        assertEquals(expected, PartitionByName.physicalBytes(duplicated))
    }

    @Test
    fun primaryDiskBytes_prefersWholeSdaNode() {
        assertEquals(472L * PartitionMath.GiB, PartitionByName.primaryDiskBytes(entries()))
        assertEquals(
            465L * PartitionMath.GiB + 96L * PartitionMath.MiB,
            PartitionByName.primaryDiskBytes(entries().filterNot { it.alias == "sda" }),
        )
    }
}
