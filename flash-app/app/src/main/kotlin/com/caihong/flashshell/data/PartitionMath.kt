package com.caihong.flashshell.data

/**
 * 布局数学纯函数（BOOT-REPAIR §5.1：v1 即带 JVM 单元测试）。
 *
 * 口径（APP-VISION-FEASIBILITY §2.2/§9.4/裁定）：
 * · esp = 1 GiB 构建固定；windows = 预算剩余；保留量用户可调（WIM 路线几何自由，下限钳制）；
 * · 预算公式门：保留 + esp + windows + 2GiB 余量 ≤ 实测 userdata；
 * · windows 下限 = 内容尺寸 + 运行余量（LTSC 精简后 ~20GB 级 → 建议下限 64 GiB 档）；
 * · GB(=2^30B) 全局换算；边界 1 MiB/4Kn 对齐。
 */
object PartitionMath {
    const val MiB = 1024L * 1024
    const val GiB = 1024L * 1024 * 1024

    const val ESP_BYTES = 1 * GiB
    const val MARGIN_BYTES = 2 * GiB
    const val WINDOWS_MIN_BYTES = 64 * GiB

    data class Budget(
        val keepBytes: Long,
        val espBytes: Long,
        val marginBytes: Long,
        val windowsBytes: Long,
        val ok: Boolean,
        val shortageBytes: Long,
    )

    /** 预算公式：windows = userdata − keep − esp − margin；ok = windows ≥ 64 GiB 下限。 */
    fun budget(keepGb: Int, userdataBytes: Long): Budget {
        val keep = keepGb.toLong() * GiB
        val windows = userdataBytes - keep - ESP_BYTES - MARGIN_BYTES
        val shortage = WINDOWS_MIN_BYTES - windows
        return Budget(keep, ESP_BYTES, MARGIN_BYTES, windows, shortage <= 0, if (shortage > 0) shortage else 0L)
    }

    /** 字节 → GiB 字符串（1 位小数；负数=口径错误调用方守卫）。 */
    fun formatGiB(bytes: Long): String = if (bytes < 0) "—" else "%.1f GiB".format(bytes / 1073741824.0)

    /** 自动选择 KiB/MiB/GiB；小分区不再全部显示成 0.0 GiB。 */
    fun formatSize(bytes: Long): String = when {
        bytes < 0 -> "—"
        bytes < 1024L -> "$bytes B"
        bytes < MiB -> "%.1f KiB".format(bytes / 1024.0)
        bytes < GiB -> "%.1f MiB".format(bytes / MiB.toDouble())
        else -> "%.2f GiB".format(bytes / GiB.toDouble())
    }

    /** 1 MiB 上取整对齐（布局对齐纪律）。 */
    fun alignMiB(bytes: Long): Long = (bytes + MiB - 1) / MiB * MiB
}
