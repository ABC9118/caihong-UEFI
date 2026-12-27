package com.caihong.flashshell.ui.partition

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.data.PartitionMath
import io.github.suqi8.coui.kmp.basic.Text
import io.github.suqi8.coui.kmp.theme.COUITheme

/** 分区线图的一段。 */
data class LineSeg(val label: String, val sizeBytes: Long, val color: Color)

/**
 * 分区线图（自绘 Canvas——coui/backdrop/Glasmio 均不提供，调研文档 §7）。
 * 一条线 + 厚度占比；选中段描边高亮；下方图例随父级滚动。
 */
@Composable
fun PartitionLineView(
    segments: List<LineSeg>,
    selectedIndex: Int? = null,
    modifier: Modifier = Modifier,
) {
    val total = segments.sumOf { it.sizeBytes }.toFloat()
    val strokeColor = COUITheme.colorScheme.primary
    val labelColor = COUITheme.colorScheme.labelSecondary
    val strokePx = with(LocalDensity.current) { 2.dp.toPx() }

    Column(modifier) {
        Canvas(Modifier.fillMaxWidth().height(28.dp)) {
            var start = 0f
            segments.forEachIndexed { i, seg ->
                val w = (seg.sizeBytes.toFloat() / total) * size.width
                drawRoundRect(
                    color = seg.color,
                    topLeft = Offset(start, 0f),
                    size = Size(w.coerceAtLeast(1f), size.height),
                    cornerRadius = CornerRadius(4f, 4f),
                )
                if (i == selectedIndex) {
                    drawRoundRect(
                        style = Stroke(width = strokePx, cap = StrokeCap.Butt),
                        color = strokeColor,
                        topLeft = Offset(start, 0f),
                        size = Size(w.coerceAtLeast(1f), size.height),
                        cornerRadius = CornerRadius(4f, 4f),
                    )
                }
                start += w
            }
        }
        Spacer(Modifier.height(8.dp))
        segments.forEachIndexed { i, seg ->
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.size(12.dp).background(seg.color))
                Spacer(Modifier.width(8.dp))
                Text(
                    text = "${seg.label}  ${PartitionMath.formatGiB(seg.sizeBytes)}",
                    style = COUITheme.textStyles.bodyXS,
                    color = if (i == selectedIndex) COUITheme.colorScheme.labelPrimary else labelColor,
                )
            }
        }
    }
}
