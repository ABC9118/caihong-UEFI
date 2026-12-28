package com.caihong.flashshell.ui.partition

import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import com.caihong.flashshell.data.HomeMath
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.data.PartitionFixture
import com.caihong.flashshell.data.PartitionGroups
import com.caihong.flashshell.data.PartitionRow
import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootResult
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/**
 * 分区页读数单源组装（BC 批：延续批 B 首页同口径——五屏同源消费面）。
 *
 * 口径：
 * · 尺寸=LivePartitionSource 四级回落（proc→sysfs→root proc→fixture）+HomeMath.alignLiveSizes 索引对齐；
 * · GPT 概要=root sgdisk 通道（RootCommand.SgdiskPrint 白名单读探针）→parseSgdiskPrint；
 *   root 失败/解析空→fixture 盘级几何回落（gptFromRoot=false 如实标注）；
 * · 分组=PartitionGroups.groupRows（四组，HomeMath.typeGroup 归类）；
 * · 地理条线段=PartitionGroups.lineSegments（root sgdisk 真实起止扇区优先，
 *   回落=行尺寸线性映射近似，调用方标注）。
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
    val (liveRows, channel) = LivePartitionSource.sdaPartitionsWithFallback()
    val aligned = HomeMath.alignLiveSizes(PartitionFixture.PARTITIONS, liveRows)
    val gpt = runCatching {
        when (val r = RootExec.run(RootCommand.SgdiskPrint)) {
            is RootResult.Ok -> LivePartitionSource.parseSgdiskPrint(r.stdout)
            else -> null
        }
    }.getOrNull()
    val tailFree = PartitionFixture.DISK_FREE_TAIL_SECTORS.toLong() * PartitionFixture.SECTOR_BYTES
    val allocated = PartitionFixture.TOTAL_BYTES - tailFree
    return PartitionReading(
        alignedRows = aligned,
        groups = PartitionGroups.groupRows(aligned),
        gptSummary = gpt,
        gptFromRoot = gpt != null,
        diskTotalBytes = PartitionFixture.TOTAL_BYTES,
        allocatedBytes = allocated,
        tailFreeBytes = tailFree,
        segments = PartitionGroups.lineSegments(
            rows = aligned,
            gpt = gpt,
            diskTotalSectors = PartitionFixture.DISK_TOTAL_SECTORS.toLong(),
            tailFreeSectors = PartitionFixture.DISK_FREE_TAIL_SECTORS.toLong(),
        ),
        channel = channel,
        diag = LivePartitionSource.diagnose(),
    )
}
