package com.caihong.flashshell.ui.partition

import com.caihong.flashshell.data.LivePartitionSource
import org.junit.Assert.assertEquals
import org.junit.Test

class PartitionReadingsTest {
    @Test
    fun byNameRows_keepsAll144AliasesAsSelectableRows() {
        val entries = (1..144).map { index ->
            val disk = 'a' + ((index - 1) / 24)
            LivePartitionSource.ByNameEntry(
                alias = "node_$index",
                target = "sd$disk$index",
                sizeBytes = index.toLong() * 4096L,
            )
        }

        val rows = byNameRows(entries)

        assertEquals(144, rows.size)
        assertEquals(144, rows.map { it.id }.distinct().size)
        assertEquals(entries.map { it.alias }, rows.map { it.name })
        assertEquals(entries.map { it.sizeBytes }, rows.map { it.sizeBytes })
    }
}
