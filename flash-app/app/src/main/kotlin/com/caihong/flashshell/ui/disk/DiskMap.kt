package com.caihong.flashshell.ui.disk

import android.graphics.Paint
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.drawIntoCanvas
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/**
 * 整盘/分区条（磁盘管理与分区表页共用）：Canvas 一次画完，段内 12sp 写名字 + 10sp 写
 * 「文件系统 · 大小」；点击选中、长按弹菜单。
 *
 * key：>=0 = 分区序号；<0 = 未分配段（-(idx+1)）。
 */
data class DiskMapSegment(
    val key: Int,
    val startLba: Long,
    val endLba: Long,
    val label: String,
    val detail: String,
    val color: Color,
    val locked: Boolean = false,
)

@Composable
fun DiskMap(
    segments: List<DiskMapSegment>,
    selectedKey: Int?,
    onSelect: (Int) -> Unit,
    modifier: Modifier = Modifier,
    onLongPress: ((DiskMapSegment) -> Unit)? = null,
) {
    val density = LocalDensity.current
    val total = remember(segments) {
        segments.sumOf { (it.endLba - it.startLba + 1).coerceAtLeast(1L) }.coerceAtLeast(1L)
    }
    val paint = remember {
        Paint().apply {
            isAntiAlias = true
            textAlign = Paint.Align.CENTER
            color = android.graphics.Color.WHITE
        }
    }

    fun pick(x: Float, width: Float): DiskMapSegment? {
        if (width <= 0f || segments.isEmpty()) return null
        val target = x / width * total
        var acc = 0L
        for (s in segments) {
            acc += (s.endLba - s.startLba + 1).coerceAtLeast(1L)
            if (target <= acc) return s
        }
        return segments.lastOrNull()
    }

    Canvas(
        modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(10.dp))
            .pointerInput(segments) {
                detectTapGestures(
                    onTap = { pos -> pick(pos.x, size.width.toFloat())?.let { onSelect(it.key) } },
                    onLongPress = { pos ->
                        pick(pos.x, size.width.toFloat())?.let { onLongPress?.invoke(it) }
                    },
                )
            },
    ) {
        val w = size.width
        val h = size.height
        val pad = 1.dp.toPx()
        val topPad = 2.dp.toPx()
        val segH = (h - topPad * 2).coerceAtLeast(4f)
        val labelPx = with(density) { 12.sp.toPx() }
        val detailPx = with(density) { 10.sp.toPx() }
        var cursor = 0f
        segments.forEach { seg ->
            val frac = (seg.endLba - seg.startLba + 1).toFloat() / total
            val left = cursor * w
            val right = (cursor + frac) * w
            cursor += frac
            val l = left + pad / 2f
            val width = (right - l - pad / 2f).coerceAtLeast(1f)
            drawRoundRect(
                color = seg.color.copy(alpha = if (seg.locked) 0.5f else 0.92f),
                topLeft = Offset(l, topPad),
                size = Size(width, segH),
                cornerRadius = CornerRadius(4.dp.toPx()),
            )
            if (seg.key == selectedKey) {
                drawRoundRect(
                    color = Color.White,
                    topLeft = Offset(l, topPad),
                    size = Size(width, segH),
                    cornerRadius = CornerRadius(4.dp.toPx()),
                    style = Stroke(width = 2.dp.toPx()),
                )
            }
            if (width >= labelPx * 2.4f) {
                val cx = l + width / 2f
                val twoLine = width >= 96.dp.toPx() && seg.detail.isNotEmpty()
                drawIntoCanvas { canvas ->
                    if (twoLine) {
                        paint.textSize = labelPx
                        canvas.nativeCanvas.drawText(seg.label, cx, topPad + segH / 2f - 1f, paint)
                        paint.textSize = detailPx
                        canvas.nativeCanvas.drawText(
                            seg.detail, cx, topPad + segH / 2f + detailPx + 2f, paint,
                        )
                    } else {
                        paint.textSize = labelPx
                        canvas.nativeCanvas.drawText(seg.label, cx, topPad + segH / 2f + labelPx * 0.35f, paint)
                    }
                }
            }
        }
    }
}
