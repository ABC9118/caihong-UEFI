package com.caihong.flashshell.data

import java.util.Locale

/**
 * 布局数学纯函数（BOOT-REPAIR §5.1：v1 即带 JVM 单元测试）。
 *
 * 口径（APP-VISION-FEASIBILITY §2.2/§9.4/裁定）：
 * · esp = 2 GiB 构建固定（用户裁定 2026-12-30：ESP 默认最低 2G，容纳 boot.wim 直存）；windows = 预算剩余；保留量用户可调（WIM 路线几何自由，下限钳制）；
 * · 预算公式门：保留 + esp + windows + 2GiB 余量 ≤ 实测 userdata；
 * · windows 下限 = 内容尺寸 + 运行余量（LTSC 精简后 ~20GB 级 → 建议下限 64 GiB 档）；
 * · GB(=2^30B) 全局换算；边界 1 MiB/4Kn 对齐。
 */
object PartitionMath {
    const val MiB = 1024L * 1024
    const val GiB = 1024L * 1024 * 1024

    const val ESP_BYTES = 2 * GiB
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

    /**
     * 分区容量统一口径：> 512MB 显示两位小数 GB；<= 512MB 显示整数 MB。
     * 此处沿用 1024 进位（1GB=1024MB），因此 0.5GB 精确等于 512MB。
     */
    fun formatPartitionSize(bytes: Long): String {
        if (bytes < 0L) return "—"
        if (bytes == 0L) return "0 MB"
        if (bytes > 512L * MiB) {
            return String.format(Locale.ROOT, "%.2f GB", bytes / GiB.toDouble())
        }
        val mib = ((bytes + MiB / 2L) / MiB).coerceAtLeast(1L)
        return "$mib MB"
    }

    /** 兼容旧调用名；分区列表/详情均使用新的 512MB 分界口径。 */
    fun formatSize(bytes: Long): String = formatPartitionSize(bytes)

    /** 1 MiB 上取整对齐（布局对齐纪律）。 */
    fun alignMiB(bytes: Long): Long = (bytes + MiB - 1) / MiB * MiB
}
