package com.caihong.flashshell.engine

import android.content.Context
import com.caihong.flashshell.data.F2fsShrink
import com.caihong.flashshell.data.GptResize
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.data.ShrinkGuardrails
import com.caihong.flashshell.data.ShrinkJournal
import java.io.File

/**
 * 缩容事务编排（批2；PLAN-02 §3）。
 *
 * 阶段序（journal 打点，断电可恢复）：
 * probe_ok → shrink_start → resize_returned → volume_verified →
 * gpt_backup → gpt_write → gpt_committed → done
 *
 * 安全模型：
 * - probe 只读预检（超级块 + 检查点计数 + 区段对齐计算），零风险；失败 = 拒绝。
 * - 检查点计数不可信 = 按全满处理（安全下界 > 当前卷容量 → 必然拒绝缩容）。
 * - GPT 备份先行（sgdisk --backup），备份失败 = 中止。
 * - fs 在线缩容（ioctl）与 GPT 改写分离；fs 缩容失败 = GPT 不动。
 * - 缩容后回读超级块校验新容量；未变化 = 中止，GPT 不动。
 * - GPT 条目动态解析：by-name → 设备节点 → 分区号；sgdisk --print 按 GPT 名称
 *   定位条目并核对分区号；新尾扇区由回读的卷容量与 GPT 扇区尺寸算出；改写后回读
 *   校验尾扇区已到位。类型码、分区名、唯一 GUID 原样回写。
 * - 每阶段 journal 打点；断电后重启可从上阶段继续（调用方负责恢复逻辑）。
 */
class ShrinkTransaction(
    private val context: Context,
    private val journalFile: File,
) {
    private val toolbox = NativeToolbox.ensure(context)
    private val appUid = android.os.Process.myUid()

    /** 事务结果（UI 层翻译；sealed 保证穷尽）。 */
    sealed class Result {
        data class ProbeOk(
            val info: F2fsShrink.VolumeInfo,
            val resizeBlocks: Long,
            val finalBlocks: Long,
            val minBytes: Long,
        ) : Result()

        data class ShrinkStarted(val blocks: Long) : Result()
        data class ResizeReturned(val blocks: Long) : Result()
        data class VolumeVerified(val newBlocks: Long) : Result()
        data class GptBackedUp(val backupPath: String) : Result()
        data class GptWritten(val partitionNumber: Int) : Result()
        data class GptCommitted(val partitionNumber: Int) : Result()
        data class Done(val targetBytes: Long) : Result()
        data class Failed(val stage: String, val message: String) : Result()
    }

    /**
     * 只读巡检结果（UI 展示容量与护栏用；不写盘、不动 GPT）。
     */
    sealed class Inspect {
        data class Ok(
            val info: F2fsShrink.VolumeInfo,
            val minimumBytes: Long,
            val violations: List<ShrinkGuardrails.Violation>,
        ) : Inspect()

        data class Failed(val message: String) : Inspect()
    }

    /**
     * 只读巡检：护栏采集 + 超级块/检查点解析 + 安全下界计算。
     * 不写盘；UI 用来展示当前容量、可缩容下界与护栏状态，也可作只读 probe 验证。
     */
    suspend fun inspect(userdataAlias: String = "userdata"): Inspect {
        val violations = try {
            ShrinkGuardrails.evaluate(GuardrailProbe.collect(context, userdataAlias))
        } catch (e: Exception) {
            listOf(ShrinkGuardrails.Violation("guardrails", "护栏采集异常：${e.message}"))
        }
        return try {
            val devicePath = probeDevice(userdataAlias)
            val sb = readSuperblock(devicePath)
            val counts = readCheckpointCounts(sb, devicePath)
            val userBlocks = counts?.userBlockCount ?: sb.blockCount
            val validBlocks = counts?.validBlockCount ?: sb.blockCount
            val usedBytes = validBlocks * F2fsShrink.BLOCK_SIZE
            val minBytes = F2fsShrink.computeOnlineMinAndroidBytes(sb, usedBytes, userBlocks)
            val info = F2fsShrink.VolumeInfo(
                device = "/dev/block/by-name/$userdataAlias",
                blockCount = sb.blockCount,
                totalBytes = sb.blockCount * F2fsShrink.BLOCK_SIZE,
                usedBytes = usedBytes,
                userBlockCount = userBlocks,
                validBlockCount = validBlocks,
                segmentCountMain = sb.segmentCountMain,
            )
            Inspect.Ok(info, minBytes, violations)
        } catch (e: F2fsShrink.ShrinkError) {
            Inspect.Failed(e.message ?: "超级块解析失败")
        } catch (e: Exception) {
            Inspect.Failed("巡检异常：${e.message}")
        }
    }

    /**
     * 完整事务：probe → fs 缩容 → 超级块回读校验 → GPT 备份 → GPT 改写 → 回读 → done。
     * 任一阶段失败 = 立即返回 Failed，journal 保留已完成阶段（断电恢复用）。
     */
    suspend fun execute(targetBytes: Long, userdataAlias: String = "userdata"): Result {
        // 阶段 0：前置护栏（电量/活动槽/解锁态/OTA 快照/holders/引导分区摘要）
        checkGuardrails(userdataAlias)?.let { return it }

        // 阶段 1：probe（只读预检）
        val probeResult = probe(targetBytes, userdataAlias)
        if (probeResult is Result.Failed) return probeResult
        val probeOk = probeResult as Result.ProbeOk

        // 阶段 2：fs 在线缩容（ioctl）
        val shrinkResult = shrinkFilesystem(targetBytes, probeOk, userdataAlias)
        if (shrinkResult is Result.Failed) return shrinkResult

        // 阶段 3：回读超级块校验新容量
        val verifyResult = verifyVolume(probeOk, userdataAlias)
        if (verifyResult is Result.Failed) return verifyResult
        val newBlocks = (verifyResult as Result.VolumeVerified).newBlocks
        val finalVolumeBytes = newBlocks * F2fsShrink.BLOCK_SIZE

        // 阶段 4：GPT 备份
        val backupResult = backupGpt()
        if (backupResult is Result.Failed) return backupResult

        // 阶段 5：GPT 改写（缩 userdata 分区条目）
        val gptResult = resizeGptPartition(finalVolumeBytes, userdataAlias)
        if (gptResult is Result.Failed) return gptResult

        // 阶段 6：done
        ShrinkJournal.recordStage(journalFile, ShrinkJournal.STAGE_DONE, targetBytes)
        return Result.Done(targetBytes)
    }

    /** 前置护栏：任一项不符返回 Failed（原盘不动）；全通过返回 null 并记 journal。 */
    private fun checkGuardrails(userdataAlias: String): Result? {
        val violations = ShrinkGuardrails.evaluate(GuardrailProbe.collect(context, userdataAlias))
        if (violations.isEmpty()) {
            ShrinkJournal.recordStage(journalFile, "guardrails_ok", 0)
            return null
        }
        return Result.Failed("guardrails", violations.joinToString("；") { it.message })
    }

    /** probe：只读超级块 + 检查点计数 + 区段对齐计算。 */
    private suspend fun probe(targetBytes: Long, userdataAlias: String): Result {
        return try {
            val devicePath = probeDevice(userdataAlias)
            val sb = readSuperblock(devicePath)
            val counts = readCheckpointCounts(sb, devicePath)
            // 检查点计数不可信 = 按全满处理，绝不把未知空间当作可释放空间。
            val userBlocks = counts?.userBlockCount ?: sb.blockCount
            val validBlocks = counts?.validBlockCount ?: sb.blockCount
            val usedBytes = validBlocks * F2fsShrink.BLOCK_SIZE

            val minBytes = F2fsShrink.computeOnlineMinAndroidBytes(sb, usedBytes, userBlocks)
            val blocks = F2fsShrink.computeOnlineResizeBlocks(sb, targetBytes, minBytes)
            val blksPerSec = (1L shl sb.logBlocksPerSeg) * sb.segsPerSec
            val finalBlocks = blocks + sb.blockCount % blksPerSec

            val info = F2fsShrink.VolumeInfo(
                device = "/dev/block/by-name/$userdataAlias",
                blockCount = sb.blockCount,
                totalBytes = sb.blockCount * F2fsShrink.BLOCK_SIZE,
                usedBytes = usedBytes,
                userBlockCount = userBlocks,
                validBlockCount = validBlocks,
                segmentCountMain = sb.segmentCountMain,
            )

            ShrinkJournal.recordStage(journalFile, "probe_ok", targetBytes)
            Result.ProbeOk(info, blocks, finalBlocks, minBytes)
        } catch (e: F2fsShrink.ShrinkError) {
            Result.Failed("probe", e.message ?: "超级块解析失败")
        } catch (e: Exception) {
            Result.Failed("probe", "probe 异常：${e.message}")
        }
    }

    /** fs 在线缩容：调用内置二进制（ioctl）。 */
    private suspend fun shrinkFilesystem(
        targetBytes: Long,
        probeOk: Result.ProbeOk,
        userdataAlias: String,
    ): Result {
        return try {
            ShrinkJournal.recordStage(journalFile, "shrink_start", targetBytes)
            val deviceNode = "/dev/block/by-name/$userdataAlias"
            val result = RootExec.run(
                RootCommand.ExecuteF2fsShrink(toolbox.f2fsShrink, "/data", probeOk.resizeBlocks, deviceNode),
            )
            if (result !is RootResult.Ok) {
                return Result.Failed("shrink", "fs 缩容失败：${errorOf(result)}")
            }
            ShrinkJournal.recordStage(journalFile, "resize_returned", targetBytes)
            Result.ResizeReturned(probeOk.resizeBlocks)
        } catch (e: Exception) {
            Result.Failed("shrink", "fs 缩容异常：${e.message}")
        }
    }

    /** 回读超级块：确认块数已缩到预期范围（未变化 = 中止，GPT 不动）。 */
    private suspend fun verifyVolume(probeOk: Result.ProbeOk, userdataAlias: String): Result {
        return try {
            val sbAfter = readSuperblock(probeDevice(userdataAlias))
            val oldBlocks = probeOk.info.blockCount
            val newBlocks = sbAfter.blockCount
            if (newBlocks <= 0 || newBlocks >= oldBlocks) {
                return Result.Failed("volume_verified", "缩容后超级块容量未变化（$newBlocks 块），GPT 不改写")
            }
            if (newBlocks > probeOk.finalBlocks) {
                return Result.Failed(
                    "volume_verified",
                    "缩容后超级块容量 $newBlocks 块超过预期 ${probeOk.finalBlocks} 块，GPT 不改写",
                )
            }
            ShrinkJournal.recordStage(journalFile, "volume_verified", newBlocks * F2fsShrink.BLOCK_SIZE)
            Result.VolumeVerified(newBlocks)
        } catch (e: F2fsShrink.ShrinkError) {
            Result.Failed("volume_verified", e.message ?: "缩容后超级块解析失败")
        } catch (e: Exception) {
            Result.Failed("volume_verified", "超级块回读异常：${e.message}")
        }
    }

    /** GPT 备份：sgdisk --backup。 */
    private suspend fun backupGpt(): Result {
        return try {
            val backupPath = File(context.filesDir, "gpt-backup-before-shrink.bin").absolutePath
            val diskPath = "/dev/block/sda" // by-name 解析前的已知整盘路径；改写前会再动态解析核对
            val result = RootExec.run(
                RootCommand.BackupGptTable(toolbox.sgdisk, diskPath, backupPath, appUid),
            )
            if (result !is RootResult.Ok) {
                return Result.Failed("gpt_backup", "GPT 备份失败：${errorOf(result)}")
            }
            ShrinkJournal.recordStage(journalFile, "gpt_backup", 0)
            Result.GptBackedUp(backupPath)
        } catch (e: Exception) {
            Result.Failed("gpt_backup", "GPT 备份异常：${e.message}")
        }
    }

    /** GPT 改写：动态解析 userdata 条目 → 算新尾扇区 → sgdisk 改写 → 回读校验。 */
    private suspend fun resizeGptPartition(finalVolumeBytes: Long, userdataAlias: String): Result {
        return try {
            val nodePath = when (val r = RootExec.run(RootCommand.ResolveByName(userdataAlias))) {
                is RootResult.Ok -> r.stdout.trim().lineSequence().lastOrNull()?.trim().orEmpty()
                else -> return Result.Failed("gpt_write", "无法解析 $userdataAlias 设备节点：${errorOf(r)}")
            }
            val (disk, number) = GptResize.parseDeviceNode(nodePath)
                ?: return Result.Failed("gpt_write", "设备节点形态无法解析：$nodePath")
            val diskPath = "/dev/block/$disk"

            val ref = readTargetRef(disk, diskPath, userdataAlias, number)
                ?: return Result.Failed("gpt_write", "GPT 中找不到 $userdataAlias 条目")
            val newLastLba = GptResize.newLastLba(ref, finalVolumeBytes)

            val guid = when (val r = RootExec.run(RootCommand.SgdiskPartitionInfo(toolbox.sgdisk, diskPath, number))) {
                is RootResult.Ok -> GptResize.parsePartitionGuid(r.stdout)
                else -> null
            }

            ShrinkJournal.recordStage(journalFile, "gpt_write", finalVolumeBytes)
            val result = RootExec.run(
                RootCommand.ResizeGptPartition(
                    sgdiskPath = toolbox.sgdisk,
                    diskPath = diskPath,
                    partitionNumber = number,
                    newFirstLba = ref.firstLba,
                    newLastLba = newLastLba,
                    typeCode = ref.typeCode,
                    partitionName = ref.name,
                    uniqueGuid = guid,
                ),
            )
            if (result !is RootResult.Ok) {
                return Result.Failed("gpt_write", "GPT 改写失败：${errorOf(result)}")
            }

            val after = readTargetRef(disk, diskPath, userdataAlias, number)
            if (after == null || after.lastLba != newLastLba) {
                return Result.Failed(
                    "gpt_committed",
                    "GPT 回读校验失败：期望尾扇区 $newLastLba，实际 ${after?.lastLba ?: "未找到条目"}",
                )
            }

            ShrinkJournal.recordStage(journalFile, "gpt_committed", finalVolumeBytes)
            Result.GptCommitted(number)
        } catch (e: GptResize.GptError) {
            Result.Failed("gpt_write", e.message ?: "GPT 改写参数无效")
        } catch (e: Exception) {
            Result.Failed("gpt_write", "GPT 改写异常：${e.message}")
        }
    }

    /** 读单盘 GPT 并定位 userdata 条目；名称/分区号不符 = null（宁可失败不误写）。 */
    private fun readTargetRef(
        disk: String,
        diskPath: String,
        userdataAlias: String,
        number: Int,
    ): GptResize.PartitionRef? {
        val print = RootExec.run(RootCommand.SgdiskPrintTool(toolbox.sgdisk, diskPath))
        val text = (print as? RootResult.Ok)?.stdout ?: return null
        val summary = LivePartitionSource.parseSgdiskPrint(text, disk) ?: return null
        return runCatching {
            GptResize.resolveTarget(summary, disk, userdataAlias, number)
        }.getOrNull()
    }

    /**
     * probe 读取目标：userdata 有且仅有一个 dm 映射时读 dm 节点（元数据加密下 raw
     * 分区为密文，明文 F2FS 超级块只在 dm 设备上）；否则回落 by-name 原节点。
     */
    private fun probeDevice(userdataAlias: String): String {
        val holders = when (val r = RootExec.run(RootCommand.ReadBlockHolders(userdataAlias))) {
            is RootResult.Ok -> r.stdout.lineSequence().map { it.trim() }.filter { it.isNotEmpty() }.toList()
            else -> emptyList()
        }
        val single = holders.singleOrNull()
        return if (single != null && single.matches(Regex("dm-\\d+"))) "/dev/block/$single"
        else "/dev/block/by-name/$userdataAlias"
    }

    /** 读超级块 8KiB 并解析（主/备两处都试）；读不到 = ShrinkError。 */
    private fun readSuperblock(devicePath: String): F2fsShrink.Superblock {
        val hex = when (val result = RootExec.run(RootCommand.ProbeBlockPrefix(devicePath))) {
            is RootResult.Ok -> result.stdout.trim()
            else -> throw F2fsShrink.ShrinkError.MetadataLocked()
        }
        if (hex.length < F2fsShrink.RAW_SUPER_HEAD_BYTES * 2) {
            throw F2fsShrink.ShrinkError.InvalidSuperblock()
        }
        return F2fsShrink.parseSuperblock(hexToBytes(hex))
    }

    /** 读两个检查点候选块，取版本最新的可信计数；都不可信 = null（调用方按全满处理）。 */
    private fun readCheckpointCounts(sb: F2fsShrink.Superblock, devicePath: String): F2fsShrink.CheckpointCounts? {
        val first = sb.cpBlkaddr
        val shift = sb.logBlocksPerSeg
        if (first < 2 || shift <= 0 || shift >= 32) return null
        var latest: F2fsShrink.Checkpoint? = null
        for (block in longArrayOf(first, first + (1L shl shift))) {
            if (block >= sb.blockCount) continue
            val raw = readBlock(devicePath, block) ?: continue
            val cp = F2fsShrink.parseCheckpoint(raw) ?: continue
            if (cp.userBlockCount <= 0L || cp.userBlockCount > sb.blockCount) continue
            if (latest == null || F2fsShrink.isNewerCheckpoint(cp.version, latest.version)) {
                latest = cp
            }
        }
        return latest?.let { F2fsShrink.CheckpointCounts(it.userBlockCount, it.validBlockCount) }
    }

    /** 读 userdata 单个 4096 块；读不到/长度不足 = null。 */
    private fun readBlock(devicePath: String, blockIndex: Long): ByteArray? {
        val hex = (RootExec.run(RootCommand.ReadBlockAt(devicePath, blockIndex)) as? RootResult.Ok)
            ?.stdout?.trim() ?: return null
        if (hex.length < F2fsShrink.BLOCK_SIZE * 2) return null
        return hexToBytes(hex.take(F2fsShrink.BLOCK_SIZE * 2))
    }

    private fun hexToBytes(hex: String): ByteArray =
        ByteArray(hex.length / 2) { i -> hex.substring(i * 2, i * 2 + 2).toInt(16).toByte() }

    private fun errorOf(result: RootResult): String = when (result) {
        is RootResult.Failed -> result.message
        is RootResult.Denied -> result.message
        is RootResult.Ok -> "exit ${result.exitCode}"
    }
}
