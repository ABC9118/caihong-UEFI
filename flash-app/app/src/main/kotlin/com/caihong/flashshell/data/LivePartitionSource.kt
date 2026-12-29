package com.caihong.flashshell.data

import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootResult
import java.io.File

/**
 * 分区 live 只读通道（0.1 新增）。三级口径（探测报告 §6.4 双通道裁定）：
 *
 * ① [/proc/partitions]——优先世界可读；部分 ROM 的 app SELinux 域拒绝直接读取时，
 *   经已授权 RootGate 走只读 `su -c cat /proc/partitions` 后备；
 * ② by-name 枚举——/dev/block/by-name 每个符号链接逐项保留，作为分区页主数据源；
 * ③ 全盘 GPT 详情（类型码/名称/起止扇区）——需 root，对 /sys/class/block 枚举出的每张
 *   物理盘执行 `sgdisk --print`。本机校准为 sda..sdf 六张表，共 142 个物理分区。
 *
 * 全部为只读探针，无任何写/挂载/格式化语义。
 */
object LivePartitionSource {

    data class ProcRow(val name: String, val sizeBytes: Long)

    /** 分区数据源：by-name 目录逐节点 → GPT 诊断 → fixture 回落。 */
    enum class PartitionSource { ByName, Proc, Sysfs, RootProc, RootGpt, Fixture }

    /** live 读失败诊断（fail 上屏用，如实计数不编造）。 */
    data class LiveDiagnostic(
        val procRows: Int,
        val sysfsRows: Int,
        val byNameOk: Boolean,
        val blockDevices: Int = 0,
        val gptTables: Int = 0,
        val gptPartitions: Int = 0,
        val byNameNodes: Int = 0,
    )

    /**
     * sda 分区名形态（sd + 盘字母 + 分区号 = sda1；实测名写死守卫）。
     * CI 批 1 轮 2 测试实证：旧 ^sd\d+$ 对 sda1 零匹配（缺盘字母位）= sdaPartitions 恒空 =
     * 0.1「live 读失败」真根因（≥13 行阈值门静默吞掉，一直 fixture 回落不报错）。
     * 三通道（proc/sysfs/by-name）共用此常量，形态假设不再漂移。
     */
    val SDA_NAME_RE = Regex("^sd[a-z]\\d+$")

    /** 物理整盘名（不含 sda1 这类分区）；同时覆盖常见 eMMC/NVMe 命名。 */
    val PHYSICAL_DISK_NAME_RE = Regex("^(sd[a-z]+|mmcblk\\d+|nvme\\d+n\\d+)$")

    /** 纯函数：/proc/partitions 解析（major minor #blocks name；#blocks×1024=字节）。 */
    fun parseProcPartitions(text: String): List<ProcRow> {
        val rows = mutableListOf<ProcRow>()
        text.lineSequence().forEach { line ->
            val parts = line.trim().split(Regex("\\s+"))
            if (parts.size >= 4) {
                val blocks = parts[2].toLongOrNull()
                if (blocks != null) rows += ProcRow(parts[3], blocks * 1024L)
            }
        }
        return rows
    }

    /** 纯函数：从 proc 文本提取 sda 分区行（盘行/dm/loop 剔除）。 */
    fun parseSdaPartitions(text: String): List<ProcRow> =
        parseProcPartitions(text).filter { SDA_NAME_RE.matches(it.name) }

    /** /proc/partitions 直接读取（世界可读优先，失败交给 root 后备）。 */
    fun procPartitions(): List<ProcRow> =
        runCatching { parseProcPartitions(File("/proc/partitions").readText()) }
            .getOrDefault(emptyList())

    /** sda 分区行（sda1..sda17；含盘行 sda 与 dm/loop 行剔除）。 */
    fun sdaPartitions(): List<ProcRow> = runCatching {
        parseSdaPartitions(File("/proc/partitions").readText())
    }.getOrDefault(emptyList())

    /** Root 后备：只读 `cat /proc/partitions`，仅经白名单 RootCommand。 */
    fun rootSdaPartitions(): List<ProcRow> = when (val result = RootExec.run(RootCommand.ReadProcPartitions)) {
        is RootResult.Ok -> parseSdaPartitions(result.stdout)
        else -> emptyList()
    }

    /** 二级通道：/sys/block/sda/sdaN/size 枚举（世界可读，零权限零 root；size=512B 扇区数）。 */
    fun sysfsSdaPartitions(): List<ProcRow> = parseSysfsSda(
        entries = runCatching { File("/sys/block/sda").listFiles { d -> d.isDirectory } }
            .getOrNull()?.map { it.name }.orEmpty(),
        sizeText = { name ->
            runCatching { File("/sys/block/sda/$name/size").readText().trim() }.getOrNull()
        },
    )

    /** 纯函数：sysfs 枚举 → 分区行（SDA_NAME_RE 过滤；size 数字 × 512；坏值跳过）。 */
    fun parseSysfsSda(entries: List<String>, sizeText: (String) -> String?): List<ProcRow> =
        entries.filter { SDA_NAME_RE.matches(it) }.mapNotNull { name ->
            sizeText(name)?.toLongOrNull()?.let { ProcRow(name, it * 512L) }
        }

    /** 分区数据源判定（≥13 行=宽松门，防 OEM 行缺失误判；fixture 回落不编造）。 */
    fun sdaPartitionsWithFallback(): Pair<List<ProcRow>, PartitionSource> {
        val proc = sdaPartitions()
        if (proc.size >= 13) return proc to PartitionSource.Proc
        val sysfs = sysfsSdaPartitions()
        if (sysfs.size >= 13) return sysfs to PartitionSource.Sysfs
        val rootProc = rootSdaPartitions()
        if (rootProc.size >= 13) return rootProc to PartitionSource.RootProc
        return emptyList<ProcRow>() to PartitionSource.Fixture
    }

    /** /sys/class/block 中的物理整盘；分区项名字带数字，不会混入。 */
    fun physicalDiskNames(): List<String> = runCatching {
        File("/sys/class/block").listFiles()
            ?.map { it.name }
            ?.filter { PHYSICAL_DISK_NAME_RE.matches(it) }
            ?.sortedWith(compareBy<String> { it.takeWhile(Char::isLetter).length }.thenBy { it })
            .orEmpty()
    }.getOrDefault(emptyList())

    /** live 读失败诊断（proc/sysfs/by-name 与全盘 GPT 计数）。 */
    fun diagnose(
        byName: Map<String, List<String>>? = byNameMap(),
        tables: List<GptSummary> = emptyList(),
    ): LiveDiagnostic = LiveDiagnostic(
        procRows = sdaPartitions().size,
        sysfsRows = sysfsSdaPartitions().size,
        byNameOk = byName != null,
        blockDevices = physicalDiskNames().size,
        gptTables = tables.size,
        gptPartitions = tables.sumOf { it.entries.size },
        byNameNodes = byName?.values?.sumOf { it.size } ?: 0,
    )

    fun diagnose(snapshot: PartitionSnapshot): LiveDiagnostic = LiveDiagnostic(
        procRows = parseSdaPartitions(
            runCatching { File("/proc/partitions").readText() }.getOrDefault(""),
        ).size,
        sysfsRows = snapshot.entries.count { it.sizeBytes > 0L },
        byNameOk = snapshot.entries.isNotEmpty(),
        blockDevices = snapshot.tables.size,
        gptTables = snapshot.tables.size,
        gptPartitions = snapshot.tables.sumOf { it.entries.size },
        byNameNodes = snapshot.entries.size,
    )

    data class ByNameEntry(
        val alias: String,
        val target: String,
        val sizeBytes: Long,
        val typeCode: String = "",
        val gptStartSector: Long? = null,
        val gptEndSector: Long? = null,
        val sectorBytes: Long? = null,
        val filesystem: String? = null,
    )

    data class PartitionSnapshot(
        val entries: List<ByNameEntry>,
        val tables: List<GptSummary>,
    ) {
        fun gptFor(target: String): Pair<GptSummary, GptEntry>? {
            val location = targetLocation(target) ?: return null
            val table = tables.firstOrNull { it.diskName == location.disk } ?: return null
            val entry = table.entries.firstOrNull { it.index == location.partitionNumber } ?: return null
            return table to entry
        }
    }

    data class TargetLocation(val disk: String, val partitionNumber: Int)

    fun targetLocation(target: String): TargetLocation? {
        val match = Regex("^(sd[a-z]+|mmcblk\\d+|nvme\\d+n\\d+)(p?)(\\d+)$")
            .matchEntire(target) ?: return null
        return TargetLocation(
            disk = match.groupValues[1],
            partitionNumber = match.groupValues[3].toInt(),
        )
    }

    /**
     * /dev/block/by-name 目录中的完整节点清单。这里不按物理 target 去重：用户看到的是
     * 目录里真实存在的 144 条 by-name 节点，别名与底层分区必须一一保留。
     */
    fun readByNameEntries(): List<ByNameEntry> = readPartitionSnapshot().entries

    /** 搜索等只需要节点名时直接读取目录，避免不必要地触发 GPT/NTFS 探针。 */
    fun readByNameAliases(): List<String> =
        readBaseByNameEntries().map { it.alias }.distinct()

    /**
     * 单次刷新使用的统一快照：by-name 别名、root 域大小、GPT 类型/几何与 NTFS 签名。
     * 首页和分区表都消费这里，不再各自补读 sysfs 或使用不同的类型口径。
     */
    fun readPartitionSnapshot(): PartitionSnapshot {
        val base = readBaseByNameEntries()
        if (base.isEmpty()) return PartitionSnapshot(emptyList(), emptyList())

        val procSizes = procBlockSizes()
        val rootSizes = readRootBlockSizes()
        val sizes = procSizes + rootSizes
        val disks = base.mapNotNull { targetLocation(it.target)?.disk }
            .distinct()
            .ifEmpty { physicalDiskNames() }
        val tables = readAllGpt(disks)
        val preliminary = buildPartitionSnapshot(base, sizes, tables)
        val ntfsTargets = preliminary.entries
            .asSequence()
            .filterNot { isWholeDiskEntry(it) }
            .filter {
                it.typeCode.equals("0700", ignoreCase = true) ||
                    it.alias.equals("windows", ignoreCase = true)
            }
            .map { it.target }
            .distinct()
            .filter { target ->
                val alias = preliminary.entries.first { it.target == target }.alias
                hasNtfsSignature(alias)
            }
            .toSet()
        return buildPartitionSnapshot(base, sizes, tables, ntfsTargets)
    }

    private fun readBaseByNameEntries(): List<ByNameEntry> {
        val direct = runCatching {
            val directory = File("/dev/block/by-name")
            directory.listFiles()
                ?.mapNotNull { node ->
                    val target = runCatching { node.canonicalFile.name }.getOrNull()
                    if (target.isNullOrBlank() || !BLOCK_TARGET_RE.matches(target)) {
                        null
                    } else {
                        ByNameEntry(
                            alias = node.name,
                            target = target,
                            sizeBytes = 0L,
                        )
                    }
                }
                ?.sortedWith(BY_NAME_ORDER)
        }.getOrNull()
        if (!direct.isNullOrEmpty()) return direct

        return when (val result = RootExec.run(RootCommand.ListBlockByName)) {
            is RootResult.Ok -> parseByNameEntries(result.stdout)
            else -> emptyList()
        }
    }

    /** 纯映射：把大小、GPT 类型/几何和 NTFS 证据合入 by-name 别名，不改变条目数量。 */
    fun buildPartitionSnapshot(
        base: List<ByNameEntry>,
        sizesByTarget: Map<String, Long>,
        tables: List<GptSummary>,
        ntfsTargets: Set<String> = emptySet(),
    ): PartitionSnapshot {
        val byDisk = tables.associateBy { it.diskName }
        val entries = base.map { entry ->
            val location = targetLocation(entry.target)
            val table = location?.let { byDisk[it.disk] }
            val gpt = location?.let { loc ->
                table?.entries?.firstOrNull { it.index == loc.partitionNumber }
            }
            val gptBytes = if (gpt != null && table != null) table.bytesOf(gpt) else 0L
            entry.copy(
                sizeBytes = sizesByTarget[entry.target]?.takeIf { it > 0L }
                    ?: entry.sizeBytes.takeIf { it > 0L }
                    ?: gptBytes,
                typeCode = gpt?.code ?: entry.typeCode,
                gptStartSector = gpt?.startSector,
                gptEndSector = gpt?.endSector,
                sectorBytes = table?.sectorBytes,
                filesystem = if (entry.target in ntfsTargets) "NTFS" else entry.filesystem,
            )
        }
        return PartitionSnapshot(entries.sortedWith(BY_NAME_ORDER), tables)
    }

    private fun readRootBlockSizes(): Map<String, Long> =
        when (val result = RootExec.run(RootCommand.ReadBlockSizes)) {
            is RootResult.Ok -> parseBlockSizes(result.stdout)
            else -> emptyMap()
        }

    private fun procBlockSizes(): Map<String, Long> {
        val direct = runCatching { File("/proc/partitions").readText() }.getOrNull()
        val text = direct?.takeIf { it.isNotBlank() } ?: when (
            val result = RootExec.run(RootCommand.ReadProcPartitions)
        ) {
            is RootResult.Ok -> result.stdout
            else -> ""
        }
        return parseProcPartitions(text).associate { it.name to it.sizeBytes }
    }

    /** 纯函数：root 批量输出 `<target>\t<bytes>`。 */
    fun parseBlockSizes(text: String): Map<String, Long> =
        text.lineSequence().mapNotNull { raw ->
            val parts = raw.trim().split(Regex("\\s+"))
            if (parts.size < 2 || !BLOCK_TARGET_RE.matches(parts[0])) return@mapNotNull null
            val bytes = parts[1].toLongOrNull()?.takeIf { it > 0L } ?: return@mapNotNull null
            parts[0] to bytes
        }.toMap()

    private fun hasNtfsSignature(alias: String): Boolean =
        when (val result = RootExec.run(RootCommand.ReadFsSignature(alias))) {
            is RootResult.Ok -> result.stdout.startsWith("NTFS")
            else -> false
        }

    private fun isWholeDiskEntry(entry: ByNameEntry): Boolean =
        entry.alias == entry.target &&
            PHYSICAL_DISK_NAME_RE.matches(entry.target)

    /** 纯函数：逐条解析 `ls -l /dev/block/by-name`，绝不按 target 合并别名。 */
    fun parseByNameEntries(text: String): List<ByNameEntry> =
        text.lineSequence().mapNotNull { rawLine ->
            val line = rawLine.trim()
            val marker = line.lastIndexOf(" -> ")
            if (marker <= 0) return@mapNotNull null
            val left = line.substring(0, marker).trim().split(Regex("\\s+"))
            val alias = left.lastOrNull()?.takeIf { BY_NAME_ALIAS_RE.matches(it) }
                ?: return@mapNotNull null
            val targetPath = line.substring(marker + " -> ".length).trim()
            val target = targetPath.substringBefore(' ').trimEnd('/').substringAfterLast('/')
            if (!BLOCK_TARGET_RE.matches(target)) return@mapNotNull null
            ByNameEntry(alias, target, 0L)
        }.toList().sortedWith(BY_NAME_ORDER)

    /** by-name 直接目录枚举 → 每张物理分区节点的全部别名（诊断兼容口径）。 */
    fun byNameMap(): Map<String, List<String>>? =
        readByNameEntries().takeIf { it.isNotEmpty() }
            ?.groupBy({ it.target }, { it.alias })
            ?.mapValues { (_, names) -> names.sorted() }

    private val BLOCK_TARGET_RE = Regex("^[A-Za-z0-9_.-]{1,128}$")
    private val BY_NAME_ALIAS_RE = Regex("^[A-Za-z0-9_.-]{1,128}$")
    private val BY_NAME_ORDER = compareBy<ByNameEntry>(
        { naturalTargetKey(it.target) },
        { it.alias },
    )

    private fun naturalTargetKey(target: String): String {
        val match = Regex("^(.*?)(\\d+)$").matchEntire(target)
        return if (match == null) {
            target.padEnd(32, '0')
        } else {
            match.groupValues[1].padEnd(24, '0') +
                match.groupValues[2].padStart(8, '0')
        }
    }

    /** 纯函数：解析 `ls -l /dev/block/by-name`；返回 target(sde13) → aliases。 */
    fun parseByNameListing(text: String): Map<String, List<String>> =
        parseByNameEntries(text)
            .groupBy({ it.target }, { it.alias })
            .mapValues { (_, names) -> names.sorted() }

    data class GptEntry(
        val index: Int,
        val startSector: Long,
        val endSector: Long,
        val sizeText: String,
        val code: String,
        val name: String,
    )

    data class GptSummary(
        val diskSizeText: String,
        val sectorSizeText: String,
        val totalEntries: Int,
        val freeTailText: String,
        val entries: List<GptEntry>,
        val diskName: String = "sda",
        val totalSectors: Long = 0L,
        val sectorBytes: Long = 4096L,
        val firstUsableSector: Long = 0L,
        val lastUsableSector: Long = 0L,
        val freeSectors: Long = 0L,
    ) {
        fun bytesOf(entry: GptEntry): Long =
            (entry.endSector - entry.startSector + 1L).coerceAtLeast(0L) * sectorBytes
    }

    /**
     * sgdisk --print 输出解析（六张表均走同一解析器）。
     * 精确大小由起止扇区 × GPT 逻辑扇区实时计算，不采用显示值四舍五入后的文本。
     */
    fun parseSgdiskPrint(text: String, fallbackDiskName: String = "sda"): GptSummary? {
        val entries = mutableListOf<GptEntry>()
        var diskSizeText = "—"
        var sectorSizeText = "—"
        var freeTailText = "—"
        var diskName = fallbackDiskName
        var totalSectors = 0L
        var sectorBytes = 4096L
        var firstUsableSector = 0L
        var lastUsableSector = 0L
        var freeSectors = 0L
        val diskLine = Regex("^Disk /dev/block/([^:]+):\\s+(\\d+)\\s+sectors,\\s+(.+)$")
        val usableLine = Regex("^First usable sector is\\s+(\\d+),\\s+last usable sector is\\s+(\\d+)")
        val freeLine = Regex("^Total free space is\\s+(\\d+)\\s+sectors\\s+\\((.+)\\)$")
        text.lineSequence().forEach { rawLine ->
            val line = rawLine.trim()
            val disk = diskLine.matchEntire(line)
            val row = Regex(
                "^\\s*(\\d+)\\s+(\\d+)\\s+(\\d+)\\s+([\\d.]+)\\s+(bytes|KiB|MiB|GiB|TiB)\\s+([0-9A-Fa-f]{4})\\s+(.+?)\\s*$",
            ).matchEntire(rawLine)
            when {
                row != null -> entries += GptEntry(
                    row.groupValues[1].toInt(),
                    row.groupValues[2].toLong(),
                    row.groupValues[3].toLong(),
                    "${row.groupValues[4]} ${row.groupValues[5]}",
                    row.groupValues[6].uppercase(),
                    row.groupValues[7],
                )
                disk != null -> {
                    diskName = disk.groupValues[1]
                    totalSectors = disk.groupValues[2].toLong()
                    diskSizeText = disk.groupValues[3].trim()
                }
                line.contains("Sector size") -> {
                    sectorSizeText = line.substringAfter(":").trim()
                    sectorBytes = Regex("\\d+").find(sectorSizeText)?.value?.toLongOrNull()
                        ?.coerceAtLeast(512L) ?: 4096L
                }
                usableLine.containsMatchIn(line) -> {
                    val m = usableLine.matchEntire(line)!!
                    firstUsableSector = m.groupValues[1].toLong()
                    lastUsableSector = m.groupValues[2].toLong()
                }
                freeLine.containsMatchIn(line) -> {
                    val m = freeLine.matchEntire(line)!!
                    freeSectors = m.groupValues[1].toLong()
                    freeTailText = m.groupValues[1] + " sectors (" + m.groupValues[2].trim() + ")"
                }
            }
        }
        return entries.takeIf { it.isNotEmpty() }?.let {
            GptSummary(
                diskSizeText = diskSizeText,
                sectorSizeText = sectorSizeText,
                totalEntries = it.size,
                freeTailText = freeTailText,
                entries = it,
                diskName = diskName,
                totalSectors = totalSectors,
                sectorBytes = sectorBytes,
                firstUsableSector = firstUsableSector,
                lastUsableSector = lastUsableSector,
                freeSectors = freeSectors,
            )
        }
    }

    /** 读取全部物理盘 GPT；单盘失败不吞掉其他五张表。 */
    fun readAllGpt(disks: List<String> = physicalDiskNames()): List<GptSummary> =
        disks.mapNotNull { disk ->
            val path = "/dev/block/$disk"
            when (val result = RootExec.run(RootCommand.SgdiskPrintDisk(path))) {
                is RootResult.Ok -> parseSgdiskPrint(result.stdout, disk)
                else -> null
            }
        }
}
