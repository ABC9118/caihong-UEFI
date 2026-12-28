package com.caihong.flashshell.ui.flash

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.ui.designsystem.StaggerItem
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.scaffold.GlasmioPinnedListPage
import io.github.neoruaa.glasmio.ui.GlasmioButton

/**
 * 部署落地页（fixup15：用户裁定「部署分页增加一页显示」）——双栏大色块卡阵：
 * · 左=合体 boot 修补（按钮 disabled 占位——「按钮后面的页面先不做」，批 CD 落地）；
 * · 右=Windows 部署（接原刷写向导事务流——ShellApp 深推 Flash#wizard）；
 * · 下排=Linux/macOS 部署入口预留（三 OS 部署工具愿景；识别/状态口径同首页
 *   DeployStatusCard 的 partRole 通道）。
 *
 * 形态（用户裁定）：大圆角卡片+实色填充+标题+副题+开始按钮；宽窗（≥720dp）2×2
 * 双栏、窄窗堆叠；demo footer 口径同 manage/向导（如实标注占位）。
 */
@Composable
fun DeployScreen(onStartWindows: () -> Unit) {
    val wide = LocalConfiguration.current.screenWidthDp >= 720
    val cards = mutableListOf<DeployCardSpec>()
    cards += DeployCardSpec(
        title = stringResource(R.string.deploy_boot_patch),
        subtitle = stringResource(R.string.deploy_boot_patch_summary),
        note = stringResource(R.string.deploy_pending),
        fill = DeployPalette.BootPatch,
        enabled = false,
        onStart = {},
    )
    cards += DeployCardSpec(
        title = stringResource(R.string.deploy_windows),
        subtitle = stringResource(R.string.deploy_windows_summary),
        note = null,
        fill = DeployPalette.Windows,
        enabled = true,
        onStart = onStartWindows,
    )
    cards += DeployCardSpec(
        title = stringResource(R.string.deploy_linux),
        subtitle = stringResource(R.string.deploy_reserved),
        note = null,
        fill = DeployPalette.Linux,
        enabled = false,
        onStart = {},
    )
    cards += DeployCardSpec(
        title = stringResource(R.string.deploy_macos),
        subtitle = stringResource(R.string.deploy_reserved),
        note = null,
        fill = DeployPalette.Macos,
        enabled = false,
        onStart = {},
    )

    GlasmioPinnedListPage(
        title = stringResource(R.string.nav_flash),
        collapseEnterBreakpoint = 32.dp,
    ) {
        item {
            StaggerItem(0) {
                // for 语句（chunked/forEachIndexed 等 inline 高阶 lambda 不继承
                // Composable 上下文——轮 60 编译门实证，同 ShellApp tabItems 纪律）
                if (wide) {
                    Column {
                        for (i in cards.indices step 2) {
                            Row(horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                                DeployCard(cards[i], Modifier.weight(1f))
                                if (i + 1 < cards.size) {
                                    DeployCard(cards[i + 1], Modifier.weight(1f))
                                }
                            }
                            if (i + 2 < cards.size) Spacer(Modifier.height(16.dp))
                        }
                    }
                } else {
                    Column {
                        for (i in cards.indices) {
                            DeployCard(cards[i], Modifier.fillMaxWidth())
                            if (i < cards.lastIndex) Spacer(Modifier.height(16.dp))
                        }
                    }
                }
            }
        }
        item {
            Text(
                text = stringResource(R.string.demo_mode),
                style = GlasmioTheme.typography.bodySmall,
                color = LocalGlassColors.current.secondaryContent,
                modifier = Modifier.padding(top = 12.dp),
            )
        }
    }
}

private data class DeployCardSpec(
    val title: String,
    val subtitle: String,
    val note: String?,
    val fill: Color,
    val enabled: Boolean,
    val onStart: () -> Unit,
)

/**
 * 部署大色块卡（fixup15 形态裁定）：实色圆角填充+标题+副题（+可选注记）+开始按钮。
 * enabled=false=入口/页面未落地（如实 disabled，不装作可点）。
 */
@Composable
private fun DeployCard(spec: DeployCardSpec, modifier: Modifier = Modifier) {
    Column(
        modifier.fillMaxWidth()
            .heightIn(min = 200.dp)
            .clip(RoundedCornerShape(20.dp))
            .background(spec.fill)
            .padding(20.dp),
    ) {
        Text(
            text = spec.title,
            style = GlasmioTheme.typography.titleLarge,
            color = Color.White,
            fontWeight = FontWeight.SemiBold,
        )
        Spacer(Modifier.height(6.dp))
        Text(
            text = spec.subtitle,
            style = GlasmioTheme.typography.bodyMedium,
            color = Color.White.copy(alpha = 0.85f),
        )
        spec.note?.let { note ->
            Spacer(Modifier.height(4.dp))
            Text(
                text = note,
                style = GlasmioTheme.typography.labelMedium,
                color = Color.White.copy(alpha = 0.7f),
            )
        }
        Spacer(Modifier.height(16.dp))
        GlasmioButton(
            onClick = spec.onStart,
            enabled = spec.enabled,
            modifier = Modifier.align(Alignment.Start),
        ) {
            Text(stringResource(R.string.deploy_start))
        }
    }
}

/** 部署卡色板（四角色四色，区隔于首页构成条角色色板——不同屏不同语义）。 */
private object DeployPalette {
    val BootPatch = Color(0xFFFF9F0A) // iOS 系统橙
    val Windows = Color(0xFF0A84FF) // iOS 系统蓝
    val Linux = Color(0xFF30D158) // iOS 系统绿
    val Macos = Color(0xFFBF5AF2) // iOS 系统紫
}
