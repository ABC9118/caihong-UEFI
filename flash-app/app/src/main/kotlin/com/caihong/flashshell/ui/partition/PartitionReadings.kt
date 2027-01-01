package com.caihong.flashshell.ui.partition

import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import com.caihong.flashshell.data.HomeMath
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.data.PartitionByName
import com.caihong.flashshell.data.PartitionFixture
import com.caihong.flashshell.data.PartitionGroups
import com.caihong.flashshell.data.PartitionRow
import com.caihong.flashshell.data.PartitionSnapshotStore
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File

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

/**
 * 分区页读数进程内缓存（批 3：重进秒开）。列表页与详情页共享同一缓存，
 * 打开详情不再触发第二次完整读取；手动刷新（refreshKey>0）保留加载态。
 */
object PartitionReadingCache {
    @Volatile
    var latest: PartitionReading? = null
        private set

    fun update(reading: PartitionReading) {
        latest = reading
    }
}

/**
 * 分区页读数（refreshKey 递增触发重读；组装期=null=加载态；重进先落缓存）。
 * 批1 缓存层：底层分区快照改走 [PartitionSnapshotStore] 持久缓存——
 * 冷启动即回上次真实快照，手动刷新（refreshKey>0）才全量重探，
 * 事务失效（store.invalidated）后下次进页自动重探。
 */
@Composable
fun rememberPartitionReading(refreshKey: Int = 0, file: File? = null): PartitionReading? {
    var reading by remember(refreshKey) {
        mutableStateOf<PartitionReading?>(if (refreshKey == 0) PartitionReadingCache.latest else null)
    }
    LaunchedEffect(refreshKey) {
        val fresh = withContext(Dispatchers.IO) {
            if (file == null) {
                assemblePartitionReading()
            } else {
                assemblePartitionReading(
                    snapshot = PartitionSnapshotStore.load(file)?.snapshot,
                    file = file,
                    forceRefresh = refreshKey > 0 || PartitionSnapshotStore.invalidated,
                )
            }
        }
        PartitionReadingCache.update(fresh)
        reading = fresh
    }
    return reading
}

fun assemblePartitionReading(
    snapshot: LivePartitionSource.PartitionSnapshot? = null,
    file: File? = null,
    forceRefresh: Boolean = false,
): PartitionReading {
    // 批1 缓存层：快照优先；无快照或强制刷新（手动/事务失效）才全量重探并落盘。
    val resolved = when {
        snapshot != null && !forceRefresh -> snapshot
        else -> {
            val fresh = LivePartitionSource.readPartitionSnapshot()
            if (file != null && fresh.entries.isNotEmpty()) {
                val stamped = PartitionSnapshotStore.Stamped(fresh, System.currentTimeMillis())
                PartitionSnapshotStore.encode(file, stamped)
                PartitionSnapshotStore.latest = stamped
            }
            fresh
        }
    }
    val byNameEntries = resolved.entries
    if (byNameEntries.isNotEmpty()) return assembleByNameReading(resolved)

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
        diag = LivePartitionSource.diagnose(byName = null, tables = emptyList()),
        disks = listOf(fallbackDisk),
    )
}

/** 纯映射：每个 by-name 目录项生成一行，行 ID 使用别名，确保 144 项均可独立选择。 */
fun byNameRows(entries: List<LivePartitionSource.ByNameEntry>): List<PartitionRow> =
    PartitionByName.rows(entries)

private fun assembleByNameReading(
    snapshot: LivePartitionSource.PartitionSnapshot,
): PartitionReading {
    val entries = snapshot.entries
    val rows = byNameRows(entries)
    val visualRows = PartitionByName.partitionRows(entries)
        .distinctBy { it.physicalTarget }
    val totalBytes = PartitionByName.primaryDiskBytes(entries)
    val totalSectors = (totalBytes / PartitionFixture.SECTOR_BYTES).coerceAtLeast(1L)
    // 列表保留 144 个别名；总览按物理 target 去重，并用真实字节数作为段宽。
    val segments = PartitionGroups.byNameSegments(visualRows)
    val gptSummary = snapshot.tables.firstOrNull { it.diskName == "sda" }
        ?: snapshot.tables.firstOrNull()
    val disk = DiskPartitionReading(
        diskName = "by-name",
        totalBytes = totalBytes,
        sectorBytes = PartitionFixture.SECTOR_BYTES.toLong(),
        firstUsableSector = 0L,
        lastUsableSector = totalSectors,
        tailFreeBytes = 0L,
        rows = rows,
        gpt = gptSummary,
        segments = segments,
    )
    return PartitionReading(
        alignedRows = rows,
        groups = PartitionGroups.groupRows(rows),
        gptSummary = gptSummary,
        gptFromRoot = gptSummary != null,
        diskTotalBytes = totalBytes,
        allocatedBytes = PartitionByName.physicalBytes(entries),
        tailFreeBytes = 0L,
        segments = segments,
        channel = LivePartitionSource.PartitionSource.ByName,
        diag = LivePartitionSource.diagnose(snapshot),
        disks = listOf(disk),
    )
}
