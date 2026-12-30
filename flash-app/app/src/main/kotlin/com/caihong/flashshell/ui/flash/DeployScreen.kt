package com.caihong.flashshell.ui.flash

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Build
import androidx.compose.material.icons.filled.Computer
import androidx.compose.material.icons.filled.Terminal
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.PartitionMath
import com.caihong.flashshell.ui.home.HomeReading
import com.caihong.flashshell.ui.home.rememberHomeReading
import com.caihong.flashshell.ui.designsystem.AtlasColors
import com.caihong.flashshell.ui.designsystem.AtlasPage
import com.caihong.flashshell.ui.designsystem.AtlasSectionLabel
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.glass.GlassEmphasis
import io.github.neoruaa.glasmio.ui.GlasmioButton
import io.github.neoruaa.glasmio.ui.GlasmioCard
import io.github.neoruaa.glasmio.ui.GlasmioGroupedList

private val BootTone = Color(0xFF6E6E73)
private val LinuxTone = Color(0xFF7C8A62)
private val MacosTone = Color(0xFF8A7183)

/**
 * 部署落地页（用户 2026-12-28 定稿）：Windows 是唯一可执行主行动，使用中性实体
 * 面板与一个系统蓝实心按钮；合体 boot、Linux、macOS 只是同一分组列表里的预留入口。
 */
@Composable
fun DeployScreen(onStartWindows: () -> Unit) {
    val wide = LocalConfiguration.current.screenWidthDp >= 720
    val reading = rememberHomeReading()
    AtlasPage(
        title = stringResource(R.string.nav_flash),
        subtitle = stringResource(R.string.deploy_subtitle),
    ) {
        item(key = "deploy-content") {
            if (wide) {
                Row(
                    modifier = Modifier.fillMaxWidth().padding(top = 4.dp),
                    horizontalArrangement = Arrangement.spacedBy(18.dp),
                    verticalAlignment = Alignment.Top,
                ) {
                    // 右列卡片上方有 AtlasSectionLabel；左列补同样式空占位（与真实
                    // 标签同字体度量），两卡顶边对齐。
                    Column(Modifier.weight(0.58f)) {
                        AtlasSectionLabel(text = " ")
                        WindowsDeployPanel(
                            onStartWindows = onStartWindows,
                            reading = reading,
                            modifier = Modifier.fillMaxWidth(),
                        )
                    }
                    OtherMethodsPanel(Modifier.weight(0.42f))
                }
            } else {
                Column(
                    modifier = Modifier.fillMaxWidth().padding(top = 4.dp),
                    verticalArrangement = Arrangement.spacedBy(18.dp),
                ) {
                    WindowsDeployPanel(
                        onStartWindows = onStartWindows,
                        reading = reading,
                        modifier = Modifier.fillMaxWidth(),
                    )
                    OtherMethodsPanel(Modifier.fillMaxWidth())
                }
            }
        }
    }
}

@Composable
private fun WindowsDeployPanel(
    onStartWindows: () -> Unit,
    reading: HomeReading?,
    modifier: Modifier = Modifier,
) {
    val colors = LocalGlassColors.current
    GlasmioCard(modifier) {
        Column(Modifier.fillMaxWidth().padding(22.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(
                    modifier = Modifier
                        .size(46.dp)
                        .clip(RoundedCornerShape(14.dp))
                        .background(AtlasColors.Windows),
                    contentAlignment = Alignment.Center,
                ) {
                    WindowsMark(color = Color.White, modifier = Modifier.size(22.dp))
                }
                Spacer(Modifier.width(14.dp))
                Column(Modifier.weight(1f)) {
                    Text(
                        text = stringResource(R.string.deploy_windows),
                        style = GlasmioTheme.typography.titleLarge,
                        color = colors.content,
                        fontWeight = FontWeight.SemiBold,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    Text(
                        text = stringResource(R.string.deploy_windows_summary),
                        style = GlasmioTheme.typography.bodyMedium,
                        color = colors.secondaryContent,
                        maxLines = 2,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
            }
            Spacer(Modifier.height(22.dp))
            Text(
                text = stringResource(R.string.deploy_windows_steps),
                style = GlasmioTheme.typography.bodyLarge,
                color = colors.content.copy(alpha = 0.82f),
            )
            Spacer(Modifier.height(10.dp))
            Text(
                text = stringResource(R.string.deploy_windows_check_note),
                style = GlasmioTheme.typography.bodySmall,
                color = colors.secondaryContent,
            )
            Spacer(Modifier.height(14.dp))
            // 动作就绪条件（设计稿 §8）：只陈述执行条件（目标分区、本机空间），
            // 不抢首页「系统已安装」结论的职责。
            ReadinessRow(
                ok = reading?.windowsPartitionDetected == true,
                text = when {
                    reading == null -> null
                    reading.windowsPartitionDetected -> stringResource(
                        R.string.deploy_ready_partition_ok,
                        PartitionMath.formatPartitionSize(reading.windowsBytes),
                    )
                    else -> stringResource(R.string.deploy_ready_partition_missing)
                },
            )
            ReadinessRow(
                ok = reading?.dataAvailBytes != null,
                text = reading?.let {
                    val avail = it.dataAvailBytes
                    if (avail != null) {
                        stringResource(
                            R.string.deploy_ready_storage,
                            PartitionMath.formatGiB(avail),
                        )
                    } else {
                        stringResource(R.string.deploy_ready_storage_unknown)
                    }
                },
            )
            Spacer(Modifier.height(28.dp))
            GlasmioButton(
                onClick = onStartWindows,
                emphasis = GlassEmphasis.Prominent,
                modifier = Modifier.fillMaxWidth().heightIn(min = 48.dp),
            ) {
                Text(
                    text = stringResource(R.string.deploy_start),
                    fontWeight = FontWeight.SemiBold,
                )
            }
        }
    }
}

/** 就绪条件行：状态点 + 单行文字；读不到时点为琥珀色、文字如实「未知」。 */
@Composable
private fun ReadinessRow(ok: Boolean, text: String?) {
    val colors = LocalGlassColors.current
    Row(
        Modifier.fillMaxWidth().padding(vertical = 3.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(
            Modifier.size(7.dp)
                .clip(CircleShape)
                .background(if (ok) AtlasColors.Success else AtlasColors.Warning),
        )
        Spacer(Modifier.width(8.dp))
        Text(
            text = text ?: "—",
            style = GlasmioTheme.typography.bodyMedium,
            color = colors.secondaryContent,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

@Composable
private fun OtherMethodsPanel(modifier: Modifier = Modifier) {
    Column(modifier) {
        AtlasSectionLabel(stringResource(R.string.deploy_other_methods))
        GlasmioGroupedList {
            DeployMethodRow(
                title = stringResource(R.string.deploy_boot_patch),
                summary = stringResource(R.string.deploy_boot_patch_summary),
                icon = Icons.Default.Build,
                tone = BootTone,
                showTopSeparator = false,
            )
            DeployMethodRow(
                title = stringResource(R.string.deploy_linux),
                summary = stringResource(R.string.deploy_linux_summary),
                icon = Icons.Default.Terminal,
                tone = LinuxTone,
            )
            DeployMethodRow(
                title = stringResource(R.string.deploy_macos),
                summary = stringResource(R.string.deploy_macos_summary),
                icon = Icons.Default.Computer,
                tone = MacosTone,
            )
        }
    }
}

@Composable
private fun DeployMethodRow(
    title: String,
    summary: String,
    icon: ImageVector,
    tone: Color,
    showTopSeparator: Boolean = true,
) {
    val colors = LocalGlassColors.current
    Column(Modifier.fillMaxWidth().padding(horizontal = 16.dp)) {
        if (showTopSeparator) {
            Box(Modifier.fillMaxWidth().height(1.dp).background(colors.separator))
        }
        Row(
            modifier = Modifier.padding(vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Box(
                modifier = Modifier
                    .size(34.dp)
                    .clip(RoundedCornerShape(11.dp))
                    .background(tone.copy(alpha = 0.16f)),
                contentAlignment = Alignment.Center,
            ) {
                Icon(
                    imageVector = icon,
                    contentDescription = null,
                    tint = tone,
                    modifier = Modifier.size(18.dp),
                )
            }
            Spacer(Modifier.width(12.dp))
            Column(Modifier.weight(1f)) {
                Text(
                    text = title,
                    style = GlasmioTheme.typography.bodyLarge,
                    color = colors.content,
                    fontWeight = FontWeight.Medium,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                Text(
                    text = summary,
                    style = GlasmioTheme.typography.bodySmall,
                    color = colors.secondaryContent,
                    maxLines = 2,
                    overflow = TextOverflow.Ellipsis,
                )
            }
            Spacer(Modifier.width(10.dp))
            Text(
                text = stringResource(R.string.deploy_coming_soon),
                style = GlasmioTheme.typography.labelMedium,
                color = colors.secondaryContent,
                fontWeight = FontWeight.Medium,
                maxLines = 1,
            )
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
