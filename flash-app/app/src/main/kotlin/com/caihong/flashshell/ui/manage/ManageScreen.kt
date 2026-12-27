package com.caihong.flashshell.ui.manage

import androidx.compose.runtime.Composable
import androidx.compose.ui.res.stringResource
import com.caihong.flashshell.R
import com.caihong.flashshell.ui.shell.PlaceholderBody

/**
 * 管理页占位（批 A）。
 *
 * 批 E 迁移：GlasmioSegmentedControl 视图过滤+GlasmioGroupedList 双分组
 * （Android ops / Windows ops）+ swipe actions+编辑模式；全局下载管理视图入口
 * （ForegroundService 长事务）；状态徽标体系。探针面板（Gpt/Mirror/Root）按
 * Glasmio 重做——探针逻辑在 engine 层存活。
 */
@Composable
fun ManageScreen() {
    PlaceholderBody(title = stringResource(R.string.nav_manage))
}
