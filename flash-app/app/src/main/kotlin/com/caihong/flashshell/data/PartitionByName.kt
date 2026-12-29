package com.caihong.flashshell.data

/**
 * `/dev/block/by-name` 目录项到统一分区行的纯映射。
 *
 * 分区页与首页共用这一份口径：目录里每个别名各占一行，不按底层 target 合并；
 * 首页构成条只剔除 `sda -> sda` 这类整盘节点，保留 super、userdata 与全部小分区。
 */
object PartitionByName {
    fun isWholeDisk(entry: LivePartitionSource.ByNameEntry): Boolean =
        entry.alias == entry.target &&
            LivePartitionSource.PHYSICAL_DISK_NAME_RE.matches(entry.target)

    fun rows(entries: List<LivePartitionSource.ByNameEntry>): List<PartitionRow> {
        val aliasesByTarget = entries.groupBy({ it.target }, { it.alias })
            .mapValues { (_, aliases) -> aliases.sorted() }
        return entries.mapIndexed { index, entry ->
            val location = LivePartitionSource.targetLocation(entry.target)
            val disk = location?.disk ?: entry.target
            val partitionNumber = location?.partitionNumber ?: (index + 1)
            val aliases = aliasesByTarget[entry.target] ?: listOf(entry.alias)
            val meaning = PartitionCatalog.meaning(entry.alias, aliases, entry.typeCode)
            PartitionRow(
                index = index + 1,
                name = entry.alias,
                sizeBytes = entry.sizeBytes,
                typeCode = entry.typeCode,
                byName = entry.alias,
                note = meaning.description,
                disk = disk,
                partitionNumber = partitionNumber,
                aliases = aliases,
                idOverride = entry.alias,
                physicalTarget = entry.target,
                filesystem = entry.filesystem,
            )
        }
    }

    /** 首页构成条的数据行：排除整盘节点，保留所有可读分区别名。 */
    fun partitionRows(entries: List<LivePartitionSource.ByNameEntry>): List<PartitionRow> =
        rows(entries).filterIndexed { index, _ -> !isWholeDisk(entries[index]) }

    /**
     * 物理分区总量近似（显示用）：同一 target 的别名只计一次，整盘节点本身不计入，
     * 避免把 `sda` 整盘容量与其分区容量重复相加。
     */
    fun physicalBytes(entries: List<LivePartitionSource.ByNameEntry>): Long =
        entries
            .filterNot { isWholeDisk(it) }
            .distinctBy { it.target }
            .sumOf { it.sizeBytes.coerceAtLeast(0L) }

    /** 首页/分区轨摘要展示的主盘容量：优先 `sda` 整盘节点，缺失时退回物理分区总量。 */
    fun primaryDiskBytes(entries: List<LivePartitionSource.ByNameEntry>): Long =
        entries
            .firstOrNull { it.alias == "sda" && isWholeDisk(it) && it.sizeBytes > 0L }
            ?.sizeBytes
            ?: physicalBytes(entries).coerceAtLeast(1L)
}
