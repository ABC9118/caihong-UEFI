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
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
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
 * · 横屏 4/8 不对称双栏：左=状态+Android，右=部署卷容量；
 * · 竖屏仍维持 3/5 关系，窗口过窄才改成单栏；
 * · 分区角色带跨全宽，以角色字形、尺寸和选中抬升表达内容，不显示整盘百分比。
 *
 * 用量不可读时展示真实分区容量，不用空环占据视觉面积。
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
                                modifier = Modifier.fillMaxWidth().heightIn(min = 140.dp),
                            )
                            AndroidSystemCard(
                                reading = reading,
                                modifier = Modifier.fillMaxWidth().heightIn(min = 272.dp),
                            )
                        }
                        WindowsStorageCard(
                            reading = reading,
                            modifier = Modifier.weight(0.64f).heightIn(min = 444.dp),
                        )
                    }
                } else {
                    Column(verticalArrangement = Arrangement.spacedBy(16.dp)) {
                        DeploymentStatusCard(reading, Modifier.fillMaxWidth().heightIn(min = 140.dp))
                        AndroidSystemCard(reading, Modifier.fillMaxWidth().heightIn(min = 272.dp))
                        WindowsStorageCard(reading, Modifier.fillMaxWidth().heightIn(min = 380.dp))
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
            .clip(RoundedCornerShape(28.dp))
            .background(fill),
    ) {
        WindowsMark(
            color = ink,
            modifier = Modifier
                .align(Alignment.BottomEnd)
                .padding(16.dp)
                .size(76.dp)
                .alpha(0.12f),
        )
        Column(Modifier.fillMaxWidth().padding(18.dp)) {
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
            Spacer(Modifier.height(14.dp))
            Text(
                text = status,
                style = GlasmioTheme.typography.headlineLarge,
                color = ink,
                fontWeight = FontWeight.SemiBold,
                maxLines = 1,
            )
            Spacer(Modifier.height(4.dp))
            Text(
                text = detail,
                style = GlasmioTheme.typography.bodyMedium,
                color = ink.copy(alpha = 0.82f),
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
        animationSpec = spring(dampingRatio = 0.84f, stiffness = 220f),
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
        Column(Modifier.fillMaxWidth().padding(horizontal = 18.dp, vertical = 17.dp)) {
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
                                    if (reading.charging) RolePalette.Userdata
                                    else RolePalette.Linux,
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
                            .background(RolePalette.Userdata),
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
    Box(
        modifier
            .clip(RoundedCornerShape(28.dp))
            .background(DashboardPalette.WindowsPanel),
    ) {
        Column(Modifier.fillMaxWidth().padding(22.dp)) {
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
            Spacer(Modifier.height(16.dp))
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                VolumeCapacityTile(
                    label = stringResource(R.string.home_capacity_esp),
                    totalBytes = reading.espBytes,
                    usedBytes = reading.espUsedBytes,
                    accent = DashboardPalette.EspRing,
                    modifier = Modifier.weight(1f),
                )
                VolumeCapacityTile(
                    label = stringResource(R.string.home_capacity_windows),
                    totalBytes = reading.windowsBytes,
                    usedBytes = reading.windowsUsedBytes,
                    accent = DashboardPalette.WindowsRing,
                    modifier = Modifier.weight(1f),
                )
            }
            Spacer(Modifier.height(16.dp))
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
                    color = DashboardPalette.WindowsInk.copy(alpha = 0.72f),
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
                    color = DashboardPalette.WindowsInk.copy(alpha = 0.76f),
                )
            }
        }
    }
}

@Composable
private fun VolumeCapacityTile(
    label: String,
    totalBytes: Long,
    usedBytes: Long?,
    accent: Color,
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
        label = "volumeUsage-$label",
    )
    val totalText = PartitionMath.formatGiB(totalBytes)
    val usedText = usedBytes?.let(PartitionMath::formatGiB)
    val description = if (hasUsage) {
        stringResource(R.string.home_capacity_a11y, label, usedText.orEmpty(), totalText)
    } else {
        stringResource(R.string.home_capacity_a11y_unknown, label, totalText)
    }

    Column(
        modifier = modifier
            .heightIn(min = 256.dp)
            .clip(RoundedCornerShape(22.dp))
            .background(DashboardPalette.WindowsInk.copy(alpha = 0.08f))
            .semantics { contentDescription = description }
            .padding(17.dp),
        verticalArrangement = Arrangement.SpaceBetween,
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Box(
                Modifier.size(9.dp)
                    .clip(CircleShape)
                    .background(accent),
            )
            Spacer(Modifier.width(8.dp))
            Text(
                text = label,
                style = GlasmioTheme.typography.titleMedium,
                color = DashboardPalette.WindowsInk,
                fontWeight = FontWeight.SemiBold,
            )
            Spacer(Modifier.weight(1f))
            Text(
                text = if (hasUsage) "${(progress * 100f).roundToInt()}%" else "—",
                style = GlasmioTheme.typography.labelLarge.copy(
                    fontFamily = FontFamily.Monospace,
                    fontFeatureSettings = "tnum",
                ),
                color = DashboardPalette.WindowsInk.copy(alpha = if (hasUsage) 0.92f else 0.68f),
            )
        }
        Spacer(Modifier.height(20.dp))
        Text(
            text = totalText,
            style = GlasmioTheme.typography.headlineLarge.copy(
                fontFamily = FontFamily.Monospace,
                fontFeatureSettings = "tnum",
            ),
            color = DashboardPalette.WindowsInk,
            fontWeight = FontWeight.SemiBold,
            maxLines = 1,
        )
        Text(
            text = stringResource(R.string.home_volume_capacity),
            style = GlasmioTheme.typography.bodySmall,
            color = DashboardPalette.WindowsInk.copy(alpha = 0.72f),
        )
        Spacer(Modifier.height(16.dp))
        Box(
            Modifier.fillMaxWidth()
                .height(8.dp)
                .clip(RoundedCornerShape(percent = 50))
                .background(DashboardPalette.WindowsInk.copy(alpha = 0.14f)),
        ) {
            if (hasUsage && progress > 0f) {
                Box(
                    Modifier.fillMaxWidth(progress)
                        .fillMaxHeight()
                        .clip(RoundedCornerShape(percent = 50))
                        .background(accent),
                )
            }
        }
        Spacer(Modifier.height(8.dp))
        Text(
            text = if (hasUsage) {
                "${usedText ?: "—"} / $totalText"
            } else {
                stringResource(R.string.home_usage_unknown)
            },
            style = GlasmioTheme.typography.bodySmall.copy(
                fontFamily = if (hasUsage) FontFamily.Monospace else FontFamily.Default,
                fontFeatureSettings = if (hasUsage) "tnum" else null,
            ),
            color = DashboardPalette.WindowsInk.copy(alpha = 0.78f),
            maxLines = 1,
        )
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
                        ?: stringResource(R.string.home_partition_atlas_hint),
                    style = GlasmioTheme.typography.bodyLarge,
                    color = selectedRole?.let(::roleColor) ?: colors.secondaryContent,
                    fontWeight = if (selectedRole != null) FontWeight.SemiBold else FontWeight.Normal,
                )
                if (selectedSegment != null) {
                    Spacer(Modifier.weight(1f))
                    Text(
                        text = PartitionMath.formatGiB(selectedSegment.bytes),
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
    val StatusDetected = Color(0xFF68572F)
    val StatusDetectedInk = Color(0xFFFFF7DD)
    val StatusMissing = Color(0xFF303A49)
    val StatusMissingInk = Color(0xFFF0F4FA)

    val WindowsPanel = Color(0xFF123D68)
    val WindowsInk = Color(0xFFF2F7FF)
    val EspRing = Color(0xFF76D9CC)
    val WindowsRing = Color(0xFFA8C8FF)
}
