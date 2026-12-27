package com.caihong.flashshell.ui.partition

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.data.PartitionFixture
import com.caihong.flashshell.data.PartitionMath
import com.caihong.flashshell.ui.designsystem.pageRecorder
import com.caihong.flashshell.ui.isWideWindow
import com.caihong.flashshell.ui.shell.ShellTopBar
import io.github.suqi8.coui.kmp.basic.BasicComponent
import io.github.suqi8.coui.kmp.basic.COUIScrollBehavior
import io.github.suqi8.coui.kmp.basic.Card
import io.github.suqi8.coui.kmp.basic.CardListGroup
import io.github.suqi8.coui.kmp.basic.EmptyState
import io.github.suqi8.coui.kmp.basic.ListDetailLayout
import io.github.suqi8.coui.kmp.basic.Scaffold
import io.github.suqi8.coui.kmp.basic.SnackbarHost
import io.github.suqi8.coui.kmp.basic.Text
import io.github.suqi8.coui.kmp.basic.TopAppBarSearchBar
import io.github.suqi8.coui.kmp.basic.TopTips
import io.github.suqi8.coui.kmp.basic.rememberTopAppBarSearchState
import io.github.suqi8.coui.kmp.basic.rememberTopAppBarState
import io.github.suqi8.coui.kmp.basic.topAppBarSearchContent
import io.github.suqi8.coui.kmp.basic.topAppBarSearchResults
import io.github.suqi8.coui.kmp.theme.COUITheme

/**
 * 分区表页（v0.2 批 1：壳顶栏+页记录+二级通道；三区域重做=批 3）。
 * 一级通道=/proc/partitions（世界可读，零权限零 root）；二级=/sys/block/sda 枚举；
 * by-name 枚举优雅降级；GPT 类型码/名称详情=root 增强，走管理模式 GPT 探针（sgdisk 白名单命令）。
 * 两级 live 均失败→fixture 回落（尺寸实测口径，不编造）+ 诊断计数上屏。
 */
@Composable
fun PartitionScreen(onDemo: (String) -> Unit, snackbarHostState: io.github.suqi8.coui.kmp.basic.SnackbarHostState) {
    val wide = isWideWindow()
    val scrollBehavior = COUIScrollBehavior(rememberTopAppBarState())
    var query by rememberSaveable { mutableStateOf("") }
    var searching by rememberSaveable { mutableStateOf(false) }
    val searchState = rememberTopAppBarSearchState(active = searching)
    var selectedIndex by rememberSaveable { mutableIntStateOf(-1) }

    // live 通道（一级→二级→fixture 回落）+ 失败诊断
    val (liveRows, source) = remember { LivePartitionSource.sdaPartitionsWithFallback() }
    val diag = remember { LivePartitionSource.diagnose() }
    val byName = remember { LivePartitionSource.byNameMap() }

    val rows = remember(source) {
        if (source == LivePartitionSource.PartitionSource.Fixture) {
            PartitionFixture.PARTITIONS.map {
                PartitionDisplayRow(
                    index = it.index,
                    name = it.name,
                    sizeBytes = it.sizeBytes,
                    typeCode = it.typeCode,
                    byNameNode = it.byName,
                    note = it.note,
                    live = false,
                )
            }
        } else {
            liveRows.map { p ->
                PartitionDisplayRow(
                    index = p.name.drop(3).toIntOrNull() ?: 0,
                    name = p.name,
                    sizeBytes = p.sizeBytes,
                    typeCode = "—",
                    byNameNode = byName?.get(p.name),
                    note = "live ${source.name.lowercase()}",
                    live = true,
                )
            }
        }
    }

    val filtered = remember(query, rows) {
        val q = query.trim()
        if (q.isEmpty()) rows
        else rows.filter {
            it.name.contains(q, ignoreCase = true) ||
                (it.byNameNode?.contains(q, ignoreCase = true) == true)
        }
    }
    val selected = rows.firstOrNull { it.index == selectedIndex }

    Scaffold(
        topBar = {
            // 分区页搜索为核心能力，宽窄窗统一用可折叠大标题栏 + 栏联动搜索（规则 8）。
            ShellTopBar(
                title = stringResource(R.string.partition_title),
                wide = wide,
                largeTitle = true,
                scrollBehavior = scrollBehavior,
                searchState = searchState,
                bottomContent = {
                    TopAppBarSearchBar(
                        query = query,
                        onQueryChange = { query = it },
                        expanded = searching,
                        onExpandedChange = {
                            searching = it
                            if (!it) query = ""
                        },
                        cancelText = stringResource(R.string.search_cancel),
                        label = stringResource(R.string.search_hint),
                    )
                },
            )
        },
        snackbarHost = { SnackbarHost(state = snackbarHostState) },
    ) { padding ->
        Box(
            Modifier
                .fillMaxSize()
                .pageRecorder()
                .nestedScroll(scrollBehavior.nestedScrollConnection)
                .padding(padding),
        ) {
            if (searchState.isContentVisible) {
                Box(Modifier.topAppBarSearchContent(searchState)) {
                    Column(Modifier.fillMaxSize()) {
                        sourceBadge(source, diag, byName)
                        ListDetailLayout(
                            list = {
                                LazyColumn(contentPadding = PaddingValues(vertical = 8.dp)) {
                                    itemsIndexed(filtered) { _, row ->
                                        PartitionRowCard(
                                            row = row,
                                            selected = row.index == selectedIndex,
                                            onClick = { selectedIndex = row.index },
                                        )
                                    }
                                }
                            },
                            detail = selected?.let { row ->
                                { PartitionDetailPane(row = row, allRows = rows) }
                            },
                            emptyDetail = {
                                EmptyState(
                                    title = stringResource(R.string.partition_none_selected),
                                    modifier = Modifier.fillMaxSize(),
                                )
                            },
                        )
                    }
                }
            }
            if (searchState.isResultsVisible) {
                LazyColumn(
                    modifier = Modifier.topAppBarSearchResults(searchState),
                    contentPadding = PaddingValues(vertical = 8.dp),
                ) {
                    itemsIndexed(filtered) { _, row ->
                        PartitionRowCard(
                            row = row,
                            selected = row.index == selectedIndex,
                            onClick = { selectedIndex = row.index },
                        )
                    }
                }
            }
        }
    }
}

/** 数据源徽标 + live 失败诊断计数 + by-name 降级提示。 */
@Composable
private fun sourceBadge(
    source: LivePartitionSource.PartitionSource,
    diag: LivePartitionSource.LiveDiagnostic,
    byName: Map<String, String>?,
) {
    Column {
        when (source) {
            LivePartitionSource.PartitionSource.Proc -> TopTips(
                text = stringResource(R.string.partition_live_ok),
                modifier = Modifier.padding(horizontal = 16.dp, vertical = 8.dp),
            )
            LivePartitionSource.PartitionSource.Sysfs -> TopTips(
                text = stringResource(R.string.partition_live_sysfs),
                modifier = Modifier.padding(horizontal = 16.dp, vertical = 8.dp),
            )
            LivePartitionSource.PartitionSource.Fixture -> {
                TopTips(
                    text = stringResource(R.string.partition_live_fallback),
                    modifier = Modifier.padding(horizontal = 16.dp, vertical = 8.dp),
                )
                Text(
                    text = stringResource(
                        R.string.partition_diag,
                        diag.procRows,
                        diag.sysfsRows,
                        if (diag.byNameOk) "✓" else "—",
                    ),
                    style = COUITheme.textStyles.bodyXS,
                    color = COUITheme.colorScheme.labelSecondary,
                    modifier = Modifier.padding(horizontal = 16.dp, vertical = 4.dp),
                )
            }
        }
        if (source != LivePartitionSource.PartitionSource.Fixture && byName == null) {
            TopTips(
                text = stringResource(R.string.byname_degraded),
                modifier = Modifier.padding(horizontal = 16.dp),
            )
        }
    }
}

/** live/fixture 两源统一显示行。 */
data class PartitionDisplayRow(
    val index: Int,
    val name: String,
    val sizeBytes: Long,
    val typeCode: String,
    val byNameNode: String?,
    val note: String?,
    val live: Boolean,
)

@Composable
private fun PartitionRowCard(row: PartitionDisplayRow, selected: Boolean, onClick: () -> Unit) {
    Card(
        modifier = Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 4.dp),
        onClick = onClick,
    ) {
        BasicComponent(
            title = row.name,
            summary = "${PartitionMath.formatGiB(row.sizeBytes)} · ${row.typeCode}",
            selected = selected,
            onClick = onClick,
            endActions = {
                Text(
                    text = row.byNameNode ?: row.name,
                    style = COUITheme.textStyles.bodyXS,
                    color = COUITheme.colorScheme.labelTertiary,
                )
            },
        )
    }
}

@Composable
private fun PartitionDetailPane(row: PartitionDisplayRow, allRows: List<PartitionDisplayRow>) {
    val segments = allRows.map { p ->
        LineSeg(label = p.name, sizeBytes = p.sizeBytes, color = segColor(p.index))
    }
    LazyColumn(contentPadding = PaddingValues(16.dp)) {
        item { PartitionLineView(segments = segments, selectedIndex = row.index - 1) }
        item { Spacer(Modifier.height(16.dp)) }
        item {
            if (row.live) {
                TopTips(
                    text = stringResource(R.string.label_live),
                    modifier = Modifier.padding(bottom = 16.dp),
                )
            }
            Card {
                CardListGroup {
                    item {
                        BasicComponent(
                            title = stringResource(R.string.label_size),
                            summary = PartitionMath.formatGiB(row.sizeBytes),
                        )
                    }
                    item {
                        BasicComponent(
                            title = stringResource(R.string.label_type_code),
                            summary = row.typeCode,
                        )
                    }
                    item {
                        BasicComponent(
                            title = stringResource(R.string.label_byname),
                            summary = row.byNameNode
                                ?: if (row.live) stringResource(R.string.byname_degraded)
                                else stringResource(R.string.label_unverified_name),
                        )
                    }
                    if (row.note != null) {
                        item {
                            BasicComponent(title = stringResource(R.string.label_note), summary = row.note)
                        }
                    }
                }
            }
        }
    }
}

/** 线图颜色语义（调研文档 §7）：类型 → 色槽（按分区序号，live/fixture 同序）。 */
@Composable
private fun segColor(index: Int): Color = when (index) {
    13 -> COUITheme.colorScheme.secondaryContainer // super
    14 -> COUITheme.colorScheme.fillSolid // userdata
    15 -> COUITheme.colorScheme.success // esp
    16 -> COUITheme.colorScheme.container16 // msr
    17 -> COUITheme.colorScheme.primary // windows
    else -> COUITheme.colorScheme.container12 // oem
}
