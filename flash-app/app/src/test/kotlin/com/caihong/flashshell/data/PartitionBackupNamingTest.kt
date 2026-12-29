package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class PartitionBackupNamingTest {

    @Test
    fun mime_isRawDiskImageWhichMapsToImg() {
        assertEquals("application/x-raw-disk-image", PartitionBackupNaming.MIME)
    }

    @Test
    fun suggestedName_alwaysEndsWithImg() {
        assertEquals("boot_a.img", PartitionBackupNaming.suggestedName("boot_a"))
        assertEquals("userdata.img", PartitionBackupNaming.desiredName("userdata"))
    }

    @Test
    fun needsRename_detectsImageBinAndDoubleExtension() {
        assertFalse(PartitionBackupNaming.needsRename("boot_a.img", "boot_a"))
        assertFalse(PartitionBackupNaming.needsRename("boot_a.IMG", "boot_a"))
        assertTrue(PartitionBackupNaming.needsRename("boot_a.image", "boot_a"))
        assertTrue(PartitionBackupNaming.needsRename("boot_a.bin", "boot_a"))
        assertTrue(PartitionBackupNaming.needsRename("boot_a.img.bin", "boot_a"))
        assertTrue(PartitionBackupNaming.needsRename("boot_a", "boot_a"))
        assertTrue(PartitionBackupNaming.needsRename(null, "boot_a"))
    }

    @Test
    fun hasImgSuffix_onlyAcceptsImg() {
        assertTrue(PartitionBackupNaming.hasImgSuffix("boot_a.img"))
        assertTrue(PartitionBackupNaming.hasImgSuffix("boot_a (1).IMG"))
        assertFalse(PartitionBackupNaming.hasImgSuffix("boot_a.image"))
        assertFalse(PartitionBackupNaming.hasImgSuffix("boot_a.bin"))
        assertFalse(PartitionBackupNaming.hasImgSuffix("boot_a.img.bin"))
    }
}
