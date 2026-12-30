package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class FileBrowserModelsTest {

    @Test
    fun candidateAliases_selects_esp_windows_and_future_linux_names() {
        val aliases = listOf(
            "esp",
            "windows",
            "linux_root",
            "ext4_data",
            "userdata",
            "boot_a",
        )

        assertEquals(
            listOf("esp", "windows", "linux_root", "ext4_data"),
            FileBrowserMath.candidateAliases(aliases),
        )
    }

    @Test
    fun parseVolumeDiscovery_reads_alias_size_and_filesystem() {
        val volumes = FileBrowserMath.parseVolumeDiscovery(
            """
            esp|sda15|1073741824|vfat
            windows|sda17|160694272000|ntfs
            linux|sda20|2147483648|ext4
            bad|sda21|0|
            """.trimIndent(),
        )

        assertEquals(listOf("esp", "windows", "linux", "bad"), volumes.map { it.alias })
        assertEquals(160694272000L, volumes[1].sizeBytes)
        assertEquals("ntfs", volumes[1].fsType)
        assertEquals(MountableVolumeKind.Windows, volumes[1].kind)
        assertEquals(MountableVolumeKind.Linux, volumes[2].kind)
    }

    @Test
    fun parseDfBytes_reads_used_total_from_mounted_row() {
        val usage = FileBrowserMath.parseDfBytes(
            """
            Filesystem 1K-blocks Used Available Use% Mounted on
            /dev/block/loop0 1048576 524288 524288 50% /data/local/tmp/caihong-mounts/esp
            """.trimIndent(),
            "/data/local/tmp/caihong-mounts/esp",
        )
        // -k 列为 KiB，产出换算字节。
        assertEquals(VolumeUsage(524288L * 1024L, 1048576L * 1024L), usage)
    }

    @Test
    fun parseDfBytes_rejects_missing_row_zero_and_out_of_range() {
        val mount = "/data/local/tmp/caihong-mounts/windows"
        assertNull(
            FileBrowserMath.parseDfBytes(
                "Filesystem 1K-blocks Used Available Use% Mounted on",
                mount,
            ),
        )
        assertNull(
            FileBrowserMath.parseDfBytes(
                "/dev/block/sda1 0 5 3 100% $mount",
                mount,
            ),
        )
        assertNull(
            FileBrowserMath.parseDfBytes(
                "/dev/block/sda1 100 200 50 200% $mount",
                mount,
            ),
        )
    }

    @Test
    fun parseDirectoryListing_sorts_directories_first_and_classifies_files() {
        val entries = FileBrowserMath.parseDirectoryListing(
            """
            f|2048|10|/storage/emulated/0/photo.PNG
            d|4096|11|/storage/emulated/0/Download
            f|16|12|/storage/emulated/0/notes.txt
            """.trimIndent(),
        )

        assertEquals(listOf("Download", "notes.txt", "photo.PNG"), entries.map { it.name })
        assertTrue(entries[0].isDirectory)
        assertEquals(FileEntryKind.Image, entries[2].kind)
        assertEquals(FileEntryKind.Document, entries[1].kind)
    }

    @Test
    fun path_helpers_reject_escape_and_normalize_dot_segments() {
        assertEquals(
            "/storage/emulated/0/Download",
            FileBrowserMath.normalizeAbsolutePath(
                "/storage/emulated/0/Download/../Download",
            ),
        )
        assertEquals(
            "/storage/emulated/0",
            FileBrowserMath.parentPath("/storage/emulated/0/Download"),
        )
        assertNull(FileBrowserMath.childPath("/storage/emulated/0", "../outside"))
        assertFalse(FileBrowserMath.isValidName("a/b"))
        assertTrue(FileBrowserMath.isValidName("a file.txt"))
    }

    @Test
    fun format_file_size_uses_readable_binary_units() {
        assertEquals("0 B", FileBrowserMath.formatFileSize(0))
        assertEquals("1.0 KB", FileBrowserMath.formatFileSize(1024))
        assertEquals("1.0 MB", FileBrowserMath.formatFileSize(1024L * 1024L))
        assertEquals("1.00 GB", FileBrowserMath.formatFileSize(1024L * 1024L * 1024L))
    }
}
