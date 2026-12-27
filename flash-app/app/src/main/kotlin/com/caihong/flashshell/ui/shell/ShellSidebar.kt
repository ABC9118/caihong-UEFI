package com.caihong.flashshell.ui.shell

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.graphics.vector.rememberVectorPainter
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.ui.Screen
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.scaffold.GlasmioAdaptiveNavigationState
import io.github.neoruaa.glasmio.ui.GlasmioSidebarToggleIcon

/**
 * 侧栏（BC 形态批：对齐 Glasmio 示例 app 侧栏范式自绘——玻璃标题头+连续圆角行+选中态）。
 *
 * 上游 GlasmioSidebarRow 第二重载 symbol=SfSymbol 走 SfIcon 链（stripped assets 首帧崩，R12），
 * 第三重载 leading 自控但整行形态仍以自绘对齐上游（ConvexCapsule 近似+选中 content 0.1f+
 * leading 34dp 槽）；标题头范式=GlasmioSidebarToolbar（app 名+trailing 收起 ToggleIcon——
 * GlasmioSidebarToggleIcon 为 Canvas 自绘 path 零 SfIcon 安全面）；搜索框=CD 批（SearchField
 * 内部 SfIcon.Search 崩面规避）。
 */
@Composable
internal fun ShellSidebar(
    state: GlasmioAdaptiveNavigationState,
    selectedRoute: String,
    onSelect: (String) -> Unit,
) {
    val colors = LocalGlassColors.current
    Column(
        Modifier.fillMaxSize()
            .statusBarsPadding()
            .navigationBarsPadding()
            .padding(horizontal = 10.dp),
    ) {
        // 标题头：app 名（headline）+右侧玻璃收起按钮（GlasmioSidebarToggleIcon 自绘 path）
        Row(
            Modifier.fillMaxWidth()
                .height(52.dp)
                .padding(top = 4.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                text = stringResource(R.string.app_name),
                style = GlasmioTheme.typography.headlineLarge,
                color = colors.content,
                modifier = Modifier.weight(1f).padding(start = 12.dp),
            )
            Box(
                Modifier.size(40.dp)
                    .clip(RoundedCornerShape(20.dp))
                    .background(colors.content.copy(alpha = 0.08f))
                    .clickable { state.sidebarExpanded = false },
                contentAlignment = Alignment.Center,
            ) {
                GlasmioSidebarToggleIcon(tint = colors.content)
            }
        }
        Spacer(Modifier.height(6.dp))
        Screen.entries.forEach { screen ->
            val selected = screen.name == selectedRoute
            val tint = if (selected) colors.accent else colors.content
            Row(
                Modifier.fillMaxWidth()
                    .heightIn(min = 44.dp)
                    .clip(RoundedCornerShape(22.dp))
                    .background(if (selected) colors.content.copy(alpha = 0.10f) else Color.Transparent)
                    .clickable { onSelect(screen.name) }
                    .padding(start = 10.dp, end = 16.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Box(Modifier.width(34.dp), contentAlignment = Alignment.Center) {
                    Image(
                        rememberVectorPainter(screen.icon),
                        contentDescription = null,
                        colorFilter = ColorFilter.tint(tint),
                        modifier = Modifier.size(20.dp),
                    )
                }
                Spacer(Modifier.width(4.dp))
                Text(
                    text = screen.label(),
                    style = GlasmioTheme.typography.bodyLarge,
                    color = colors.content,
                    fontWeight = if (selected) FontWeight.SemiBold else FontWeight.Normal,
                    modifier = Modifier.weight(1f).padding(vertical = 11.dp),
                )
            }
        }
    }
}
