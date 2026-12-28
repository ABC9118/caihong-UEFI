package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class PartitionCatalogTest {
    @Test
    fun ab_slot_names_shareSemanticDescription() {
        val a = PartitionCatalog.meaning("boot_a", listOf("boot_a"), "FFFF")
        val b = PartitionCatalog.meaning("boot_b", listOf("boot_b"), "FFFF")
        assertEquals(PartitionKind.Boot, a.kind)
        assertEquals("Android 启动分区", a.typeLabel)
        assertEquals(a.description, b.description)
    }

    @Test
    fun platformPartitionTypes_areDistinguished() {
        assertEquals(
            PartitionKind.Windows,
            PartitionCatalog.meaning("esp", listOf("esp"), "EF00").kind,
        )
        assertEquals(
            PartitionKind.Userdata,
            PartitionCatalog.meaning("userdata", listOf("userdata"), "A03A").kind,
        )
        assertEquals(
            PartitionKind.Bootloader,
            PartitionCatalog.meaning("abl_a", listOf("abl_a"), "FFFF").kind,
        )
        assertEquals(
            PartitionKind.Reserved,
            PartitionCatalog.meaning("last_parti", listOf("last_parti"), "FFFF").kind,
        )
    }

    @Test
    fun unknownName_isNotGuessedButStillGetsCodeFallback() {
        val unknown = PartitionCatalog.meaning("vendor_blob_x", emptyList(), "FFFF")
        assertEquals(PartitionKind.Other, unknown.kind)
        assertEquals("OEM / 未映射 GPT 类型", unknown.typeLabel)
        assertNotEquals("", unknown.description)
        assertTrue(unknown.description.contains("未收录"))
    }

    @Test
    fun rowIdentity_isUniqueAcrossDisks() {
        val a = PartitionRow(13, "boot_a", 1, "FFFF", "boot_a", null, disk = "sde")
        val b = PartitionRow(13, "boot_a", 1, "FFFF", "boot_a", null, disk = "sdf")
        assertNotEquals(a.id, b.id)
        assertEquals("sde13", a.id)
        assertEquals("sdf13", b.id)
    }
}
