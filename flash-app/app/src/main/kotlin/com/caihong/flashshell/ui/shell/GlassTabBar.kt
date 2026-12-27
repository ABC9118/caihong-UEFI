package com.caihong.flashshell.ui.shell

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.graphics.vector.rememberVectorPainter
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.ui.Screen
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.ui.GlasmioSidebarToggleIcon

/**
 * 自绘胶囊 tab bar（BC 形态批：顶 TopTabs/底 BottomBar 两落位同组件，对齐示例 app 质感）。
 *
 * 路线裁定：GlasmioTabBar 的 GlasmioTabItem.symbol=SfSymbol enum 渲染走 SfIcon 链
 * （stripped glasmio-icons 件下未命中符号首帧崩，R12）——自绘胶囊同 ShellSidebar/
 * GlassListRow 一贯规避路线；形态对齐示例（浮动玻璃胶囊+五目的地图标+标签+选中 accent
 * 指示+1dp 边缘高光+首位 sidebar-toggle 槽——GlasmioSidebarToggleIcon 为 Canvas 自绘
 * path 零 SfIcon 安全面）。
 *
 * @param onToggleSidebar 非 null=首位渲染侧栏切换按钮（随时切换纪律：横屏侧栏+顶栏共存，
 *   汉堡/收起一键互转——GlasmioAdaptiveNavigationState.toggleSidebar）
 */
@Composable
fun GlassTabBar(
    selectedRoute: String,
    onSelected: (String) -> Unit,
    modifier: Modifier = Modifier,
    horizontal: Boolean = false,
    onToggleSidebar: (() -> Unit)? = null,
) {
    val colors = LocalGlassColors.current
    Row(
        modifier
            .fillMaxWidth()
            .height(if (horizontal) 44.dp else 56.dp)
            .padding(horizontal = 36.dp)
            .clip(RoundedCornerShape(if (horizontal) 22.dp else 28.dp))
            .background(colors.elevatedBackground.copy(alpha = 0.72f))
            .border(1.dp, colors.content.copy(alpha = 0.10f), RoundedCornerShape(if (horizontal) 22.dp else 28.dp))
            .padding(horizontal = 6.dp, vertical = 4.dp),
        horizontalArrangement = Arrangement.spacedBy(2.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (onToggleSidebar != null) {
            Box(
                Modifier.size(if (horizontal) 36.dp else 44.dp)
                    .clip(RoundedCornerShape(20.dp))
                    .clickable(onClick = onToggleSidebar)
                    .padding(6.dp),
                contentAlignment = Alignment.Center,
            ) {
                GlasmioSidebarToggleIcon(tint = colors.content)
            }
            Spacer(Modifier.width(4.dp))
        }
        Screen.entries.forEach { screen ->
            val selected = screen.name == selectedRoute
            val tint = if (selected) colors.accent else colors.secondaryContent
            Box(
                Modifier.weight(1f)
                    .fillMaxHeight()
                    .clip(RoundedCornerShape(if (horizontal) 18.dp else 24.dp))
                    .alpha(if (selected) 1f else 0.9f)
                    .then(
                        if (selected) Modifier.background(colors.accent.copy(alpha = 0.16f)) else Modifier,
                    )
                    .clickable(onClick = { onSelected(screen.name) })
                    .padding(horizontal = 6.dp),
                contentAlignment = Alignment.Center,
            ) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.Center,
                ) {
                    Image(
                        rememberVectorPainter(screen.icon),
                        contentDescription = null,
                        colorFilter = ColorFilter.tint(tint),
                        modifier = Modifier.size(if (horizontal) 18.dp else 20.dp),
                    )
                    if (horizontal) Spacer(Modifier.width(6.dp))
                    Text(
                        text = screen.label(),
                        style = GlasmioTheme.typography.bodyLarge,
                        color = tint,
                    )
                }
            }
        }
    }
}

/** 顶栏居中限宽容器（TopTabs 落位：tab bar 居中自然宽度——示例 topBarPreferredWidth 范式）。 */
@Composable
fun GlassTabBarTopSlot(
    selectedRoute: String,
    onSelected: (String) -> Unit,
    availableWidth: Dp,
    onToggleSidebar: (() -> Unit)? = null,
) {
    val width = availableWidth.coerceAtMost(760.dp)
    Box(Modifier.fillMaxWidth().padding(top = 8.dp), contentAlignment = Alignment.TopCenter) {
        GlassTabBar(
            selectedRoute = selectedRoute,
            onSelected = onSelected,
            onToggleSidebar = onToggleSidebar,
            modifier = Modifier.width(width),
        )
    }
}
