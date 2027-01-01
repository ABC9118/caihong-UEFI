package com.caihong.flashshell.engine

import android.content.Context
import com.caihong.flashshell.data.GptResize
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.data.WindowsSpacePlan

/**
 * 批3 · Windows 安装流程编排（PLAN-03 §1–§5）。
 *
 * 依赖顺序：缩容完成（批2）→ 可分配空间 ≥80GiB → 新建 NTFS 分区 → mkntfs 格式化
 * → 只读 loop 挂载 ISO → wimlib-imagex apply install.wim → 卸载。
 * 每一步都是具名阶段，失败立即返回 [Result.Failed]（不静默、不推进）。
 *
 * 未包含（后续步骤）：ESP 启动文件写入、驱动投放调用、NVRAM Boot#### 写入、UI。
 * 这些在 [WindowsInstaller] 之外由 UI/PLAN-05 负责，真机窗口内逐项验证。
 */
class WindowsInstaller(
    private val context: Context,
    private val userdataAlias: String = "userdata",
) {
    private val toolbox = NativeToolbox.ensure(context)

    sealed class Result {
        data class PartitionCreated(val number: Int, val firstLba: Long, val lastLba: Long) : Result()
        data class Formatted(val alias: String) : Result()
        data class IsoMounted(val mountDir: String) : Result()
        data class Applied(val imageIndex: Int) : Result()
        data class Done(val windowsAlias: String) : Result()
        data class Failed(val stage: String, val message: String) : Result()
    }

    /**
     * 完整流程：建分区 → 格式化 → 挂 ISO → 解包 WIM → 清理挂载。
     *
     * @param isoPath 用户存储里的 ISO 路径（/storage/emulated/0/...）
     * @param imageIndex install.wim 里的映像号（1 起）
     * @param windowsAlias 新分区 GPT 名称（也是期望的 by-name 别名）
     */
    suspend fun install(isoPath: String, imageIndex: Int = 1, windowsAlias: String = "Windows"): Result {
        val ref = resolveUserdata()
            ?: return Result.Failed("plan", "无法动态解析 $userdataAlias 的 GPT 条目")

        val gpt = lastGpt ?: return Result.Failed("plan", "GPT 摘要缺失")
        // 缩容后 userdata 条目尾扇区之后到 last-usable 之间是未分配空间。
        val tailFirst = ref.lastLba + 1
        val tailLast = gpt.lastUsableSector
        val allocatable = (tailLast - tailFirst + 1).coerceAtLeast(0) * ref.sectorBytes
        if (allocatable < WindowsSpacePlan.MIN_WINDOWS_BYTES) {
            return Result.Failed("plan", "未分配空间 ${allocatable shr 30}GiB 不足 80GiB，请先回缩容页扩量")
        }

        val usedNumbers = gpt.entries.map { it.index }.toSet()
        val number = (1..128).firstOrNull { it !in usedNumbers }
            ?: return Result.Failed("plan", "GPT 无可用分区号")
        val firstLba = tailFirst
        val lastLba = tailLast
        val diskPath = "/dev/block/${ref.disk}"

        val created = RootExec.run(
            RootCommand.CreateGptPartition(
                sgdiskPath = toolbox.sgdisk,
                diskPath = diskPath,
                partitionNumber = number,
                firstLba = firstLba,
                lastLba = lastLba,
                partitionName = windowsAlias,
            ),
        )
        if (created !is RootResult.Ok) return Result.Failed("partition", "新建 GPT 分区失败：${describe(created)}")

        val formatted = RootExec.run(RootCommand.FormatVolumeNtfs(toolbox.mkntfs, windowsAlias))
        if (formatted !is RootResult.Ok) return Result.Failed("format", "mkntfs 失败：${describe(formatted)}")

        val isoDir = "/data/local/tmp/caihong-mounts/iso"
        val mountedIso = RootExec.run(RootCommand.MountIsoReadOnly(isoPath, isoDir))
        if (mountedIso !is RootResult.Ok) return Result.Failed("iso_mount", "ISO 挂载失败：${describe(mountedIso)}")

        try {
            val winMount = RootExec.run(RootCommand.MountVolumeWritable(windowsAlias))
            if (winMount !is RootResult.Ok) return Result.Failed("windows_mount", "Windows 分区挂载失败：${describe(winMount)}")

            val wim = "$isoDir/sources/install.wim"
            val apply = RootExec.run(
                RootCommand.ApplyWimImage(toolbox.wimlib, wim, imageIndex, "/data/local/tmp/caihong-mounts/$windowsAlias"),
            )
            if (apply !is RootResult.Ok) return Result.Failed("apply", "wimlib apply 失败：${describe(apply)}")

            return Result.Done(windowsAlias)
        } finally {
            RootExec.run(RootCommand.UnmountVolume(windowsAlias))
            RootExec.run(RootCommand.UnmountAndCleanup(isoDir))
        }
    }

    // 最近一次解析出的 GPT 摘要（供 install 使用）
    private var lastGpt: LivePartitionSource.GptSummary? = null

    private fun resolveUserdata(): GptResize.PartitionRef? {
        val node = when (val r = RootExec.run(RootCommand.ResolveByName(userdataAlias))) {
            is RootResult.Ok -> r.stdout.trim().lineSequence().lastOrNull()?.trim().orEmpty()
            else -> return null
        }
        val (disk, number) = GptResize.parseDeviceNode(node) ?: return null
        val diskPath = "/dev/block/$disk"
        val print = RootExec.run(RootCommand.SgdiskPrintTool(toolbox.sgdisk, diskPath))
        val text = (print as? RootResult.Ok)?.stdout ?: return null
        val summary = LivePartitionSource.parseSgdiskPrint(text, disk) ?: return null
        lastGpt = summary
        return runCatching { GptResize.resolveTarget(summary, disk, userdataAlias, number) }.getOrNull()
    }

    private fun describe(result: RootResult): String = when (result) {
        is RootResult.Failed -> result.message
        is RootResult.Denied -> result.message
        is RootResult.Ok -> "exit ${result.exitCode}"
    }
}
