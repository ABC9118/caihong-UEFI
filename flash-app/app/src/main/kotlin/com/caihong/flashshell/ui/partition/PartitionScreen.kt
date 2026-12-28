package com.caihong.flashshell.ui.partition

import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Storage
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.IconButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.graphics.vector.rememberVectorPainter
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.HomeMath
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.data.PartitionGroups
import com.caihong.flashshell.data.PartitionMath
import com.caihong.flashshell.ui.designsystem.StaggerItem
import com.caihong.flashshell.ui.home.DonutView
import com.caihong.flashshell.ui.home.groupColor
import com.caihong.flashshell.ui.shell.GlassListRow
import com.caihong.flashshell.ui.shell.GlassReadoutRow
import com.caihong.flashshell.ui.shell.GlassTypeSwatch
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.GlassColors
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.glass.GlassEmphasis
import io.github.neoruaa.glasmio.scaffold.GlasmioContentUnavailableConfiguration
import io.github.neoruaa.glasmio.scaffold.GlasmioContentUnavailableView
import io.github.neoruaa.glasmio.scaffold.GlasmioHeaderAction
import io.github.neoruaa.glasmio.scaffold.GlasmioPinnedListPage
import io.github.neoruaa.glasmio.scaffold.glasmioAdaptiveContent
import io.github.neoruaa.glasmio.ui.GlasmioButton
import io.github.neoruaa.glasmio.ui.GlasmioCard
import io.github.neoruaa.glasmio.ui.GlasmioCardTitle
import io.github.neoruaa.glasmio.ui.GlasmioGroupedList

/**
 * 分区页（BC 形态批：三区域+宽屏 split 两区独立滚动+开始刷写入口；概览图形二选一=donut
 * （线性地理条已删——用户裁定）；折叠断点 32dp（渐变过渡上移）；数据/引擎层零动）。
 *
 * 区域 1 概览=GlasmioPinnedListPage 折叠大标题+盘摘要卡（donut 复用首页自绘件+GPT 口径
 * 读数+来源标注+双按钮 fixup15：刷入镜像 Prominent→Flash#wizard 深推/备份镜像 disabled
 * 占位）；区域 2 列表=类型四组分组
 * （GlasmioCardTitle+GlasmioGroupedList+GlassListRow 自绘行）；区域 3 详情=窄屏 nav3
 * detail push（key=Partition#<分区号>，壳 header leading 返回+swipe back 双通道），宽屏
 * （≥1000dp 且高≥700dp）split view 同屏双列（D8 自实现：左列表右详情两区各独立
 * LazyListState 滚动互不干扰，选中即切换不 push；宽屏根 Column 带 glasmioAdaptiveContent
 * （fixup15：自绘布局不经 PageBody=侧栏 inset 未消费=遮挡根因，补消费同其他页自适应）。
 * 空态=ContentUnavailableView
 * image=Painter 自绘向量；live 诊断 footer=partition_diag 串（如实计数）。
 */
@Composable
fun PartitionScreen(entryKey: String, onNavigate: (String) -> Unit, onStartFlash: () -> Unit) {
    val index = PartitionGroups.partitionIndexOf(entryKey)
    if (index != null) {
        PartitionDetailScreen(index)
    } else {
        PartitionListScreen(onNavigate, onStartFlash)
    }
}

@Composable
private fun PartitionListScreen(onNavigate: (String) -> Unit, onStartFlash: () -> Unit) {
    var refreshKey by remember { mutableIntStateOf(0) }
    val reading = rememberPartitionReading(refreshKey)
    val contentColor = LocalGlassColors.current.content
    val configuration = LocalConfiguration.current
    val wide = configuration.screenWidthDp >= 1000 && configuration.screenHeightDp >= 700
    var selectedIndex by rememberSaveable { mutableIntStateOf(15) }
    if (wide) {
        // 宽屏 split 独立布局（出 PinnedListPage 列表作用域——双 LazyColumn 有限高测量；
        // LazyListScope item 内 Row+LazyColumn=infinity maximum height 崩溃，轮 52 实证）
        // fixup15 侧栏遮挡修复：宽屏 split 自绘布局不经 GlasmioPageBody/PinnedListPage
        // （二者内部消费 LocalGlasmioSidebarInsets），自绘根 Column 补 glasmioAdaptiveContent
        // =同口径消费侧栏 contentInset——侧栏 morph 展开时内容让位，不被遮挡（用户裁定
        // 「像其他几页自适应」）。
        Column(Modifier.fillMaxSize().glasmioAdaptiveContent()) {
            PartitionPageHeader(onRefresh = { refreshKey++ })
            if (reading == null) {
                PartitionLoading(contentColor)
            } else {
                PartitionSplitPane(
                    reading,
                    selectedIndex,
                    onStartFlash,
                    modifier = Modifier.weight(1f),
                ) { newIndex ->
                    selectedIndex = newIndex
                }
            }
        }
    } else {
        GlasmioPinnedListPage(
            title = stringResource(R.string.nav_partition),
            collapseEnterBreakpoint = 32.dp,
            actions = {
                GlasmioHeaderAction(
                    key = "partition.refresh",
                    visualKey = "arrow.clockwise",
                    contentDescription = stringResource(R.string.home_refresh),
                    onClick = { refreshKey++ },
                ) {
                    Image(
                        rememberVectorPainter(Icons.Default.Refresh),
                        contentDescription = null,
                        colorFilter = ColorFilter.tint(LocalGlassColors.current.content),
                        modifier = Modifier.size(20.dp),
                    )
                }
            },
        ) {
            if (reading == null) {
                item { PartitionLoading(contentColor) }
            } else {
                val r = reading
                item(key = "overview") {
                    StaggerItem(0) { PartitionOverviewCard(r, onStartFlash) }
                }
                r.groups.forEachIndexed { gi, group ->
                    item(key = "group-${group.group}") {
                        StaggerItem(gi + 1) {
                            Column {
                                GlasmioCardTitle(HomeMath.label(group.group))
                                GlasmioGroupedList {
                                    group.rows.forEachIndexed { i, row ->
                                        val g = HomeMath.typeGroup(row.byName, row.name, row.typeCode)
                                        GlassListRow(
                                            title = row.name,
                                            subtitle = row.note ?: HomeMath.label(g),
                                            detail = PartitionMath.formatGiB(row.sizeBytes),
                                            leading = { GlassTypeSwatch(groupColor(g)) },
                                            onClick = { onNavigate(PartitionGroups.detailKeyOf(row.index)) },
                                            showTopSeparator = i > 0,
                                        )
                                    }
                                }
                            }
                        }
                    }
                }
                item(key = "diag") { PartitionDiagnosticFooter(r, contentColor) }
            }
        }
    }
}

/** 宽屏 split 页头（大标题+刷新——PinnedListPage 大标题范式自绘，split 独立布局用）。 */
@Composable
private fun PartitionPageHeader(onRefresh: () -> Unit) {
    val colors = LocalGlassColors.current
    Row(
        Modifier.fillMaxWidth().padding(horizontal = 20.dp, vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            text = stringResource(R.string.nav_partition),
            style = GlasmioTheme.typography.headlineLarge,
            color = colors.content,
            modifier = Modifier.weight(1f),
        )
        IconButton(onClick = onRefresh) {
            Image(
                rememberVectorPainter(Icons.Default.Refresh),
                contentDescription = null,
                colorFilter = ColorFilter.tint(colors.content),
                modifier = Modifier.size(20.dp),
            )
        }
    }
}

/**
 * 宽屏 split view（D8 自实现）：左 38% 分组列表、右 62% 概览+详情卡——两区各独立
 * LazyListState 滚动互不干扰（用户裁定：左列表与右概览不同步滑动）。选中行高亮随
 * GlassListRow selected；不经 nav3 push（split 态选择=页内状态）。
 */
@Composable
private fun PartitionSplitPane(
    r: PartitionReading,
    selectedIndex: Int,
    onStartFlash: () -> Unit,
    modifier: Modifier = Modifier,
    onSelect: (Int) -> Unit,
) {
    val colors = LocalGlassColors.current
    val listState = rememberLazyListState()
    val detailState = rememberLazyListState()
    // weight 不在函数体内使用（Modifier.weight 是 ColumnScope/RowScope 成员扩展——
    // PartitionSplitPane 调用处处于外层 Column 的 ColumnScope，由调用处经 modifier
    // 参数传入；函数体内 Row 自身 modifier 链用 weight 会解析到
    // RowColumnParentData.weight 属性报 Cannot access，轮 55 实证）。
    Row(
        modifier.fillMaxWidth()
            .padding(top = 4.dp),
    ) {
        LazyColumn(
            state = listState,
            modifier = Modifier.fillMaxHeight()
                .weight(0.38f)
                .padding(end = 12.dp),
        ) {
            r.groups.forEach { group ->
                item { GlasmioCardTitle(HomeMath.label(group.group)) }
                item {
                    GlasmioGroupedList {
                        group.rows.forEachIndexed { i, row ->
                            val g = HomeMath.typeGroup(row.byName, row.name, row.typeCode)
                            GlassListRow(
                                title = row.name,
                                subtitle = row.note ?: HomeMath.label(g),
                                detail = PartitionMath.formatGiB(row.sizeBytes),
                                leading = { GlassTypeSwatch(groupColor(g)) },
                                showTopSeparator = i > 0,
                                selected = row.index == selectedIndex,
                                onClick = { onSelect(row.index) },
                            )
                        }
                    }
                }
            }
            item { PartitionDiagnosticFooter(r, colors.content) }
        }
        val selected = r.alignedRows.firstOrNull { it.index == selectedIndex }
        LazyColumn(
            state = detailState,
            modifier = Modifier.fillMaxHeight()
                .weight(0.62f)
                .padding(start = 12.dp),
        ) {
            if (selected == null) {
                item { PartitionEmpty(colors.content) }
            } else {
                item(key = "overview") { PartitionOverviewCard(r, onStartFlash) }
                item(key = "gap") { Spacer(Modifier.height(12.dp)) }
                item(key = "cards") { PartitionDetailCards(selected.index, r) }
            }
        }
    }
}

@Composable
private fun PartitionDetailScreen(index: Int) {
    val reading = rememberPartitionReading(0)
    val colors = LocalGlassColors.current
    val row = reading?.alignedRows?.firstOrNull { it.index == index }
    GlasmioPinnedListPage(
        title = row?.name ?: "—",
        subtitle = row?.byName,
        collapseEnterBreakpoint = 32.dp,
    ) {
        if (reading == null) {
            item { PartitionLoading(colors.content) }
        } else if (row == null) {
            item { PartitionEmpty(colors.content) }
        } else {
            val r = reading
            item(key = "cards") {
                StaggerItem(0) {
                    PartitionDetailCards(index, r)
                }
            }
        }
    }
}

/** 分区详情卡组（split 右栏与 push 详情屏共用）：摘要+GPT 扇区几何+备注。 */
@Composable
private fun PartitionDetailCards(index: Int, r: PartitionReading) {
    val colors = LocalGlassColors.current
    val row = r.alignedRows.firstOrNull { it.index == index } ?: return
    val gpt = r.gptSummary?.entries?.firstOrNull { it.index == index }
    val g = HomeMath.typeGroup(row.byName, row.name, row.typeCode)
    GlasmioCard(Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp)) {
            GlasmioCardTitle(stringResource(R.string.partition_overview))
            GlassReadoutRow(stringResource(R.string.partition_detail_index), "#${row.index}", colors)
            GlassReadoutRow(stringResource(R.string.label_type_code), row.typeCode, colors)
            GlassReadoutRow(stringResource(R.string.partition_detail_role), HomeMath.label(g), colors)
            GlassReadoutRow(stringResource(R.string.label_size), PartitionMath.formatGiB(row.sizeBytes), colors)
            GlassReadoutRow(
                stringResource(R.string.partition_detail_fraction),
                "${(HomeMath.fraction(row.sizeBytes, r.diskTotalBytes) * 100).toInt()}%",
                colors,
            )
            GlassReadoutRow(stringResource(R.string.label_byname), row.byName ?: "—", colors)
        }
    }
    Spacer(Modifier.height(12.dp))
    GlasmioCard(Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp)) {
            GlasmioCardTitle(stringResource(R.string.partition_gpt_geometry))
            GlassReadoutRow(
                stringResource(R.string.partition_detail_sectors),
                gpt?.let { "${it.startSector} – ${it.endSector}" } ?: "—",
                colors,
            )
            GlassReadoutRow(
                stringResource(R.string.partition_detail_sector_count),
                gpt?.let { (it.endSector - it.startSector + 1L).toString() } ?: "—",
                colors,
            )
            GlassReadoutRow(
                stringResource(R.string.partition_gpt_basis),
                if (r.gptFromRoot) {
                    stringResource(R.string.partition_gpt_root)
                } else {
                    stringResource(R.string.partition_gpt_fixture)
                },
                colors,
            )
        }
    }
    row.note?.let { note ->
        Spacer(Modifier.height(12.dp))
        GlasmioCard(Modifier.fillMaxWidth()) {
            Column(Modifier.padding(16.dp)) {
                GlasmioCardTitle(stringResource(R.string.label_note))
                Text(
                    text = note,
                    style = GlasmioTheme.typography.bodyLarge,
                    color = colors.content,
                )
            }
        }
    }
}

@Composable
private fun PartitionOverviewCard(r: PartitionReading, onStartFlash: () -> Unit) {
    val colors = LocalGlassColors.current
    GlasmioCard(Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp)) {
            GlasmioCardTitle(stringResource(R.string.partition_overview))
            DonutView(
                segments = HomeMath.donutSegments(r.alignedRows),
                modifier = Modifier.fillMaxWidth().padding(vertical = 8.dp),
                ringDiameter = 168.dp,
            ) { selected ->
                PartitionDonutCenter(selected, r, colors)
            }
            GlassReadoutRow(stringResource(R.string.label_disk_total), PartitionMath.formatGiB(r.diskTotalBytes), colors)
            GlassReadoutRow(
                stringResource(R.string.label_gpt_allocated),
                "${PartitionMath.formatGiB(r.allocatedBytes)} / ${PartitionMath.formatGiB(r.diskTotalBytes)}",
                colors,
            )
            GlassReadoutRow(stringResource(R.string.label_gpt_free), PartitionMath.formatGiB(r.tailFreeBytes), colors)
            GlassReadoutRow(stringResource(R.string.label_partition_count), r.alignedRows.size.toString(), colors)
            GlassReadoutRow(
                stringResource(R.string.partition_gpt_basis),
                if (r.gptFromRoot) {
                    stringResource(R.string.partition_gpt_root)
                } else {
                    stringResource(R.string.partition_gpt_fixture)
                },
                colors,
            )
            Spacer(Modifier.height(12.dp))
            // fixup15 用户裁定：开始刷写按钮拆双按钮——刷入镜像（Prominent→Flash#wizard
            // 深推）+备份镜像（disabled 占位：备份通道=批 CD 引擎面，写动作逐项授权纪律，
            // 演示模式不装作可点）。
            Row(
                Modifier.fillMaxWidth().padding(top = 4.dp),
                horizontalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                GlasmioButton(
                    onClick = onStartFlash,
                    emphasis = GlassEmphasis.Prominent,
                    modifier = Modifier.weight(1f),
                ) {
                    Text(stringResource(R.string.partition_flash_image))
                }
                GlasmioButton(
                    onClick = {},
                    enabled = false,
                    modifier = Modifier.weight(1f),
                ) {
                    Text(stringResource(R.string.partition_backup_image))
                }
            }
        }
    }
}

@Composable
private fun PartitionDonutCenter(
    selected: HomeMath.DonutSegment?,
    r: PartitionReading,
    colors: GlassColors,
) {
    Column(horizontalAlignment = Alignment.CenterHorizontally) {
        if (selected == null) {
            val pct = (r.allocatedBytes.toFloat() / r.diskTotalBytes.coerceAtLeast(1L) * 100).toInt()
            Text(
                text = "$pct%",
                style = GlasmioTheme.typography.headlineLarge.copy(fontFamily = FontFamily.Monospace),
                color = colors.content,
                fontWeight = FontWeight.SemiBold,
            )
            Text(
                text = stringResource(R.string.home_gpt_allocated_pct),
                style = GlasmioTheme.typography.labelLarge,
                color = colors.secondaryContent,
            )
        } else {
            Text(
                text = selected.label,
                style = GlasmioTheme.typography.titleMedium,
                color = groupColor(selected.group),
            )
            Text(
                text = PartitionMath.formatGiB(selected.bytes),
                style = GlasmioTheme.typography.headlineLarge.copy(fontFamily = FontFamily.Monospace),
                color = colors.content,
            )
            Text(
                text = "${(HomeMath.fraction(selected.bytes, r.diskTotalBytes) * 100).toInt()}% ${stringResource(R.string.home_selected_of_total)}",
                style = GlasmioTheme.typography.labelLarge,
                color = colors.secondaryContent,
            )
        }
    }
}

@Composable
private fun PartitionDiagnosticFooter(r: PartitionReading, contentColor: Color) {
    val channelLabel = when (r.channel) {
        LivePartitionSource.PartitionSource.Proc -> "live /proc/partitions"
        LivePartitionSource.PartitionSource.Sysfs -> "live /sys/block/sda"
        LivePartitionSource.PartitionSource.Fixture -> "fixture"
    }
    Text(
        text = stringResource(
            R.string.partition_diag,
            channelLabel,
            r.diag.procRows,
            r.diag.sysfsRows,
            if (r.diag.byNameOk) "OK" else "需 root",
        ),
        style = GlasmioTheme.typography.bodySmall,
        color = contentColor.copy(alpha = 0.55f),
        modifier = Modifier.padding(top = 12.dp),
    )
    Text(
        text = stringResource(R.string.partition_gpt_basis) + "：" +
            if (r.gptFromRoot) stringResource(R.string.partition_gpt_root)
            else stringResource(R.string.partition_gpt_fixture),
        style = GlasmioTheme.typography.bodySmall,
        color = contentColor.copy(alpha = 0.55f),
    )
}

@Composable
private fun PartitionLoading(contentColor: Color) {
    Column(
        horizontalAlignment = Alignment.CenterHorizontally,
        modifier = Modifier.fillMaxWidth().padding(32.dp),
    ) {
        CircularProgressIndicator(color = contentColor, modifier = Modifier.size(28.dp))
        Spacer(Modifier.height(12.dp))
        Text(
            text = stringResource(R.string.partition_loading),
            style = GlasmioTheme.typography.bodyLarge,
            color = contentColor.copy(alpha = 0.6f),
        )
    }
}

@Composable
private fun PartitionEmpty(contentColor: Color) {
    GlasmioContentUnavailableView(
        GlasmioContentUnavailableConfiguration.empty(
            stringResource(R.string.partition_none_selected),
        ).copy(image = rememberVectorPainter(Icons.Default.Storage)),
        Modifier.fillMaxWidth().padding(32.dp),
    )
}
