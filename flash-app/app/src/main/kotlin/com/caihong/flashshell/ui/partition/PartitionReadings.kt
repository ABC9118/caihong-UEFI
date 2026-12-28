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
 * 有 root 时以每张物理盘的 `sgdisk --print` 为权威：名称、类型、精确大小和扇区几何全部来自
 * GPT，不再与 17 行 fixture 做索引对齐。只有全盘读取彻底失败时才显示 sda fixture。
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
    val byName = LivePartitionSource.byNameMap()
    val tables = LivePartitionSource.readAllGpt()
    if (tables.isNotEmpty()) {
        val diskReadings = tables.map { table ->
            val rows = table.entries.map { entry ->
                val aliases = byName?.get("${table.diskName}${entry.index}").orEmpty()
                val meaning = PartitionCatalog.meaning(entry.name, aliases, entry.code)
                PartitionRow(
                    index = entry.index,
                    name = entry.name,
                    sizeBytes = table.bytesOf(entry),
                    typeCode = entry.code,
                    byName = aliases.firstOrNull(),
                    note = meaning.description,
                    disk = table.diskName,
                    partitionNumber = entry.index,
                    aliases = aliases,
                )
            }
            val lastEnd = table.entries.maxOfOrNull { it.endSector } ?: table.firstUsableSector
            val tailFreeSectors = (table.lastUsableSector - lastEnd).coerceAtLeast(0L)
            val totalBytes = table.totalSectors.coerceAtLeast(
                table.lastUsableSector + table.freeSectors + 6L,
            ) * table.sectorBytes
            DiskPartitionReading(
                diskName = table.diskName,
                totalBytes = totalBytes,
                sectorBytes = table.sectorBytes,
                firstUsableSector = table.firstUsableSector,
                lastUsableSector = table.lastUsableSector,
                tailFreeBytes = tailFreeSectors * table.sectorBytes,
                rows = rows,
                gpt = table,
                segments = PartitionGroups.lineSegments(
                    rows = rows,
                    gpt = table,
                    diskTotalSectors = table.totalSectors,
                    tailFreeSectors = tailFreeSectors,
                    firstUsable = table.firstUsableSector,
                ),
            )
        }
        val allRows = diskReadings.flatMap { it.rows }
        val primary = diskReadings.firstOrNull { it.diskName == "sda" } ?: diskReadings.first()
        val allocated = (primary.totalBytes - primary.tailFreeBytes).coerceAtLeast(0L)
        return PartitionReading(
            alignedRows = allRows,
            groups = PartitionGroups.groupRows(allRows),
            gptSummary = primary.gpt,
            gptFromRoot = true,
            diskTotalBytes = primary.totalBytes,
            allocatedBytes = allocated,
            tailFreeBytes = primary.tailFreeBytes,
            segments = primary.segments,
            channel = LivePartitionSource.PartitionSource.RootGpt,
            diag = LivePartitionSource.diagnose(byName, tables),
            disks = diskReadings,
        )
    }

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
        diag = LivePartitionSource.diagnose(byName, emptyList()),
        disks = listOf(fallbackDisk),
    )
}
