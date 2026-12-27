package com.caihong.flashshell.ui.partition

import androidx.compose.runtime.Composable
import androidx.compose.ui.res.stringResource
import com.caihong.flashshell.R
import com.caihong.flashshell.ui.shell.PlaceholderBody

/**
 * 分区页占位（批 A）。
 *
 * 批 C 迁移：三区域重做（概览 pinned 页+列表 grouped list+详情 push detail）；
 * header search+类型 scope；swipe actions；骨架加载；live 诊断行（SDA_NAME_RE 根因
 * 修复存活）；宽屏 split view 自实现（D8）。PartitionLineView 按 Glasmio 色板重建
 * （批 A 暂撤——coui 色板引用）。
 */
@Composable
fun PartitionScreen() {
    PlaceholderBody(title = stringResource(R.string.nav_partition))
}
