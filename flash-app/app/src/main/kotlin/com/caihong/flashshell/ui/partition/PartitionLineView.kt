package com.caihong.flashshell.ui.partition

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.data.PartitionFixture
import com.caihong.flashshell.data.PartitionGroups
import com.caihong.flashshell.ui.home.groupColor
import io.github.neoruaa.glasmio.core.LocalGlassColors

/**
 * 分区地理条（BC 批：PartitionLineView 按 Glasmio 色板重建——批 1 coui 色板引用件已随迁移撤除）。
 *
 * 盘扇区区间→横向色带（iOS 磁盘工具语言）：类型组色板（HomeMath.typeGroup→PartitionPalette，
 * 复用首页 donut 同源色板），空闲段（首隙/尾闲，group=null）=玻璃 separator 灰，
 * 整条连续圆角 capsule（half-height）。无缝分段（iOS 磁盘工具口径）；端扇区含端绘制。
 */
@Composable
fun PartitionLineView(
    segments: List<PartitionGroups.LineSegment>,
    modifier: Modifier = Modifier,
    height: Dp = 14.dp,
) {
    val colors = LocalGlassColors.current
    Canvas(
        modifier
            .fillMaxWidth()
            .height(height)
            .clip(RoundedCornerShape(height / 2)),
    ) {
        val total = PartitionFixture.DISK_TOTAL_SECTORS.toFloat()
        if (total <= 0f) return@Canvas
        segments.forEach { seg ->
            val x0 = seg.startSector.toFloat() / total * size.width
            val x1 = (seg.endSector + 1L).toFloat() / total * size.width
            val color = seg.group?.let { groupColor(it) } ?: colors.separator
            drawRect(color, Offset(x0, 0f), Size((x1 - x0).coerceAtLeast(0.5f), size.height))
        }
    }
}
