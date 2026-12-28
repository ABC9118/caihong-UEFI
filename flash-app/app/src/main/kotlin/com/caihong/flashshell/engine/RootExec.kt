package com.caihong.flashshell.engine

import java.io.BufferedReader
import java.io.InputStreamReader
import java.util.concurrent.TimeUnit

/**
 * Root 执行通道（0.1 新增，用户 2026-12-27 指示「root 权限获取的测试」）。
 *
 * 安全架构（gen P2 守卫逐项断言）：
 * · 本文件是全工程**唯一**进程执行点（ProcessBuilder 仅此处出现）；
 * · 命令白名单 sealed：仅 [SuId]（`su -c id`，root 授权测试）、[SgdiskPrint]
 *   （`sgdisk --print`，GPT 只读解析）、[ReadProcPartitions]（分区尺寸只读后备）与
 *   [GetpropOem]（OEM 码只读补读）——白名单外命令编译期不可达；
 * · 调用点：管理模式探针页按钮 onClick + 冷启动入口闸（RootGate，用户 2026-12-27 裁定
 *   「拿到 Root 才能进入 App」）；KernelSU/Magisk 系统授权框始终是人闸（首次允许后记住）；
 * · 只读：白名单命令均为读探针，无写/刷/重启/挂载语义；
 * · 超时 10s + 输出全量排空（防进程挂死）；无 su/授权拒绝=降级结果，不抛异常上屏。
 */
sealed class RootCommand(val argv: List<String>) {
    /** root 授权测试：su -c id（读探针；触发 KernelSU/Magisk 授权框=人闸）。 */
    object SuId : RootCommand(listOf("su", "-c", "id"))

    /** GPT 只读解析：sgdisk --print /dev/block/sda（读探针；sda=本盘实测口径）。 */
    object SgdiskPrint : RootCommand(listOf("su", "-c", "sgdisk", "--print", "/dev/block/sda"))

    /** 任意物理磁盘的 GPT 只读解析；路径经构造器白名单守卫，禁止 shell 元字符。 */
    data class SgdiskPrintDisk(val diskPath: String) : RootCommand(
        listOf("su", "-c", "sgdisk", "--print", diskPath),
    ) {
        init {
            require(DISK_PATH_RE.matches(diskPath)) { "unsupported block device path: $diskPath" }
        }
    }

    /** by-name 目录只读枚举；直接目录 API 不可用时由 root 通道取符号链接清单。 */
    object ListBlockByName : RootCommand(listOf("su", "-c", "ls -l /dev/block/by-name"))

    /** 分区尺寸只读后备：部分 ROM 阻止 app 域直接读取 proc 时由已授权 root 读同一文件。 */
    object ReadProcPartitions : RootCommand(listOf("su", "-c", "cat /proc/partitions"))

    /**
     * OEM 型号码只读：getprop ro.vendor.product.oem（OPD2401/2403/2404 族硬件版本码，
     * 同设备不同版本/国版外版区分口径）。单串命令形态（su -c 后整体作为命令串，跨 su
     * 实现语义精确）。真机实证（2026-12-27 OPD2513）：app 进程属性区该键不可见
     * （run-as getprop 返回空，shell 视角=OPD2404）——root 通道是唯一权威读取路径。
     */
    object GetpropOem : RootCommand(listOf("su", "-c", "getprop ro.vendor.product.oem"))

    private companion object {
        val DISK_PATH_RE = Regex("^/dev/block/(sd[a-z]+|mmcblk\\d+|nvme\\d+n\\d+)$")
    }
}

sealed class RootResult {
    /** 退出码 0：stdout 全量。 */
    data class Ok(val stdout: String, val exitCode: Int) : RootResult()

    /** 无 su/环境异常（未授权前也可能落此）：降级显示，不报错上屏。 */
    data class Denied(val message: String) : RootResult()

    /** 执行错误/非零退出/超时（含授权被拒）。 */
    data class Failed(val message: String) : RootResult()
}

object RootExec {
    private const val TIMEOUT_SECONDS = 10L

    /**
     * su 解析候选（真机实证驱动，2026-12-27 OPD2513/SDK 37）：应用进程 exec("su") 报
     * ENOENT（error=2）而 adb shell which su=/system/bin/su、KernelSU（ksu/ksud）在位——
     * 定制 ROM 应用进程 PATH 解析面与 shell 域异构。候选=先 PATH 解析，再绝对路径
     * （KernelSU/Magisk su 挂载点位置异构全覆盖）；启动异常（ENOENT 等）换下一候选，
     * 执行成功但非零退出短路返回 Failed（su 存在但命令失败，换候选无意义）。
     */
    private val SU_CANDIDATES = listOf("su", "/system/bin/su", "/system/xbin/su", "/sbin/su")

    fun run(command: RootCommand): RootResult {
        // 命令白名单 argv 首元素恒为 "su"（gen P2 守卫不变：唯一执行点，白名单外编译期不可达）
        val rest = command.argv.drop(1)
        var lastMessage: String? = null
        for (candidate in SU_CANDIDATES) {
            try {
                val process =
                    ProcessBuilder(listOf(candidate) + rest).redirectErrorStream(true).start()
                val out = process.inputStream.bufferedReader().readText()
                if (!process.waitFor(TIMEOUT_SECONDS, TimeUnit.SECONDS)) {
                    process.destroyForcibly()
                    return RootResult.Failed("timeout ${TIMEOUT_SECONDS}s (su=$candidate)")
                }
                val code = process.exitValue()
                if (code == 0) return RootResult.Ok(out, code)
                return RootResult.Failed("exit=$code: ${out.take(200)} (su=$candidate)")
            } catch (e: Exception) {
                lastMessage = "${e.message} (su=$candidate)"
            }
        }
        return RootResult.Denied(lastMessage ?: "root unavailable")
    }
}
