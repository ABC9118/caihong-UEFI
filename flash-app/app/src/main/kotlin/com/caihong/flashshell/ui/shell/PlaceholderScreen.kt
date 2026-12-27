package com.caihong.flashshell.ui.shell

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.scaffold.GlasmioPageBody
import io.github.neoruaa.glasmio.scaffold.glasmioHorizontalContentPadding
import io.github.neoruaa.glasmio.scaffold.glasmioHorizontalEdgeToEdge
import io.github.neoruaa.glasmio.scaffold.rememberGlasmioFlingBehavior

/**
 * 批 A 占位页体（五屏共用，批 B–E 逐屏替换为迁移内容）。
 *
 * 双职责：
 * 1. 验证 Glasmio 页面范式——GlasmioPageBody（折叠大标题槽位+渐进边缘模糊+
 *    overscroll+iOS 回弹 fling+滚动条适配），列表绑定 scrollBarState；
 * 2. 真机滑动回归 FIRST 的验证载体——60 行 LazyColumn 覆盖批 1 滑动故障面。
 */
@Composable
fun PlaceholderBody(title: String) {
    val listState = rememberLazyListState()
    val contentColor = LocalGlassColors.current.content
    GlasmioPageBody(
        contentPadding = PaddingValues(horizontal = 20.dp),
        scrollBarState = listState,
    ) { padding ->
        LazyColumn(
            state = listState,
            flingBehavior = rememberGlasmioFlingBehavior(),
            modifier = Modifier.fillMaxSize()
                .glasmioHorizontalEdgeToEdge()
                .consumeWindowInsets(padding),
            contentPadding = glasmioHorizontalContentPadding(padding),
        ) {
            item {
                Column(
                    Modifier.statusBarsPadding().padding(bottom = 12.dp),
                ) {
                    Text(
                        text = title,
                        style = GlasmioTheme.typography.headlineLarge,
                        color = contentColor,
                    )
                    Text(
                        text = stringResource(R.string.placeholder_note),
                        style = GlasmioTheme.typography.bodyLarge,
                        color = contentColor.copy(alpha = 0.6f),
                    )
                }
            }
            items(60) { index ->
                Text(
                    text = "Row ${index + 1}",
                    style = GlasmioTheme.typography.bodyLarge,
                    color = contentColor.copy(alpha = 0.8f),
                    modifier = Modifier.padding(vertical = 8.dp),
                )
            }
        }
    }
}
