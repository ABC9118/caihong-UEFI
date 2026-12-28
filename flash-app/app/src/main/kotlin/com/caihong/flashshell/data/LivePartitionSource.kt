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
 * ③ GPT 详情（类型码/名称/起止扇区）——需 root，经 [com.caihong.flashshell.engine.RootExec]
 *   白名单命令 `sgdisk --print`（设备自带 sgdisk 权威读，探测报告 §5.1 实证）。
 *
 * 全部为只读探针，无任何写/挂载/格式化语义。
 */
object LivePartitionSource {

    data class ProcRow(val name: String, val sizeBytes: Long)

    /** 分区数据源：直接 proc → sysfs → root proc → fixture 回落。 */
    enum class PartitionSource { Proc, Sysfs, RootProc, Fixture }

    /** live 读失败诊断（fail 上屏用，如实计数不编造）。 */
    data class LiveDiagnostic(val procRows: Int, val sysfsRows: Int, val byNameOk: Boolean)

    /**
     * sda 分区名形态（sd + 盘字母 + 分区号 = sda1；实测名写死守卫）。
     * CI 批 1 轮 2 测试实证：旧 ^sd\d+$ 对 sda1 零匹配（缺盘字母位）= sdaPartitions 恒空 =
     * 0.1「live 读失败」真根因（≥13 行阈值门静默吞掉，一直 fixture 回落不报错）。
     * 三通道（proc/sysfs/by-name）共用此常量，形态假设不再漂移。
     */
    val SDA_NAME_RE = Regex("^sd[a-z]\\d+$")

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

    /** live 读失败诊断（三行上屏：proc 行数/sysfs 行数/by-name 在位）。 */
    fun diagnose(): LiveDiagnostic =
        LiveDiagnostic(procRows = sdaPartitions().size, sysfsRows = sysfsSdaPartitions().size, byNameOk = byNameMap() != null)

    /** by-name 枚举（无 root 可能失败→null=降级标注；目标名形态 sdaN，同 SDA_NAME_RE）。 */
    fun byNameMap(): Map<String, String>? = runCatching {
        File("/dev/block/by-name").listFiles()
            ?.filter { it.isDirectory.not() }
            ?.associate { it.name to (it.canonicalFile.name.takeIf { n -> n != it.name } ?: it.name) }
            ?.filterValues { SDA_NAME_RE.matches(it) }
    }.getOrNull()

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
    )

    /** sgdisk --print 输出解析（行形态："15 84205340 84467483 1024 MiB EF00 esp"）。 */
    fun parseSgdiskPrint(text: String): GptSummary? {
        val entries = mutableListOf<GptEntry>()
        var diskSizeText = "—"
        var sectorSizeText = "—"
        var freeTailText = "—"
        text.lineSequence().forEach { line ->
            val row = Regex(
                "^\\s*(\\d+)\\s+(\\d+)\\s+(\\d+)\\s+([\\d.]+)\\s+(KiB|MiB|GiB|TiB)\\s+([0-9A-Fa-f]{4})\\s+(.+?)\\s*$",
            ).matchEntire(line)
            if (row != null) {
                entries += GptEntry(
                    row.groupValues[1].toInt(),
                    row.groupValues[2].toLong(),
                    row.groupValues[3].toLong(),
                    "${row.groupValues[4]} ${row.groupValues[5]}",
                    row.groupValues[6].uppercase(),
                    row.groupValues[7],
                )
            } else if (line.startsWith("Disk /dev/")) {
                diskSizeText = line.substringAfter(":", "").trim()
            } else if (line.contains("Sector size")) {
                sectorSizeText = line.substringAfter(":").trim()
            } else if (line.startsWith("Total free space")) {
                freeTailText = line.substringAfter("is").trim()
            }
        }
        return entries.takeIf { it.isNotEmpty() }?.let {
            GptSummary(diskSizeText, sectorSizeText, it.size, freeTailText, it)
        }
    }
}
