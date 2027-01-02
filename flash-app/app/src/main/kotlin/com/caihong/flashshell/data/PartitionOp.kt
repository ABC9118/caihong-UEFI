package com.caihong.flashshell.data

/** 磁盘管理待执行队列里的一条操作（排队 → 应用，应用时由事务层顺序执行）。 */
sealed interface PartitionOp {
    val number: Int
    val label: String

    data class Create(
        override val number: Int,
        val startLba: Long,
        val endLba: Long,
        val typeCode: String,
        val name: String,
    ) : PartitionOp {
        override val label: String get() = "新建分区 $number（$name · $typeCode）"
    }

    data class Delete(override val number: Int, val name: String) : PartitionOp {
        override val label: String get() = "删除分区 $number（$name）"
    }

    data class Rename(override val number: Int, val from: String, val to: String) : PartitionOp {
        override val label: String get() = "重命名 $number：$from → $to"
    }

    data class ChangeType(override val number: Int, val from: String, val to: String) : PartitionOp {
        override val label: String get() = "改类型 $number：$from → $to"
    }
}

/** 队列校验（纯函数）：在给定拓扑下检查整批操作是否合法。 */
object PartitionPlan {
    private val NAME_RE = Regex("^[A-Za-z0-9_.-]{1,36}$")
    private val TYPE_RE = Regex("^[0-9A-Fa-f]{4}$")

    fun validate(topology: DiskTopology, ops: List<PartitionOp>): List<String> {
        val errors = mutableListOf<String>()
        val deleted = mutableSetOf<Int>()
        val created = mutableListOf<PartitionOp.Create>()

        for (op in ops) {
            when (op) {
                is PartitionOp.Create -> {
                    if (!NAME_RE.matches(op.name)) errors += "分区名非法：${op.name}"
                    if (!TYPE_RE.matches(op.typeCode)) errors += "类型代码非法：${op.typeCode}"
                    if (op.endLba < op.startLba) errors += "起止扇区颠倒"
                    val existing = topology.partitionAt(op.number)
                    if (existing != null && existing.index !in deleted) errors += "分区号 ${op.number} 已被占用"
                    val inGap = topology.gaps.any { op.startLba >= it.startLba && op.endLba <= it.endLba }
                    if (!inGap) errors += "新建范围不在未分配空间内"
                    if (!topology.writable || op.startLba <= topology.lockedThroughLba) {
                        errors += "只能修改 userdata 之后的区域"
                    }
                    if (created.any { it.startLba <= op.endLba && op.startLba <= it.endLba }) {
                        errors += "新建区间与其他新建分区重叠"
                    }
                    created += op
                }
                is PartitionOp.Delete -> {
                    val p = topology.partitionAt(op.number)
                    when {
                        p == null -> errors += "分区 ${op.number} 不存在"
                        p.locked -> errors += "系统分区 ${op.number} 不可删除"
                        op.number in deleted -> errors += "分区 ${op.number} 重复删除"
                        else -> deleted += op.number
                    }
                }
                is PartitionOp.Rename -> {
                    val p = topology.partitionAt(op.number)
                    when {
                        p == null -> errors += "分区 ${op.number} 不存在"
                        p.locked -> errors += "系统分区 ${op.number} 不可改名"
                        !NAME_RE.matches(op.to) -> errors += "分区名非法：${op.to}"
                    }
                }
                is PartitionOp.ChangeType -> {
                    val p = topology.partitionAt(op.number)
                    when {
                        p == null -> errors += "分区 ${op.number} 不存在"
                        p.locked -> errors += "系统分区 ${op.number} 不可改类型"
                        !TYPE_RE.matches(op.to) -> errors += "类型代码非法：${op.to}"
                    }
                }
            }
        }
        return errors
    }

    /** 新建分区类型 → parted 的 fs 名（parted 只按 fs 名写 GPT 类型；其余靠 sgdisk 补）。 */
    fun partedFsForType(typeCode: String): String = when (typeCode.uppercase()) {
        "EF00" -> "fat32"
        "8300" -> "ext4"
        "8200" -> "linux-swap"
        else -> "ntfs"
    }

    /** 分区可挂载的文件系统 → 浏览器的 fsType（ext4/ntfs/vfat）。 */
    fun mountFsOf(fs: FsKind): String? = fs.mountType
}
