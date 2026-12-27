package com.caihong.flashshell.ui.home

import androidx.compose.runtime.Composable
import androidx.compose.ui.res.stringResource
import com.caihong.flashshell.R
import com.caihong.flashshell.ui.shell.PlaceholderBody

/**
 * 首页占位（批 A）。
 *
 * 批 B 迁移：双栏（左 Android / 右 Windows）+ donut 交互化（点按段高亮+中心详情+
 * 图例+变形动画）+ GPT 口径读数（数据层 PartitionMath/BuildPropSource/LivePartitionSource
 * 存活层零动）+ WidgetCard 接口 + PullToRefreshBox。
 */
@Composable
fun HomeScreen() {
    PlaceholderBody(title = stringResource(R.string.nav_home))
}
