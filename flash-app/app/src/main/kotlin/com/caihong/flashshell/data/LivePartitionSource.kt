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
 * ② by-name 枚举——/dev/block/by-name 目录读取，无 root 可能失败→优雅降级标注；
 * ③ 全盘 GPT 详情（类型码/名称/起止扇区）——需 root，对 /sys/class/block 枚举出的每张
 *   物理盘执行 `sgdisk --print`。本机校准为 sda..sdf 六张表，共 142 个物理分区。
 *
 * 全部为只读探针，无任何写/挂载/格式化语义。
 */
object LivePartitionSource {

    data class ProcRow(val name: String, val sizeBytes: Long)

    /** 分区数据源：直接 proc → sysfs → root proc → fixture 回落。 */
    enum class PartitionSource { Proc, Sysfs, RootProc, RootGpt, Fixture }

    /** live 读失败诊断（fail 上屏用，如实计数不编造）。 */
    data class LiveDiagnostic(
        val procRows: Int,
        val sysfsRows: Int,
        val byNameOk: Boolean,
        val blockDevices: Int = 0,
        val gptTables: Int = 0,
        val gptPartitions: Int = 0,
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

    /** by-name 指向的物理分区，captures 1=整盘、2=可选 p 前缀、3=分区号。 */
    private val PARTITION_TARGET_RE = Regex("^(sd[a-z]+|mmcblk\\d+|nvme\\d+n\\d+)(p?)(\\d+)$")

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
    )

    /** by-name 直接目录枚举 → 每张物理分区节点的全部别名。 */
    fun byNameMap(): Map<String, List<String>>? {
        val direct = runCatching {
            File("/dev/block/by-name").listFiles()
                ?.filter { it.isDirectory.not() }
                ?.mapNotNull { node ->
                    val target = runCatching { node.canonicalFile.name }.getOrNull()
                    if (target != null && PARTITION_TARGET_RE.matches(target)) {
                        target to node.name
                    } else {
                        null
                    }
                }
                ?.groupBy({ it.first }, { it.second })
                ?.mapValues { (_, names) -> names.sorted() }
        }.getOrNull()
        if (!direct.isNullOrEmpty()) return direct

        return when (val result = RootExec.run(RootCommand.ListBlockByName)) {
            is RootResult.Ok -> parseByNameListing(result.stdout).takeIf { it.isNotEmpty() }
            else -> null
        }
    }

    /** 纯函数：解析 `ls -l /dev/block/by-name`；返回 target(sde13) → aliases。 */
    fun parseByNameListing(text: String): Map<String, List<String>> {
        val link = Regex("^\\S+\\s+\\S+\\s+\\S+\\s+\\S+\\s+\\S+\\s+\\S+\\s+\\S+\\s+(\\S+)\\s+->\\s+/dev/block/([^\\s/]+)\\s*$")
        return text.lineSequence().mapNotNull { line ->
            link.matchEntire(line.trim())?.let { match ->
                val alias = match.groupValues[1]
                val target = match.groupValues[2]
                if (PARTITION_TARGET_RE.matches(target)) target to alias else null
            }
        }.toList()
            .groupBy({ it.first }, { it.second })
            .mapValues { (_, names) -> names.sorted() }
    }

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
