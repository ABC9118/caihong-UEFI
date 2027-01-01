package com.caihong.flashshell.engine

import android.content.Context
import com.caihong.flashshell.data.DriverDropTarget
import com.caihong.flashshell.data.GptResize
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.data.WindowsPartitionPlan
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
     * 完整流程（四步向导确认后执行）：建 ESP + Windows 两个分区 → 各自格式化 →
     * 挂 ISO → 解包 WIM → 写 ESP 启动文件 → 清理挂载。
     *
     * @param isoPath 已落到本地的 ISO 路径（应用私有目录）
     * @param espBytes 步骤 3 选定的 ESP 大小
     * @param windowsBytes 步骤 3 选定的 Windows 分区大小
     * @param imageIndex install.wim 里的映像号（1 起）
     * @param windowsAlias 新分区 GPT 名称（也是期望的 by-name 别名）
     */
    suspend fun install(
        isoPath: String,
        espBytes: Long,
        windowsBytes: Long,
        imageIndex: Int = 1,
        windowsAlias: String = "Windows",
        espAlias: String = "esp",
    ): Result {
        val ref = resolveUserdata()
            ?: return Result.Failed("plan", "无法动态解析 $userdataAlias 的 GPT 条目")

        val gpt = lastGpt ?: return Result.Failed("plan", "GPT 摘要缺失")
        // userdata 之后到 last-usable 之间的最大空闲窗口（跳过已存在的分区，别踩到旧的 Windows/ESP）。
        val gap = largestFreeGap(gpt, ref.lastLba + 1, gpt.lastUsableSector)
            ?: return Result.Failed("plan", "userdata 之后没有空闲空间，请先回缩容页腾出空间")
        val allocatable = (gap.second - gap.first + 1).coerceAtLeast(0) * ref.sectorBytes
        val layout = when (val v = WindowsPartitionPlan.verify(allocatable, espBytes, windowsBytes)) {
            is WindowsPartitionPlan.Verdict.Rejected -> return Result.Failed("plan", v.reason)
            is WindowsPartitionPlan.Verdict.Ok -> v.layout
        }
        val spans = WindowsPartitionPlan.spans(gap.first, gap.second, layout)
            ?: return Result.Failed("plan", "按 1 MiB 对齐后放不进空闲空间")

        val usedNumbers = gpt.entries.map { it.index }.toSet()
        val freeNumbers = (1..128).filter { it !in usedNumbers }
        if (freeNumbers.size < 2) return Result.Failed("plan", "GPT 可用分区号不足（需要 ESP 与 Windows 两个）")
        val espNumber = freeNumbers[0]
        val windowsNumber = freeNumbers[1]
        val diskPath = "/dev/block/${ref.disk}"
        // 刚建的分区还没进 /dev/block/by-name，格式化/挂载都带设备节点名兜底。
        val espDev = deviceNameOf(ref.disk, espNumber)
        val winDev = deviceNameOf(ref.disk, windowsNumber)

        // BCD 不改路线：新分区继承旧 Windows 分区的唯一 GUID（旧条目先轮换新 GUID）。
        val existingWindows = gpt.entries.firstOrNull { it.name.contains("windows", ignoreCase = true) }
        var inheritedGuid: String? = null
        if (existingWindows != null) {
            val info = RootExec.run(RootCommand.SgdiskPartitionInfo(toolbox.sgdisk, diskPath, existingWindows.index))
            val oldGuid = (info as? RootResult.Ok)?.let { GptResize.parsePartitionGuid(it.stdout) }
                ?: return Result.Failed("bcd", "无法读取旧 Windows 分区的唯一 GUID")
            val rotated = RootExec.run(
                RootCommand.SetPartitionGuid(
                    sgdiskPath = toolbox.sgdisk,
                    diskPath = diskPath,
                    partitionNumber = existingWindows.index,
                    uniqueGuid = java.util.UUID.randomUUID().toString().uppercase(),
                ),
            )
            if (rotated !is RootResult.Ok) return Result.Failed("bcd", "旧分区 GUID 轮换失败：${describe(rotated)}")
            inheritedGuid = oldGuid
        }

        val createdEsp = RootExec.run(
            RootCommand.CreateGptPartition(
                sgdiskPath = toolbox.sgdisk,
                diskPath = diskPath,
                partitionNumber = espNumber,
                firstLba = spans.espFirstLba,
                lastLba = spans.espLastLba,
                typeCode = WindowsPartitionPlan.ESP_TYPE_CODE,
                partitionName = espAlias,
            ),
        )
        if (createdEsp !is RootResult.Ok) return Result.Failed("partition", "新建 ESP 失败：${describe(createdEsp)}")

        val created = RootExec.run(
            RootCommand.CreateGptPartition(
                sgdiskPath = toolbox.sgdisk,
                diskPath = diskPath,
                partitionNumber = windowsNumber,
                firstLba = spans.windowsFirstLba,
                lastLba = spans.windowsLastLba,
                typeCode = WindowsPartitionPlan.WINDOWS_TYPE_CODE,
                partitionName = windowsAlias,
                uniqueGuid = inheritedGuid,
            ),
        )
        if (created !is RootResult.Ok) return Result.Failed("partition", "新建 Windows 分区失败：${describe(created)}")

        val formattedEsp = RootExec.run(RootCommand.FormatVolumeFat32(toolbox.mkfsFat, espAlias, espDev))
        if (formattedEsp !is RootResult.Ok) return Result.Failed("format", "ESP 格式化失败：${describe(formattedEsp)}")

        val formatted = RootExec.run(RootCommand.FormatVolumeNtfs(toolbox.mkntfs, windowsAlias, winDev))
        if (formatted !is RootResult.Ok) return Result.Failed("format", "mkntfs 失败：${describe(formatted)}")

        val isoDir = "/data/local/tmp/caihong-mounts/iso"
        val mountedIso = RootExec.run(RootCommand.MountIsoReadOnly(isoPath, isoDir))
        if (mountedIso !is RootResult.Ok) return Result.Failed("iso_mount", "ISO 挂载失败：${describe(mountedIso)}")

        try {
            val winMount = RootExec.run(RootCommand.MountVolumeWritable(windowsAlias, winDev))
            if (winMount !is RootResult.Ok) return Result.Failed("windows_mount", "Windows 分区挂载失败：${describe(winMount)}")

            val wim = "$isoDir/sources/install.wim"
            val apply = RootExec.run(
                RootCommand.ApplyWimImage(toolbox.wimlib, wim, imageIndex, "/data/local/tmp/caihong-mounts/$windowsAlias"),
            )
            if (apply !is RootResult.Ok) return Result.Failed("apply", "wimlib apply 失败：${describe(apply)}")

            val espError = writeEspBootFiles(isoDir, espAlias, espDev)
            if (espError != null) return Result.Failed("esp", espError)

            return Result.Done(windowsAlias)
        } finally {
            RootExec.run(RootCommand.UnmountVolume(windowsAlias))
            RootExec.run(RootCommand.UnmountAndCleanup(isoDir))
        }
    }

    /** ESP 启动文件写入（bootmgfw + fallback BOOTAA64）；成功返回 null，失败返回原因。 */
    private fun writeEspBootFiles(isoDir: String, espAlias: String = "esp", espDev: String? = null): String? {
        val espMount = "/data/local/tmp/caihong-mounts/$espAlias"
        val mounted = RootExec.run(RootCommand.MountVolumeWritableFat(espAlias, espDev))
        if (mounted !is RootResult.Ok) return "ESP 可写挂载失败：${describe(mounted)}"
        try {
            val copies = listOf(
                "$isoDir/efi/microsoft/boot/bootmgfw.efi" to "$espMount/EFI/Microsoft/Boot/bootmgfw.efi",
                "$isoDir/efi/boot/bootaa64.efi" to "$espMount/EFI/Boot/BOOTAA64.efi",
            )
            for ((src, dst) in copies) {
                val r = RootExec.run(RootCommand.CopyToVolume(src, dst))
                if (r !is RootResult.Ok) return "ESP 写入失败（${dst.substringAfterLast('/')}）：${describe(r)}"
            }
            return null
        } finally {
            RootExec.run(RootCommand.UnmountVolume(espAlias))
        }
    }

    /**
     * 驱动投放：校验 ZIP → 解压到应用私有目录 → 写 manifest/cmd/任务 XML →
     * 挂载 Windows 分区可写 → 复制驱动文件与生成文件 → 卸载。
     */
    suspend fun dropDrivers(zipPath: String, windowsAlias: String = "Windows"): Result {
        val zip = java.io.File(zipPath)
        if (!zip.exists()) return Result.Failed("verify", "驱动包不存在：$zipPath")
        val verified = try {
            DriverPackageVerifier.verify(zip)
        } catch (e: DriverPackageVerifier.VerifyError) {
            return Result.Failed("verify", e.message ?: "驱动包校验失败")
        }
        val stageDir = java.io.File(context.filesDir, "driver-stage").apply { deleteRecursively(); mkdirs() }
        try {
            DriverPackageVerifier.extractTo(zip, stageDir)
        } catch (e: DriverPackageVerifier.VerifyError) {
            return Result.Failed("extract", e.message ?: "驱动包解压失败")
        }
        val generatedDir = java.io.File(context.filesDir, "driver-drop").apply { mkdirs() }
        val generated = DriverDropTarget.buildDropFiles(verified, zip.name, System.currentTimeMillis())
        val mount = "/data/local/tmp/caihong-mounts/$windowsAlias"

        val mounted = RootExec.run(RootCommand.MountVolumeWritable(windowsAlias))
        if (mounted !is RootResult.Ok) return Result.Failed("windows_mount", "Windows 分区挂载失败：${describe(mounted)}")
        try {
            stageDir.walkTopDown().filter { it.isFile }.forEach { f ->
                val rel = f.relativeTo(stageDir).path.replace('\\', '/')
                val r = RootExec.run(RootCommand.CopyToVolume(f.absolutePath, "$mount/Drivers/$rel"))
                if (r !is RootResult.Ok) return Result.Failed("driver_copy", "复制驱动失败 $rel：${describe(r)}")
            }
            for (df in generated) {
                val tmp = java.io.File(generatedDir, df.relativePath.replace('/', '_'))
                tmp.writeBytes(df.content)
                val r = RootExec.run(RootCommand.CopyToVolume(tmp.absolutePath, "$mount/${df.relativePath}"))
                if (r !is RootResult.Ok) return Result.Failed("drop", "投放 ${df.relativePath} 失败：${describe(r)}")
            }
            return Result.Done(windowsAlias)
        } finally {
            RootExec.run(RootCommand.UnmountVolume(windowsAlias))
        }
    }

    /**
     * 只读空间检测：用内置 sgdisk 动态解析 userdata 的 GPT 条目，未分配空间 =
     * userdata 尾扇区之后到 last-usable 之间的扇区。解析失败返回 null。
     */
    suspend fun spacePlan(): WindowsSpacePlan.Plan? {
        val ref = resolveUserdata() ?: return null
        val gpt = lastGpt ?: return null
        val gap = largestFreeGap(gpt, ref.lastLba + 1, gpt.lastUsableSector)
        val allocatable = gap?.let { (it.second - it.first + 1).coerceAtLeast(0L) * ref.sectorBytes } ?: 0L
        val required = WindowsSpacePlan.MIN_WINDOWS_BYTES + WindowsPartitionPlan.MIN_ESP_BYTES
        return WindowsSpacePlan.Plan(
            allocatableBytes = allocatable,
            requiredBytes = required,
            enough = allocatable >= required,
            userdataBytes = (ref.lastLba - ref.firstLba + 1) * ref.sectorBytes,
        )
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

    /** GPT 分区号 → 设备节点名（mmcblk0p58 / sda58）。 */
    private fun deviceNameOf(disk: String, number: Int): String =
        if (disk.startsWith("mmcblk") || disk.startsWith("nvme")) "${disk}p$number" else "$disk$number"

    /** [fromLba, toLba] 里最大的一段未被任何分区占用的扇区区间。 */
    private fun largestFreeGap(
        gpt: LivePartitionSource.GptSummary,
        fromLba: Long,
        toLba: Long,
    ): Pair<Long, Long>? {
        if (toLba < fromLba) return null
        var cursor = fromLba
        var best: Pair<Long, Long>? = null
        fun consider(start: Long, end: Long) {
            if (end < start) return
            val cur = best
            if (cur == null || (end - start) > (cur.second - cur.first)) best = start to end
        }
        val occupied = gpt.entries
            .filter { it.endSector >= fromLba && it.startSector <= toLba }
            .sortedBy { it.startSector }
        for (entry in occupied) {
            if (entry.startSector > cursor) consider(cursor, entry.startSector - 1)
            if (entry.endSector + 1 > cursor) cursor = entry.endSector + 1
        }
        if (cursor <= toLba) consider(cursor, toLba)
        return best
    }

    private fun describe(result: RootResult): String = when (result) {
        is RootResult.Failed -> result.message
        is RootResult.Denied -> result.message
        is RootResult.Ok -> "exit ${result.exitCode}"
    }
}
