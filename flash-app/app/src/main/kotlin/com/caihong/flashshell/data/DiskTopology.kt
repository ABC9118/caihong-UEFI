package com.caihong.flashshell.data

/** 文件系统类型（由分区首扇区魔数或 blkid 探测得出）。 */
enum class FsKind(val label: String, val mountType: String?) {
    Ntfs("NTFS", "ntfs"),
    Fat32("FAT32", "vfat"),
    Ext4("ext4", "ext4"),
    Raw("RAW", null),
    Unknown("未知", null),
}

/** 整盘视图里的一个 GPT 条目。locked=系统分区：只读展示，不可被磁盘管理改写。 */
data class DiskPartition(
    val index: Int,
    val name: String,
    val typeCode: String,
    val startLba: Long,
    val endLba: Long,
    val fs: FsKind,
    val locked: Boolean,
)

/** 未分配扇区区间（闭区间）。 */
data class DiskGap(val startLba: Long, val endLba: Long)

/**
 * 整盘拓扑（纯数据）：`sgdisk --print` 全表 + 文件系统探测结果。
 * 可写范围 = userdata 结束扇区之后；userdata 及之前的分区一律 locked。
 */
data class DiskTopology(
    val diskPath: String,
    val totalSectors: Long,
    val sectorBytes: Long,
    val firstUsable: Long,
    val lastUsable: Long,
    val partitions: List<DiskPartition>,
    val gaps: List<DiskGap>,
    val lockedThroughLba: Long,
) {
    val totalBytes: Long get() = totalSectors * sectorBytes
    val writable: Boolean get() = lockedThroughLba >= 0L

    fun partitionAt(index: Int): DiskPartition? = partitions.firstOrNull { it.index == index }

    fun bytesOf(p: DiskPartition): Long =
        (p.endLba - p.startLba + 1).coerceAtLeast(0L) * sectorBytes

    fun bytesOf(g: DiskGap): Long =
        (g.endLba - g.startLba + 1).coerceAtLeast(0L) * sectorBytes

    /** userdata 之后的空闲段（可新建分区的范围）。 */
    fun writableGaps(): List<DiskGap> =
        if (!writable) emptyList() else gaps.filter { it.startLba > lockedThroughLba }

    /** 只展示 userdata 及其后的分区；userdata 之前的分区不显示。 */
    val visiblePartitions: List<DiskPartition>
        get() = if (!writable) partitions
        else partitions.filter { it.startLba > lockedThroughLba || it.endLba == lockedThroughLba }

    /** 展示范围起点 = userdata 的起始扇区；无 userdata 时退回 firstUsable。 */
    val mapStartLba: Long
        get() = visiblePartitions.firstOrNull()?.startLba ?: firstUsable

    fun nextFreeIndex(): Int? = (1..128).firstOrNull { i -> partitions.none { it.index == i } }

    companion object {
        const val SECTOR_BYTES = 4096L
        const val ALIGN_SECTORS = 256L
    }
}

object DiskTopologyBuilder {
    const val LOCKED_NONE = -1L

    /**
     * 从 sgdisk 摘要 + 各分区文件系统探测结果构造整盘拓扑。
     * userdata 不存在时整盘锁定（writable=false，所有分区 locked）。
     */
    fun build(
        summary: LivePartitionSource.GptSummary,
        diskPath: String,
        fsByIndex: Map<Int, FsKind>,
        userdataName: String = "userdata",
    ): DiskTopology {
        val sector = summary.sectorBytes.coerceAtLeast(1L)
        val firstUsable = summary.firstUsableSector.coerceAtLeast(0L)
        val lastUsable = summary.lastUsableSector.coerceAtLeast(firstUsable)
        val sorted = summary.entries.sortedBy { it.startSector }
        val userdata = sorted.firstOrNull { it.name.equals(userdataName, ignoreCase = true) }
        val lockedThrough = userdata?.endSector ?: LOCKED_NONE
        val partitions = sorted.map { e ->
            DiskPartition(
                index = e.index,
                name = e.name,
                typeCode = e.code.uppercase(),
                startLba = e.startSector,
                endLba = e.endSector,
                fs = fsByIndex[e.index] ?: FsKind.Unknown,
                locked = userdata == null || e.startSector <= lockedThrough,
            )
        }
        val gaps = gapsOf(sorted.map { it.startSector to it.endSector }, firstUsable, lastUsable)
        return DiskTopology(
            diskPath = diskPath,
            totalSectors = summary.totalSectors,
            sectorBytes = sector,
            firstUsable = firstUsable,
            lastUsable = lastUsable,
            partitions = partitions,
            gaps = gaps,
            lockedThroughLba = lockedThrough,
        )
    }

    /** [first, last] 内未被任何分区占用的扇区区间。 */
    fun gapsOf(occupied: List<Pair<Long, Long>>, first: Long, last: Long): List<DiskGap> {
        if (last < first) return emptyList()
        val out = mutableListOf<DiskGap>()
        var cursor = first
        occupied.sortedBy { it.first }.forEach { (s, e) ->
            if (e < first || s > last) return@forEach
            if (s > cursor) out += DiskGap(cursor, minOf(s - 1, last))
            if (e + 1 > cursor) cursor = e + 1
        }
        if (cursor <= last) out += DiskGap(cursor, last)
        return out.filter { it.startLba <= it.endLba }
    }

    fun typeLabel(code: String): String = when (code.uppercase()) {
        "0700" -> "Basic data"
        "EF00" -> "EFI System"
        "0C01" -> "MS reserved"
        "8300" -> "Linux filesystem"
        "8200" -> "Linux swap"
        "2700" -> "Windows RE"
        "8E00" -> "Linux LVM"
        "FD00" -> "Linux RAID"
        "EF02" -> "BIOS boot"
        else -> "GPT $code"
    }

    fun alignUp(lba: Long): Long =
        ((lba + DiskTopology.ALIGN_SECTORS - 1) / DiskTopology.ALIGN_SECTORS) * DiskTopology.ALIGN_SECTORS

    /** 分区展示名：空名显示 "(无名称)"。 */
    fun displayName(p: DiskPartition): String = p.name.ifBlank { "(无名称)" }
}
