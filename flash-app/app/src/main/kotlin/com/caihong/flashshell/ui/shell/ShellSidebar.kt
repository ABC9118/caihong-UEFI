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

/**
 * 侧栏（批 C-1：文字行+material 向量图标，接 nav3 selectTab）。
 *
 * GlasmioSidebarRow 内部走 SfIcon 链（stripped assets 下未命中符号首帧崩，蓝图 R12）
 * 故自实现；行语义=sample 范式（图标+标签+选中态），连续圆角精修随批 C-2 视觉迁移。
 */
@Composable
internal fun ShellSidebar(
    state: GlasmioAdaptiveNavigationState,
    selectedRoute: String,
    onSelect: (String) -> Unit,
) {
    val contentColor = LocalGlassColors.current.content
    Column(
        Modifier.fillMaxSize()
            .statusBarsPadding()
            .navigationBarsPadding()
            .padding(horizontal = 10.dp),
    ) {
        Text(
            text = stringResource(R.string.app_name),
            style = GlasmioTheme.typography.headlineLarge,
            color = contentColor,
            modifier = Modifier.padding(start = 12.dp, top = 8.dp, bottom = 8.dp),
        )
        Screen.entries.forEach { screen ->
            val isSelected = screen.name == selectedRoute
            Box(
                Modifier.fillMaxWidth()
                    .padding(vertical = 2.dp)
                    .clip(RoundedCornerShape(10.dp))
                    .background(
                        if (isSelected) contentColor.copy(alpha = 0.12f) else Color.Transparent,
                    )
                    .clickable { onSelect(screen.name) }
                    .padding(horizontal = 12.dp, vertical = 10.dp),
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Image(
                        rememberVectorPainter(screen.icon),
                        contentDescription = null,
                        colorFilter = ColorFilter.tint(contentColor),
                        modifier = Modifier.size(20.dp),
                    )
                    Spacer(Modifier.width(10.dp))
                    Text(
                        text = screen.label(),
                        style = GlasmioTheme.typography.bodyLarge,
                        color = contentColor,
                        fontWeight = if (isSelected) FontWeight.SemiBold else FontWeight.Normal,
                    )
                }
            }
        }
    }
}
