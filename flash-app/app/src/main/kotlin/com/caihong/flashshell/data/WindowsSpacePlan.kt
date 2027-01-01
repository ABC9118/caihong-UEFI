package com.caihong.flashshell.data

/**
 * 批3 · 可分配空间检测（PLAN-03 §1）。
 *
 * 纯函数：缩容后 userdata GPT 条目尾部到原分区末尾之间的未分配空间，再扣掉
 * Windows 安装最低需求（80GiB）。空间账本与批2 缩容同一套（F2fsShrink 安全下界）。
 */
object WindowsSpacePlan {

    /** Windows 安装最低可分配空间。 */
    const val MIN_WINDOWS_BYTES = 80L shl 30

    data class Plan(
        val allocatableBytes: Long,
        val requiredBytes: Long,
        val enough: Boolean,
        /** userdata 分区总字节数（确认页「改变前/改变后」线性图的分母）。 */
        val userdataBytes: Long = 0L,
    )

    /**
     * 未分配空间（字节）：userdata 分区 GPT 字节数 − 当前 F2FS 卷字节数。
     * 任一为负/零 = 0（未缩容或数据不可信）。
     */
    fun allocatableBytes(partitionBytes: Long, fsTotalBytes: Long): Long =
        (partitionBytes - fsTotalBytes).coerceAtLeast(0L)

    /**
     * 由 GPT 条目与卷信息生成安装空间计划；同盘条目需取 userdata 自身。
     */
    fun plan(ref: GptResize.PartitionRef, fsTotalBytes: Long): Plan {
        val partitionBytes = (ref.lastLba - ref.firstLba + 1) * ref.sectorBytes
        val allocatable = allocatableBytes(partitionBytes, fsTotalBytes)
        return Plan(allocatable, MIN_WINDOWS_BYTES, allocatable >= MIN_WINDOWS_BYTES)
    }

    /** 从 GPT 摘要直接取 userdata 条目并出计划（找不到条目 = null）。 */
    fun planFromGpt(
        summary: LivePartitionSource.GptSummary,
        disk: String,
        alias: String,
        deviceNumber: Int?,
        fsTotalBytes: Long,
    ): Plan? = runCatching {
        plan(GptResize.resolveTarget(summary, disk, alias, deviceNumber), fsTotalBytes)
    }.getOrNull()
}
