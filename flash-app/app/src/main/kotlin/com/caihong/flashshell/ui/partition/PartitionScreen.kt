package com.caihong.flashshell.ui.partition

import android.content.Context
import android.net.Uri
import android.provider.DocumentsContract
import android.provider.OpenableColumns
import android.view.HapticFeedbackConstants
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInVertically
import androidx.compose.animation.slideOutVertically
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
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
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Search
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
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
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.vector.rememberVectorPainter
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
import com.caihong.flashshell.data.HomeBandMath
import com.caihong.flashshell.data.HomeMath
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.data.PartRole
import com.caihong.flashshell.data.PartitionBackupNaming
import com.caihong.flashshell.data.PartitionFixture
import com.caihong.flashshell.data.PartitionGroups
import com.caihong.flashshell.data.PartitionMath
import com.caihong.flashshell.data.PartitionRow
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
import com.caihong.flashshell.ui.designsystem.rememberReducedMotion
import com.caihong.flashshell.ui.shell.GlassReadoutRow
import io.github.neoruaa.glasmio.core.GlassColors
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.glass.GlassEmphasis
import io.github.neoruaa.glasmio.scaffold.GlasmioContentUnavailableConfiguration
import io.github.neoruaa.glasmio.scaffold.GlasmioContentUnavailableView
import io.github.neoruaa.glasmio.ui.GlasmioButton
import io.github.neoruaa.glasmio.ui.GlasmioCard
import io.github.neoruaa.glasmio.ui.GlasmioGroupedList
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlin.math.max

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
    var refreshKey by remember { mutableIntStateOf(0) }
    val reading = rememberPartitionReading(refreshKey)
    val colors = LocalGlassColors.current
    val wide = LocalConfiguration.current.screenWidthDp >= 900
    var selectedId by rememberSaveable { mutableStateOf("") }
    var query by rememberSaveable { mutableStateOf("") }
    val backup = rememberPartitionBackupController()
    val view = LocalView.current
    val effectiveSelectedId = selectedId.takeIf { id ->
        reading?.alignedRows?.any { it.id == id } == true
    } ?: reading?.alignedRows?.firstOrNull()?.id.orEmpty()

    if (wide) {
        AtlasPage(
            title = stringResource(R.string.nav_partition),
            subtitle = stringResource(R.string.partition_subtitle),
            actions = {
                IconButton(onClick = { refreshKey++ }) {
                    Image(
                        rememberVectorPainter(Icons.Default.Refresh),
                        contentDescription = stringResource(R.string.home_refresh),
                        colorFilter = ColorFilter.tint(colors.content),
                        modifier = Modifier.size(20.dp),
                    )
                }
            },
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
                        onRefresh = { refreshKey++ },
                        backup = backup,
                    )
                }
            }
        }
    } else {
        PartitionCompactCatalog(
            reading = reading,
            query = query,
            onQueryChange = { query = it },
            onRefresh = { refreshKey++ },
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
                // 右卡的操作按钮在 18dp 内容边距之上结束；左卡同步留出同高边距，底边齐平。
                modifier = Modifier.weight(0.48f).fillMaxHeight().padding(bottom = 18.dp),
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
                GlasmioButton(
                    onClick = {},
                    enabled = false,
                    modifier = Modifier.weight(1f),
                ) {
                    Text(stringResource(R.string.partition_flash_image))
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
                text = stringResource(R.string.partition_flash_disabled_reason),
                style = GlasmioTheme.typography.labelSmall,
                color = colors.secondaryContent,
            )
        }
    }
}

@Composable
private fun PartitionDetailScreen(partitionId: String) {
    val reading = rememberPartitionReading(0)
    val row = reading?.alignedRows?.firstOrNull { it.id == partitionId }
    val backup = rememberPartitionBackupController()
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

private data class PendingBackup(val alias: String, val expectedBytes: Long)

@Composable
private fun rememberPartitionBackupController(): PartitionBackupController {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val view = LocalView.current
    var state by remember { mutableStateOf<PartitionBackupState>(PartitionBackupState.Idle) }
    var pending by remember { mutableStateOf<PendingBackup?>(null) }
    val picker = rememberLauncherForActivityResult(
        ActivityResultContracts.CreateDocument(PartitionBackupNaming.MIME),
    ) { uri ->
        val target = pending
        pending = null
        if (uri == null || target == null) {
            state = PartitionBackupState.Idle
        } else {
            state = PartitionBackupState.Running(target.alias)
            scope.launch {
                val result = withContext(Dispatchers.IO) {
                    backupToUserDestination(context, uri, target)
                }
                state = if (result is RootResult.Ok) {
                    // 备份结果触觉（批 4）：成功 CONFIRM（API 30+，minSdk 31 无需守卫）、
                    // 失败 LongPress。
                    view.performHapticFeedback(HapticFeedbackConstants.CONFIRM)
                    PartitionBackupState.Done(target.alias)
                } else {
                    view.performHapticFeedback(HapticFeedbackConstants.LONG_PRESS)
                    PartitionBackupState.Failed(target.alias)
                }
            }
        }
    }
    return PartitionBackupController(state) { row ->
        if (state !is PartitionBackupState.Running) {
            val target = PendingBackup(row.byName ?: row.name, row.sizeBytes)
            pending = target
            picker.launch(PartitionBackupNaming.suggestedName(target.alias))
        }
    }
}

private fun queryDisplayName(context: Context, uri: Uri): String? = runCatching {
    context.contentResolver.query(
        uri,
        arrayOf(OpenableColumns.DISPLAY_NAME),
        null,
        null,
        null,
    )?.use { cursor ->
        if (!cursor.moveToFirst()) return@use null
        val column = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
        if (column >= 0) cursor.getString(column) else null
    }
}.getOrNull()

/** 供应商上报的目标文件大小；-1 表示该供应商不提供 SIZE 列。 */
private fun queryContentSize(context: Context, uri: Uri): Long = runCatching {
    context.contentResolver.query(
        uri,
        arrayOf(OpenableColumns.SIZE),
        null,
        null,
        null,
    )?.use { cursor ->
        val column = cursor.getColumnIndex(OpenableColumns.SIZE)
        if (!cursor.moveToFirst() || column < 0 || cursor.isNull(column)) -1L
        else cursor.getLong(column)
    } ?: -1L
}.getOrDefault(-1L)

/**
 * SAF 路径选择后的备份流程：dd 之前先把扩展名强制成 `.img`（供应商自动改名时
 * 用 renameDocument 改回，修不了就立刻失败，不浪费整盘传输），再 raw dd 写入
 * 用户选定位置，最后校验大小；任何失败都删除半成品，不留下错误后缀或空文件。
 */
private fun backupToUserDestination(
    context: Context,
    uri: Uri,
    target: PendingBackup,
): RootResult {
    val resolver = context.contentResolver
    val desired = PartitionBackupNaming.suggestedName(target.alias)
    if (!PartitionBackupNaming.hasImgSuffix(queryDisplayName(context, uri).orEmpty())) {
        runCatching { DocumentsContract.renameDocument(resolver, uri, desired) }
    }
    val fixedName = queryDisplayName(context, uri).orEmpty()
    if (!PartitionBackupNaming.hasImgSuffix(fixedName)) {
        runCatching { resolver.delete(uri, null, null) }
        return RootResult.Failed("destination is not *.img: $fixedName")
    }
    val backup = backupPartition(context, uri, target.alias)
    if (backup !is RootResult.Ok) {
        runCatching { resolver.delete(uri, null, null) }
        return backup
    }
    val size = queryContentSize(context, uri)
    if (!PartitionBackupNaming.backupSizeAccepted(size, target.expectedBytes)) {
        runCatching { resolver.delete(uri, null, null) }
        return RootResult.Failed(
            "backup size rejected: actual=$size expected=${target.expectedBytes}",
        )
    }
    return backup
}

private fun backupPartition(context: Context, uri: Uri, alias: String): RootResult {
    val output = runCatching { context.contentResolver.openOutputStream(uri, "w") }
        .getOrNull()
        ?: return RootResult.Failed("cannot open backup destination")
    return runCatching {
        output.use { RootExec.backup(RootCommand.BackupByName(alias), it) }
    }.getOrElse { RootResult.Failed(it.message ?: "backup failed") }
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
        actions = {
            IconButton(onClick = onRefresh) {
                Icon(
                    Icons.Default.Refresh,
                    contentDescription = stringResource(R.string.home_refresh),
                    tint = LocalGlassColors.current.content,
                    modifier = Modifier.size(20.dp),
                )
            }
        },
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
