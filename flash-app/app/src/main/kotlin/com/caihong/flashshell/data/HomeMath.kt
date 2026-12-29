package com.caihong.flashshell.data

/**
 * 首页 donut 构成条角色（fixup15 用户裁定：小分区/super/userdata 各为一段，ESP/
 * Windows 识别到即显示，Linux/macOS 识别接口同口径预留——App 定位=三 OS 部署工具）。
 * 与 PartitionTypeGroup 四组口径并行不混：typeGroup 管分区页分组/色板，PartRole
 * 管首页构成条维度。
 */
enum class PartRole { AndroidSmall, Super, Userdata, Esp, Windows, Linux, Macos, Other }

/**
 * 首页读数数学纯函数（批 B：读数单源化的首页组装面；JVM 可测，无 compose/android 依赖）。
 *
 * 口径（用户 2026-12-27 裁定延续批 1；fixup15 角色维度扩展）：
 * · GPT 数字=sgdisk 通道；live proc/sysfs 尺寸按分区序号对齐替换 fixture 尺寸，
 *   名称/类型码沿用 fixture（live 通道无类型信息，如实标注）；
 * · ESP/Windows「已用」=GPT 已分配=分区大小（空 ESP；NTFS 未挂载直读=批 D 引擎面）；
 * · oem01–12 名称/类型码未核=Other 组，不编造（fixture 如实标注口径延续）——
 *   安卓小分区识别不全先不管（用户 2026-12-28 裁定），未核 oem 行如实落 Other；
 * · 构成条角色=partRole 八角色（Linux=gdisk 8xxx 系类型码+名称 hint；macOS=Apple
 *   AF 系类型码+名称 hint；A03A 非 userdata=Android 小分区）。
 */
object HomeMath {

    /** gdisk Linux 系类型码（8300 文件系统/8200 交换/8301 保留/8E00 LVM）。 */
    private val LINUX_TYPE_CODES = setOf("8300", "8200", "8301", "8E00")

    /** gdisk Apple 系类型码（AF00 HFS+/AF01·AF02 RAID/AF03 标签/ABA1 boot）。 */
    private val MACOS_TYPE_CODES = setOf("AF00", "AF01", "AF02", "AF03", "ABA1")

    /** Windows 基本数据、MSR 与 Windows Recovery 的标准 gdisk 类型码。 */
    private val WINDOWS_DATA_TYPE_CODES = setOf("0700", "2700")
    private const val WINDOWS_MSR_TYPE_CODE = "0C01"

    /** GPT 分区类型分组（色板/图例/donut 聚合维度）。 */
    enum class PartitionTypeGroup { Esp, Windows, Android, Other }

    data class DonutSegment(
        val group: PartitionTypeGroup,
        val label: String,
        val bytes: Long,
        /** 构成条角色（roleDonutSegments 口径）；null=四组聚合段（donutSegments 口径）。 */
        val role: PartRole? = null,
        /** 单个分区段的稳定标识（partitionSegments 口径）；聚合段为 null。 */
        val key: String? = null,
    )

    /**
     * 分组归类（byName 优先于显示名——显示名带「名称未核」后缀；typeCode 4 位 hex）。
     * msr=Microsoft Reserved 归 Windows 系；super/userdata 归 Android 系；oem 未核=Other。
     */
    fun typeGroup(byName: String?, name: String, typeCode: String): PartitionTypeGroup {
        val key = (byName ?: name).lowercase()
        val code = typeCode.uppercase()
        val kind = PartitionCatalog.meaning(name, listOfNotNull(byName), code).kind
        val windowsDataCode = code in WINDOWS_DATA_TYPE_CODES &&
            (kind == PartitionKind.Other || kind == PartitionKind.Windows)
        return when {
            code == "EF00" || key == "esp" -> PartitionTypeGroup.Esp
            key == "windows" || key == "msr" || windowsDataCode ||
                code == WINDOWS_MSR_TYPE_CODE || kind == PartitionKind.Windows ->
                PartitionTypeGroup.Windows
            key == "super" || key == "userdata" || code == "A03A" ||
                code.startsWith("A") ||
                (kind != PartitionKind.Other && kind != PartitionKind.Reserved) ->
                PartitionTypeGroup.Android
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

    // ===== fixup15：首页构成条角色维度 =====

    /**
     * 角色归类（构成条维度）。判定序=ESP→Windows→super→userdata→Linux→macOS→
     * Android 小分区（A03A 非 userdata）→Other；未核 oem 行=Other（识别不全先不管）。
     */
    fun partRole(byName: String?, name: String, typeCode: String): PartRole {
        val key = (byName ?: name).lowercase()
        val code = typeCode.uppercase()
        val kind = PartitionCatalog.meaning(name, listOfNotNull(byName), code).kind
        val windowsDataCode = code in WINDOWS_DATA_TYPE_CODES &&
            (kind == PartitionKind.Other || kind == PartitionKind.Windows)
        return when {
            code == "EF00" || key == "esp" -> PartRole.Esp
            key == "windows" || key == "msr" || windowsDataCode ||
                code == WINDOWS_MSR_TYPE_CODE || kind == PartitionKind.Windows ->
                PartRole.Windows
            key == "super" -> PartRole.Super
            key == "userdata" -> PartRole.Userdata
            code in LINUX_TYPE_CODES || key.contains("linux") -> PartRole.Linux
            code in MACOS_TYPE_CODES ||
                key.contains("mac") || key.contains("apple") || key.contains("hfs") -> PartRole.Macos
            code == "A03A" || (code.startsWith("A") && code != "A03A") ||
                (kind != PartitionKind.Other && kind != PartitionKind.Reserved) ->
                PartRole.AndroidSmall
            else -> PartRole.Other
        }
    }

    /** 角色聚合构成条段（组序固定；全零角色省略，调用方回落标注）。 */
    fun roleDonutSegments(rows: List<PartitionRow>): List<DonutSegment> {
        val sums = mutableMapOf<PartRole, Long>()
        rows.forEach { row ->
            val role = partRole(row.byName, row.name, row.typeCode)
            sums[role] = (sums[role] ?: 0L) + row.sizeBytes
        }
        return PartRole.entries.mapNotNull { role ->
            val bytes = sums[role]
            if (bytes == null || bytes <= 0L) null else DonutSegment(
                group = role.coarseGroup,
                label = roleLabel(role),
                bytes = bytes,
                role = role,
            )
        }
    }

    /**
     * 首页分区总览的单分区段：每个 by-name 分区各占一段，按角色顺序聚拢
     * （小分区→super→userdata→ESP→Windows→Linux→macOS→其他），角色内按名称排序。
     * 与 roleDonutSegments 的角色聚合不同，这个函数保留每个分区的独立色段与标识。
     */
    fun partitionSegments(rows: List<PartitionRow>): List<DonutSegment> =
        rows.distinctBy { it.physicalTarget }
            .map { row ->
                val role = partRole(row.byName, row.name, row.typeCode)
                DonutSegment(
                    group = typeGroup(row.byName, row.name, row.typeCode),
                    label = row.name,
                    bytes = row.sizeBytes,
                    role = role,
                    key = row.id,
                )
            }
            .sortedWith(
                compareBy<DonutSegment>(
                    { it.role?.ordinal ?: Int.MAX_VALUE },
                    { it.label.lowercase() },
                    { it.key.orEmpty() },
                ),
            )

    fun isEspPartition(row: PartitionRow): Boolean =
        row.typeCode.equals("EF00", ignoreCase = true) || hasAlias(row, "esp")

    /** 可承载 Windows 系统/恢复数据的容量；MSR 与 ESP 不计入该容量。 */
    fun isWindowsDataPartition(row: PartitionRow): Boolean {
        val code = row.typeCode.uppercase()
        if (isEspPartition(row) || hasAlias(row, "msr") || code == WINDOWS_MSR_TYPE_CODE) return false
        val kind = PartitionCatalog.meaning(row.name, row.aliases, code).kind
        return hasAlias(row, "windows") ||
            (code in WINDOWS_DATA_TYPE_CODES &&
                (kind == PartitionKind.Other || kind == PartitionKind.Windows)) ||
            kind == PartitionKind.Windows
    }

    fun isNtfsVerified(row: PartitionRow): Boolean =
        row.filesystem.equals("NTFS", ignoreCase = true)

    private fun hasAlias(row: PartitionRow, alias: String): Boolean =
        sequenceOf(row.byName, row.name).plus(row.aliases.asSequence())
            .filterNotNull()
            .any { it.equals(alias, ignoreCase = true) }

    fun roleLabel(role: PartRole): String = when (role) {
        PartRole.AndroidSmall -> "Android 小分区"
        PartRole.Super -> "super"
        PartRole.Userdata -> "userdata"
        PartRole.Esp -> "ESP"
        PartRole.Windows -> "Windows"
        PartRole.Linux -> "Linux"
        PartRole.Macos -> "macOS"
        PartRole.Other -> "其他"
    }

    /** 角色→四组粗粒度映射（DonutSegment.group 兼容字段；构成条色板不走它）。 */
    private val PartRole.coarseGroup: PartitionTypeGroup get() = when (this) {
        PartRole.AndroidSmall, PartRole.Super, PartRole.Userdata -> PartitionTypeGroup.Android
        PartRole.Esp -> PartitionTypeGroup.Esp
        PartRole.Windows -> PartitionTypeGroup.Windows
        PartRole.Linux, PartRole.Macos, PartRole.Other -> PartitionTypeGroup.Other
    }
}
