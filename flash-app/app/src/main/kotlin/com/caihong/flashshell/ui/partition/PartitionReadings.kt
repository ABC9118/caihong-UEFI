package com.caihong.flashshell.ui.partition

import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import com.caihong.flashshell.data.HomeMath
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.data.PartitionCatalog
import com.caihong.flashshell.data.PartitionFixture
import com.caihong.flashshell.data.PartitionGroups
import com.caihong.flashshell.data.PartitionRow
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

data class DiskPartitionReading(
    val diskName: String,
    val totalBytes: Long,
    val sectorBytes: Long,
    val firstUsableSector: Long,
    val lastUsableSector: Long,
    val tailFreeBytes: Long,
    val rows: List<PartitionRow>,
    val gpt: LivePartitionSource.GptSummary?,
    val segments: List<PartitionGroups.LineSegment>,
)

/**
 * 分区页读数单源。
 *
 * 主数据源=`/dev/block/by-name` 的逐条目录项：144 个别名分别保留，不按底层 target 合并。
 * 大小从 `/sys/class/block/<target>/size` 读取；只有 by-name 目录彻底不可读时才回落 fixture。
 */
data class PartitionReading(
    val alignedRows: List<PartitionRow>,
    val groups: List<PartitionGroups.RowGroup>,
    val gptSummary: LivePartitionSource.GptSummary?,
    val gptFromRoot: Boolean,
    val diskTotalBytes: Long,
    val allocatedBytes: Long,
    val tailFreeBytes: Long,
    val segments: List<PartitionGroups.LineSegment>,
    val channel: LivePartitionSource.PartitionSource,
    val diag: LivePartitionSource.LiveDiagnostic,
    val disks: List<DiskPartitionReading>,
)

/** 分区页读数（refreshKey 递增触发重读；组装期=null=加载态）。 */
@Composable
fun rememberPartitionReading(refreshKey: Int = 0): PartitionReading? {
    var reading by remember(refreshKey) { mutableStateOf<PartitionReading?>(null) }
    LaunchedEffect(refreshKey) {
        reading = withContext(Dispatchers.IO) { assemblePartitionReading() }
    }
    return reading
}

fun assemblePartitionReading(): PartitionReading {
    val byNameEntries = LivePartitionSource.readByNameEntries()
    if (byNameEntries.isNotEmpty()) return assembleByNameReading(byNameEntries)

    val rows = PartitionFixture.PARTITIONS
    val total = PartitionFixture.TOTAL_BYTES
    val tail = PartitionFixture.DISK_FREE_TAIL_SECTORS.toLong() * PartitionFixture.SECTOR_BYTES
    val fallbackDisk = DiskPartitionReading(
        diskName = "sda",
        totalBytes = total,
        sectorBytes = PartitionFixture.SECTOR_BYTES.toLong(),
        firstUsableSector = PartitionFixture.FIRST_USABLE_SECTOR.toLong(),
        lastUsableSector = PartitionFixture.LAST_USABLE_SECTOR.toLong(),
        tailFreeBytes = tail,
        rows = rows,
        gpt = null,
        segments = PartitionGroups.lineSegments(
            rows = rows,
            gpt = null,
            diskTotalSectors = PartitionFixture.DISK_TOTAL_SECTORS.toLong(),
            tailFreeSectors = PartitionFixture.DISK_FREE_TAIL_SECTORS.toLong(),
        ),
    )
    return PartitionReading(
        alignedRows = rows,
        groups = PartitionGroups.groupRows(rows),
        gptSummary = null,
        gptFromRoot = false,
        diskTotalBytes = total,
        allocatedBytes = total - tail,
        tailFreeBytes = tail,
        segments = fallbackDisk.segments,
        channel = LivePartitionSource.PartitionSource.Fixture,
        diag = LivePartitionSource.diagnose(tables = emptyList()),
        disks = listOf(fallbackDisk),
    )
}

/** 纯映射：每个 by-name 目录项生成一行，行 ID 使用别名，确保 144 项均可独立选择。 */
fun byNameRows(entries: List<LivePartitionSource.ByNameEntry>): List<PartitionRow> =
    entries.mapIndexed { index, entry ->
        val (disk, partitionNumber) = targetLocation(entry.target, index + 1)
        val meaning = PartitionCatalog.meaning(entry.alias, listOf(entry.alias), "")
        PartitionRow(
            index = index + 1,
            name = entry.alias,
            sizeBytes = entry.sizeBytes,
            typeCode = "",
            byName = entry.alias,
            note = meaning.description,
            disk = disk,
            partitionNumber = partitionNumber,
            aliases = listOf(entry.alias),
            idOverride = entry.alias,
        )
    }

private fun assembleByNameReading(
    entries: List<LivePartitionSource.ByNameEntry>,
): PartitionReading {
    val rows = byNameRows(entries)
    val aliasesByTarget = entries.groupBy({ it.target }, { it.alias })
    val physicalRows = entries
        .distinctBy { it.target }
        .mapIndexed { index, entry ->
            val (disk, partitionNumber) = targetLocation(entry.target, index + 1)
            PartitionRow(
                index = index + 1,
                name = aliasesByTarget[entry.target]?.firstOrNull() ?: entry.alias,
                sizeBytes = entry.sizeBytes.takeIf { it > 0L } ?: 1L,
                typeCode = "",
                byName = entry.alias,
                note = null,
                disk = disk,
                partitionNumber = partitionNumber,
                aliases = aliasesByTarget[entry.target].orEmpty(),
                idOverride = entry.target,
            )
        }
    val totalBytes = physicalRows.sumOf { it.sizeBytes }.coerceAtLeast(1L)
    val totalSectors = (totalBytes / PartitionFixture.SECTOR_BYTES).coerceAtLeast(1L)
    val segments = PartitionGroups.lineSegments(
        rows = physicalRows,
        gpt = null,
        diskTotalSectors = totalSectors,
        tailFreeSectors = 0L,
        firstUsable = 0L,
    )
    val disk = DiskPartitionReading(
        diskName = "by-name",
        totalBytes = totalBytes,
        sectorBytes = PartitionFixture.SECTOR_BYTES.toLong(),
        firstUsableSector = 0L,
        lastUsableSector = totalSectors,
        tailFreeBytes = 0L,
        rows = physicalRows,
        gpt = null,
        segments = segments,
    )
    return PartitionReading(
        alignedRows = rows,
        groups = PartitionGroups.groupRows(rows),
        gptSummary = null,
        gptFromRoot = false,
        diskTotalBytes = totalBytes,
        allocatedBytes = totalBytes,
        tailFreeBytes = 0L,
        segments = segments,
        channel = LivePartitionSource.PartitionSource.ByName,
        diag = LivePartitionSource.LiveDiagnostic(
            procRows = 0,
            sysfsRows = rows.count { it.sizeBytes > 0L },
            byNameOk = true,
            blockDevices = physicalRows.map { it.disk }.distinct().size,
            byNameNodes = rows.size,
        ),
        disks = listOf(disk),
    )
}

private fun targetLocation(target: String, fallbackNumber: Int): Pair<String, Int> {
    val match = Regex("^(sd[a-z]+|mmcblk\\d+|nvme\\d+n\\d+)(p?)(\\d+)$")
        .matchEntire(target)
    return if (match == null) {
        target to fallbackNumber
    } else {
        match.groupValues[1] to match.groupValues[3].toInt()
    }
}
