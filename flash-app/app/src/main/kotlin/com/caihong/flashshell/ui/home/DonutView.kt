package com.caihong.flashshell.ui.home

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.data.HomeMath
import com.caihong.flashshell.data.HomeMath.DonutSegment
import com.caihong.flashshell.data.PartitionMath
import io.github.neoruaa.glasmio.core.LocalGlassColors
import kotlin.math.atan2
import kotlin.math.hypot

/**
 * 分区类型色板（iOS 系统色族，色盲可辨；深色模式同色）。
 * 批 B 口径；批 E 视觉精修可随 GlasmioTheme 色板再对齐。
 */
internal object PartitionPalette {
    val Esp = Color(0xFF0A84FF) // iOS 系统蓝
    val Windows = Color(0xFFFF9F0A) // iOS 系统橙
    val Android = Color(0xFF30D158) // iOS 系统绿
    val Other = Color(0xFF8E8E93) // iOS 系统灰
}

internal fun groupColor(group: HomeMath.PartitionTypeGroup): Color = when (group) {
    HomeMath.PartitionTypeGroup.Esp -> PartitionPalette.Esp
    HomeMath.PartitionTypeGroup.Windows -> PartitionPalette.Windows
    HomeMath.PartitionTypeGroup.Android -> PartitionPalette.Android
    HomeMath.PartitionTypeGroup.Other -> PartitionPalette.Other
}

/**
 * 构成条角色色板（fixup15：角色细分维度，八色可辨——小分区/super/userdata/ESP/
 * Windows/Linux/macOS/其他）。深色模式同色。
 */
internal object RolePalette {
    val AndroidSmall = Color(0xFF30D158) // iOS 系统绿（延续 Android 组色）
    val Super = Color(0xFF64D2FF) // iOS 系统青
    val Userdata = Color(0xFF5E5CE6) // iOS 系统靛
    val Esp = Color(0xFF0A84FF) // iOS 系统蓝
    val Windows = Color(0xFFFF9F0A) // iOS 系统橙
    val Linux = Color(0xFFFFD60A) // iOS 系统黄
    val Macos = Color(0xFFBF5AF2) // iOS 系统紫
    val Other = Color(0xFF8E8E93) // iOS 系统灰
}

internal fun roleColor(role: HomeMath.PartRole?): Color = when (role) {
    HomeMath.PartRole.AndroidSmall -> RolePalette.AndroidSmall
    HomeMath.PartRole.Super -> RolePalette.Super
    HomeMath.PartRole.Userdata -> RolePalette.Userdata
    HomeMath.PartRole.Esp -> RolePalette.Esp
    HomeMath.PartRole.Windows -> RolePalette.Windows
    HomeMath.PartRole.Linux -> RolePalette.Linux
    HomeMath.PartRole.Macos -> RolePalette.Macos
    null, HomeMath.PartRole.Other -> PartitionPalette.Other
}

/**
 * 分区 donut（自绘 Canvas；Glasmio 无图表件）。
 *
 * 交互（用户 2026-12-27 接受的设计语言对齐第 1 条）：点按环段高亮（选中段全alpha，
 * 其余 0.42）+中心切换该段详情，点按环外清除选中回落总口径；环下紧凑图例
 * （色块+段名+大小+占比）。数字=等宽字体（防跳动）。段间 2.5° 间隙（iOS ring 语言）。
 * 变形动画（数据变更逐段过渡）=批 C；入场由 StaggerItem 级联覆盖。
 *
 * @param segments 聚合段（bytes>0）；首页=角色维度（roleDonutSegments），分区页=四组
 * 聚合（donutSegments）
 * @param colorFor 段色解析（fixup15：首页注入 roleColor 角色色；默认 groupColor 四组色）
 * @param centerContent 中心内容回调（selected=null 时调用方给总口径视图）
 */
@Composable
fun DonutView(
    segments: List<DonutSegment>,
    modifier: Modifier = Modifier,
    ringDiameter: Dp = 180.dp,
    ringStroke: Dp = 22.dp,
    colorFor: (DonutSegment) -> Color = { groupColor(it.group) },
    centerContent: @Composable (selected: DonutSegment?) -> Unit,
) {
    val total = segments.sumOf { it.bytes }.coerceAtLeast(1L)
    var selectedIndex by remember(segments) { mutableStateOf<Int?>(null) }
    val colors = LocalGlassColors.current

    Column(horizontalAlignment = Alignment.CenterHorizontally, modifier = modifier) {
        Box(Modifier.size(ringDiameter)) {
            Canvas(Modifier.fillMaxSize()) {
                var startAngle = -90f
                val gap = if (segments.size > 1) 2.5f else 0f
                segments.forEachIndexed { i, seg ->
                    val sweep = seg.bytes.toFloat() / total * 360f
                    drawArc(
                        color = colorFor(seg).copy(alpha = if (i == selectedIndex) 1f else 0.42f),
                        startAngle = startAngle + gap / 2f,
                        sweepAngle = (sweep - gap).coerceAtLeast(0f),
                        useCenter = false,
                        style = Stroke(width = ringStroke.toPx(), cap = StrokeCap.Butt),
                    )
                    startAngle += sweep
                }
            }
            // 点按命中：环带内（半径±stroke/2 容差）按 atan2 角度找段（起点 -90° 归一）
            Box(
                Modifier.matchParentSize()
                    .pointerInput(segments, total) {
                        detectTapGestures { offset ->
                            val centerX = size.width / 2f
                            val centerY = size.height / 2f
                            val radius = hypot(offset.x - centerX, offset.y - centerY)
                            val ringR = ringDiameter.toPx() / 2f
                            val strokePx = ringStroke.toPx()
                            val onRing = radius >= ringR - strokePx / 2f - 10f &&
                                radius <= ringR + strokePx / 2f + 10f
                            val hit: Int? = if (onRing) {
                                var angle = Math.toDegrees(
                                    atan2((offset.y - centerY).toDouble(), (offset.x - centerX).toDouble()),
                                )
                                angle = (angle + 90.0 + 360.0) % 360.0
                                var acc = 0.0
                                var found: Int? = null
                                segments.forEachIndexed { i, seg ->
                                    val sweep = seg.bytes.toDouble() / total * 360.0
                                    if (found == null && angle >= acc && angle < acc + sweep) found = i
                                    acc += sweep
                                }
                                found
                            } else {
                                null
                            }
                            selectedIndex = hit
                        }
                    }
            )
            // 中心内容（未选中=调用方总口径；选中=该段详情）
            Box(Modifier.align(Alignment.Center)) {
                centerContent(segments.getOrNull(selectedIndex ?: -1))
            }
        }
        Spacer(Modifier.height(12.dp))
        // 图例
        segments.forEach { seg ->
            LegendRow(
                color = colorFor(seg),
                label = seg.label,
                bytes = seg.bytes,
                fraction = HomeMath.fraction(seg.bytes, total),
                contentColor = colors.content,
            )
        }
    }
}

@Composable
private fun LegendRow(
    color: Color,
    label: String,
    bytes: Long,
    fraction: Float,
    contentColor: Color,
) {
    Row(
        verticalAlignment = Alignment.CenterVertically,
        modifier = Modifier.fillMaxWidth().padding(vertical = 3.dp),
    ) {
        Box(Modifier.size(10.dp).padding(1.dp)) {
            Canvas(Modifier.fillMaxSize()) {
                drawRoundRect(color = color, cornerRadius = CornerRadius(5f, 5f))
            }
        }
        Spacer(Modifier.width(8.dp))
        Text(label, color = contentColor, style = GlasmioThemeTypographyBody)
        Spacer(Modifier.weight(1f))
        Text(
            text = PartitionMath.formatGiB(bytes),
            color = contentColor,
            style = GlasmioThemeTypographyBody,
            fontFamily = FontFamily.Monospace,
        )
        Text(
            text = " ${(fraction * 100).toInt()}%",
            color = contentColor.copy(alpha = 0.6f),
            style = GlasmioThemeTypographyBody,
            fontFamily = FontFamily.Monospace,
        )
    }
}

private val GlasmioThemeTypographyBody
    @Composable get() = io.github.neoruaa.glasmio.core.GlasmioTheme.typography.bodyLarge
