package com.caihong.flashshell.ui.shell

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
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

/**
 * 自绘胶囊 tab bar（BC 框架批：顶 TopTabs/底 BottomBar 两落位同组件）。
 *
 * 路线裁定：GlasmioTabBar 的 GlasmioTabItem.symbol=SfSymbol enum，渲染走 SfIcon 链
 * （stripped glasmio-icons 件下未命中符号=rememberSfComposeGlyph→assets.open(names.sfc)
 * FileNotFoundException 首帧崩，蓝图 R12/轮 13 实证）——自绘胶囊条同 ShellSidebar/
 * GlassListRow 一贯规避路线；形态对齐 sample（浮动玻璃胶囊+五目的地图标+标签+选中
 * accent 胶囊指示）。
 *
 * @param selectedRoute 当前根 tab（Screen.name）
 * @param onSelected 根 tab 切换（ShellApp selectTab）
 * @param horizontal 矮横窗 Horizontal 形态（图标标签并排，44dp 紧凑高）；默认=竖排胶囊 56dp
 */
@Composable
fun GlassTabBar(
    selectedRoute: String,
    onSelected: (String) -> Unit,
    modifier: Modifier = Modifier,
    horizontal: Boolean = false,
) {
    val colors = LocalGlassColors.current
    Row(
        modifier
            .fillMaxWidth()
            .height(if (horizontal) 44.dp else 56.dp)
            .padding(horizontal = 36.dp)
            .clip(RoundedCornerShape(if (horizontal) 22.dp else 28.dp))
            .background(colors.elevatedBackground.copy(alpha = 0.72f))
            .padding(horizontal = 6.dp, vertical = 4.dp),
        horizontalArrangement = Arrangement.spacedBy(2.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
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

/** 顶栏居中限宽容器（TopTabs 落位：tab bar 居中自然宽度——sample topBarPreferredWidth 范式）。 */
@Composable
fun GlassTabBarTopSlot(
    selectedRoute: String,
    onSelected: (String) -> Unit,
    availableWidth: Dp,
) {
    val width = availableWidth.coerceAtMost(720.dp)
    Box(Modifier.fillMaxWidth().padding(top = 8.dp), contentAlignment = Alignment.TopCenter) {
        GlassTabBar(
            selectedRoute = selectedRoute,
            onSelected = onSelected,
            modifier = Modifier.width(width),
        )
    }
}
