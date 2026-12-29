package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class PartitionBackupNamingTest {

    @Test
    fun mime_and_relative_path_do_not_let_provider_guess_image_suffix() {
        assertEquals("application/octet-stream", PartitionBackupNaming.MIME)
        assertEquals("Download/CaihongBackup/", PartitionBackupNaming.RELATIVE_PATH)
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

    @Test
    fun uniqueDisplayName_keeps_img_suffix_on_collision() {
        assertEquals(
            "boot_a.img",
            PartitionBackupNaming.uniqueDisplayName("boot_a", emptySet()),
        )
        assertEquals(
            "boot_a (1).img",
            PartitionBackupNaming.uniqueDisplayName(
                "boot_a",
                setOf("boot_a.img"),
            ),
        )
        assertEquals(
            "boot_a (2).img",
            PartitionBackupNaming.uniqueDisplayName(
                "boot_a",
                setOf("BOOT_A.IMG", "boot_a (1).img"),
            ),
        )
    }

    @Test
    fun backupSizeAccepted_rejects_zero_and_mismatch() {
        assertTrue(PartitionBackupNaming.backupSizeAccepted(-1L, 512L))
        assertTrue(PartitionBackupNaming.backupSizeAccepted(1024L, 0L))
        assertTrue(PartitionBackupNaming.backupSizeAccepted(1024L, 1024L))
        assertFalse(PartitionBackupNaming.backupSizeAccepted(0L, 512L))
        assertFalse(PartitionBackupNaming.backupSizeAccepted(1023L, 1024L))
    }
}
