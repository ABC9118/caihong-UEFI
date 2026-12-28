package com.caihong.flashshell.ui.shell

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.ui.Screen
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.scaffold.GlasmioAdaptiveNavigationState
import io.github.neoruaa.glasmio.ui.GlasmioIconButton
import io.github.neoruaa.glasmio.ui.GlasmioSidebarRow
import io.github.neoruaa.glasmio.ui.GlasmioSidebarToggleIcon
import io.github.neoruaa.glasmio.ui.GlasmioSidebarToolbar

/**
 * 侧栏（BC 上游化：Glasmio 原生组件组装——Toolbar+SidebarRow symbol 重载；完整
 * glasmio-icons 中央原版件恢复后 SfIcon/SfSymbol 链原生工作，自绘文字行路线退役）。
 *
 * 组装范式=sample SampleSidebar（MainActivity.kt:778-819）裁剪：标题头 app 名+
 * trailing 收起 ToggleIcon（Canvas 自绘 path 零 SfIcon）；行=GlasmioSidebarRow
 * symbol 重载（选中 content-alpha 0.1f 连续圆角胶囊+leading 34dp 符号槽——上游原生玻璃）；
 * 搜索框=CD 批（GlasmioSidebarSearchField 内部 SfIcon.Search——恢复 icons 后可用，
 * 随 header search 面接）。
 */
@Composable
internal fun ShellSidebar(
    state: GlasmioAdaptiveNavigationState,
    selectedRoute: String,
    onSelect: (String) -> Unit,
) {
    Column(
        Modifier.fillMaxSize()
            .statusBarsPadding()
            .navigationBarsPadding()
            .padding(horizontal = 6.dp),
    ) {
        GlasmioSidebarToolbar(
            leading = {
                Text(
                    text = "caihong",
                    style = GlasmioTheme.typography.titleMedium,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.padding(start = 8.dp),
                )
            },
            trailing = {
                GlasmioIconButton(
                    onClick = { state.sidebarExpanded = false },
                    modifier = Modifier.semantics { contentDescription = "收起侧栏" },
                ) {
                    GlasmioSidebarToggleIcon()
                }
            },
        )
        LazyColumn(Modifier.weight(1f), contentPadding = PaddingValues(bottom = 10.dp)) {
            items(Screen.entries, key = { it.name }) { screen ->
                GlasmioSidebarRow(
                    title = screen.label(),
                    symbol = screen.sfSymbol,
                    selected = screen.name == selectedRoute,
                    onClick = { onSelect(screen.name) },
                )
            }
        }
    }
}
