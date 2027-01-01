package com.caihong.flashshell.ui.partition

import android.view.HapticFeedbackConstants
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInVertically
import androidx.compose.animation.slideOutVertically
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.Folder
import androidx.compose.material.icons.filled.KeyboardArrowUp
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Search
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.FileBrowserMath
import com.caihong.flashshell.data.FileBrowserRepository
import com.caihong.flashshell.data.FileEntry
import com.caihong.flashshell.data.HomeBandMath
import com.caihong.flashshell.data.HomeMath
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.data.PartRole
import com.caihong.flashshell.data.PartitionBackupNaming
import com.caihong.flashshell.data.PartitionFixture
import com.caihong.flashshell.data.PartitionGroups
import com.caihong.flashshell.data.PartitionMath
import com.caihong.flashshell.data.PartitionRow
import com.caihong.flashshell.engine.NativeToolbox
import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootResult
import com.caihong.flashshell.ui.designsystem.AtlasColors
import com.caihong.flashshell.ui.designsystem.AtlasPage
import com.caihong.flashshell.ui.designsystem.AtlasPageHeader
import com.caihong.flashshell.ui.designsystem.AtlasStatusPill
import com.caihong.flashshell.ui.designsystem.atlasPartitionColor
import com.caihong.flashshell.ui.designsystem.atlasRoleColor
import com.caihong.flashshell.ui.designsystem.atlasRoleLabel
import com.caihong.flashshell.ui.designsystem.LocalShellRefreshTick
import com.caihong.flashshell.ui.designsystem.rememberReducedMotion
import com.caihong.flashshell.ui.shell.GlassReadoutRow
import io.github.neoruaa.glasmio.core.GlassColors
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.glass.GlassEmphasis
import io.github.neoruaa.glasmio.scaffold.GlasmioContentUnavailableConfiguration
import io.github.neoruaa.glasmio.scaffold.GlasmioContentUnavailableView
import io.github.neoruaa.glasmio.ui.GlasmioAlertButtonRole
import io.github.neoruaa.glasmio.ui.GlasmioAlertButtonSpec
import io.github.neoruaa.glasmio.ui.GlasmioAlertDialog
import io.github.neoruaa.glasmio.ui.GlasmioButton
import io.github.neoruaa.glasmio.ui.GlasmioCard
import io.github.neoruaa.glasmio.ui.GlasmioGroupedList
import io.github.neoruaa.glasmio.ui.GlasmioListRow
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

import kotlin.math.max

/** 批1 缓存层：分区快照文件路径（列表页与详情页共享）。 */
@Composable
private fun rememberPartitionSnapshotFile(): File {
    val context = LocalContext.current
    return remember(context) {
        File(context.applicationContext.filesDir, "partition-snapshot.json")
    }
}

@Composable
fun PartitionScreen(entryKey: String, onNavigate: (String) -> Unit) {
    val partitionId = PartitionGroups.partitionIdOf(entryKey)
    if (partitionId != null) {
        PartitionDetailScreen(partitionId)
    } else {
        PartitionListScreen(onNavigate)
    }
}

@Composable
private fun PartitionListScreen(
    onNavigate: (String) -> Unit,
) {
    // 刷新走顶栏动作（批 6）：LocalShellRefreshTick 递增触发全新读取；
    // 轨道面板的失败重试按钮保留（上下文语义，仅 !live 态显示）——本地
    // manualTick 与壳级 tick 求和作读取键，任一方递增都触发重读。
    val shellTick = LocalShellRefreshTick.current
    var manualTick by remember { mutableIntStateOf(0) }
    // 批1 缓存层：快照文件走持久缓存，手动刷新/事务失效才全量重探。
    val snapshotFile = rememberPartitionSnapshotFile()
    val reading = rememberPartitionReading(shellTick + manualTick, snapshotFile)
    val wide = LocalConfiguration.current.screenWidthDp >= 900
    var selectedId by rememberSaveable { mutableStateOf("") }
    var query by rememberSaveable { mutableStateOf("") }
    val backup = rememberPartitionBackupController()
    val format = rememberPartitionFormatController()
    val view = LocalView.current
    val effectiveSelectedId = selectedId.takeIf { id ->
        reading?.alignedRows?.any { it.id == id } == true
    } ?: reading?.alignedRows?.firstOrNull()?.id.orEmpty()

    if (wide) {
        AtlasPage(
            title = stringResource(R.string.nav_partition),
            subtitle = stringResource(R.string.partition_subtitle),
        ) {
            if (reading == null) {
                item(key = "wide-partition-loading") {
                    PartitionLoading(Modifier.fillMaxWidth())
                }
            } else {
                item(key = "wide-partition-workspace") {
                    PartitionWorkspace(
                        reading = reading,
                        query = query,
                        onQueryChange = { query = it },
                        selectedId = effectiveSelectedId,
                        // 选中切换给触觉（批 4）：仅真实变更时震动一次。
                        onSelect = {
                            if (it != selectedId) {
                                view.performHapticFeedback(HapticFeedbackConstants.CONTEXT_CLICK)
                                selectedId = it
                            }
                        },
                        onRefresh = { manualTick++ },
                        backup = backup,
                        format = format,
                    )
                }
            }
        }
    } else {
        PartitionCompactCatalog(
            reading = reading,
            query = query,
            onQueryChange = { query = it },
            onRefresh = { manualTick++ },
            onOpenPartition = { onNavigate(PartitionGroups.detailKeyOf(it)) },
        )
    }
}

@Composable
private fun PartitionWorkspace(
    reading: PartitionReading,
    query: String,
    onQueryChange: (String) -> Unit,
    selectedId: String,
    onSelect: (String) -> Unit,
    onRefresh: () -> Unit,
    backup: PartitionBackupController,
    format: PartitionFormatController,
) {
    val filtered = remember(reading.groups, query) {
        filterGroups(reading.groups, query)
    }
    val workspaceHeight = 620.dp
    val reducedMotion = rememberReducedMotion()
    val detailSlide = with(LocalDensity.current) { 6.dp.roundToPx() }
    Column(
        modifier = Modifier.fillMaxWidth(),
        verticalArrangement = Arrangement.spacedBy(14.dp),
    ) {
        PartitionRailPanel(
            reading = reading,
            onRefresh = onRefresh,
            modifier = Modifier.fillMaxWidth(),
        )
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .height(workspaceHeight),
            horizontalArrangement = Arrangement.spacedBy(16.dp),
        ) {
            PartitionPicker(
                reading = reading,
                query = query,
                onQueryChange = onQueryChange,
                selectedId = selectedId,
                onSelect = onSelect,
                // 两卡 fillMaxHeight 等高（批 6）：撤此前 18dp 底边距差，
                // 列表卡与详情卡底边严格对齐。
                modifier = Modifier.weight(0.48f).fillMaxHeight(),
            )
            // 详情切换过渡（批 4）：contentKey=选中 id，仅真实换选时 180ms 淡入+6dp
            // 微滑；备份态等内部重组不触发。减弱动效退化为纯淡入。
            AnimatedContent(
                targetState = selectedId,
                transitionSpec = {
                    val enter = if (reducedMotion) {
                        fadeIn(tween(160))
                    } else {
                        fadeIn(tween(180)) + slideInVertically(tween(180)) { detailSlide }
                    }
                    val exit = if (reducedMotion) {
                        fadeOut(tween(120))
                    } else {
                        fadeOut(tween(120)) + slideOutVertically(tween(120)) { -detailSlide / 2 }
                    }
                    enter togetherWith exit
                },
                label = "partitionDetailSwap",
                modifier = Modifier.weight(0.52f).fillMaxHeight(),
            ) { id ->
                PartitionDetailCard(
                    reading = reading,
                    partitionId = id,
                    backup = backup,
                    format = format,
                    fillHeight = true,
                    modifier = Modifier.fillMaxHeight(),
                )
            }
        }
    }
}

@Composable
private fun PartitionRailPanel(
    reading: PartitionReading,
    onRefresh: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val colors = LocalGlassColors.current
    val live = reading.channel != LivePartitionSource.PartitionSource.Fixture
    val byName = reading.channel == LivePartitionSource.PartitionSource.ByName
    val statusColor = if (live) AtlasColors.Success else AtlasColors.Warning
    val statusLabel = if (live) {
        if (byName) stringResource(R.string.partition_source_byname)
        else stringResource(R.string.label_live)
    } else {
        stringResource(R.string.partition_live_failed)
    }
    val roles = remember(reading.alignedRows) {
        reading.alignedRows
            .map { HomeMath.partRole(it.byName, it.name, it.typeCode) }
            .filter { it != PartRole.Other }
            .distinct()
    }

    GlasmioCard(modifier) {
        Column(Modifier.fillMaxWidth().padding(horizontal = 16.dp, vertical = 12.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text(
                        text = stringResource(R.string.partition_rail_title),
                        style = GlasmioTheme.typography.titleMedium,
                        color = colors.content,
                        fontWeight = FontWeight.SemiBold,
                    )
                    Text(
                        text = if (byName) {
                            stringResource(
                                R.string.partition_byname_meta,
                                reading.alignedRows.size,
                                PartitionMath.formatPartitionSize(reading.diskTotalBytes),
                            )
                        } else {
                            stringResource(
                                R.string.partition_rail_meta,
                                PartitionMath.formatPartitionSize(reading.disks.sumOf { it.totalBytes }),
                                reading.alignedRows.size,
                            )
                        },
                        style = GlasmioTheme.typography.bodySmall,
                        color = colors.secondaryContent,
                    )
                }
                AtlasStatusPill(statusLabel, statusColor)
                if (!live) {
                    Spacer(Modifier.width(4.dp))
                    IconButton(onClick = onRefresh, modifier = Modifier.size(36.dp)) {
                        Icon(
                            Icons.Default.Refresh,
                            contentDescription = stringResource(R.string.partition_retry),
                            tint = colors.content,
                            modifier = Modifier.size(18.dp),
                        )
                    }
                }
            }
            Spacer(Modifier.height(7.dp))
            PartitionRail(
                reading = reading,
                modifier = Modifier.fillMaxWidth().height(48.dp),
            )
            // 标尺（设计稿 §7）：五点 GiB 刻度，与轨道八等分网格线对齐，
            // 总量口径同面板元信息（diskTotalBytes）。
            Row(Modifier.fillMaxWidth().padding(top = 3.dp)) {
                val total = reading.diskTotalBytes
                listOf(0L, total / 4, total / 2, total * 3 / 4, total).forEachIndexed { index, mark ->
                    Text(
                        text = PartitionMath.formatPartitionSize(mark),
                        style = GlasmioTheme.typography.labelSmall,
                        color = colors.secondaryContent,
                        maxLines = 1,
                        textAlign = when (index) {
                            0 -> TextAlign.Start
                            4 -> TextAlign.End
                            else -> TextAlign.Center
                        },
                        modifier = Modifier.weight(1f),
                    )
                }
            }
            Spacer(Modifier.height(7.dp))
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Row(
                    modifier = Modifier.weight(1f).horizontalScroll(rememberScrollState()),
                    horizontalArrangement = Arrangement.spacedBy(10.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    for (role in roles) {
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Box(
                                Modifier.size(7.dp)
                                    .clip(CircleShape)
                                    .background(atlasRoleColor(role)),
                            )
                            Spacer(Modifier.width(5.dp))
                            Text(
                                text = atlasRoleLabel(role),
                                style = GlasmioTheme.typography.labelSmall,
                                color = colors.secondaryContent,
                                maxLines = 1,
                            )
                        }
                    }
                }
                Spacer(Modifier.width(10.dp))
                Text(
                    text = if (live) {
                        if (byName) stringResource(R.string.partition_byname_sizes)
                        else stringResource(R.string.partition_live_sizes)
                    } else {
                        stringResource(R.string.partition_live_fallback)
                    },
                    style = GlasmioTheme.typography.labelSmall,
                    color = if (live) colors.secondaryContent else AtlasColors.Warning,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }
        }
    }
}

@Composable
private fun PartitionRail(
    reading: PartitionReading,
    modifier: Modifier = Modifier,
) {
    val colors = LocalGlassColors.current
    val freeColor = colors.content.copy(alpha = 0.10f)
    val gridColor = colors.content.copy(alpha = 0.055f)
    val byName = reading.channel == LivePartitionSource.PartitionSource.ByName
    val fractions = remember(reading.segments) {
        HomeBandMath.displayFractions(
            reading.segments.map { (it.endSector - it.startSector + 1L).coerceAtLeast(0L) },
        )
    }

    Canvas(
        modifier
            .clip(RoundedCornerShape(18.dp))
            .background(colors.content.copy(alpha = 0.035f)),
    ) {
        val gridInset = size.width * 0.03f
        for (i in 1..7) {
            val x = gridInset + (size.width - gridInset * 2f) * i / 8f
            drawLine(
                color = gridColor,
                start = Offset(x, size.height * 0.16f),
                end = Offset(x, size.height * 0.84f),
                strokeWidth = 1f,
            )
        }
        val trackLeft = size.width * 0.025f
        val trackWidth = size.width * 0.95f
        val trackTop = size.height * 0.27f
        val trackHeight = size.height * 0.46f
        val gap = if (byName) 0.55.dp.toPx() else 1.2.dp.toPx()

        var fractionCursor = 0f
        reading.segments.forEachIndexed { index, segment ->
            val fraction = fractions.getOrElse(index) { 0f }
            val rawLeft = trackLeft + trackWidth * fractionCursor
            fractionCursor += fraction
            val rawRight = trackLeft + trackWidth * fractionCursor
            val left = rawLeft + if (index == 0) 0f else gap / 2f
            val right = rawRight - if (index == reading.segments.lastIndex) 0f else gap / 2f
            val width = max(right - left, 1f)
            val color = segment.role?.let {
                atlasPartitionColor(
                    role = it,
                    key = segment.partitionIndex?.toString() ?: index.toString(),
                )
            } ?: freeColor
            val shapeRadius = CornerRadius(
                x = minOf(8.dp.toPx(), width / 2f),
                y = minOf(8.dp.toPx(), trackHeight / 2f),
            )
            drawRoundRect(
                color = color,
                topLeft = Offset(left, trackTop),
                size = Size(width, trackHeight),
                cornerRadius = shapeRadius,
            )
        }
    }
}

@Composable
private fun PartitionPicker(
    reading: PartitionReading,
    query: String,
    onQueryChange: (String) -> Unit,
    selectedId: String,
    onSelect: (String) -> Unit,
    modifier: Modifier = Modifier,
) {
    val colors = LocalGlassColors.current
    val filtered = remember(reading.groups, query) {
        filterGroups(reading.groups, query)
    }

    GlasmioCard(modifier) {
        Column(Modifier.fillMaxSize().padding(14.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(
                    text = stringResource(R.string.partition_selector),
                    style = GlasmioTheme.typography.titleMedium,
                    color = colors.content,
                    fontWeight = FontWeight.SemiBold,
                )
                Spacer(Modifier.weight(1f))
                Text(
                    text = filtered.sumOf { it.rows.size }.toString(),
                    style = GlasmioTheme.typography.labelLarge.copy(
                        fontFamily = FontFamily.Monospace,
                    ),
                    color = colors.secondaryContent,
                )
            }
            Spacer(Modifier.height(10.dp))
            PartitionSearchField(
                query = query,
                onQueryChange = onQueryChange,
                modifier = Modifier.fillMaxWidth(),
            )
            if (filtered.isEmpty()) {
                PartitionNoMatches(
                    onClear = { onQueryChange("") },
                    modifier = Modifier.fillMaxWidth().weight(1f),
                )
            } else {
                LazyColumn(
                    modifier = Modifier
                        .fillMaxWidth()
                        .weight(1f)
                        .padding(top = 6.dp),
                ) {
                    for (group in filtered) {
                        item(key = "header-${group.group}") {
                            Text(
                                text = HomeMath.label(group.group),
                                style = GlasmioTheme.typography.labelMedium,
                                color = colors.secondaryContent,
                                fontWeight = FontWeight.SemiBold,
                                modifier = Modifier.padding(
                                    start = 6.dp,
                                    top = 10.dp,
                                    bottom = 4.dp,
                                ),
                            )
                        }
                        items(group.rows, key = { it.id }) { row ->
                            PartitionListRow(
                                row = row,
                                selected = row.id == selectedId,
                                onClick = { onSelect(row.id) },
                            )
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun PartitionSearchField(
    query: String,
    onQueryChange: (String) -> Unit,
    modifier: Modifier = Modifier,
) {
    val colors = LocalGlassColors.current
    Row(
        modifier = modifier
            .height(46.dp)
            .clip(RoundedCornerShape(14.dp))
            .background(colors.content.copy(alpha = 0.055f))
            .padding(horizontal = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Icon(
            Icons.Default.Search,
            contentDescription = null,
            tint = colors.secondaryContent,
            modifier = Modifier.size(18.dp),
        )
        Spacer(Modifier.width(8.dp))
        BasicTextField(
            value = query,
            onValueChange = onQueryChange,
            singleLine = true,
            textStyle = GlasmioTheme.typography.bodyMedium.copy(color = colors.content),
            cursorBrush = SolidColor(AtlasColors.Info),
            modifier = Modifier.weight(1f),
            decorationBox = { inner ->
                Box(contentAlignment = Alignment.CenterStart) {
                    if (query.isEmpty()) {
                        Text(
                            text = stringResource(R.string.search_hint),
                            style = GlasmioTheme.typography.bodyMedium,
                            color = colors.secondaryContent,
                        )
                    }
                    inner()
                }
            },
        )
        if (query.isNotEmpty()) {
            IconButton(onClick = { onQueryChange("") }, modifier = Modifier.size(32.dp)) {
                Icon(
                    Icons.Default.Close,
                    contentDescription = stringResource(R.string.search_cancel),
                    tint = colors.secondaryContent,
                    modifier = Modifier.size(17.dp),
                )
            }
        }
    }
}

@Composable
private fun PartitionListRow(
    row: PartitionRow,
    selected: Boolean,
    onClick: () -> Unit,
) {
    val colors = LocalGlassColors.current
    val role = HomeMath.partRole(row.byName, row.name, row.typeCode)
    val meaning = com.caihong.flashshell.data.PartitionCatalog.meaning(
        row.name,
        row.aliases,
        row.typeCode,
    )
    val typeLabel = com.caihong.flashshell.data.PartitionCatalog.typeLabel(
        row.name,
        row.aliases,
        row.typeCode,
    )
    // 按压反馈（批 4）：indication=null 去掉 Material 水波纹，改用底色微染。
    val interactionSource = remember { MutableInteractionSource() }
    val pressed by interactionSource.collectIsPressedAsState()
    Row(
        modifier = Modifier.fillMaxWidth()
            .clip(RoundedCornerShape(12.dp))
            .background(
                when {
                    selected -> AtlasColors.Info.copy(alpha = 0.13f)
                    pressed -> colors.content.copy(alpha = 0.06f)
                    else -> Color.Transparent
                },
            )
            .clickable(
                interactionSource = interactionSource,
                indication = null,
                onClick = onClick,
            )
            .padding(horizontal = 8.dp, vertical = 9.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(
            Modifier.width(4.dp)
                .height(34.dp)
                .clip(RoundedCornerShape(percent = 50))
                .background(atlasRoleColor(role)),
        )
        Spacer(Modifier.width(10.dp))
        Column(Modifier.weight(1f)) {
            Text(
                text = row.name,
                style = GlasmioTheme.typography.bodyMedium,
                color = colors.content,
                fontWeight = if (selected) FontWeight.SemiBold else FontWeight.Medium,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                text = if (row.typeCode.isBlank()) {
                    "$typeLabel · ${row.disk}#${row.partitionNumber}"
                } else {
                    "$typeLabel · ${row.typeCode}"
                },
                style = GlasmioTheme.typography.labelMedium,
                color = colors.secondaryContent,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
        Spacer(Modifier.width(8.dp))
        Text(
            text = if (row.sizeBytes > 0L) PartitionMath.formatSize(row.sizeBytes) else "—",
            style = GlasmioTheme.typography.bodySmall.copy(
                fontFamily = FontFamily.Monospace,
                fontFeatureSettings = "tnum",
            ),
            color = colors.content,
            maxLines = 1,
        )
    }
}

@Composable
private fun PartitionNoMatches(
    onClear: () -> Unit,
    modifier: Modifier = Modifier,
) {
    val colors = LocalGlassColors.current
    Column(
        modifier = modifier.padding(18.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center,
    ) {
        Text(
            text = stringResource(R.string.partition_empty_title),
            style = GlasmioTheme.typography.titleMedium,
            color = colors.content,
            fontWeight = FontWeight.SemiBold,
        )
        Text(
            text = stringResource(R.string.partition_empty_subtitle),
            style = GlasmioTheme.typography.bodySmall,
            color = colors.secondaryContent,
        )
        Spacer(Modifier.height(4.dp))
        Text(
            text = stringResource(R.string.partition_empty_action),
            style = GlasmioTheme.typography.labelLarge,
            color = AtlasColors.Info,
            fontWeight = FontWeight.SemiBold,
            modifier = Modifier
                .clip(RoundedCornerShape(percent = 50))
                .clickable(onClick = onClear)
                .padding(horizontal = 12.dp, vertical = 8.dp),
        )
    }
}

@Composable
private fun PartitionDetailCard(
    reading: PartitionReading,
    partitionId: String,
    backup: PartitionBackupController,
    format: PartitionFormatController,
    fillHeight: Boolean,
    modifier: Modifier = Modifier,
) {
    val colors = LocalGlassColors.current
    val row = reading.alignedRows.firstOrNull { it.id == partitionId }
    if (row == null) {
        GlasmioCard(modifier) {
            PartitionEmpty(Modifier.fillMaxSize())
        }
        return
    }
    val diskReading = reading.disks.firstOrNull { it.diskName == row.disk }
    val gpt = diskReading?.gpt?.entries?.firstOrNull { it.index == row.partitionNumber }
    val role = HomeMath.partRole(row.byName, row.name, row.typeCode)
    val roleLabel = atlasRoleLabel(role)
    val meaning = com.caihong.flashshell.data.PartitionCatalog.meaning(
        row.name,
        row.aliases,
        row.typeCode,
    )
    val byName = reading.channel == LivePartitionSource.PartitionSource.ByName
    val detailScroll = rememberScrollState()
    val backupAlias = row.byName ?: row.name
    val backupLabel = when (val state = backup.state) {
        is PartitionBackupState.Running ->
            if (state.alias == backupAlias) stringResource(R.string.partition_backup_running)
            else stringResource(R.string.partition_backup_image)
        is PartitionBackupState.Done ->
            if (state.alias == backupAlias) stringResource(R.string.partition_backup_done)
            else stringResource(R.string.partition_backup_image)
        is PartitionBackupState.Failed ->
            if (state.alias == backupAlias) stringResource(R.string.partition_backup_failed)
            else stringResource(R.string.partition_backup_image)
        PartitionBackupState.Idle -> stringResource(R.string.partition_backup_image)
    }
    // B2：ESP 格式化入口（仅 ESP 且具 by-name 节点时开放；其它分区保持只读/备份口径）
    val isEsp = role == PartRole.Esp && row.byName != null
    val formatAlias = row.byName ?: row.name
    val formatLabel = when (val fs = format.state) {
        is PartitionFormatState.Running ->
            if (fs.alias == formatAlias) stringResource(R.string.partition_format_running)
            else stringResource(R.string.partition_format_esp)
        is PartitionFormatState.Done ->
            if (fs.alias == formatAlias) stringResource(R.string.partition_format_done)
            else stringResource(R.string.partition_format_esp)
        is PartitionFormatState.Failed ->
            if (fs.alias == formatAlias) stringResource(R.string.partition_format_failed)
            else stringResource(R.string.partition_format_esp)
        PartitionFormatState.Idle -> stringResource(R.string.partition_format_esp)
    }
    val detailNote = when {
        !isEsp -> stringResource(R.string.partition_flash_disabled_reason)
        format.state is PartitionFormatState.Failed ->
            (format.state as PartitionFormatState.Failed).message
        format.state is PartitionFormatState.Done ->
            stringResource(R.string.partition_format_done_note)
        else -> stringResource(R.string.partition_format_note)
    }

    GlasmioCard(modifier) {
        Column(
            modifier = (if (fillHeight) Modifier.fillMaxSize() else Modifier.fillMaxWidth())
                .padding(18.dp),
        ) {
            Column(
                modifier = Modifier.fillMaxWidth().then(
                    if (fillHeight) {
                        Modifier.weight(1f).verticalScroll(detailScroll)
                    } else {
                        Modifier
                    },
                ),
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Box(
                        Modifier.width(6.dp)
                            .height(42.dp)
                            .clip(RoundedCornerShape(percent = 50))
                            .background(atlasRoleColor(role)),
                    )
                    Spacer(Modifier.width(12.dp))
                    Column(Modifier.weight(1f)) {
                        Text(
                            text = row.name,
                            style = GlasmioTheme.typography.titleLarge,
                            color = colors.content,
                            fontWeight = FontWeight.SemiBold,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis,
                        )
                        Text(
                            text = meaning.typeLabel,
                            style = GlasmioTheme.typography.bodySmall,
                            color = colors.secondaryContent,
                            maxLines = 1,
                        )
                    }
                    Text(
                        text = "#${row.partitionNumber}",
                        style = GlasmioTheme.typography.titleMedium.copy(
                            fontFamily = FontFamily.Monospace,
                        ),
                        color = colors.secondaryContent,
                    )
                }
                Spacer(Modifier.height(14.dp))
                Column(Modifier.fillMaxWidth()) {
                    Text(
                        text = if (row.sizeBytes > 0L) {
                            PartitionMath.formatSize(row.sizeBytes)
                        } else {
                            "—"
                        },
                        style = GlasmioTheme.typography.headlineLarge.copy(
                            fontFamily = FontFamily.Monospace,
                            fontFeatureSettings = "tnum",
                        ),
                        color = colors.content,
                        fontWeight = FontWeight.SemiBold,
                    )
                    Text(
                        text = stringResource(R.string.partition_size_caption),
                        style = GlasmioTheme.typography.bodySmall,
                        color = colors.secondaryContent,
                    )
                    Spacer(Modifier.height(10.dp))
                    Box(Modifier.fillMaxWidth().height(1.dp).background(colors.separator))
                    Spacer(Modifier.height(8.dp))
                    GlassReadoutRow(
                        "物理位置",
                        "${row.disk} · 分区 #${row.partitionNumber}",
                        colors,
                    )
                    if (byName) {
                        GlassReadoutRow(
                            stringResource(R.string.partition_byname_path),
                            "/dev/block/by-name/$backupAlias",
                            colors,
                        )
                    }
                    GlassReadoutRow(
                        if (byName) "分区名称" else "GPT 名称",
                        row.name,
                        colors,
                    )
                    GlassReadoutRow(
                        "by-name 别名",
                        row.aliases.joinToString().ifBlank { backupAlias },
                        colors,
                    )
                    GlassReadoutRow(
                        "分区类型",
                        meaning.typeLabel,
                        colors,
                    )
                    GlassReadoutRow(
                        "用途",
                        meaning.description,
                        colors,
                    )
                    GlassReadoutRow(
                        stringResource(R.string.partition_detail_role),
                        roleLabel,
                        colors,
                    )
                    GlassReadoutRow(
                        "精确大小",
                        if (row.sizeBytes > 0L) PartitionMath.formatPartitionSize(row.sizeBytes) else "—",
                        colors,
                    )
                    if (!byName) {
                        GlassReadoutRow(
                            stringResource(R.string.partition_detail_sectors),
                            gpt?.let { "${it.startSector} - ${it.endSector}" } ?: "—",
                            colors,
                        )
                        GlassReadoutRow(
                            stringResource(R.string.partition_detail_sector_count),
                            gpt?.let { (it.endSector - it.startSector + 1L).toString() } ?: "—",
                            colors,
                        )
                        GlassReadoutRow(
                            "起始字节偏移",
                            gpt?.let {
                                "${it.startSector * (diskReading?.sectorBytes ?: 4096L)} B"
                            } ?: "—",
                            colors,
                        )
                    }
                    GlassReadoutRow(
                        stringResource(R.string.partition_geometry_source),
                        when {
                            byName -> stringResource(R.string.partition_byname_geometry)
                            gpt != null -> stringResource(R.string.partition_gpt_root)
                            else -> stringResource(R.string.partition_gpt_fixture)
                        },
                        colors,
                    )
                }
            }
            Spacer(Modifier.height(12.dp))
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(10.dp),
            ) {
                if (isEsp) {
                    GlasmioButton(
                        onClick = { format.request(row) },
                        enabled = format.state !is PartitionFormatState.Running,
                        emphasis = GlassEmphasis.Prominent,
                        modifier = Modifier.weight(1f),
                    ) {
                        Text(formatLabel)
                    }
                } else {
                    GlasmioButton(
                        onClick = {},
                        enabled = false,
                        modifier = Modifier.weight(1f),
                    ) {
                        Text(stringResource(R.string.partition_flash_image))
                    }
                }
                GlasmioButton(
                    onClick = { backup.start(row) },
                    enabled = backup.state !is PartitionBackupState.Running,
                    emphasis = GlassEmphasis.Prominent,
                    modifier = Modifier.weight(1f),
                ) {
                    Text(backupLabel)
                }
            }
            Spacer(Modifier.height(6.dp))
            Text(
                text = detailNote,
                style = GlasmioTheme.typography.labelSmall,
                color = colors.secondaryContent,
            )
        }
    }
}

@Composable
private fun PartitionDetailScreen(partitionId: String) {
    // 批1 缓存层：详情页与列表页共享同一持久快照文件，进详情不再全量重探。
    val snapshotFile = rememberPartitionSnapshotFile()
    val reading = rememberPartitionReading(LocalShellRefreshTick.current, snapshotFile)
    val row = reading?.alignedRows?.firstOrNull { it.id == partitionId }
    val backup = rememberPartitionBackupController()
    val format = rememberPartitionFormatController()
    val role = row?.let { HomeMath.partRole(it.byName, it.name, it.typeCode) }
    val roleLabel = atlasRoleLabel(role)
    val subtitle = if (row != null) {
        val size = if (row.sizeBytes > 0L) PartitionMath.formatSize(row.sizeBytes) else "—"
        "${row.id} · $roleLabel · $size"
    } else {
        null
    }
    AtlasPage(
        title = row?.name ?: "—",
        subtitle = subtitle,
    ) {
        when {
            reading == null -> item { PartitionLoading() }
            row == null -> item { PartitionEmpty() }
            else -> item {
                PartitionDetailCard(
                    reading = reading,
                    partitionId = partitionId,
                    backup = backup,
                    format = format,
                    fillHeight = false,
                    modifier = Modifier.fillMaxWidth(),
                )
            }
        }
    }
}

private sealed interface PartitionBackupState {
    data object Idle : PartitionBackupState
    data class Running(val alias: String) : PartitionBackupState
    data class Done(val alias: String) : PartitionBackupState
    data class Failed(val alias: String) : PartitionBackupState
}

private data class PartitionBackupController(
    val state: PartitionBackupState,
    val start: (PartitionRow) -> Unit,
)

@Composable
private fun rememberPartitionBackupController(): PartitionBackupController {
    val scope = rememberCoroutineScope()
    val view = LocalView.current
    var state by remember { mutableStateOf<PartitionBackupState>(PartitionBackupState.Idle) }
    var pickerRow by remember { mutableStateOf<PartitionRow?>(null) }

    fun runBackup(partition: PartitionRow, dirPath: String, fileName: String) {
        val alias = partition.byName ?: partition.name
        state = PartitionBackupState.Running(alias)
        scope.launch {
            val result = withContext(Dispatchers.IO) {
                backupToPath(alias, "$dirPath/$fileName", partition.sizeBytes)
            }
            state = if (result is RootResult.Ok) {
                // 备份结果触觉（批 4）：成功 CONFIRM（API 30+，minSdk 31 无需守卫）、
                // 失败 LongPress。
                view.performHapticFeedback(HapticFeedbackConstants.CONFIRM)
                PartitionBackupState.Done(alias)
            } else {
                view.performHapticFeedback(HapticFeedbackConstants.LONG_PRESS)
                PartitionBackupState.Failed(alias)
            }
        }
    }

    val pickerTarget = pickerRow
    if (pickerTarget != null) {
        BackupDestinationDialog(
            row = pickerTarget,
            onDismiss = { pickerRow = null },
            onConfirm = { dirPath, fileName ->
                pickerRow = null
                runBackup(pickerTarget, dirPath, fileName)
            },
        )
    }
    return PartitionBackupController(state) { partition ->
        if (state !is PartitionBackupState.Running) {
            pickerRow = partition
        }
    }
}

/**
 * 直写备份到应用内浏览器选定路径（批 7）：dd of= 直写；失败或体积不符删除
 * 半成品（同旧 SAF 流口径）；体积从父目录列表回读，读不到则信任 dd 退出码。
 */
private fun backupToPath(alias: String, destPath: String, expectedBytes: Long): RootResult {
    val backup = RootExec.run(RootCommand.BackupByNameTo(alias, destPath))
    if (backup !is RootResult.Ok) {
        FileBrowserRepository.delete(listOf(destPath))
        return backup
    }
    val parent = FileBrowserMath.parentPath(destPath) ?: return backup
    val listing = RootExec.run(RootCommand.ListDirectory(parent))
    if (listing is RootResult.Ok) {
        val actual = FileBrowserMath.parseDirectoryListing(listing.stdout)
            .firstOrNull { it.path == destPath }?.sizeBytes ?: -1L
        if (!PartitionBackupNaming.backupSizeAccepted(actual, expectedBytes)) {
            FileBrowserRepository.delete(listOf(destPath))
            return RootResult.Failed(
                "backup size rejected: actual=$actual expected=$expectedBytes",
            )
        }
    }
    return backup
}

/**
 * 备份位置选择（批 7，用户裁定）：弹出自家文件管理器的目录浏览（内部存储为根），
 * 确认目标后后台按 `<分区名>.img` 导出（重名自动递增）。
 */
@Composable
private fun BackupDestinationDialog(
    row: PartitionRow,
    onDismiss: () -> Unit,
    onConfirm: (dirPath: String, fileName: String) -> Unit,
) {
    val colors = LocalGlassColors.current
    var path by remember { mutableStateOf(FileBrowserMath.InternalStorageRoot) }
    var entries by remember { mutableStateOf<List<FileEntry>?>(null) }
    var error by remember { mutableStateOf<String?>(null) }
    val alias = row.byName ?: row.name
    val dirs = entries?.filter { it.isDirectory }.orEmpty()
    val suggested = PartitionBackupNaming.uniqueDisplayName(
        alias,
        entries?.map { it.name }?.toSet().orEmpty(),
    )
    val atRoot = FileBrowserMath.normalizeAbsolutePath(path) ==
        FileBrowserMath.normalizeAbsolutePath(FileBrowserMath.InternalStorageRoot)

    LaunchedEffect(path) {
        val result = withContext(Dispatchers.IO) { FileBrowserRepository.listDirectory(path) }
        when (result) {
            is RootResult.Ok -> {
                entries = FileBrowserMath.parseDirectoryListing(result.stdout)
                error = null
            }
            is RootResult.Denied -> {
                entries = emptyList()
                error = result.message
            }
            is RootResult.Failed -> {
                entries = emptyList()
                error = result.message.lineSequence().firstOrNull { it.isNotBlank() }
            }
        }
    }

    // 批 9：统一上游玻璃对话框 + iOS 风格目录行（本页最后的 Material3 形态）。
    GlasmioAlertDialog(
        onDismissRequest = onDismiss,
        title = stringResource(R.string.partition_backup_pick_title),
        content = {
            Row(verticalAlignment = Alignment.CenterVertically) {
                IconButton(
                    onClick = {
                        val parent = FileBrowserMath.parentPath(
                            FileBrowserMath.normalizeAbsolutePath(path),
                        )
                        if (parent != null) path = parent
                    },
                    enabled = !atRoot,
                    modifier = Modifier.size(34.dp),
                ) {
                    Icon(
                        imageVector = Icons.Default.KeyboardArrowUp,
                        contentDescription = stringResource(R.string.files_up),
                        tint = colors.content,
                        modifier = Modifier.size(18.dp),
                    )
                }
                Text(
                    text = path,
                    style = GlasmioTheme.typography.bodySmall,
                    color = colors.secondaryContent,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f),
                )
            }
            Text(
                text = stringResource(R.string.partition_backup_will_save, suggested),
                style = GlasmioTheme.typography.bodySmall,
                color = colors.secondaryContent,
                modifier = Modifier.padding(top = 4.dp),
            )
            Spacer(Modifier.height(8.dp))
            Box(
                Modifier.fillMaxWidth().height(240.dp),
                contentAlignment = Alignment.Center,
            ) {
                when {
                    entries == null -> CircularProgressIndicator(
                        modifier = Modifier.size(20.dp),
                        strokeWidth = 2.dp,
                        color = colors.secondaryContent,
                    )
                    error != null -> Text(
                        text = error.orEmpty(),
                        style = GlasmioTheme.typography.bodySmall,
                        color = AtlasColors.Danger,
                        maxLines = 3,
                        overflow = TextOverflow.Ellipsis,
                    )
                    dirs.isEmpty() -> Text(
                        text = stringResource(R.string.files_empty_folder),
                        style = GlasmioTheme.typography.bodyMedium,
                        color = colors.secondaryContent,
                    )
                    else -> LazyColumn(Modifier.fillMaxWidth()) {
                        items(dirs) { dir ->
                            GlasmioListRow(
                                title = dir.name,
                                leading = {
                                    Icon(
                                        imageVector = Icons.Default.Folder,
                                        contentDescription = null,
                                        tint = AtlasColors.Info,
                                        modifier = Modifier.size(19.dp),
                                    )
                                },
                                onClick = { path = dir.path },
                            )
                        }
                    }
                }
            }
        },
        buttons = listOf(
            GlasmioAlertButtonSpec(
                label = stringResource(R.string.cancel),
                onClick = onDismiss,
                role = GlasmioAlertButtonRole.Cancel,
            ),
            GlasmioAlertButtonSpec(
                label = stringResource(R.string.partition_backup_save_here),
                onClick = { onConfirm(path, suggested) },
            ),
        ),
    )
}

private sealed interface PartitionFormatState {
    data object Idle : PartitionFormatState
    data class Running(val alias: String) : PartitionFormatState
    data class Done(val alias: String) : PartitionFormatState
    data class Failed(val alias: String, val message: String) : PartitionFormatState
}

private data class PartitionFormatController(
    val state: PartitionFormatState,
    val request: (PartitionRow) -> Unit,
)

/**
 * B2 ESP 格式化控制器（仅 ESP 入口调用）。流程：解包内置工具 → 整盘 GPT 备份
 * （尽力而为，格式化不改 GPT 结构故备份失败不阻断，但记入口径）→ 卸载占用 →
 * mkfs.fat -F 32 → blkid 回读。全程后台 IO；成功/失败给触觉 + 状态上按钮与注记。
 */
@Composable
private fun rememberPartitionFormatController(): PartitionFormatController {
    val scope = rememberCoroutineScope()
    val view = LocalView.current
    val context = LocalContext.current
    var state by remember { mutableStateOf<PartitionFormatState>(PartitionFormatState.Idle) }
    var pendingRow by remember { mutableStateOf<PartitionRow?>(null) }

    fun runFormat(row: PartitionRow) {
        val alias = row.byName ?: return
        val diskPath = "/dev/block/${row.disk}"
        val backupPath = "${context.filesDir}/gpt-backup.img"
        val deviceName = row.physicalTarget
        state = PartitionFormatState.Running(alias)
        scope.launch {
            val format = withContext(Dispatchers.IO) {
                runCatching {
                    val tools = NativeToolbox.ensure(context)
                    val uid = context.applicationInfo.uid
                    RootExec.run(
                        RootCommand.BackupGptTable(tools.sgdisk, diskPath, backupPath, uid),
                    )
                    RootExec.run(
                        RootCommand.FormatVolumeFat32(tools.mkfsFat, alias, deviceName),
                    )
                }.getOrElse { RootResult.Failed(it.message ?: "tool unpack failed") }
            }
            state = if (format is RootResult.Ok) {
                view.performHapticFeedback(HapticFeedbackConstants.CONFIRM)
                PartitionFormatState.Done(alias)
            } else {
                view.performHapticFeedback(HapticFeedbackConstants.LONG_PRESS)
                PartitionFormatState.Failed(
                    alias,
                    (format as? RootResult.Failed)?.message ?: "format failed",
                )
            }
        }
    }

    val row = pendingRow
    if (row != null) {
        FormatConfirmDialog(
            onDismiss = { pendingRow = null },
            onConfirm = {
                pendingRow = null
                runFormat(row)
            },
        )
    }
    return PartitionFormatController(state) { candidate ->
        if (state !is PartitionFormatState.Running) {
            pendingRow = candidate
        }
    }
}

@Composable
private fun FormatConfirmDialog(
    onDismiss: () -> Unit,
    onConfirm: () -> Unit,
) {
    GlasmioAlertDialog(
        onDismissRequest = onDismiss,
        title = stringResource(R.string.partition_format_title),
        message = stringResource(R.string.partition_format_message),
        buttons = listOf(
            GlasmioAlertButtonSpec(
                label = stringResource(R.string.cancel),
                onClick = onDismiss,
                role = GlasmioAlertButtonRole.Cancel,
            ),
            GlasmioAlertButtonSpec(
                label = stringResource(R.string.partition_format_confirm),
                onClick = onConfirm,
                role = GlasmioAlertButtonRole.Destructive,
            ),
        ),
    )
}

@Composable
private fun PartitionCompactCatalog(
    reading: PartitionReading?,
    query: String,
    onQueryChange: (String) -> Unit,
    onRefresh: () -> Unit,
    onOpenPartition: (String) -> Unit,
) {
    val filtered = if (reading != null) {
        remember(reading.groups, query) { filterGroups(reading.groups, query) }
    } else {
        null
    }
    val visibleGroups = filtered.orEmpty()
    AtlasPage(
        title = stringResource(R.string.nav_partition),
        subtitle = stringResource(R.string.partition_subtitle),
    ) {
        if (reading == null) {
            item { PartitionLoading() }
        } else {
            item {
                PartitionRailPanel(
                    reading = reading,
                    onRefresh = onRefresh,
                    modifier = Modifier.fillMaxWidth(),
                )
            }
            item {
                PartitionSearchField(
                    query = query,
                    onQueryChange = onQueryChange,
                    modifier = Modifier.fillMaxWidth().padding(top = 14.dp),
                )
            }
            if (visibleGroups.isEmpty()) {
                item {
                    PartitionNoMatches(
                        onClear = { onQueryChange("") },
                        modifier = Modifier.fillMaxWidth().height(180.dp),
                    )
                }
            } else {
                for (group in visibleGroups) {
                    item(key = "compact-group-${group.group}") {
                        Text(
                            text = HomeMath.label(group.group),
                            style = GlasmioTheme.typography.labelLarge,
                            color = LocalGlassColors.current.secondaryContent,
                            fontWeight = FontWeight.SemiBold,
                            modifier = Modifier.padding(start = 4.dp, top = 16.dp, bottom = 6.dp),
                        )
                    }
                    item(key = "compact-list-${group.group}") {
                        GlasmioGroupedList {
                            group.rows.forEachIndexed { i, row ->
                                PartitionCompactRow(
                                    row = row,
                                    showTopSeparator = i > 0,
                                    onClick = { onOpenPartition(row.id) },
                                )
                            }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun PartitionCompactRow(
    row: PartitionRow,
    showTopSeparator: Boolean,
    onClick: () -> Unit,
) {
    val colors = LocalGlassColors.current
    val role = HomeMath.partRole(row.byName, row.name, row.typeCode)
    val meaning = com.caihong.flashshell.data.PartitionCatalog.meaning(
        row.name,
        row.aliases,
        row.typeCode,
    )
    Column(
        Modifier.fillMaxWidth().clickable(onClick = onClick).padding(horizontal = 18.dp),
    ) {
        if (showTopSeparator) {
            Box(Modifier.fillMaxWidth().height(1.dp).background(colors.separator))
        }
        Row(
            modifier = Modifier.padding(vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Box(
                Modifier.size(11.dp)
                    .clip(RoundedCornerShape(3.dp))
                    .background(atlasRoleColor(role)),
            )
            Spacer(Modifier.width(12.dp))
            Column(Modifier.weight(1f)) {
                Text(
                    text = "${row.id} · ${row.name}",
                    style = GlasmioTheme.typography.bodyLarge,
                    color = colors.content,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                Text(
                    text = "${meaning.typeLabel} · ${row.typeCode}",
                    style = GlasmioTheme.typography.bodySmall,
                    color = colors.secondaryContent,
                    maxLines = 1,
                )
                Text(
                    text = meaning.description,
                    style = GlasmioTheme.typography.labelSmall,
                    color = colors.secondaryContent.copy(alpha = 0.82f),
                    maxLines = 2,
                    overflow = TextOverflow.Ellipsis,
                )
            }
            Text(
                text = if (row.sizeBytes > 0L) PartitionMath.formatSize(row.sizeBytes) else "—",
                style = GlasmioTheme.typography.bodyMedium.copy(
                    fontFamily = FontFamily.Monospace,
                    fontFeatureSettings = "tnum",
                ),
                color = colors.content,
            )
        }
    }
}

private fun filterGroups(
    groups: List<PartitionGroups.RowGroup>,
    query: String,
): List<PartitionGroups.RowGroup> {
    val needle = query.trim().lowercase()
    if (needle.isEmpty()) return groups
    return groups.mapNotNull { group ->
        val rows = group.rows.filter { row ->
            val role = HomeMath.partRole(row.byName, row.name, row.typeCode)
            val meaning = com.caihong.flashshell.data.PartitionCatalog.meaning(
                row.name,
                row.aliases,
                row.typeCode,
            )
            row.name.lowercase().contains(needle) ||
                row.byName.orEmpty().lowercase().contains(needle) ||
                row.aliases.any { it.lowercase().contains(needle) } ||
                row.disk.lowercase().contains(needle) ||
                row.typeCode.lowercase().contains(needle) ||
                meaning.typeLabel.lowercase().contains(needle) ||
                meaning.description.lowercase().contains(needle) ||
                role.name.lowercase().contains(needle)
        }
        if (rows.isEmpty()) null else group.copy(rows = rows)
    }
}

@Composable
// 加载/空态换上游 GlasmioContentUnavailableView（批 4）：loading 自带进度指示器。
private fun PartitionLoading(modifier: Modifier = Modifier) {
    GlasmioContentUnavailableView(
        configuration = GlasmioContentUnavailableConfiguration.loading(
            stringResource(R.string.partition_loading),
        ),
        modifier = modifier,
    )
}

@Composable
private fun PartitionEmpty(modifier: Modifier = Modifier) {
    GlasmioContentUnavailableView(
        configuration = GlasmioContentUnavailableConfiguration.empty(
            stringResource(R.string.partition_none_selected),
        ),
        modifier = modifier,
    )
}
