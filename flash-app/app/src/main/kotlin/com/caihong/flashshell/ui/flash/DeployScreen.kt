package com.caihong.flashshell.ui.flash

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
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
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.ui.designsystem.AtlasColors
import com.caihong.flashshell.ui.designsystem.AtlasPage
import com.caihong.flashshell.ui.designsystem.AtlasStatusPill
import com.caihong.flashshell.ui.designsystem.StaggerItem
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.glass.GlassEmphasis
import io.github.neoruaa.glasmio.ui.GlasmioButton

@Composable
fun DeployScreen(onStartWindows: () -> Unit) {
    val wide = LocalConfiguration.current.screenWidthDp >= 720
    AtlasPage(
        title = stringResource(R.string.nav_flash),
        subtitle = stringResource(R.string.deploy_subtitle),
    ) {
        item(key = "deploy-cards") {
            StaggerItem(0) {
                if (wide) {
                    Column(Modifier.fillMaxWidth()) {
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(16.dp),
                        ) {
                            DeployPrimaryCard(
                                badge = "BOOT",
                                title = stringResource(R.string.deploy_boot_patch),
                                subtitle = stringResource(R.string.deploy_boot_patch_summary),
                                start = AtlasColors.BootPanel,
                                end = AtlasColors.BootPanelEnd,
                                accent = AtlasColors.BootAccent,
                                status = stringResource(R.string.deploy_coming_soon),
                                ready = false,
                                onClick = null,
                                modifier = Modifier.weight(1f).height(228.dp),
                            )
                            DeployPrimaryCard(
                                badge = "WIN",
                                title = stringResource(R.string.deploy_windows),
                                subtitle = stringResource(R.string.deploy_windows_summary),
                                start = AtlasColors.WindowsPanelStart,
                                end = AtlasColors.WindowsDeep,
                                accent = AtlasColors.Info,
                                status = stringResource(R.string.deploy_ready),
                                ready = true,
                                onClick = onStartWindows,
                                modifier = Modifier.weight(1f).height(228.dp),
                            )
                        }
                        Spacer(Modifier.height(14.dp))
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(16.dp),
                        ) {
                            DeployFutureCard(
                                badge = "LINUX",
                                title = stringResource(R.string.deploy_linux),
                                subtitle = stringResource(R.string.deploy_reserved),
                                fill = AtlasColors.LinuxPanel,
                                accent = AtlasColors.Linux,
                                modifier = Modifier.weight(1f).height(112.dp),
                            )
                            DeployFutureCard(
                                badge = "MAC",
                                title = stringResource(R.string.deploy_macos),
                                subtitle = stringResource(R.string.deploy_reserved),
                                fill = AtlasColors.MacosPanel,
                                accent = AtlasColors.Macos,
                                modifier = Modifier.weight(1f).height(112.dp),
                            )
                        }
                    }
                } else {
                    Column(
                        modifier = Modifier.fillMaxWidth(),
                        verticalArrangement = Arrangement.spacedBy(14.dp),
                    ) {
                        DeployPrimaryCard(
                            badge = "BOOT",
                            title = stringResource(R.string.deploy_boot_patch),
                            subtitle = stringResource(R.string.deploy_boot_patch_summary),
                            start = AtlasColors.BootPanel,
                            end = AtlasColors.BootPanelEnd,
                            accent = AtlasColors.BootAccent,
                            status = stringResource(R.string.deploy_coming_soon),
                            ready = false,
                            onClick = null,
                            modifier = Modifier.fillMaxWidth().height(220.dp),
                        )
                        DeployPrimaryCard(
                            badge = "WIN",
                            title = stringResource(R.string.deploy_windows),
                            subtitle = stringResource(R.string.deploy_windows_summary),
                            start = AtlasColors.WindowsPanelStart,
                            end = AtlasColors.WindowsDeep,
                            accent = AtlasColors.Info,
                            status = stringResource(R.string.deploy_ready),
                            ready = true,
                            onClick = onStartWindows,
                            modifier = Modifier.fillMaxWidth().height(220.dp),
                        )
                        DeployFutureCard(
                            badge = "LINUX",
                            title = stringResource(R.string.deploy_linux),
                            subtitle = stringResource(R.string.deploy_reserved),
                            fill = AtlasColors.LinuxPanel,
                            accent = AtlasColors.Linux,
                            modifier = Modifier.fillMaxWidth().height(108.dp),
                        )
                        DeployFutureCard(
                            badge = "MAC",
                            title = stringResource(R.string.deploy_macos),
                            subtitle = stringResource(R.string.deploy_reserved),
                            fill = AtlasColors.MacosPanel,
                            accent = AtlasColors.Macos,
                            modifier = Modifier.fillMaxWidth().height(108.dp),
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun DeployPrimaryCard(
    badge: String,
    title: String,
    subtitle: String,
    start: Color,
    end: Color,
    accent: Color,
    status: String,
    ready: Boolean,
    onClick: (() -> Unit)?,
    modifier: Modifier = Modifier,
) {
    Box(
        modifier = modifier
            .clip(RoundedCornerShape(28.dp))
            .background(Brush.linearGradient(listOf(start, end))),
    ) {
        Column(Modifier.fillMaxSize().padding(20.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                PlatformBadge(badge, accent, AtlasColors.FutureInk)
                Spacer(Modifier.weight(1f))
                AtlasStatusPill(status, accent)
            }
            Spacer(Modifier.weight(1f))
            Text(
                text = title,
                style = GlasmioTheme.typography.titleLarge,
                color = AtlasColors.FutureInk,
                fontWeight = FontWeight.SemiBold,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Spacer(Modifier.height(4.dp))
            Text(
                text = subtitle,
                style = GlasmioTheme.typography.bodyMedium,
                color = AtlasColors.FutureInk.copy(alpha = 0.72f),
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
            )
            Spacer(Modifier.height(14.dp))
            if (ready && onClick != null) {
                GlasmioButton(
                    onClick = onClick,
                    emphasis = GlassEmphasis.Prominent,
                ) {
                    Text(stringResource(R.string.deploy_start))
                }
            } else {
                Row(
                    modifier = Modifier
                        .clip(RoundedCornerShape(percent = 50))
                        .background(AtlasColors.FutureInk.copy(alpha = 0.08f))
                        .padding(horizontal = 11.dp, vertical = 7.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Box(
                        Modifier.size(6.dp)
                            .clip(CircleShape)
                            .background(accent),
                    )
                    Spacer(Modifier.width(7.dp))
                    Text(
                        text = status,
                        style = GlasmioTheme.typography.labelMedium,
                        color = AtlasColors.FutureInk.copy(alpha = 0.82f),
                        fontWeight = FontWeight.Medium,
                    )
                }
            }
        }
    }
}

@Composable
private fun DeployFutureCard(
    badge: String,
    title: String,
    subtitle: String,
    fill: Color,
    accent: Color,
    modifier: Modifier = Modifier,
) {
    Row(
        modifier = modifier
            .clip(RoundedCornerShape(22.dp))
            .background(fill)
            .padding(horizontal = 18.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        PlatformBadge(badge, accent, AtlasColors.FutureInk)
        Spacer(Modifier.width(14.dp))
        Column(Modifier.weight(1f)) {
            Text(
                text = title,
                style = GlasmioTheme.typography.titleMedium,
                color = AtlasColors.FutureInk,
                fontWeight = FontWeight.SemiBold,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                text = subtitle,
                style = GlasmioTheme.typography.bodySmall,
                color = AtlasColors.FutureInk.copy(alpha = 0.66f),
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
        Spacer(Modifier.width(10.dp))
        Text(
            text = stringResource(R.string.deploy_coming_soon),
            style = GlasmioTheme.typography.labelMedium,
            color = accent,
            fontWeight = FontWeight.SemiBold,
            maxLines = 1,
        )
    }
}

@Composable
private fun PlatformBadge(
    text: String,
    accent: Color,
    ink: Color,
) {
    Row(
        modifier = Modifier
            .clip(RoundedCornerShape(11.dp))
            .background(ink.copy(alpha = 0.09f))
            .padding(horizontal = 11.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.width(3.dp).height(14.dp).clip(CircleShape).background(accent))
        Spacer(Modifier.width(7.dp))
        Text(
            text = text,
            style = GlasmioTheme.typography.labelMedium,
            color = ink.copy(alpha = 0.86f),
            fontWeight = FontWeight.SemiBold,
        )
    }
}
