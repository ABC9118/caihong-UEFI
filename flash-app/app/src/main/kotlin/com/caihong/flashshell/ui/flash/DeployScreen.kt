package com.caihong.flashshell.ui.flash

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Build
import androidx.compose.material.icons.filled.Computer
import androidx.compose.material.icons.filled.Info
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.filled.Storage
import androidx.compose.material.icons.filled.Terminal
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.DeployGate
import com.caihong.flashshell.data.ShrinkJournal
import com.caihong.flashshell.ui.home.HomeReading
import com.caihong.flashshell.ui.home.rememberHomeReading
import com.caihong.flashshell.ui.designsystem.AtlasColors
import com.caihong.flashshell.ui.designsystem.AtlasPage
import com.caihong.flashshell.ui.designsystem.AtlasSectionLabel
import com.caihong.flashshell.ui.designsystem.LocalShellRefreshTick
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.ui.GlasmioGroupedList
import java.io.File

private val BootTone = Color(0xFF6E6E73)
private val LinuxTone = Color(0xFF7C8A62)
private val MacosTone = Color(0xFF8A7183)
private val ShrinkTone = Color(0xFFB0764C)
private val RepairTone = Color(0xFF5E7C8A)

/**
 * 部署落地页（批1 改版；PLAN-01 §2）：两组入口。
 * 组 A 工具（不需缩容）：合体 boot 修补、缩容及分区、UEFI 启动修复、macOS 占位。
 * 组 B 系统安装（需先缩容分区）：Windows、Linux——门控未达时置灰并显示原因。
 * 门控=双信号（[DeployGate]）：分区表布局 + 缩容事务 journal，任一命中即开放。
 */
@Composable
fun DeployScreen(
    onStartWindows: () -> Unit,
    onStartShrink: () -> Unit = {},
    onStartDriver: () -> Unit = {},
    onStartBootPatch: () -> Unit = {},
    onStartPartMgr: () -> Unit = {},
    onStartWinDesk: () -> Unit = {},
) {
    val reading = rememberHomeReading(LocalShellRefreshTick.current)
    // 批1 门控第二信号：缩容事务 journal（批2 事务写入；本期只读判定）。
    val context = LocalContext.current
    val journalFile = remember(context) {
        File(context.applicationContext.filesDir, "shrink-journal.json")
    }
    val journal = remember(journalFile) { ShrinkJournal.load(journalFile) }
    val gate = remember(reading, journal) {
        reading?.let {
            DeployGate.evaluate(
                DeployGate.Signals(
                    espDetected = it.espBytes > 0L,
                    windowsNtfsDetected = it.windowsPartitionDetected,
                    linuxPartitionDetected = it.linuxPartitionDetected,
                    shrinkJournalComplete = journal?.complete == true,
                ),
            )
        }
    }
    AtlasPage(
        title = stringResource(R.string.nav_flash),
        subtitle = stringResource(R.string.deploy_subtitle),
    ) {
        item(key = "deploy-tools-label") {
            AtlasSectionLabel(text = stringResource(R.string.deploy_group_tools))
        }
        item(key = "deploy-tools") {
            GlasmioGroupedList {
                DeployMethodRow(
                    title = stringResource(R.string.deploy_boot_patch),
                    summary = stringResource(R.string.deploy_boot_patch_summary),
                    icon = Icons.Default.Build,
                    tone = BootTone,
                    enabled = true,
                    onClick = onStartBootPatch,
                    showTopSeparator = false,
                )
                DeployMethodRow(
                    title = stringResource(R.string.deploy_shrink),
                    summary = stringResource(R.string.deploy_shrink_summary),
                    icon = Icons.Default.Storage,
                    tone = ShrinkTone,
                    enabled = true,
                    onClick = onStartShrink,
                )
                DeployMethodRow(
                    title = "分区管理",
                    summary = "查看 / 删除 / 新建 userdata 之后的 GPT 分区",
                    icon = Icons.Default.Storage,
                    tone = RepairTone,
                    enabled = true,
                    onClick = onStartPartMgr,
                )
                DeployMethodRow(
                    title = "驱动注入",
                    summary = "校验驱动 ZIP 并投放到 Windows 分区",
                    icon = Icons.Default.Settings,
                    tone = RepairTone,
                    enabled = true,
                    onClick = onStartDriver,
                )
                DeployMethodRow(
                    title = stringResource(R.string.deploy_boot_repair),
                    summary = stringResource(R.string.deploy_boot_repair_summary),
                    icon = Icons.Default.Settings,
                    tone = RepairTone,
                    enabled = false,
                )
                DeployMethodRow(
                    title = stringResource(R.string.deploy_macos),
                    summary = macosSummary(reading),
                    icon = Icons.Default.Computer,
                    tone = MacosTone,
                    enabled = false,
                    detail = macosDetail(reading),
                )
            }
        }
        item(key = "deploy-install-label") {
            AtlasSectionLabel(text = stringResource(R.string.deploy_group_install))
        }
        item(key = "deploy-install") {
            GlasmioGroupedList {
                DeployMethodRow(
                    title = stringResource(R.string.deploy_windows),
                    summary = stringResource(R.string.deploy_windows_summary),
                    icon = Icons.Default.Info,
                    tone = AtlasColors.Windows,
                    enabled = gate?.get(DeployGate.System.Windows)?.open == true,
                    blockedReason = gateBlockedText(gate?.get(DeployGate.System.Windows)),
                    detail = installDetail(reading?.windowsInstalled),
                    onClick = if (gate?.get(DeployGate.System.Windows)?.open == true) onStartWinDesk else null,
                    showTopSeparator = false,
                )
                DeployMethodRow(
                    title = stringResource(R.string.deploy_linux),
                    summary = stringResource(R.string.deploy_linux_summary),
                    icon = Icons.Default.Terminal,
                    tone = LinuxTone,
                    enabled = gate?.get(DeployGate.System.Linux)?.open == true,
                    blockedReason = gateBlockedText(gate?.get(DeployGate.System.Linux)),
                    detail = installDetail(reading?.linuxPartitionDetected),
                )
            }
        }
    }
}

/** macOS 占位摘要：检测态如实显示（PLAN-06 §1）。 */
@Composable
private fun macosSummary(reading: HomeReading?): String = when {
    reading == null -> stringResource(R.string.deploy_macos_summary)
    reading.macosPartitionDetected -> stringResource(R.string.deploy_macos_detected)
    else -> stringResource(R.string.deploy_macos_not_detected)
}

/** macOS 占位附加行：检测态 + 安装提示。 */
@Composable
private fun macosDetail(reading: HomeReading?): String =
    stringResource(R.string.deploy_macos_hint)

/** 安装状态角标：已安装=绿，未安装/未知=灰。 */
@Composable
private fun installDetail(installed: Boolean?): String = when (installed) {
    true -> stringResource(R.string.deploy_installed)
    else -> stringResource(R.string.deploy_not_installed)
}

/** 门控置灰原因（开放=null）。 */
@Composable
private fun gateBlockedText(gate: DeployGate.Gate?): String? =
    if (gate?.open == false) stringResource(R.string.deploy_gate_needs_shrink) else null

@Composable
private fun DeployMethodRow(
    title: String,
    summary: String,
    icon: ImageVector,
    tone: Color,
    showTopSeparator: Boolean = true,
    enabled: Boolean = true,
    blockedReason: String? = null,
    detail: String? = null,
    onClick: (() -> Unit)? = null,
) {
    val colors = LocalGlassColors.current
    Column(Modifier.fillMaxWidth().padding(horizontal = 16.dp)) {
        if (showTopSeparator) {
            Box(Modifier.fillMaxWidth().height(1.dp).background(colors.separator))
        }
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .then(if (onClick != null) Modifier.clickable(onClick = onClick) else Modifier)
                .padding(vertical = 12.dp),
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
                    color = if (enabled) colors.content else colors.content.copy(alpha = 0.45f),
                    fontWeight = FontWeight.Medium,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                Text(
                    text = blockedReason ?: summary,
                    style = GlasmioTheme.typography.bodySmall,
                    color = if (enabled) colors.secondaryContent else colors.secondaryContent.copy(alpha = 0.45f),
                    maxLines = 2,
                    overflow = TextOverflow.Ellipsis,
                )
            }
            Spacer(Modifier.width(10.dp))
            detail?.let {
                Text(
                    text = it,
                    style = GlasmioTheme.typography.labelMedium,
                    color = colors.secondaryContent,
                    fontWeight = FontWeight.Medium,
                    maxLines = 1,
                )
            }
        }
    }
}

