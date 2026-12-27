package com.caihong.flashshell.ui.partition

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Storage
import androidx.compose.material3.CircularProgressIndicator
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
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.HomeMath
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.data.PartitionGroups
import com.caihong.flashshell.data.PartitionMath
import com.caihong.flashshell.data.PartitionRow
import com.caihong.flashshell.ui.designsystem.StaggerItem
import com.caihong.flashshell.ui.home.DonutView
import com.caihong.flashshell.ui.home.groupColor
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.GlassColors
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.scaffold.GlasmioContentUnavailableConfiguration
import io.github.neoruaa.glasmio.scaffold.GlasmioContentUnavailableView
import io.github.neoruaa.glasmio.scaffold.GlasmioHeaderAction
import io.github.neoruaa.glasmio.scaffold.GlasmioPinnedListPage
import io.github.neoruaa.glasmio.ui.GlasmioCard
import io.github.neoruaa.glasmio.ui.GlasmioCardTitle
import io.github.neoruaa.glasmio.ui.GlasmioGroupedList

/**
 * 分区页（BC 批主体迁移：三区域——概览 pinned 页+分组列表+详情 push；数据/引擎层零动）。
 *
 * 区域 1 概览=GlasmioPinnedListPage 折叠大标题+盘摘要卡（地理条 PartitionLineView+
 * donut 复用首页自绘件+GPT 口径读数+来源标注）；区域 2 列表=类型四组分组
 * （GlasmioCardTitle+GlasmioGroupedList+自绘 PartitionListRow；行 clickable 自绘路线——
 * GlasmioListRow 0.1.7 真机 tap 无 push 响应（行 clickable semantics 导出正常但 onClick
 * 通路未达，二分诊断指向上游行点击黑盒），自绘 Box.clickable 同 ShellSidebar 已验证范式，
 * 也为 CD 批 split view 列表区复用）；区域 3 详情=nav3 detail push（key=Partition#<分区号>，
 * 壳 header leading 返回按钮+swipe back 双通道）。
 * 空态=GlasmioContentUnavailableView image=Painter 自绘向量（systemName 空置规避 SfIcon 链 R12）。
 * live 诊断 footer=partition_diag 串（通道/proc/sysfs/by-name 如实计数，不编造）。
 */
@Composable
fun PartitionScreen(entryKey: String, onNavigate: (String) -> Unit) {
    val index = PartitionGroups.partitionIndexOf(entryKey)
    if (index != null) {
        PartitionDetailScreen(index)
    } else {
        PartitionListScreen(onNavigate)
    }
}

@Composable
private fun PartitionListScreen(onNavigate: (String) -> Unit) {
    var refreshKey by remember { mutableIntStateOf(0) }
    val reading = rememberPartitionReading(refreshKey)
    val contentColor = LocalGlassColors.current.content
    GlasmioPinnedListPage(
        title = stringResource(R.string.nav_partition),
        actions = {
            GlasmioHeaderAction(
                key = "partition.refresh",
                visualKey = "arrow.clockwise",
                contentDescription = stringResource(R.string.home_refresh),
                onClick = { refreshKey++ },
            ) {
                // foundation.Image+rememberVectorPainter 自绘（HeaderAction content 自控图标；
                // visualKey 仅语义键不走 SfIcon 渲染——R12 纪律同侧栏路线）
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
            val r = reading!!
            item(key = "overview") {
                StaggerItem(0) { PartitionOverviewCard(r) }
            }
            r.groups.forEachIndexed { gi, group ->
                item(key = "group-${group.group}") {
                    StaggerItem(gi + 1) {
                        Column {
                            GlasmioCardTitle(HomeMath.label(group.group))
                            GlasmioGroupedList {
                                group.rows.forEachIndexed { i, row ->
                                    val g = HomeMath.typeGroup(row.byName, row.name, row.typeCode)
                                    PartitionListRow(
                                        row = row,
                                        group = g,
                                        showTopSeparator = i > 0,
                                        onClick = { onNavigate(PartitionGroups.detailKeyOf(row.index)) },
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

@Composable
private fun PartitionDetailScreen(index: Int) {
    val reading = rememberPartitionReading(0)
    val colors = LocalGlassColors.current
    val row = reading?.alignedRows?.firstOrNull { it.index == index }
    GlasmioPinnedListPage(
        title = row?.name ?: "—",
        subtitle = row?.byName,
    ) {
        if (reading == null) {
            item { PartitionLoading(colors.content) }
        } else if (row == null) {
            item { PartitionEmpty(colors.content) }
        } else {
            val r = reading
            val gpt = r.gptSummary?.entries?.firstOrNull { it.index == index }
            val g = HomeMath.typeGroup(row.byName, row.name, row.typeCode)
            item(key = "summary") {
                StaggerItem(0) {
                    GlasmioCard(Modifier.fillMaxWidth()) {
                        Column(Modifier.padding(16.dp)) {
                            CardTitle(stringResource(R.string.partition_overview), colors)
                            ReadoutRow(stringResource(R.string.partition_detail_index), "#${row.index}", colors)
                            ReadoutRow(stringResource(R.string.label_type_code), row.typeCode, colors)
                            ReadoutRow(stringResource(R.string.partition_detail_role), HomeMath.label(g), colors)
                            ReadoutRow(stringResource(R.string.label_size), PartitionMath.formatGiB(row.sizeBytes), colors)
                            ReadoutRow(
                                stringResource(R.string.partition_detail_fraction),
                                "${(HomeMath.fraction(row.sizeBytes, r.diskTotalBytes) * 100).toInt()}%",
                                colors,
                            )
                            ReadoutRow(stringResource(R.string.label_byname), row.byName ?: "—", colors)
                        }
                    }
                }
            }
            item(key = "gpt") {
                StaggerItem(1) {
                    GlasmioCard(Modifier.fillMaxWidth()) {
                        Column(Modifier.padding(16.dp)) {
                            CardTitle(stringResource(R.string.partition_gpt_geometry), colors)
                            ReadoutRow(
                                stringResource(R.string.partition_detail_sectors),
                                gpt?.let { "${it.startSector} – ${it.endSector}" } ?: "—",
                                colors,
                            )
                            ReadoutRow(
                                stringResource(R.string.partition_detail_sector_count),
                                gpt?.let { (it.endSector - it.startSector + 1L).toString() } ?: "—",
                                colors,
                            )
                            ReadoutRow(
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
                }
            }
            row.note?.let { note ->
                item(key = "note") {
                    StaggerItem(2) {
                        GlasmioCard(Modifier.fillMaxWidth()) {
                            Column(Modifier.padding(16.dp)) {
                                CardTitle(stringResource(R.string.label_note), colors)
                                Text(
                                    text = note,
                                    style = GlasmioTheme.typography.bodyLarge,
                                    color = colors.content,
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
private fun PartitionOverviewCard(r: PartitionReading) {
    val colors = LocalGlassColors.current
    GlasmioCard(Modifier.fillMaxWidth()) {
        Column(Modifier.padding(16.dp)) {
            CardTitle(stringResource(R.string.partition_overview), colors)
            PartitionLineView(
                r.segments,
                Modifier.fillMaxWidth().padding(vertical = 10.dp),
            )
            DonutView(
                segments = HomeMath.donutSegments(r.alignedRows),
                modifier = Modifier.fillMaxWidth().padding(vertical = 8.dp),
                ringDiameter = 168.dp,
            ) { selected ->
                PartitionDonutCenter(selected, r, colors)
            }
            ReadoutRow(stringResource(R.string.label_disk_total), PartitionMath.formatGiB(r.diskTotalBytes), colors)
            ReadoutRow(
                stringResource(R.string.label_gpt_allocated),
                "${PartitionMath.formatGiB(r.allocatedBytes)} / ${PartitionMath.formatGiB(r.diskTotalBytes)}",
                colors,
            )
            ReadoutRow(stringResource(R.string.label_gpt_free), PartitionMath.formatGiB(r.tailFreeBytes), colors)
            ReadoutRow(stringResource(R.string.label_partition_count), r.alignedRows.size.toString(), colors)
            ReadoutRow(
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

/**
 * 分区列表行（BC 批：自绘 clickable 行）。
 *
 * 背景=GlasmioListRow 0.1.7 真机实证 tap 无 onClick 响应（行 clickable semantics 正常导出，
 * 事件未达回调——上游行点击通路黑盒，二分诊断指向该层）；自绘 Box.clickable 路线同
 * ShellSidebar 已验证范式。形态对齐 GlasmioListRow（leading 色块+双文本列+等宽 detail+
 * 顶分隔线 20dp inset），组背景由 GlasmioGroupedList 容器承载。
 */
@Composable
private fun PartitionListRow(
    row: PartitionRow,
    group: HomeMath.PartitionTypeGroup,
    showTopSeparator: Boolean,
    onClick: () -> Unit,
) {
    val colors = LocalGlassColors.current
    Column(
        Modifier.fillMaxWidth()
            .clickable(onClick = onClick)
            .padding(horizontal = 20.dp),
    ) {
        if (showTopSeparator) {
            Box(
                Modifier.fillMaxWidth()
                    .height(1.dp)
                    .background(colors.separator),
            )
        }
        Row(
            Modifier.padding(vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            TypeSwatch(groupColor(group))
            Spacer(Modifier.width(12.dp))
            Column(Modifier.weight(1f)) {
                Text(
                    text = row.name,
                    style = GlasmioTheme.typography.bodyLarge,
                    color = colors.content,
                )
                Text(
                    text = row.note ?: HomeMath.label(group),
                    style = GlasmioTheme.typography.bodySmall,
                    color = colors.secondaryContent,
                )
            }
            Text(
                text = PartitionMath.formatGiB(row.sizeBytes),
                style = GlasmioTheme.typography.bodyLarge.copy(fontFamily = FontFamily.Monospace),
                color = colors.secondaryContent,
            )
        }
    }
}

/** 类型色块（leading 自绘；systemName=SfIcon 链 R12 规避路线）。 */
@Composable
private fun TypeSwatch(color: Color) {
    Box(Modifier.size(10.dp).clip(RoundedCornerShape(3.dp)).background(color))
}

@Composable
private fun CardTitle(text: String, colors: GlassColors) {
    Text(
        text = text,
        style = GlasmioTheme.typography.labelLarge,
        color = colors.secondaryContent,
        modifier = Modifier.padding(bottom = 8.dp),
    )
}

@Composable
private fun ReadoutRow(title: String, value: String, colors: GlassColors) {
    Row(
        Modifier.fillMaxWidth().padding(vertical = 5.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(title, style = GlasmioTheme.typography.bodyLarge, color = colors.secondaryContent)
        Spacer(Modifier.weight(1f))
        Text(
            text = value,
            style = GlasmioTheme.typography.bodyLarge,
            color = colors.content,
            fontFamily = FontFamily.Monospace,
            textAlign = TextAlign.End,
        )
    }
}
