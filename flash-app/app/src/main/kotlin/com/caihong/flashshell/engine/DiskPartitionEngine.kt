package com.caihong.flashshell.engine

import com.caihong.flashshell.data.DiskTopology
import com.caihong.flashshell.data.DiskTopologyBuilder
import com.caihong.flashshell.data.FsKind
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.data.PartitionFs
import com.caihong.flashshell.data.PartitionOp
import com.caihong.flashshell.data.PartitionPlan
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * 磁盘管理引擎：整盘拓扑读取 + 待执行队列的事务式落地。
 *
 * 事务顺序：校验 → `sgdisk --backup` → 逐条执行 → `sgdisk --verify` → 恢复磁盘 GUID。
 * 任一步失败立即用备份 `--load-backup` 回滚。
 */
object DiskPartitionEngine {
    const val DISK_PATH = "/dev/block/sda"
    const val DISK_GUID = "23E38A40-49D6-7D76-A436-D3E752F1A4F6"
    const val BACKUP_DIR = "/data/local/tmp/gpt-backups"
    const val PARTED = "/data/local/tmp/tools/parted"

    sealed interface ApplyOutcome {
        data class Done(val backupPath: String) : ApplyOutcome
        data class Failed(val message: String, val rolledBack: Boolean) : ApplyOutcome
    }

    /** 读整盘拓扑：sgdisk --print 全表 + 每个分区首 8 KiB 魔数判文件系统。 */
    fun loadTopology(tools: NativeToolbox.Tools): Result<DiskTopology> {
        val print = RootExec.run(RootCommand.SgdiskPrintTool(tools.sgdisk, DISK_PATH))
        if (print !is RootResult.Ok) {
            return Result.failure(IllegalStateException("读取分区表失败：${describe(print)}"))
        }
        val summary = LivePartitionSource.parseSgdiskPrint(print.stdout, "sda")
            ?: return Result.failure(IllegalStateException("分区表解析失败"))
        val fsByIndex = summary.entries.associate { entry ->
            val node = "/dev/block/sda${entry.index}"
            val hex = when (val r = RootExec.run(RootCommand.ProbeBlockPrefix(node))) {
                is RootResult.Ok -> r.stdout
                else -> ""
            }
            entry.index to PartitionFs.fromHex(hex)
        }
        return Result.success(DiskTopologyBuilder.build(summary, DISK_PATH, fsByIndex))
    }

    /** 应用队列：备份 GPT → 顺序执行 → 校验 → 恢复磁盘 GUID；失败回滚。 */
    fun apply(tools: NativeToolbox.Tools, topology: DiskTopology, ops: List<PartitionOp>): ApplyOutcome {
        if (ops.isEmpty()) return ApplyOutcome.Failed("队列为空", false)
        val errors = PartitionPlan.validate(topology, ops)
        if (errors.isNotEmpty()) return ApplyOutcome.Failed(errors.joinToString("；"), false)

        val stamp = SimpleDateFormat("yyyyMMdd-HHmmss", Locale.ROOT).format(Date())
        val backup = "$BACKUP_DIR/gpt-$stamp.bin"
        val backed = RootExec.run(RootCommand.SgdiskBackupGpt(tools.sgdisk, DISK_PATH, backup))
        if (backed !is RootResult.Ok) {
            return ApplyOutcome.Failed("GPT 备份失败：${describe(backed)}", false)
        }

        for (op in ops) {
            val r = runOp(tools, op)
            if (r !is RootResult.Ok) {
                return ApplyOutcome.Failed("${op.label} 失败：${describe(r)}", rollback(tools, backup))
            }
        }

        val verify = RootExec.run(RootCommand.SgdiskVerify(tools.sgdisk, DISK_PATH))
        if (verify !is RootResult.Ok) {
            return ApplyOutcome.Failed("GPT 校验失败：${describe(verify)}", rollback(tools, backup))
        }
        val guid = RootExec.run(RootCommand.SgdiskSetDiskGuid(tools.sgdisk, DISK_PATH, DISK_GUID))
        if (guid !is RootResult.Ok) {
            return ApplyOutcome.Failed("恢复磁盘 GUID 失败：${describe(guid)}", false)
        }
        return ApplyOutcome.Done(backup)
    }

    /** 从快照回滚整盘 GPT（快照列表用）。 */
    fun restore(tools: NativeToolbox.Tools, backupPath: String): Boolean =
        RootExec.run(RootCommand.RestoreGptTable(tools.sgdisk, DISK_PATH, backupPath)) is RootResult.Ok

    private fun runOp(tools: NativeToolbox.Tools, op: PartitionOp): RootResult = when (op) {
        is PartitionOp.Delete ->
            RootExec.run(RootCommand.PartedRemove(PARTED, DISK_PATH, op.number))
        is PartitionOp.Create -> {
            val created = RootExec.run(
                RootCommand.CreateGptPartition(
                    sgdiskPath = tools.sgdisk,
                    diskPath = DISK_PATH,
                    partitionNumber = op.number,
                    firstLba = op.startLba,
                    lastLba = op.endLba,
                    typeCode = op.typeCode,
                    partitionName = op.name,
                ),
            )
            if (created !is RootResult.Ok) {
                created
            } else {
                // 内核立刻看到新分区节点：parted BLKPG remove + mkpart（同旧分区管理流程）。
                RootExec.run(RootCommand.PartedRemove(PARTED, DISK_PATH, op.number))
                RootExec.run(
                    RootCommand.PartedMkPart(
                        partedPath = PARTED,
                        disk = DISK_PATH,
                        name = op.name,
                        fs = PartitionPlan.partedFsForType(op.typeCode),
                        startSector = op.startLba,
                        endSector = op.endLba,
                    ),
                )
            }
        }
        is PartitionOp.Rename ->
            RootExec.run(RootCommand.SgdiskSetName(tools.sgdisk, DISK_PATH, op.number, op.to))
        is PartitionOp.ChangeType ->
            RootExec.run(RootCommand.SgdiskSetTypeCode(tools.sgdisk, DISK_PATH, op.number, op.to))
    }

    private fun rollback(tools: NativeToolbox.Tools, backup: String): Boolean =
        RootExec.run(RootCommand.RestoreGptTable(tools.sgdisk, DISK_PATH, backup)) is RootResult.Ok

    private fun describe(result: RootResult): String = when (result) {
        is RootResult.Failed -> result.message.lineSequence().firstOrNull { it.isNotBlank() } ?: result.message
        is RootResult.Denied -> result.message
        is RootResult.Ok -> "exit ${result.exitCode}"
    }
}
