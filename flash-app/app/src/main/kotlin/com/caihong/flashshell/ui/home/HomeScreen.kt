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
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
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
import com.caihong.flashshell.ui.designsystem.AtlasColors
import com.caihong.flashshell.ui.designsystem.LocalShellTopContentPadding
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.scaffold.GlasmioPageBody
import io.github.neoruaa.glasmio.scaffold.glasmioHorizontalContentPadding
import io.github.neoruaa.glasmio.scaffold.glasmioHorizontalEdgeToEdge
import io.github.neoruaa.glasmio.scaffold.rememberGlasmioFlingBehavior
import io.github.neoruaa.glasmio.scaffold.rememberGlasmioHeaderCollapseState
import io.github.neoruaa.glasmio.scaffold.rememberGlasmioHeaderScrollEdgeState

@Composable
fun HomeScreen() {
    var refreshKey by remember { mutableIntStateOf(0) }
    val reading = rememberHomeReading(refreshKey)
    val listState = rememberLazyListState()
    val collapse by rememberGlasmioHeaderCollapseState(listState)
    val scrollEdge = rememberGlasmioHeaderScrollEdgeState(listState)
    val topContentPadding = LocalShellTopContentPadding.current
    val contentColor = LocalGlassColors.current.content

    GlasmioPageBody(
        contentPadding = PaddingValues(start = 24.dp, top = topContentPadding, end = 24.dp),
        scrollBarState = listState,
        topBarBlurProgress = { (scrollEdge.value * 0.42f).coerceIn(0f, 0.42f) },
        backgroundColor = Color.Transparent,
    ) { padding ->
        LazyColumn(
            state = listState,
            flingBehavior = rememberGlasmioFlingBehavior(),
            modifier = Modifier.fillMaxSize()
                .glasmioHorizontalEdgeToEdge()
                .consumeWindowInsets(padding),
            contentPadding = glasmioHorizontalContentPadding(padding),
        ) {
            item(key = "home-header") {
                HomeHeader(
                    reading = reading,
                    collapse = collapse,
                    contentColor = contentColor,
                    onRefresh = { refreshKey++ },
                )
            }
            when {
                reading == null -> item(key = "home-loading") { LoadingBlock(contentColor) }
                else -> item(key = "home-dashboard") { HomeDashboard(reading) }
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
        modifier = Modifier.fillMaxWidth().padding(top = 10.dp, bottom = 16.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(Modifier.weight(1f)) {
            Text(
                text = reading?.model
                    ?: if (reading == null) stringResource(R.string.home_loading) else "—",
                style = GlasmioTheme.typography.headlineLarge,
                color = contentColor,
                fontSize = (30f - collapse * 7f).coerceAtLeast(23f).sp,
                fontWeight = FontWeight.SemiBold,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            reading?.systemVersion?.let { systemVersion ->
                Text(
                    text = systemVersion,
                    style = GlasmioTheme.typography.bodyMedium,
                    color = contentColor.copy(alpha = 0.64f),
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
            .background(AtlasColors.Success.copy(alpha = 0.13f))
            .padding(horizontal = 10.dp, vertical = 6.dp),
    ) {
        Box(Modifier.size(6.dp).clip(CircleShape).background(AtlasColors.Success))
        Spacer(Modifier.size(6.dp))
        Text(
            text = "ROOT",
            color = colors.content.copy(alpha = 0.78f),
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
        CircularProgressIndicator(color = AtlasColors.Android, modifier = Modifier.size(30.dp))
        Spacer(Modifier.height(14.dp))
        Text(
            text = stringResource(R.string.home_loading),
            style = GlasmioTheme.typography.bodyLarge,
            color = contentColor.copy(alpha = 0.62f),
        )
    }
}
