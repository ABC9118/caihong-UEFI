package com.caihong.flashshell.ui.home

import android.view.HapticFeedbackConstants
import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.animateDpAsState
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.spring
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.requiredHeight
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.Dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.HomeBandMath
import com.caihong.flashshell.data.HomeMath
import com.caihong.flashshell.data.PartRole
import com.caihong.flashshell.data.PartitionMath
import com.caihong.flashshell.ui.designsystem.AtlasColors
import com.caihong.flashshell.ui.designsystem.atlasPartitionColor
import com.caihong.flashshell.ui.designsystem.atlasRoleColor
import com.caihong.flashshell.ui.designsystem.atlasRoleLabel
import com.caihong.flashshell.ui.designsystem.rememberReducedMotion
import io.github.neoruaa.glasmio.core.GlassColors
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.ui.GlasmioCard
import kotlin.math.roundToInt

@Composable
internal fun HomeDashboard(reading: HomeReading) {
    BoxWithConstraints(Modifier.fillMaxWidth()) {
        val wide = maxWidth >= 700.dp
        Column(
            modifier = Modifier.fillMaxWidth(),
            verticalArrangement = Arrangement.spacedBy(14.dp),
        ) {
            Box(Modifier.fillMaxWidth()) {
                if (wide) {
                    // 底边对齐（批 6）：量左列（状态卡+安卓卡）实测高度，Windows 卡
                    // 高度跟随；左列 min 合计 410dp 恒成立，右卡内容不会被裁切。
                    var leftColumnHeight by remember { mutableStateOf<Int?>(null) }
                    val density = LocalDensity.current
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(14.dp),
                        verticalAlignment = Alignment.Top,
                    ) {
                        Column(
                            modifier = Modifier.weight(0.38f)
                                .onGloballyPositioned { leftColumnHeight = it.size.height },
                            verticalArrangement = Arrangement.spacedBy(14.dp),
                        ) {
                            DeploymentStatusCard(
                                reading = reading,
                                modifier = Modifier.fillMaxWidth().heightIn(min = 128.dp),
                            )
                            AndroidSystemCard(
                                reading = reading,
                                modifier = Modifier.fillMaxWidth().heightIn(min = 268.dp),
                            )
                        }
                        WindowsStorageCard(
                            reading = reading,
                            modifier = Modifier.weight(0.62f)
                                .heightIn(min = 410.dp)
                                .then(
                                    leftColumnHeight?.let { h ->
                                        Modifier.requiredHeight(with(density) { h.toDp() })
                                    } ?: Modifier
                                ),
                        )
                    }
                } else {
                    Column(verticalArrangement = Arrangement.spacedBy(14.dp)) {
                        DeploymentStatusCard(reading, Modifier.fillMaxWidth().heightIn(min = 128.dp))
                        AndroidSystemCard(reading, Modifier.fillMaxWidth().heightIn(min = 268.dp))
                        WindowsStorageCard(reading, Modifier.fillMaxWidth().heightIn(min = 380.dp))
                    }
                }
            }
            Box(Modifier.fillMaxWidth()) {
                PartitionAtlasCard(reading)
            }
        }
    }
}

@Composable
private fun DeploymentStatusCard(
    reading: HomeReading,
    modifier: Modifier = Modifier,
) {
    // 部署结论三态（设计稿 §3）：已安装=可信识别；未安装=无任何分区特征
    // （中性色，不当作错误）；无法确认=有分区但系统文件/启动项未核实（琥珀）。
    val installed = reading.windowsInstalled
    val partitionOnly = !installed && reading.windowsPartitionDetected
    val fillStart by animateColorAsState(
        targetValue = if (installed) AtlasColors.StatusReadyStart else AtlasColors.StatusIdleStart,
        animationSpec = tween(280),
        label = "deploymentStatusStart",
    )
    val fillEnd by animateColorAsState(
        targetValue = if (installed) AtlasColors.StatusReadyEnd else AtlasColors.StatusIdleEnd,
        animationSpec = tween(280),
        label = "deploymentStatusEnd",
    )
    val accent by animateColorAsState(
        targetValue = when {
            installed -> AtlasColors.Success
            partitionOnly -> AtlasColors.Warning
            else -> AtlasColors.Other
        },
        animationSpec = tween(280),
        label = "deploymentStatusAccent",
    )
    val status = stringResource(
        when {
            installed -> R.string.status_installed
            partitionOnly -> R.string.status_unconfirmed
            else -> R.string.status_not_installed
        },
    )
    val detail = if (reading.windowsPartitionDetected) {
        stringResource(
            R.string.home_status_detected_detail,
            PartitionMath.formatPartitionSize(reading.windowsBytes),
        )
    } else {
        stringResource(R.string.home_status_missing_detail)
    }

    Box(
        modifier
            .clip(RoundedCornerShape(30.dp))
            .background(Brush.linearGradient(listOf(fillStart, fillEnd))),
    ) {
        WindowsMark(
            color = AtlasColors.StatusInk,
            modifier = Modifier
                .align(Alignment.BottomEnd)
                .padding(16.dp)
                .size(76.dp)
                .alpha(0.08f),
        )
        // 内边距与同页其余卡片统一为 22dp（批 5 对齐）。
        Column(Modifier.fillMaxWidth().padding(22.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                WindowsMark(color = AtlasColors.StatusInk, modifier = Modifier.size(18.dp))
                Spacer(Modifier.width(8.dp))
                Text(
                    text = stringResource(R.string.home_deploy_status),
                    style = GlasmioTheme.typography.labelLarge,
                    color = AtlasColors.StatusInk.copy(alpha = 0.72f),
                    fontWeight = FontWeight.SemiBold,
                )
            }
            Spacer(Modifier.height(14.dp))
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(
                    Modifier.size(8.dp)
                        .clip(CircleShape)
                        .background(accent),
                )
                Spacer(Modifier.width(8.dp))
                Text(
                    text = status,
                    style = GlasmioTheme.typography.headlineLarge,
                    color = AtlasColors.StatusInk,
                    fontWeight = FontWeight.SemiBold,
                    maxLines = 1,
                )
            }
            Spacer(Modifier.height(4.dp))
            Text(
                text = detail,
                style = GlasmioTheme.typography.bodyMedium,
                color = AtlasColors.StatusInk.copy(alpha = 0.78f),
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
    }
}

@Composable
private fun AndroidSystemCard(
    reading: HomeReading,
    modifier: Modifier = Modifier,
) {
    val colors = LocalGlassColors.current
    val totalBytes = reading.dataTotalBytes
    val availableBytes = reading.dataAvailBytes
    val usedBytes = if (totalBytes != null && availableBytes != null) {
        (totalBytes - availableBytes).coerceAtLeast(0L)
    } else {
        null
    }
    val availableFraction = if (totalBytes != null && totalBytes > 0L && availableBytes != null) {
        (availableBytes.toFloat() / totalBytes.toFloat()).coerceIn(0f, 1f)
    } else {
        0f
    }
    val fraction by animateFloatAsState(
        targetValue = availableFraction,
        // 临界阻尼（批 4）：容量表读数收敛不回弹。
        animationSpec = spring(dampingRatio = 1f, stiffness = 220f),
        label = "androidStorageAvailability",
    )
    val availableText = availableBytes?.let(PartitionMath::formatGiB) ?: "—"
    val totalText = totalBytes?.let(PartitionMath::formatGiB)
    val storageSummary = if (usedBytes != null && totalText != null) {
        stringResource(
            R.string.home_storage_summary,
            PartitionMath.formatGiB(usedBytes),
            totalText,
        )
    } else {
        stringResource(R.string.home_storage_total_unknown)
    }
    val storageDescription = if (totalText != null) {
        stringResource(R.string.home_storage_a11y, availableText, totalText)
    } else {
        stringResource(R.string.home_storage_a11y_unknown, availableText)
    }

    GlasmioCard(modifier) {
        // 内边距与同页其余卡片统一为 22dp（批 5 对齐）。
        Column(Modifier.fillMaxWidth().padding(22.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(
                    Modifier.size(8.dp)
                        .clip(CircleShape)
                        .background(AtlasColors.Android),
                )
                Spacer(Modifier.width(8.dp))
                Text(
                    text = stringResource(R.string.home_android_system),
                    style = GlasmioTheme.typography.labelLarge,
                    color = colors.secondaryContent,
                    fontWeight = FontWeight.SemiBold,
                )
                Spacer(Modifier.weight(1f))
                val batteryPercent = reading.batteryPercent
                if (batteryPercent != null) {
                    val batteryLabel = stringResource(
                        if (reading.charging) R.string.home_battery_charging
                        else R.string.home_battery_not_charging,
                    )
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        modifier = Modifier
                            .clip(RoundedCornerShape(percent = 50))
                            .background(colors.content.copy(alpha = 0.06f))
                            .padding(horizontal = 8.dp, vertical = 4.dp),
                    ) {
                        Box(
                            Modifier.size(6.dp)
                                .clip(CircleShape)
                                .background(
                                    if (reading.charging) AtlasColors.Success
                                    else AtlasColors.Other,
                                ),
                        )
                        Spacer(Modifier.width(5.dp))
                        Text(
                            text = "$batteryPercent% · $batteryLabel",
                            style = GlasmioTheme.typography.labelMedium,
                            color = colors.secondaryContent,
                            maxLines = 1,
                        )
                    }
                }
            }
            Spacer(Modifier.height(11.dp))
            Row(verticalAlignment = Alignment.Bottom) {
                Text(
                    text = availableText,
                    style = GlasmioTheme.typography.headlineLarge.copy(
                        fontFamily = FontFamily.Monospace,
                        fontFeatureSettings = "tnum",
                    ),
                    color = colors.content,
                    fontWeight = FontWeight.SemiBold,
                    maxLines = 1,
                )
                if (totalText != null) {
                    Text(
                        text = "/ $totalText",
                        style = GlasmioTheme.typography.titleMedium.copy(
                            fontFamily = FontFamily.Monospace,
                            fontFeatureSettings = "tnum",
                        ),
                        color = colors.secondaryContent,
                        modifier = Modifier.padding(start = 8.dp, bottom = 4.dp),
                        maxLines = 1,
                    )
                }
            }
            Text(
                text = stringResource(R.string.home_system_available),
                style = GlasmioTheme.typography.bodyMedium,
                color = colors.secondaryContent,
            )
            Spacer(Modifier.height(10.dp))
            Box(
                Modifier.fillMaxWidth()
                    .height(7.dp)
                    .clip(RoundedCornerShape(percent = 50))
                    .background(colors.content.copy(alpha = 0.08f))
                    .semantics { contentDescription = storageDescription },
            ) {
                if (fraction > 0f) {
                    Box(
                        Modifier.fillMaxWidth(fraction)
                            .fillMaxHeight()
                            .clip(RoundedCornerShape(percent = 50))
                            .background(AtlasColors.Android),
                    )
                }
            }
            Spacer(Modifier.height(6.dp))
            Text(
                text = storageSummary,
                style = GlasmioTheme.typography.bodySmall.copy(
                    fontFamily = FontFamily.Monospace,
                    fontFeatureSettings = "tnum",
                ),
                color = colors.secondaryContent,
                maxLines = 1,
            )
            Spacer(Modifier.height(11.dp))
            Box(Modifier.fillMaxWidth().height(1.dp).background(colors.separator))
            Spacer(Modifier.height(10.dp))
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                AndroidFact(
                    label = stringResource(R.string.label_android),
                    value = "Android ${reading.androidRelease}",
                    colors = colors,
                    modifier = Modifier.weight(1f),
                )
                AndroidFact(
                    label = stringResource(R.string.home_security_patch),
                    value = reading.securityPatch ?: "—",
                    colors = colors,
                    modifier = Modifier.weight(1f),
                )
            }
            Spacer(Modifier.height(9.dp))
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                AndroidFact(
                    label = stringResource(R.string.home_kernel),
                    value = reading.kernelVersion ?: "—",
                    colors = colors,
                    modifier = Modifier.weight(1f),
                )
                AndroidFact(
                    label = stringResource(R.string.home_abi),
                    value = reading.abi,
                    colors = colors,
                    modifier = Modifier.weight(1f),
                )
            }
        }
    }
}

@Composable
private fun AndroidFact(
    label: String,
    value: String,
    colors: GlassColors,
    modifier: Modifier = Modifier,
) {
    Column(modifier) {
        Text(
            text = label,
            style = GlasmioTheme.typography.labelMedium,
            color = colors.secondaryContent,
        )
        Text(
            text = value,
            style = GlasmioTheme.typography.bodyMedium.copy(
                fontFamily = FontFamily.Monospace,
                fontFeatureSettings = "tnum",
            ),
            color = colors.content,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

@Composable
private fun WindowsStorageCard(
    reading: HomeReading,
    modifier: Modifier = Modifier,
) {
    val colors = LocalGlassColors.current
    GlasmioCard(modifier) {
        Column(Modifier.fillMaxWidth().padding(22.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(
                    Modifier.size(34.dp)
                        .clip(RoundedCornerShape(11.dp))
                        .background(AtlasColors.Windows.copy(alpha = 0.13f)),
                    contentAlignment = Alignment.Center,
                ) {
                    WindowsMark(
                        color = AtlasColors.Windows,
                        modifier = Modifier.size(18.dp),
                    )
                }
                Spacer(Modifier.width(12.dp))
                Column(Modifier.weight(1f)) {
                    Text(
                        text = stringResource(R.string.home_windows_storage),
                        style = GlasmioTheme.typography.titleLarge,
                        color = colors.content,
                        fontWeight = FontWeight.SemiBold,
                    )
                    Text(
                        text = stringResource(R.string.home_windows_storage_summary),
                        style = GlasmioTheme.typography.bodySmall,
                        color = colors.secondaryContent,
                    )
                }
                if (reading.channel == com.caihong.flashshell.data.LivePartitionSource.PartitionSource.Fixture) {
                    Text(
                        text = stringResource(R.string.home_fixture_note),
                        style = GlasmioTheme.typography.labelSmall,
                        color = AtlasColors.Warning,
                        fontWeight = FontWeight.Medium,
                    )
                }
            }
            Spacer(Modifier.height(18.dp))
            // 容量环（设计稿 §5）：Windows 主环 + ESP 细辅助环，不同权重；
            // 环内大数字=剩余百分比，环下=精确已用/总量；读不到时画断开
            // 轨道并如实「暂不可读」，不画伪数据。
            Row(
                Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(16.dp),
                // 环大小有层级（主 138/辅 92），底对齐让标签与用量文字共基线。
                verticalAlignment = Alignment.Bottom,
            ) {
                CapacityGauge(
                    label = stringResource(R.string.home_capacity_windows),
                    totalBytes = reading.windowsBytes,
                    usedBytes = reading.windowsUsedBytes,
                    accent = AtlasColors.Windows,
                    ringSize = 138.dp,
                    stroke = 13.dp,
                    emphasis = true,
                    modifier = Modifier.weight(3f),
                )
                CapacityGauge(
                    label = stringResource(R.string.home_capacity_esp),
                    totalBytes = reading.espBytes,
                    usedBytes = reading.espUsedBytes,
                    accent = AtlasColors.Esp,
                    ringSize = 92.dp,
                    stroke = 9.dp,
                    emphasis = false,
                    modifier = Modifier.weight(2f),
                )
            }
            Spacer(Modifier.height(18.dp))
            Box(
                Modifier.fillMaxWidth()
                    .height(1.dp)
                    .background(colors.separator),
            )
            Spacer(Modifier.height(14.dp))
            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                Text(
                    text = stringResource(R.string.label_disk_total),
                    style = GlasmioTheme.typography.bodyMedium,
                    color = colors.secondaryContent,
                )
                Spacer(Modifier.width(8.dp))
                Text(
                    text = PartitionMath.formatPartitionSize(reading.diskTotalBytes),
                    style = GlasmioTheme.typography.bodyMedium.copy(
                        fontFamily = FontFamily.Monospace,
                        fontFeatureSettings = "tnum",
                    ),
                    color = colors.content,
                )
                Spacer(Modifier.weight(1f))
                Text(
                    text = "${reading.partitionCount} · ${stringResource(R.string.label_partition_count)}",
                    style = GlasmioTheme.typography.bodyMedium,
                    color = colors.secondaryContent,
                )
            }
        }
    }
}

/**
 * 容量环（设计稿 §5）：实色 Canvas 弧，不给环套玻璃层。fraction=null 表示用量
 * 不可读——轨道断成四段短弧，明确「没有读数」而不是 0% 用量。
 */
@Composable
private fun CapacityGauge(
    label: String,
    totalBytes: Long,
    usedBytes: Long?,
    accent: Color,
    ringSize: Dp,
    stroke: Dp,
    emphasis: Boolean,
    modifier: Modifier = Modifier,
) {
    val colors = LocalGlassColors.current
    val hasUsage = usedBytes != null && totalBytes > 0L
    val totalText = PartitionMath.formatPartitionSize(totalBytes)
    val usedText = usedBytes?.let(PartitionMath::formatPartitionSize)
    val fraction = if (hasUsage) {
        (usedBytes!!.toFloat() / totalBytes.toFloat()).coerceIn(0f, 1f)
    } else {
        null
    }
    val remainingText = fraction?.let { "${((1f - it) * 100f).roundToInt()}%" } ?: "—"
    val description = if (hasUsage) {
        stringResource(R.string.home_capacity_a11y, label, usedText.orEmpty(), totalText)
    } else {
        stringResource(R.string.home_capacity_a11y_unknown, label, totalText)
    }
    Column(
        modifier.semantics { contentDescription = description },
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Box(Modifier.size(ringSize), contentAlignment = Alignment.Center) {
            Canvas(Modifier.fillMaxSize()) {
                val width = stroke.toPx()
                val topLeft = Offset(width / 2f, width / 2f)
                val arc = Size(size.width - width, size.height - width)
                val track = colors.content.copy(alpha = 0.10f)
                val trackStyle = Stroke(width = width, cap = StrokeCap.Round)
                if (fraction != null) {
                    drawArc(
                        color = track,
                        startAngle = 0f,
                        sweepAngle = 360f,
                        useCenter = false,
                        topLeft = topLeft,
                        size = arc,
                        style = trackStyle,
                    )
                    drawArc(
                        color = accent,
                        startAngle = -90f,
                        sweepAngle = 360f * fraction,
                        useCenter = false,
                        topLeft = topLeft,
                        size = arc,
                        style = trackStyle,
                    )
                } else {
                    for (start in listOf(-90f, 0f, 90f, 180f)) {
                        drawArc(
                            color = track,
                            startAngle = start,
                            sweepAngle = 70f,
                            useCenter = false,
                            topLeft = topLeft,
                            size = arc,
                            style = trackStyle,
                        )
                    }
                }
            }
            Text(
                text = remainingText,
                style = (if (emphasis) {
                    GlasmioTheme.typography.titleLarge
                } else {
                    GlasmioTheme.typography.titleMedium
                }).copy(
                    fontFamily = FontFamily.Monospace,
                    fontFeatureSettings = "tnum",
                ),
                color = colors.content,
                fontWeight = FontWeight.SemiBold,
            )
        }
        Spacer(Modifier.height(8.dp))
        Text(
            text = label,
            style = GlasmioTheme.typography.titleMedium,
            color = colors.content,
            fontWeight = FontWeight.SemiBold,
            maxLines = 1,
        )
        Text(
            text = if (hasUsage) "${usedText ?: "—"} / $totalText"
            else stringResource(R.string.home_usage_unknown),
            style = GlasmioTheme.typography.bodySmall.copy(
                fontFamily = if (hasUsage) FontFamily.Monospace else FontFamily.Default,
                fontFeatureSettings = if (hasUsage) "tnum" else null,
            ),
            color = colors.secondaryContent,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

@Composable
private fun PartitionAtlasCard(reading: HomeReading) {
    val colors = LocalGlassColors.current
    val view = LocalView.current
    val segments = remember(reading.partitionSegments) {
        reading.partitionSegments.filter { it.role != null }
    }
    val roles = remember(segments) {
        segments.mapNotNull { it.role }.distinct()
    }
    var selectedKey by rememberSaveable { mutableStateOf<String?>(null) }
    val selectedSegment = segments.firstOrNull { it.key == selectedKey }
    val selectedRole = selectedSegment?.role

    GlasmioCard(Modifier.fillMaxWidth()) {
        Column(Modifier.fillMaxWidth().padding(22.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(
                    text = stringResource(R.string.home_partition_atlas),
                    style = GlasmioTheme.typography.titleLarge,
                    color = colors.content,
                    fontWeight = FontWeight.SemiBold,
                )
                Spacer(Modifier.weight(1f))
                Text(
                    text = stringResource(
                        R.string.home_partition_atlas_meta,
                        PartitionMath.formatPartitionSize(reading.diskTotalBytes),
                        reading.partitionCount,
                    ),
                    style = GlasmioTheme.typography.bodyMedium.copy(
                        fontFamily = FontFamily.Monospace,
                        fontFeatureSettings = "tnum",
                    ),
                    color = colors.secondaryContent,
                )
            }
            Spacer(Modifier.height(12.dp))
            Row(
                modifier = Modifier.fillMaxWidth().heightIn(min = 28.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Column(Modifier.weight(1f)) {
                    Text(
                        text = selectedSegment?.label
                            ?: stringResource(R.string.home_partition_atlas_hint),
                        style = GlasmioTheme.typography.bodyLarge,
                        color = selectedRole?.let(::atlasRoleColor) ?: colors.secondaryContent,
                        fontWeight = if (selectedSegment != null) FontWeight.SemiBold else FontWeight.Normal,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    if (selectedSegment != null && selectedRole != null) {
                        Text(
                            text = atlasRoleLabel(selectedRole),
                            style = GlasmioTheme.typography.labelSmall,
                            color = colors.secondaryContent,
                            maxLines = 1,
                        )
                    }
                }
                if (selectedSegment != null) {
                    Text(
                        text = if (selectedSegment.bytes > 0L) {
                            PartitionMath.formatPartitionSize(selectedSegment.bytes)
                        } else {
                            "—"
                        },
                        style = GlasmioTheme.typography.titleMedium.copy(
                            fontFamily = FontFamily.Monospace,
                            fontFeatureSettings = "tnum",
                        ),
                        color = colors.content,
                    )
                }
            }
            Spacer(Modifier.height(14.dp))
            PartitionBand(
                segments = segments,
                selectedKey = selectedKey,
                onSelect = {
                    view.performHapticFeedback(HapticFeedbackConstants.CONTEXT_CLICK)
                    selectedKey = it
                },
            )
            Spacer(Modifier.height(14.dp))
            RoleLegend(
                roles = roles,
                selectedRole = selectedRole,
                onSelect = { role ->
                    segments.firstOrNull { it.role == role }?.key?.let {
                        view.performHapticFeedback(HapticFeedbackConstants.CONTEXT_CLICK)
                        selectedKey = it
                    }
                },
            )
        }
    }
}

@Composable
private fun PartitionBand(
    segments: List<HomeMath.DonutSegment>,
    selectedKey: String?,
    onSelect: (String) -> Unit,
) {
    val colors = LocalGlassColors.current
    val reducedMotion = rememberReducedMotion()
    val fractions = remember(segments) {
        HomeBandMath.displayFractions(segments.map { it.bytes })
    }
    val nonSelectedAlpha by animateFloatAsState(
        targetValue = if (selectedKey == null) 1f else 0.44f,
        animationSpec = tween(180),
        label = "bandNonSelectedAlpha",
    )
    val inactiveTop by animateDpAsState(
        targetValue = if (selectedKey == null) 0.dp else 6.dp,
        // 临界阻尼+减弱动效直落（批 4）：选中段「升起」不再过冲。
        animationSpec = if (reducedMotion) {
            tween(durationMillis = 1)
        } else {
            spring(dampingRatio = 1f, stiffness = 360f)
        },
        label = "bandInactiveTop",
    )
    val descriptionBuilder = StringBuilder()
    segments.forEachIndexed { index, segment ->
        if (index > 0) descriptionBuilder.append("，")
        descriptionBuilder.append(segment.label)
        descriptionBuilder.append(' ')
        descriptionBuilder.append(
            if (segment.bytes > 0L) PartitionMath.formatPartitionSize(segment.bytes) else "—",
        )
    }
    val description = descriptionBuilder.toString()
    val shape = RoundedCornerShape(14.dp)

    Canvas(
        Modifier.fillMaxWidth()
            .height(64.dp)
            .clip(shape)
            .background(colors.content.copy(alpha = 0.07f))
            .semantics { contentDescription = description }
            .pointerInput(segments, fractions) {
                detectTapGestures { position ->
                    val fractionX = (position.x / size.width.toFloat().coerceAtLeast(1f))
                        .coerceIn(0f, 0.9999f)
                    var edge = 0f
                    val index = fractions.indexOfFirst { share ->
                        edge += share
                        fractionX < edge
                    }
                    segments.getOrNull(index)?.key?.let(onSelect)
                }
            },
    ) {
        val gap = 1.5.dp.toPx()
        var left = 0f
        fractions.forEachIndexed { index, fraction ->
            val segment = segments[index]
            val role = segment.role ?: PartRole.Other
            val selected = segment.key == selectedKey
            val right = left + size.width * fraction
            val drawLeft = left + if (index == 0) 0f else gap / 2f
            val drawRight = right - if (index == fractions.lastIndex) 0f else gap / 2f
            val top = if (selectedKey != null && !selected) inactiveTop.toPx() else 0f
            val width = (drawRight - drawLeft).coerceAtLeast(1f)
            val alpha = if (selectedKey == null || selected) 1f else nonSelectedAlpha
            drawRoundRect(
                color = atlasPartitionColor(role, segment.key ?: segment.label).copy(alpha = alpha),
                topLeft = Offset(drawLeft, top),
                size = Size(width, size.height - top),
                cornerRadius = CornerRadius(
                    x = minOf(10.dp.toPx(), width / 2f),
                    y = minOf(10.dp.toPx(), (size.height - top) / 2f),
                )
            )
            left = right
        }
    }
}

@Composable
private fun RoleLegend(
    roles: List<PartRole>,
    selectedRole: PartRole?,
    onSelect: (PartRole) -> Unit,
) {
    val colors = LocalGlassColors.current
    Row(
        modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        for (role in roles) {
            val isSelected = role == selectedRole
            val background by animateColorAsState(
                targetValue = if (isSelected) {
                    atlasRoleColor(role).copy(alpha = 0.16f)
                } else {
                    Color.Transparent
                },
                animationSpec = tween(180),
                label = "legendBackground-${role.name}",
            )
            Row(
                verticalAlignment = Alignment.CenterVertically,
                modifier = Modifier
                    .heightIn(min = 48.dp)
                    .clip(RoundedCornerShape(percent = 50))
                    .background(background)
                    .clickable { onSelect(role) }
                    .padding(horizontal = 11.dp),
            ) {
                Box(
                    Modifier.size(8.dp)
                        .clip(CircleShape)
                        .background(atlasRoleColor(role)),
                )
                Spacer(Modifier.width(7.dp))
                Text(
                    text = atlasRoleLabel(role),
                    style = GlasmioTheme.typography.bodyMedium,
                    color = if (isSelected) colors.content else colors.secondaryContent,
                    fontWeight = if (isSelected) FontWeight.SemiBold else FontWeight.Normal,
                )
            }
        }
    }
}

@Composable
private fun WindowsMark(
    color: Color,
    modifier: Modifier = Modifier,
) {
    Canvas(modifier) {
        val gap = size.minDimension * 0.09f
        val cellWidth = (size.width - gap) / 2f
        val cellHeight = (size.height - gap) / 2f
        val radius = CornerRadius(size.minDimension * 0.06f)
        drawRoundRect(
            color = color,
            topLeft = Offset.Zero,
            size = Size(cellWidth, cellHeight),
            cornerRadius = radius,
        )
        drawRoundRect(
            color = color,
            topLeft = Offset(cellWidth + gap, 0f),
            size = Size(cellWidth, cellHeight),
            cornerRadius = radius,
        )
        drawRoundRect(
            color = color,
            topLeft = Offset(0f, cellHeight + gap),
            size = Size(cellWidth, cellHeight),
            cornerRadius = radius,
        )
        drawRoundRect(
            color = color,
            topLeft = Offset(cellWidth + gap, cellHeight + gap),
            size = Size(cellWidth, cellHeight),
            cornerRadius = radius,
        )
    }
}
