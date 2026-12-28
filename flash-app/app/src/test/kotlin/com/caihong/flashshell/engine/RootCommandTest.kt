package com.caihong.flashshell.engine

import org.junit.Assert.assertEquals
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
            RootCommand.ReadProcPartitions,
            RootCommand.GetpropOem,
        ).forEach {
            assertEquals("su", it.argv.first())
        }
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
        assertEquals(true, RootCommand.SgdiskPrint.argv.contains("--print"))
        assertEquals(true, RootCommand.SgdiskPrintDisk("/dev/block/sdf").argv.contains("--print"))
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
    fun readProcPartitions_is_exact_readonly_command() {
        assertEquals(
            listOf("su", "-c", "cat /proc/partitions"),
            RootCommand.ReadProcPartitions.argv,
        )
    }
}
