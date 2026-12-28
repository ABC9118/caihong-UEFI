package com.caihong.flashshell.ui.home

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.isSystemInDarkTheme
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
import androidx.compose.ui.graphics.Brush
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
import io.github.neoruaa.glasmio.scaffold.GlasmioAdaptiveNavigationDefaults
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
 * 和 by-name 文案。暖色材质头部为顶栏提供玻璃采样背景，滚动边缘只保留轻量模糊。
 */
@Composable
fun HomeScreen(drawUnderTopBar: Boolean = false) {
    var refreshKey by remember { mutableIntStateOf(0) }
    val reading = rememberHomeReading(refreshKey)
    val listState = rememberLazyListState()
    val collapse by rememberGlasmioHeaderCollapseState(listState)
    val scrollEdge by rememberGlasmioHeaderScrollEdgeState(listState)
    val contentColor = LocalGlassColors.current.content

    GlasmioPageBody(
        contentPadding = PaddingValues(horizontal = 24.dp),
        scrollBarState = listState,
        topBarBlurProgress = { (scrollEdge * 0.22f).coerceIn(0f, 0.22f) },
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
                    drawUnderTopBar = drawUnderTopBar,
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
    drawUnderTopBar: Boolean,
    onRefresh: () -> Unit,
) {
    val dark = isSystemInDarkTheme()
    val material = if (dark) {
        Brush.linearGradient(
            listOf(
                Color(0xFF342E2A),
                Color(0xFF252220),
                Color(0xFF3B332D),
            ),
        )
    } else {
        Brush.linearGradient(
            listOf(
                Color(0xFFF1E4D9),
                Color(0xFFE5CEBC),
                Color(0xFFF6EFE8),
            ),
        )
    }

    Box(
        Modifier.fillMaxWidth()
            .clip(RoundedCornerShape(30.dp))
            .background(material),
    ) {
        Row(
            verticalAlignment = Alignment.CenterVertically,
            modifier = Modifier.fillMaxWidth()
                .statusBarsPadding()
                .padding(
                    start = 22.dp,
                    end = 16.dp,
                    top = if (drawUnderTopBar) {
                        GlasmioAdaptiveNavigationDefaults.TopBarHeight + 18.dp
                    } else {
                        18.dp
                    },
                    bottom = 20.dp,
                ),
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
                val systemVersion = reading?.systemVersion
                if (systemVersion != null) {
                    Text(
                        text = systemVersion,
                        style = GlasmioTheme.typography.bodyLarge,
                        color = contentColor.copy(alpha = 0.66f),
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
