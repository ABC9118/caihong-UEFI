package com.caihong.flashshell.data

import java.io.File

/**
 * 分区 live 只读通道（0.1 新增）。三级口径（探测报告 §6.4 双通道裁定）：
 *
 * ① [/proc/partitions]——世界可读，**零权限零 root**（Linux /proc 全局可读），
 *   给出 sda1–17 的 #blocks 实测尺寸（与 fixture 同源实测值）；
 * ② by-name 枚举——/dev/block/by-name 目录读取，无 root 可能失败→优雅降级标注；
 * ③ GPT 详情（类型码/名称/起止扇区）——需 root，经 [com.caihong.flashshell.engine.RootExec]
 *   白名单命令 `sgdisk --print`（设备自带 sgdisk 权威读，探测报告 §5.1 实证）。
 *
 * 全部为只读探针，无任何写/挂载/格式化语义。
 */
object LivePartitionSource {

    data class ProcRow(val name: String, val sizeBytes: Long)

    /** /proc/partitions 解析（major minor #blocks name；#blocks×1024=字节）。 */
    fun procPartitions(): List<ProcRow> {
        val rows = mutableListOf<ProcRow>()
        runCatching {
            File("/proc/partitions").forEachLine { line ->
                val parts = line.trim().split(Regex("\\s+"))
                if (parts.size >= 4) {
                    val blocks = parts[2].toLongOrNull()
                    if (blocks != null) rows += ProcRow(parts[3], blocks * 1024L)
                }
            }
        }
        return rows
    }

    /** sda 分区行（sda1..sda17；含盘行 sda 与 dm/loop 行剔除）。 */
    fun sdaPartitions(): List<ProcRow> =
        procPartitions().filter { Regex("^sd\\d+$").matches(it.name) }

    /** by-name 枚举（无 root 可能失败→null=降级标注）。 */
    fun byNameMap(): Map<String, String>? = runCatching {
        File("/dev/block/by-name").listFiles()
            ?.filter { it.isDirectory.not() }
            ?.associate { it.name to (it.canonicalFile.name.takeIf { n -> n != it.name } ?: it.name) }
            ?.filterValues { Regex("^sd\\d+$").matches(it) }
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
