package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class HomeMathTest {
    private fun row(index: Int, name: String, size: Long, code: String, byName: String? = null) =
        PartitionRow(index, name, size, code, byName, null)

    @Test
    fun typeGroup_esp_by_code_and_byName() {
        assertEquals(HomeMath.PartitionTypeGroup.Esp, HomeMath.typeGroup("esp", "esp", "EF00"))
        assertEquals(HomeMath.PartitionTypeGroup.Esp, HomeMath.typeGroup("sda15（未核）", "sda15", "EF00"))
    }

    @Test
    fun typeGroup_windows_family() {
        assertEquals(HomeMath.PartitionTypeGroup.Windows, HomeMath.typeGroup("windows", "windows", "0700"))
        assertEquals(HomeMath.PartitionTypeGroup.Windows, HomeMath.typeGroup("msr", "msr", "FFFF"))
        assertEquals(HomeMath.PartitionTypeGroup.Windows, HomeMath.typeGroup("x", "x", "0700"))
        assertEquals(HomeMath.PartitionTypeGroup.Windows, HomeMath.typeGroup("x", "x", "0C01"))
        assertEquals(HomeMath.PartitionTypeGroup.Windows, HomeMath.typeGroup("x", "x", "2700"))
    }

    @Test
    fun knownFirmwareName_winsOverLegacy0700CodeMismatch() {
        // 真机 sde41 是 modem_b，但 GPT code 被厂商标成 0700；不能误判成 Windows。
        assertEquals(
            HomeMath.PartitionTypeGroup.Android,
            HomeMath.typeGroup("modem_b", "modem_b", "0700"),
        )
        assertEquals(
            PartRole.AndroidSmall,
            HomeMath.partRole("modem_b", "modem_b", "0700"),
        )
    }

    @Test
    fun typeGroup_android_family() {
        assertEquals(HomeMath.PartitionTypeGroup.Android, HomeMath.typeGroup("super", "super", "FFFF"))
        assertEquals(HomeMath.PartitionTypeGroup.Android, HomeMath.typeGroup("userdata", "userdata", "A03A"))
    }

    @Test
    fun typeGroup_unverified_oem_falls_to_Other() {
        assertEquals(HomeMath.PartitionTypeGroup.Other, HomeMath.typeGroup("oem01（名称未核）", "oem01", "—"))
    }

    @Test
    fun donutSegments_aggregates_four_groups() {
        val rows = listOf(
            row(14, "esp", 1 * PartitionMath.GiB, "EF00", "esp"),
            row(16, "msr", 16 * PartitionMath.MiB, "FFFF", "msr"),
            row(17, "windows", 100 * PartitionMath.GiB, "0700", "windows"),
            row(13, "super", 14 * PartitionMath.GiB, "FFFF", "super"),
            row(1, "oem01（名称未核）", 8 * PartitionMath.MiB, "—", null),
        )
        val segments = HomeMath.donutSegments(rows)
        assertEquals(4, segments.size)
        val byGroup = segments.associateBy { it.group }
        assertEquals(1 * PartitionMath.GiB, byGroup[HomeMath.PartitionTypeGroup.Esp]!!.bytes)
        assertEquals(100 * PartitionMath.GiB + 16 * PartitionMath.MiB, byGroup[HomeMath.PartitionTypeGroup.Windows]!!.bytes)
        assertEquals(14 * PartitionMath.GiB, byGroup[HomeMath.PartitionTypeGroup.Android]!!.bytes)
        assertEquals(8 * PartitionMath.MiB, byGroup[HomeMath.PartitionTypeGroup.Other]!!.bytes)
    }

    @Test
    fun alignLiveSizes_replaces_by_index_with_name_guard() {
        val fixture = listOf(row(1, "oem01", 8 * PartitionMath.MiB, "—"), row(14, "esp", 1 * PartitionMath.GiB, "EF00", "esp"))
        val live = listOf(
            LivePartitionSource.ProcRow("sda1", 16 * PartitionMath.MiB),
            LivePartitionSource.ProcRow("sda14", 2 * PartitionMath.GiB),
        )
        val aligned = HomeMath.alignLiveSizes(fixture, live)
        assertEquals(16 * PartitionMath.MiB, aligned[0].sizeBytes)
        assertEquals(2 * PartitionMath.GiB, aligned[1].sizeBytes)
    }

    @Test
    fun alignLiveSizes_empty_live_falls_back() {
        // 13 行宽松门已随轮 32 修复从 HomeMath 移除（通道判定归 LivePartitionSource
        // 单源）；本测试改为覆盖保留的 empty-live 回落守卫。
        val fixture = listOf(row(1, "oem01", 8 * PartitionMath.MiB, "—"))
        val aligned = HomeMath.alignLiveSizes(fixture, emptyList())
        assertEquals(8 * PartitionMath.MiB, aligned[0].sizeBytes)
    }

    @Test
    fun fraction_guards_zero_total() {
        assertEquals(0f, HomeMath.fraction(5, 0))
        assertEquals(1f, HomeMath.fraction(5, 5))
    }

    // ===== fixup15：构成条角色维度 =====

    @Test
    fun partRole_fixture_roles() {
        assertEquals(PartRole.Esp, HomeMath.partRole("esp", "esp", "EF00"))
        assertEquals(PartRole.Super, HomeMath.partRole("super", "super", "FFFF"))
        assertEquals(PartRole.Userdata, HomeMath.partRole("userdata", "userdata", "A03A"))
        assertEquals(PartRole.Windows, HomeMath.partRole("windows", "windows", "0700"))
        assertEquals(PartRole.Windows, HomeMath.partRole("msr", "msr", "FFFF"))
        // A03A 非 userdata=Android 小分区；未核 oem=Other（识别不全先不管裁定）
        assertEquals(PartRole.AndroidSmall, HomeMath.partRole(null, "boot", "A03A"))
        assertEquals(PartRole.Other, HomeMath.partRole("oem01（名称未核）", "oem01", "—"))
    }

    @Test
    fun partRole_linux_macos_recognition() {
        // Linux=gdisk 8xxx 系（8300 文件系统/8200 交换/8E00 LVM）或名称 hint
        assertEquals(PartRole.Linux, HomeMath.partRole(null, "sda20", "8300"))
        assertEquals(PartRole.Linux, HomeMath.partRole(null, "swap", "8200"))
        assertEquals(PartRole.Linux, HomeMath.partRole(null, "lvm", "8E00"))
        assertEquals(PartRole.Linux, HomeMath.partRole("linux_root", "sda21", "—"))
        // macOS=Apple AF 系（AF00 HFS+/ABA1 boot）或名称 hint
        assertEquals(PartRole.Macos, HomeMath.partRole(null, "disk0s2", "AF00"))
        assertEquals(PartRole.Macos, HomeMath.partRole("apple_boot", "sda22", "—"))
        // 类型码优先于名称 hint（EF00 是 ESP 不是其他）
        assertEquals(PartRole.Esp, HomeMath.partRole("mac_esp", "esp", "EF00"))
    }

    @Test
    fun roleDonutSegments_order_zero_skip_and_aggregation() {
        val rows = listOf(
            row(13, "super", 14 * PartitionMath.GiB, "FFFF", "super"),
            row(14, "userdata", 300 * PartitionMath.GiB, "A03A", "userdata"),
            row(15, "esp", 1 * PartitionMath.GiB, "EF00", "esp"),
            row(16, "msr", 16 * PartitionMath.MiB, "FFFF", "msr"),
            row(17, "windows", 100 * PartitionMath.GiB, "0700", "windows"),
            row(1, "oem01（名称未核）", 8 * PartitionMath.MiB, "—", null),
        )
        val segments = HomeMath.roleDonutSegments(rows)
        // 组序=AndroidSmall,Super,Userdata,Esp,Windows,Linux,Macos,Other；
        // 全零角色（AndroidSmall/Linux/Macos）省略；msr 聚合进 Windows
        assertEquals(
            listOf("super", "userdata", "ESP", "Windows", "其他"),
            segments.map { it.label },
        )
        assertEquals(PartRole.Super, segments[0].role)
        assertEquals(14 * PartitionMath.GiB, segments[0].bytes)
        assertEquals(100 * PartitionMath.GiB + 16 * PartitionMath.MiB, segments[3].bytes)
        assertEquals(8 * PartitionMath.MiB, segments[4].bytes)
    }

    @Test
    fun partitionSegments_keepEachPartitionAndSortByRole() {
        val rows = listOf(
            row(17, "windows", 100L * PartitionMath.GiB, "", "windows"),
            row(13, "super", 14L * PartitionMath.GiB, "", "super"),
            row(5, "frp", 512L * 1024L, "", "frp"),
            row(14, "userdata", 300L * PartitionMath.GiB, "", "userdata"),
            row(15, "esp", 1L * PartitionMath.GiB, "", "esp"),
        ).map { it.copy(idOverride = it.byName) }

        val segments = HomeMath.partitionSegments(rows)

        assertEquals(5, segments.size)
        assertEquals(
            listOf("frp", "super", "userdata", "esp", "windows"),
            segments.map { it.label },
        )
        assertEquals(
            listOf(
                PartRole.AndroidSmall,
                PartRole.Super,
                PartRole.Userdata,
                PartRole.Esp,
                PartRole.Windows,
            ),
            segments.map { it.role },
        )
        assertEquals(segments.size, segments.map { it.key }.distinct().size)
    }

    @Test
    fun partitionSegments_dedupePhysicalTargetsAndKeepUnknownSize() {
        val windows = row(
            17,
            "windows",
            100L * PartitionMath.GiB,
            "0700",
            "windows",
        ).copy(physicalTarget = "sda17", filesystem = "NTFS")
        val alias = windows.copy(
            index = 18,
            name = "windows_bak",
            byName = "windows_bak",
            idOverride = "windows_bak",
        )
        val unknown = row(19, "mystery", 0L, "", "mystery").copy(
            physicalTarget = "sda19",
        )

        val segments = HomeMath.partitionSegments(listOf(alias, windows, unknown))

        assertEquals(listOf("windows_bak", "mystery"), segments.map { it.label })
        assertEquals(2, segments.size)
        assertTrue(HomeMath.isWindowsDataPartition(windows))
        assertTrue(HomeMath.isNtfsVerified(windows))
    }

    @Test
    fun windows_detection_excludes_esp_and_msr_even_when_alias_is_not_primary() {
        val esp = PartitionRow(
            15,
            "a_esp_alias",
            PartitionMath.GiB,
            "FFFF",
            "a_esp_alias",
            null,
            aliases = listOf("a_esp_alias", "esp"),
            physicalTarget = "sda15",
        )
        val msr = PartitionRow(
            16,
            "a_msr_alias",
            16L * PartitionMath.MiB,
            "FFFF",
            "a_msr_alias",
            null,
            aliases = listOf("a_msr_alias", "msr"),
            physicalTarget = "sda16",
        )

        assertTrue(HomeMath.isEspPartition(esp))
        assertTrue(!HomeMath.isWindowsDataPartition(esp))
        assertTrue(!HomeMath.isWindowsDataPartition(msr))
    }
}
