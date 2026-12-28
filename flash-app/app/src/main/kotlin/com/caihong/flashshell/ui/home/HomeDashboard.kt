package com.caihong.flashshell.ui.home

import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.animateDpAsState
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.spring
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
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
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.HomeBandMath
import com.caihong.flashshell.data.HomeMath
import com.caihong.flashshell.data.PartRole
import com.caihong.flashshell.data.PartitionMath
import com.caihong.flashshell.ui.designsystem.StaggerItem
import io.github.neoruaa.glasmio.core.GlassColors
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.ui.GlasmioCard
import kotlin.math.roundToInt

/**
 * 首页完整构图：
 * · 横屏 4/8 不对称双栏：左=状态+Android，右=Windows 双容量仪表；
 * · 竖屏仍维持 3/5 关系，窗口过窄才改成单栏；
 * · 分区角色带跨全宽，以角色字形、尺寸和选中抬升表达内容，不显示整盘百分比。
 *
 * 彩色大卡是读数内容本身，不再叠玻璃；玻璃由壳级导航/工具栏采样这些色块。
 */
@Composable
internal fun HomeDashboard(reading: HomeReading) {
    BoxWithConstraints(Modifier.fillMaxWidth()) {
        val wide = maxWidth >= 700.dp
        Column(
            modifier = Modifier.fillMaxWidth(),
            verticalArrangement = Arrangement.spacedBy(18.dp),
        ) {
            StaggerItem(0, Modifier.fillMaxWidth()) {
                if (wide) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(16.dp),
                        verticalAlignment = Alignment.Top,
                    ) {
                        Column(
                            modifier = Modifier.weight(0.36f),
                            verticalArrangement = Arrangement.spacedBy(16.dp),
                        ) {
                            DeploymentStatusCard(
                                reading = reading,
                                modifier = Modifier.fillMaxWidth().heightIn(min = 214.dp),
                            )
                            AndroidSystemCard(
                                reading = reading,
                                modifier = Modifier.fillMaxWidth().heightIn(min = 250.dp),
                            )
                        }
                        WindowsStorageCard(
                            reading = reading,
                            modifier = Modifier.weight(0.64f).heightIn(min = 480.dp),
                        )
                    }
                } else {
                    Column(verticalArrangement = Arrangement.spacedBy(16.dp)) {
                        DeploymentStatusCard(reading, Modifier.fillMaxWidth().heightIn(min = 214.dp))
                        AndroidSystemCard(reading, Modifier.fillMaxWidth().heightIn(min = 250.dp))
                        WindowsStorageCard(reading, Modifier.fillMaxWidth().heightIn(min = 480.dp))
                    }
                }
            }
            StaggerItem(1, Modifier.fillMaxWidth()) {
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
    val detected = reading.windowsPartitionDetected
    val fill by animateColorAsState(
        targetValue = if (detected) DashboardPalette.StatusDetected else DashboardPalette.StatusMissing,
        animationSpec = tween(320),
        label = "deploymentStatusFill",
    )
    val ink = if (detected) DashboardPalette.StatusDetectedInk else DashboardPalette.StatusMissingInk
    val status = stringResource(
        if (detected) R.string.home_status_partition_detected else R.string.home_status_partition_missing,
    )
    val detail = stringResource(
        if (detected) R.string.home_status_detected_detail else R.string.home_status_missing_detail,
        PartitionMath.formatGiB(reading.windowsBytes),
    )

    Box(
        modifier
            .clip(RoundedCornerShape(30.dp))
            .background(fill),
    ) {
        WindowsMark(
            color = ink,
            modifier = Modifier
                .align(Alignment.BottomEnd)
                .padding(18.dp)
                .size(92.dp)
                .alpha(0.12f),
        )
        Column(Modifier.fillMaxWidth().padding(22.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                WindowsMark(color = ink, modifier = Modifier.size(18.dp))
                Spacer(Modifier.width(8.dp))
                Text(
                    text = stringResource(R.string.home_deploy_status).uppercase(),
                    style = GlasmioTheme.typography.labelLarge,
                    color = ink.copy(alpha = 0.74f),
                    fontWeight = FontWeight.SemiBold,
                )
            }
            Spacer(Modifier.height(26.dp))
            Text(
                text = status,
                style = GlasmioTheme.typography.headlineLarge,
                color = ink,
                fontWeight = FontWeight.SemiBold,
                maxLines = 1,
            )
            Spacer(Modifier.height(7.dp))
            Text(
                text = detail,
                style = GlasmioTheme.typography.bodyLarge,
                color = ink.copy(alpha = 0.74f),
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
    GlasmioCard(modifier) {
        Column(Modifier.fillMaxWidth().padding(20.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(
                    Modifier.size(8.dp)
                        .clip(CircleShape)
                        .background(RolePalette.Userdata),
                )
                Spacer(Modifier.width(8.dp))
                Text(
                    text = stringResource(R.string.home_android_system).uppercase(),
                    style = GlasmioTheme.typography.labelLarge,
                    color = colors.secondaryContent,
                    fontWeight = FontWeight.SemiBold,
                )
            }
            Spacer(Modifier.height(18.dp))
            Text(
                text = reading.dataAvailBytes?.let(PartitionMath::formatGiB) ?: "—",
                style = GlasmioTheme.typography.headlineLarge.copy(
                    fontFamily = FontFamily.Monospace,
                    fontFeatureSettings = "tnum",
                ),
                color = colors.content,
                fontWeight = FontWeight.SemiBold,
                maxLines = 1,
            )
            Text(
                text = stringResource(R.string.home_system_available),
                style = GlasmioTheme.typography.bodyMedium,
                color = colors.secondaryContent,
            )
            Spacer(Modifier.height(18.dp))
            Box(Modifier.fillMaxWidth().height(1.dp).background(colors.separator))
            Spacer(Modifier.height(12.dp))
            DeviceFact(
                label = stringResource(R.string.home_factory_model),
                value = reading.model ?: "—",
                colors = colors,
            )
            Spacer(Modifier.height(8.dp))
            DeviceFact(
                label = stringResource(R.string.home_abi),
                value = reading.abi,
                colors = colors,
            )
        }
    }
}

@Composable
private fun DeviceFact(
    label: String,
    value: String,
    colors: GlassColors,
) {
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Text(
            text = label,
            style = GlasmioTheme.typography.bodyMedium,
            color = colors.secondaryContent,
        )
        Spacer(Modifier.weight(1f))
        Text(
            text = value,
            style = GlasmioTheme.typography.bodyMedium.copy(
                fontFamily = FontFamily.Monospace,
                fontFeatureSettings = "tnum",
            ),
            color = colors.content,
            textAlign = TextAlign.End,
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
    Box(
        modifier
            .clip(RoundedCornerShape(32.dp))
            .background(DashboardPalette.WindowsPanel),
    ) {
        Column(Modifier.fillMaxWidth().padding(24.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(
                    Modifier.size(34.dp)
                        .clip(RoundedCornerShape(11.dp))
                        .background(DashboardPalette.WindowsInk.copy(alpha = 0.10f)),
                    contentAlignment = Alignment.Center,
                ) {
                    WindowsMark(color = DashboardPalette.WindowsInk, modifier = Modifier.size(18.dp))
                }
                Spacer(Modifier.width(12.dp))
                Column(Modifier.weight(1f)) {
                    Text(
                        text = stringResource(R.string.home_windows_storage),
                        style = GlasmioTheme.typography.titleLarge,
                        color = DashboardPalette.WindowsInk,
                        fontWeight = FontWeight.SemiBold,
                    )
                    Text(
                        text = stringResource(R.string.home_windows_storage_summary),
                        style = GlasmioTheme.typography.bodySmall,
                        color = DashboardPalette.WindowsInk.copy(alpha = 0.64f),
                    )
                }
            }
            Spacer(Modifier.height(18.dp))
            BoxWithConstraints(Modifier.fillMaxWidth()) {
                val diameter = if (maxWidth >= 520.dp) 178.dp else 148.dp
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.SpaceEvenly,
                    verticalAlignment = Alignment.Top,
                ) {
                    CapacityGauge(
                        label = stringResource(R.string.home_capacity_esp),
                        totalBytes = reading.espBytes,
                        usedBytes = reading.espUsedBytes,
                        accent = DashboardPalette.EspRing,
                        diameter = diameter,
                        modifier = Modifier.weight(1f),
                    )
                    Spacer(Modifier.width(12.dp))
                    CapacityGauge(
                        label = stringResource(R.string.home_capacity_windows),
                        totalBytes = reading.windowsBytes,
                        usedBytes = reading.windowsUsedBytes,
                        accent = DashboardPalette.WindowsRing,
                        diameter = diameter,
                        modifier = Modifier.weight(1f),
                    )
                }
            }
            Spacer(Modifier.height(20.dp))
            Box(
                Modifier.fillMaxWidth()
                    .height(1.dp)
                    .background(DashboardPalette.WindowsInk.copy(alpha = 0.14f)),
            )
            Spacer(Modifier.height(14.dp))
            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                Text(
                    text = stringResource(R.string.label_disk_total),
                    style = GlasmioTheme.typography.bodyMedium,
                    color = DashboardPalette.WindowsInk.copy(alpha = 0.58f),
                )
                Spacer(Modifier.width(8.dp))
                Text(
                    text = PartitionMath.formatGiB(reading.diskTotalBytes),
                    style = GlasmioTheme.typography.bodyMedium.copy(
                        fontFamily = FontFamily.Monospace,
                        fontFeatureSettings = "tnum",
                    ),
                    color = DashboardPalette.WindowsInk,
                )
                Spacer(Modifier.weight(1f))
                Text(
                    text = "${reading.partitionCount} · ${stringResource(R.string.label_partition_count)}",
                    style = GlasmioTheme.typography.bodyMedium,
                    color = DashboardPalette.WindowsInk.copy(alpha = 0.68f),
                )
            }
        }
    }
}

@Composable
private fun CapacityGauge(
    label: String,
    totalBytes: Long,
    usedBytes: Long?,
    accent: Color,
    diameter: Dp,
    modifier: Modifier = Modifier,
) {
    val hasUsage = usedBytes != null && totalBytes > 0L
    val target = if (hasUsage) {
        (usedBytes!!.toFloat() / totalBytes.toFloat()).coerceIn(0f, 1f)
    } else {
        0f
    }
    val progress by animateFloatAsState(
        targetValue = target,
        animationSpec = spring(dampingRatio = 0.82f, stiffness = 220f),
        label = "capacity-$label",
    )
    val totalText = PartitionMath.formatGiB(totalBytes)
    val usedText = usedBytes?.let(PartitionMath::formatGiB)
    val description = if (hasUsage) {
        stringResource(R.string.home_capacity_a11y, label, usedText.orEmpty(), totalText)
    } else {
        stringResource(R.string.home_capacity_a11y_unknown, label, totalText)
    }

    Column(
        modifier = modifier.semantics { contentDescription = description },
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Box(Modifier.size(diameter), contentAlignment = Alignment.Center) {
            Canvas(Modifier.fillMaxSize()) {
                val strokeWidth = diameter.toPx() * 0.075f
                val inset = strokeWidth / 2f
                val arcSize = Size(size.width - strokeWidth, size.height - strokeWidth)
                val arcOrigin = Offset(inset, inset)
                drawArc(
                    color = accent.copy(alpha = 0.18f),
                    startAngle = -90f,
                    sweepAngle = 360f,
                    useCenter = false,
                    topLeft = arcOrigin,
                    size = arcSize,
                    style = Stroke(width = strokeWidth, cap = StrokeCap.Round),
                )
                if (hasUsage && progress > 0f) {
                    drawArc(
                        color = accent,
                        startAngle = -90f,
                        sweepAngle = 360f * progress,
                        useCenter = false,
                        topLeft = arcOrigin,
                        size = arcSize,
                        style = Stroke(width = strokeWidth, cap = StrokeCap.Round),
                    )
                }
            }
            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                Text(
                    text = if (hasUsage) "${(progress * 100f).roundToInt()}%" else "—",
                    style = GlasmioTheme.typography.headlineLarge.copy(
                        fontFamily = FontFamily.Monospace,
                        fontFeatureSettings = "tnum",
                    ),
                    color = DashboardPalette.WindowsInk,
                    fontWeight = FontWeight.SemiBold,
                )
                Text(
                    text = stringResource(R.string.home_used).uppercase(),
                    style = GlasmioTheme.typography.labelMedium,
                    color = DashboardPalette.WindowsInk.copy(alpha = 0.54f),
                )
            }
        }
        Spacer(Modifier.height(12.dp))
        Text(
            text = label,
            style = GlasmioTheme.typography.titleMedium,
            color = DashboardPalette.WindowsInk,
            fontWeight = FontWeight.SemiBold,
        )
        Spacer(Modifier.height(3.dp))
        Text(
            text = "${usedText ?: "—"} / $totalText",
            style = GlasmioTheme.typography.bodyMedium.copy(
                fontFamily = FontFamily.Monospace,
                fontFeatureSettings = "tnum",
            ),
            color = DashboardPalette.WindowsInk.copy(alpha = 0.72f),
            textAlign = TextAlign.Center,
            maxLines = 1,
        )
        if (!hasUsage) {
            Spacer(Modifier.height(5.dp))
            Text(
                text = stringResource(R.string.home_usage_unknown),
                style = GlasmioTheme.typography.bodySmall,
                color = DashboardPalette.WindowsInk.copy(alpha = 0.54f),
            )
        }
    }
}

@Composable
private fun PartitionAtlasCard(reading: HomeReading) {
    val colors = LocalGlassColors.current
    val segments = reading.roleSegments
        .filter { it.bytes > 0L }
        .sortedBy { bandOrder(it.role ?: PartRole.Other) }
    var selectedRoleName by rememberSaveable { mutableStateOf<String?>(null) }
    val selectedRole = selectedRoleName?.let(PartRole::valueOf)
    val selectedSegment = segments.firstOrNull { it.role == selectedRole }
    val haptic = LocalHapticFeedback.current

    fun select(role: PartRole) {
        selectedRoleName = role.name
        haptic.performHapticFeedback(HapticFeedbackType.TextHandleMove)
    }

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
                        PartitionMath.formatGiB(reading.diskTotalBytes),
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
                Text(
                    text = selectedRole?.let { roleDisplayName(it) }
                        ?: stringResource(R.string.label_disk_total),
                    style = GlasmioTheme.typography.bodyLarge,
                    color = selectedRole?.let(::roleColor) ?: colors.secondaryContent,
                    fontWeight = if (selectedRole != null) FontWeight.SemiBold else FontWeight.Normal,
                )
                Spacer(Modifier.weight(1f))
                Text(
                    text = selectedSegment?.let { PartitionMath.formatGiB(it.bytes) }
                        ?: PartitionMath.formatGiB(reading.diskTotalBytes),
                    style = GlasmioTheme.typography.titleMedium.copy(
                        fontFamily = FontFamily.Monospace,
                        fontFeatureSettings = "tnum",
                    ),
                    color = colors.content,
                )
            }
            Spacer(Modifier.height(14.dp))
            PartitionBand(
                segments = segments,
                selectedRole = selectedRole,
                onSelect = ::select,
            )
            Spacer(Modifier.height(14.dp))
            RoleLegend(
                segments = segments,
                selectedRole = selectedRole,
                onSelect = ::select,
            )
        }
    }
}

@Composable
private fun PartitionBand(
    segments: List<HomeMath.DonutSegment>,
    selectedRole: PartRole?,
    onSelect: (PartRole) -> Unit,
) {
    val colors = LocalGlassColors.current
    val fractions = remember(segments) {
        HomeBandMath.displayFractions(segments.map { it.bytes })
    }
    val shape = RoundedCornerShape(14.dp)

    Box(
        Modifier.fillMaxWidth()
            .height(64.dp)
            .clip(shape)
            .background(colors.content.copy(alpha = 0.07f)),
    ) {
        Row(Modifier.fillMaxSize()) {
            for ((index, segment) in segments.withIndex()) {
                val role = segment.role ?: PartRole.Other
                val isSelected = role == selectedRole
                val roleLabel = roleDisplayName(role)
                val sizeLabel = PartitionMath.formatGiB(segment.bytes)
                val description = stringResource(R.string.home_band_segment_a11y, roleLabel, sizeLabel)
                val weight by animateFloatAsState(
                    targetValue = fractions[index] * if (isSelected) 1.10f else 1f,
                    animationSpec = spring(dampingRatio = 0.82f, stiffness = 260f),
                    label = "bandWeight-${role.name}",
                )
                val lift by animateDpAsState(
                    targetValue = if (isSelected) 0.dp else 6.dp,
                    animationSpec = spring(dampingRatio = 0.82f, stiffness = 360f),
                    label = "bandLift-${role.name}",
                )
                Box(
                    Modifier.weight(weight.coerceAtLeast(0.0001f))
                        .fillMaxHeight()
                        .semantics {
                            contentDescription = description
                            selected = isSelected
                        }
                        .clickable { onSelect(role) }
                        .padding(top = lift)
                        .background(roleColor(role)),
                )
            }
        }
    }
}

@Composable
private fun RoleLegend(
    segments: List<HomeMath.DonutSegment>,
    selectedRole: PartRole?,
    onSelect: (PartRole) -> Unit,
) {
    val colors = LocalGlassColors.current
    Row(
        modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        for (segment in segments) {
            val role = segment.role ?: PartRole.Other
            val isSelected = role == selectedRole
            val background by animateColorAsState(
                targetValue = if (isSelected) roleColor(role).copy(alpha = 0.16f) else Color.Transparent,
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
                        .background(roleColor(role)),
                )
                Spacer(Modifier.width(7.dp))
                Text(
                    text = roleDisplayName(role),
                    style = GlasmioTheme.typography.bodyMedium,
                    color = if (isSelected) colors.content else colors.secondaryContent,
                    fontWeight = if (isSelected) FontWeight.SemiBold else FontWeight.Normal,
                )
            }
        }
    }
}

@Composable
private fun roleDisplayName(role: PartRole): String = when (role) {
    PartRole.AndroidSmall -> stringResource(R.string.home_role_android_small)
    PartRole.Super -> "super"
    PartRole.Userdata -> "userdata"
    PartRole.Esp -> "ESP"
    PartRole.Windows -> "Windows"
    PartRole.Linux -> "Linux"
    PartRole.Macos -> "macOS"
    PartRole.Other -> stringResource(R.string.home_role_system_small)
}

private fun bandOrder(role: PartRole): Int = when (role) {
    PartRole.Other, PartRole.AndroidSmall -> 0
    PartRole.Super -> 1
    PartRole.Userdata -> 2
    PartRole.Esp -> 3
    PartRole.Windows -> 4
    PartRole.Linux -> 5
    PartRole.Macos -> 6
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

private object DashboardPalette {
    val StatusDetected = Color(0xFF70551B)
    val StatusDetectedInk = Color(0xFFFFF7DD)
    val StatusMissing = Color(0xFF303A49)
    val StatusMissingInk = Color(0xFFF0F4FA)

    val WindowsPanel = Color(0xFF123D68)
    val WindowsInk = Color(0xFFF2F7FF)
    val EspRing = Color(0xFF76D9CC)
    val WindowsRing = Color(0xFFA8C8FF)
}
