package com.caihong.flashshell.data

/**
 * 首页读数数学纯函数（批 B：读数单源化的首页组装面；JVM 可测，无 compose/android 依赖）。
 *
 * 口径（用户 2026-12-27 裁定延续批 1）：
 * · GPT 数字=sgdisk 通道；live proc/sysfs 尺寸按分区序号对齐替换 fixture 尺寸，
 *   名称/类型码沿用 fixture（live 通道无类型信息，如实标注）；
 * · ESP/Windows「已用」=GPT 已分配=分区大小（空 ESP；NTFS 未挂载直读=批 D 引擎面）；
 * · oem01–12 名称/类型码未核=Other 组，不编造（fixture 如实标注口径延续）。
 */
object HomeMath {

    /** GPT 分区类型分组（色板/图例/donut 聚合维度）。 */
    enum class PartitionTypeGroup { Esp, Windows, Android, Other }

    data class DonutSegment(
        val group: PartitionTypeGroup,
        val label: String,
        val bytes: Long,
    )

    /**
     * 分组归类（byName 优先于显示名——显示名带「名称未核」后缀；typeCode 4 位 hex）。
     * msr=Microsoft Reserved 归 Windows 系；super/userdata 归 Android 系；oem 未核=Other。
     */
    fun typeGroup(byName: String?, name: String, typeCode: String): PartitionTypeGroup {
        val key = (byName ?: name).lowercase()
        val code = typeCode.uppercase()
        return when {
            code == "EF00" || key == "esp" -> PartitionTypeGroup.Esp
            key == "windows" || key == "msr" || code == "0700" -> PartitionTypeGroup.Windows
            key == "super" || key == "userdata" || code == "A03A" -> PartitionTypeGroup.Android
            else -> PartitionTypeGroup.Other
        }
    }

    /**
     * fixture 行尺寸用 live proc 行按分区序号对齐替换（sdaN 行序=分区号升序；
     * 名称形态守卫 sda{index} 双证对齐，防 proc 行序异构 OEM 漂移）；live 缺失回落
     * fixture 尺寸。宽松门（≥13 行）是 LivePartitionSource.sdaPartitionsWithFallback 的
     * 通道判定职责——本函数不再重复判定（读数单源纪律；轮 32 测试实证双重门困住合法用例）。
     */
    fun alignLiveSizes(
        fixtureRows: List<PartitionRow>,
        liveRows: List<LivePartitionSource.ProcRow>,
    ): List<PartitionRow> {
        if (liveRows.isEmpty()) return fixtureRows
        return fixtureRows.mapIndexed { i, row ->
            val live = liveRows.getOrNull(i)
            if (live != null && live.name.equals("sda${row.index}", ignoreCase = true)) {
                row.copy(sizeBytes = live.sizeBytes)
            } else {
                row
            }
        }
    }

    /** donut 四组聚合（组内字节求和；全零=空列表，调用方回落标注）。 */
    fun donutSegments(rows: List<PartitionRow>): List<DonutSegment> {
        val sums = mutableMapOf<PartitionTypeGroup, Long>()
        rows.forEach { row ->
            val group = typeGroup(row.byName, row.name, row.typeCode)
            sums[group] = (sums[group] ?: 0L) + row.sizeBytes
        }
        return PartitionTypeGroup.entries.mapNotNull { group ->
            val bytes = sums[group]
            if (bytes == null || bytes <= 0L) null else DonutSegment(group, label(group), bytes)
        }
    }

    fun label(group: PartitionTypeGroup): String = when (group) {
        PartitionTypeGroup.Esp -> "ESP"
        PartitionTypeGroup.Windows -> "Windows"
        PartitionTypeGroup.Android -> "Android"
        PartitionTypeGroup.Other -> "其他"
    }

    /** 段占比（0..1）；total<=0=0。 */
    fun fraction(bytes: Long, total: Long): Float =
        if (total <= 0L) 0f else (bytes.toFloat() / total.toFloat()).coerceIn(0f, 1f)
}
