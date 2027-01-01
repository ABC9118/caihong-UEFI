package com.caihong.flashshell.data

/**
 * 部署页组 B 门控（批1；PLAN-01 §2）。
 *
 * 双信号判据：
 * ① 分区表信号——缓存布局里检测得到目标系统分区
 *    （Windows：ESP + NTFS 校验的 Windows 数据分区；Linux：Linux 角色分区）。
 * ② journal 信号——[ShrinkJournal] 存在且事务完整（done 阶段）。
 *
 * 任一命中即开放；两信号都缺失 = 置灰并显示原因。
 * 冲突（journal 完整但分区表反而查不到）不视为错误：分区表是权威，
 * 开放判定只要求「查得到」或「journal 完整」之一，UI 如实标注依据。
 *
 * 纯函数，JVM 可测，无 compose/android 依赖。
 */
object DeployGate {

    enum class System { Windows, Linux }

    /** 门控输入：布局检测结论 + journal 完整性。 */
    data class Signals(
        val espDetected: Boolean,
        val windowsNtfsDetected: Boolean,
        val linuxPartitionDetected: Boolean,
        val shrinkJournalComplete: Boolean,
    )

    /** 单系统门控结论。 */
    data class Gate(
        val system: System,
        val open: Boolean,
        /** open=false 时的置灰原因键（UI 层翻译）；open=true 时为 null。 */
        val blockedReason: BlockedReason?,
        /** 开放依据（UI 如实标注）：partition=分区表信号，journal=事务日志信号。 */
        val basis: Basis?,
    )

    enum class BlockedReason { NeedsShrink }

    enum class Basis { Partition, Journal }

    /** 纯判定：两系统各自求 Gate。 */
    fun evaluate(signals: Signals): Map<System, Gate> {
        val windowsPartition = signals.espDetected && signals.windowsNtfsDetected
        val linuxPartition = signals.linuxPartitionDetected
        return mapOf(
            System.Windows to gate(
                System.Windows,
                partitionSignal = windowsPartition,
                journal = signals.shrinkJournalComplete,
            ),
            System.Linux to gate(
                System.Linux,
                partitionSignal = linuxPartition,
                journal = signals.shrinkJournalComplete,
            ),
        )
    }

    private fun gate(
        system: System,
        partitionSignal: Boolean,
        journal: Boolean,
    ): Gate = when {
        partitionSignal && journal -> Gate(system, open = true, null, Basis.Partition)
        partitionSignal -> Gate(system, open = true, null, Basis.Partition)
        journal -> Gate(system, open = true, null, Basis.Journal)
        else -> Gate(system, open = false, BlockedReason.NeedsShrink, null)
    }
}
