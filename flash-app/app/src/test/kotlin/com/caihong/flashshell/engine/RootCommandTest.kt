package com.caihong.flashshell.engine

import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test

/**
 * Root 命令白名单形态守卫（gen P2：RootExec 为全工程唯一进程执行点，白名单 sealed
 * 编译期不可达白名单外命令）。本测试锁住命令 argv 形态不漂移。
 */
class RootCommandTest {
    @Test
    fun whitelist_all_commands_head_su() {
        listOf(
            RootCommand.SuId,
            RootCommand.SgdiskPrint,
            RootCommand.SgdiskPrintDisk("/dev/block/sde"),
            RootCommand.ListBlockByName,
            RootCommand.BackupByName("boot_a"),
            RootCommand.ReadProcPartitions,
            RootCommand.GetpropOem,
            RootCommand.ReadVolumeUsage("esp"),
            RootCommand.ReadUefiBootEntries,
        ).forEach {
            assertEquals("su", it.argv.first())
        }
    }

    @Test
    fun readVolumeUsage_isQuotedMountPointAndRejectsInjection() {
        assertEquals(
            listOf("su", "-c", "df -P -k '/data/local/tmp/caihong-mounts/esp'"),
            RootCommand.ReadVolumeUsage("esp").argv,
        )
        assertThrows(IllegalArgumentException::class.java) {
            RootCommand.ReadVolumeUsage("esp; id")
        }
    }

    @Test
    fun readUefiBootEntries_is_readonly_efivars_script() {
        val script = RootCommand.ReadUefiBootEntries.argv[2]
        // 只读语义守卫：仅枚举 efivars，无写入/卸载类命令。
        assertEquals(true, script.contains("/sys/firmware/efi/efivars"))
        assertEquals(true, script.contains("NOEFIVARS"))
        assertEquals(true, script.contains("BootOrder"))
        assertEquals(true, script.contains("cat"))
        assertEquals(false, script.contains("rm "))
        assertEquals(false, script.contains("dd "))
    }

    @Test
    fun getpropOem_single_command_string_form() {
        // 单串命令形态：su -c 后整体作为命令串，跨 su/toybox 实现语义精确
        assertEquals(
            listOf("su", "-c", "getprop ro.vendor.product.oem"),
            RootCommand.GetpropOem.argv,
        )
    }

    @Test
    fun sgdiskPrint_readonly_flag_present() {
        assertEquals(
            listOf("su", "-c", "sgdisk --print /dev/block/sda"),
            RootCommand.SgdiskPrint.argv,
        )
        assertEquals(
            listOf("su", "-c", "sgdisk --print /dev/block/sdf"),
            RootCommand.SgdiskPrintDisk("/dev/block/sdf").argv,
        )
    }

    @Test
    fun sgdiskDisk_rejectsShellInjectionPath() {
        val rejected = runCatching {
            RootCommand.SgdiskPrintDisk("/dev/block/sda; reboot")
        }.isFailure
        assertEquals(true, rejected)
    }

    @Test
    fun listBlockByName_isExactReadonlyCommand() {
        assertEquals(
            listOf("su", "-c", "ls -l /dev/block/by-name"),
            RootCommand.ListBlockByName.argv,
        )
    }

    @Test
    fun backupByName_isSingleCommandStringAndRejectsInjection() {
        assertEquals(
            listOf("su", "-c", "dd if=/dev/block/by-name/userdata bs=4M"),
            RootCommand.BackupByName("userdata").argv,
        )
        assertEquals(
            true,
            runCatching { RootCommand.BackupByName("userdata; reboot") }.isFailure,
        )
        assertEquals(
            true,
            runCatching { RootCommand.BackupByName("../sda1") }.isFailure,
        )
    }

    @Test
    fun readProcPartitions_is_exact_readonly_command() {
        assertEquals(
            listOf("su", "-c", "cat /proc/partitions"),
            RootCommand.ReadProcPartitions.argv,
        )
    }
}
