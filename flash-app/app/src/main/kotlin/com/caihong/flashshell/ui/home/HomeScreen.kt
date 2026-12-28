package com.caihong.flashshell.ui.home

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.IconButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.graphics.vector.rememberVectorPainter
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.caihong.flashshell.R
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.scaffold.GlasmioPageBody
import io.github.neoruaa.glasmio.scaffold.glasmioHorizontalContentPadding
import io.github.neoruaa.glasmio.scaffold.glasmioHorizontalEdgeToEdge
import io.github.neoruaa.glasmio.scaffold.rememberGlasmioFlingBehavior
import io.github.neoruaa.glasmio.scaffold.rememberGlasmioHeaderCollapseState
import io.github.neoruaa.glasmio.scaffold.rememberGlasmioHeaderScrollEdgeState

/**
 * 首页编排层：设备身份、刷新与页面容器。仪表组件和分区带位于 HomeDashboard.kt。
 *
 * 首页构图批：中央信息只显示真实读数或明确未知态；删除诊断通道、GPT 已分配百分比
 * 和 by-name 文案。页面背景保持安静，状态卡与 Windows 容量仪表作为稳定的彩色内容，
 * 悬浮导航经过时由 Glasmio 原生材质采样。
 */
@Composable
fun HomeScreen() {
    var refreshKey by remember { mutableIntStateOf(0) }
    val reading = rememberHomeReading(refreshKey)
    val listState = rememberLazyListState()
    val collapse by rememberGlasmioHeaderCollapseState(listState)
    val scrollEdge by rememberGlasmioHeaderScrollEdgeState(listState)
    val contentColor = LocalGlassColors.current.content

    GlasmioPageBody(
        contentPadding = PaddingValues(horizontal = 24.dp),
        scrollBarState = listState,
        topBarBlurProgress = { scrollEdge },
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
                HomeHeader(
                    reading = reading,
                    collapse = collapse,
                    contentColor = contentColor,
                    onRefresh = { refreshKey++ },
                )
            }
            when {
                reading == null -> item { LoadingBlock(contentColor) }
                else -> item { HomeDashboard(reading!!) }
            }
        }
    }
}

@Composable
private fun HomeHeader(
    reading: HomeReading?,
    collapse: Float,
    contentColor: Color,
    onRefresh: () -> Unit,
) {
    Row(
        verticalAlignment = Alignment.CenterVertically,
        modifier = Modifier.fillMaxWidth().statusBarsPadding(),
    ) {
        Column(Modifier.weight(1f)) {
            Text(
                text = reading?.model
                    ?: if (reading == null) stringResource(R.string.home_loading) else "—",
                style = GlasmioTheme.typography.headlineLarge,
                color = contentColor,
                fontSize = (32f - collapse * 12f).coerceAtLeast(19f).sp,
                fontWeight = FontWeight.SemiBold,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            reading?.let { r ->
                Text(
                    text = listOfNotNull(r.systemVersion, "Android ${r.androidRelease}").joinToString(" · "),
                    style = GlasmioTheme.typography.bodyLarge,
                    color = contentColor.copy(alpha = 0.62f),
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }
        }
        if (reading?.rootOk == true) RootBadge()
        IconButton(onClick = onRefresh) {
            Image(
                rememberVectorPainter(Icons.Default.Refresh),
                contentDescription = stringResource(R.string.home_refresh),
                colorFilter = ColorFilter.tint(contentColor),
                modifier = Modifier.size(21.dp),
            )
        }
    }
}

@Composable
private fun RootBadge() {
    val colors = LocalGlassColors.current
    Row(
        verticalAlignment = Alignment.CenterVertically,
        modifier = Modifier
            .clip(RoundedCornerShape(percent = 50))
            .background(colors.content.copy(alpha = 0.07f))
            .padding(horizontal = 10.dp, vertical = 6.dp),
    ) {
        Box(Modifier.size(6.dp).clip(RoundedCornerShape(percent = 50)).background(colors.accent))
        Spacer(Modifier.size(5.dp))
        Text(
            text = "ROOT",
            color = colors.content.copy(alpha = 0.72f),
            style = GlasmioTheme.typography.labelMedium,
            fontWeight = FontWeight.SemiBold,
        )
    }
}

@Composable
private fun LoadingBlock(contentColor: Color) {
    Column(
        horizontalAlignment = Alignment.CenterHorizontally,
        modifier = Modifier.fillMaxWidth().padding(48.dp),
    ) {
        CircularProgressIndicator(color = contentColor, modifier = Modifier.size(30.dp))
        Spacer(Modifier.height(14.dp))
        Text(
            text = stringResource(R.string.home_loading),
            style = GlasmioTheme.typography.bodyLarge,
            color = contentColor.copy(alpha = 0.62f),
        )
    }
}
