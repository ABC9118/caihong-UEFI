package com.caihong.flashshell.ui.disk

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.caihong.flashshell.data.DiskGap
import com.caihong.flashshell.data.DiskPartition
import com.caihong.flashshell.data.DiskTopology
import com.caihong.flashshell.data.DiskTopologyBuilder
import com.caihong.flashshell.data.FileBrowserRepository
import com.caihong.flashshell.data.MountableVolume
import com.caihong.flashshell.data.PartitionOp
import com.caihong.flashshell.data.PartitionPlan
import com.caihong.flashshell.engine.DiskPartitionEngine
import com.caihong.flashshell.engine.NativeToolbox
import com.caihong.flashshell.ui.designsystem.AtlasColors
import com.caihong.flashshell.ui.designsystem.AtlasPageHeader
import com.caihong.flashshell.ui.designsystem.LocalShellTopContentPadding
import com.caihong.flashshell.ui.files.DualPaneVolumeBrowser
import com.caihong.flashshell.ui.files.VolumeSessionStore
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.scaffold.GlasmioPageBody
import io.github.neoruaa.glasmio.ui.GlasmioButton
import io.github.neoruaa.glasmio.ui.GlasmioCard
import io.github.neoruaa.glasmio.ui.GlasmioCardTitle
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

private enum class DiskTab(val label: String) { Params("分区参数"), Files("浏览文件") }

private sealed interface DiskDialog {
    data object NewPartition : DiskDialog
    data class Delete(val p: DiskPartition) : DiskDialog
    data class Rename(val p: DiskPartition) : DiskDialog
    data class ChangeType(val p: DiskPartition) : DiskDialog
}

private val TYPE_CHOICES = listOf(
    "0700" to "Basic data",
    "EF00" to "ESP",
    "0C01" to "MSR",
    "8300" to "Linux",
    "8200" to "Swap",
    "2700" to "WinRE",
)

@Composable
fun DiskManagerScreen() {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val topPadding = LocalShellTopContentPadding.current
    val tools = remember { NativeToolbox.ensure(context) }

    var topology by remember { mutableStateOf<DiskTopology?>(null) }
    var volumes by remember { mutableStateOf<List<MountableVolume>?>(null) }
    var loading by remember { mutableStateOf(true) }
    var loadError by remember { mutableStateOf<String?>(null) }
    var selectedIndex by remember { mutableStateOf<Int?>(null) }
    var tab by remember { mutableStateOf(DiskTab.Params) }
    var queue by remember { mutableStateOf<List<PartitionOp>>(emptyList()) }
    var busy by remember { mutableStateOf(false) }
    var notice by remember { mutableStateOf<String?>(null) }
    var dialog by remember { mutableStateOf<DiskDialog?>(null) }

    fun reload() {
        scope.launch {
            loading = true
            val result = withContext(Dispatchers.IO) { DiskPartitionEngine.loadTopology(tools) }
            result.onSuccess { t ->
                topology = t
                volumes = FileBrowserRepository.volumesFromTopology(t)
                loadError = null
                if (selectedIndex == null || t.partitionAt(selectedIndex!!) == null) {
                    selectedIndex = t.partitions.firstOrNull { it.name.equals("windows", ignoreCase = true) }?.index
                        ?: t.partitions.lastOrNull()?.index
                }
            }.onFailure { loadError = it.message ?: "读取磁盘失败" }
            loading = false
        }
    }

    fun applyQueue() {
        val t = topology ?: return
        if (queue.isEmpty() || busy) return
        scope.launch {
            busy = true
            dialog = null
            val outcome = withContext(Dispatchers.IO) {
                VolumeSessionStore.unmountAll()
                DiskPartitionEngine.apply(tools, t, queue)
            }
            busy = false
            notice = when (outcome) {
                is DiskPartitionEngine.ApplyOutcome.Done ->
                    "已应用 ${queue.size} 项操作（GPT 备份：${outcome.backupPath}）"
                is DiskPartitionEngine.ApplyOutcome.Failed ->
                    "失败：${outcome.message}" + if (outcome.rolledBack) "（GPT 已回滚）" else "（未改动）"
            }
            if (outcome is DiskPartitionEngine.ApplyOutcome.Done) queue = emptyList()
            reload()
        }
    }

    LaunchedEffect(Unit) { reload() }

    GlasmioPageBody(
        contentPadding = PaddingValues(start = 18.dp, top = topPadding, end = 18.dp),
        backgroundColor = Color.Transparent,
    ) { padding ->
        Column(Modifier.fillMaxSize().padding(padding)) {
            AtlasPageHeader(
                title = "磁盘管理",
                subtitle = "整盘分区拓扑 · 队列式操作 · 文件浏览",
            )
            notice?.let {
                Text(
                    it,
                    style = GlasmioTheme.typography.bodySmall,
                    color = LocalGlassColors.current.secondaryContent,
                    modifier = Modifier.padding(bottom = 6.dp),
                )
            }
            val t = topology
            when {
                t == null && loading -> Text("正在读取磁盘…", style = GlasmioTheme.typography.bodyMedium)
                t == null -> {
                    Text(loadError ?: "读取磁盘失败", style = GlasmioTheme.typography.bodyMedium)
                    Spacer(Modifier.height(8.dp))
                    GlasmioButton(onClick = ::reload) { Text("重试") }
                }
                else -> {
                    DiskMapTopology(t, selectedIndex) { selectedIndex = it }
                    Spacer(Modifier.height(6.dp))
                    Text(
                        "${t.diskPath} · ${sizeText(t.totalBytes)} · ${t.sectorBytes / 1024}KiB 扇区 · " +
                            "${t.partitions.size} 个分区 · ${t.gaps.size} 段未分配",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    Spacer(Modifier.height(8.dp))
                    TabRow(tab) { tab = it }
                    Spacer(Modifier.height(6.dp))
                    when (tab) {
                        DiskTab.Params -> Column(Modifier.weight(1f).verticalScroll(rememberScrollState())) {
                            dialog?.let { d ->
                                DialogPanel(
                                    dialog = d,
                                    topology = t,
                                    onCancel = { dialog = null },
                                    onOp = { op ->
                                        queue = queue + op
                                        dialog = null
                                    },
                                )
                                Spacer(Modifier.height(8.dp))
                            }
                            ActionBar(
                                topology = t,
                                selected = selectedIndex?.let { t.partitionAt(it) },
                                busy = busy,
                                queueSize = queue.size,
                                onNew = { dialog = DiskDialog.NewPartition },
                                onDelete = { selectedIndex?.let { t.partitionAt(it) }?.let { dialog = DiskDialog.Delete(it) } },
                                onRename = { selectedIndex?.let { t.partitionAt(it) }?.let { dialog = DiskDialog.Rename(it) } },
                                onChangeType = { selectedIndex?.let { t.partitionAt(it) }?.let { dialog = DiskDialog.ChangeType(it) } },
                                onApply = ::applyQueue,
                                onDiscard = { queue = emptyList() },
                            )
                            Spacer(Modifier.height(10.dp))
                            PartitionTable(t, selectedIndex) { selectedIndex = it }
                            Spacer(Modifier.height(10.dp))
                            selectedIndex?.let { t.partitionAt(it) }?.let { p ->
                                PartitionDetail(t, p)
                            }
                            if (queue.isNotEmpty()) {
                                Spacer(Modifier.height(10.dp))
                                QueueList(queue) { idx -> queue = queue.filterIndexed { i, _ -> i != idx } }
                            }
                            Spacer(Modifier.height(24.dp))
                        }
                        DiskTab.Files -> Box(Modifier.weight(1f)) {
                            DualPaneVolumeBrowser(volumes, Modifier.fillMaxSize())
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun DiskMapTopology(t: DiskTopology, selected: Int?, onSelect: (Int) -> Unit) {
    val colors = LocalGlassColors.current
    Row(
        Modifier.fillMaxWidth().height(56.dp).clip(RoundedCornerShape(12.dp)),
        horizontalArrangement = Arrangement.spacedBy(1.dp),
    ) {
        val segments: List<Pair<Long, DiskPartition?>> = buildList {
            val pieces = (t.partitions.map { it.startLba to it } + t.gaps.map { it.startLba to null })
                .sortedBy { it.first }
            pieces.forEachIndexed { i, (start, p) ->
                val end = p?.endLba ?: t.gaps.first { it.startLba == start }.endLba
                add((end - start + 1).coerceAtLeast(1L) to p)
            }
        }
        segments.forEach { (len, p) ->
            val color = when {
                p == null -> Color.Gray.copy(alpha = 0.18f)
                p.locked -> Color.Gray.copy(alpha = 0.45f)
                p.typeCode == "EF00" -> AtlasColors.Esp
                p.fs == com.caihong.flashshell.data.FsKind.Ntfs -> AtlasColors.Windows
                p.fs == com.caihong.flashshell.data.FsKind.Ext4 -> AtlasColors.Linux
                else -> AtlasColors.Other
            }
            Box(
                Modifier
                    .weight(len.toFloat().coerceAtLeast(1f))
                    .fillMaxHeight()
                    .background(if (p != null && p.index == selected) color else color.copy(alpha = 0.8f))
                    .then(if (p != null) Modifier.clickable { onSelect(p.index) } else Modifier),
                contentAlignment = Alignment.Center,
            ) {
                if (p != null) {
                    Text(
                        p.name.ifBlank { "#${p.index}" },
                        color = Color.White,
                        fontSize = 9.sp,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                } else {
                    Text("未分配", color = colors.secondaryContent, fontSize = 9.sp, maxLines = 1)
                }
            }
        }
    }
}

@Composable
private fun TabRow(tab: DiskTab, onChange: (DiskTab) -> Unit) {
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        DiskTab.entries.forEach { t ->
            val active = t == tab
            GlasmioButton(onClick = { onChange(t) }, enabled = !active) { Text(t.label) }
        }
    }
}

@Composable
private fun ActionBar(
    topology: DiskTopology,
    selected: DiskPartition?,
    busy: Boolean,
    queueSize: Int,
    onNew: () -> Unit,
    onDelete: () -> Unit,
    onRename: () -> Unit,
    onChangeType: () -> Unit,
    onApply: () -> Unit,
    onDiscard: () -> Unit,
) {
    Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        GlasmioButton(onClick = onNew, enabled = !busy && topology.writableGaps().isNotEmpty()) { Text("新建分区") }
        GlasmioButton(onClick = onDelete, enabled = !busy && selected != null && !selected.locked) { Text("删除") }
        GlasmioButton(onClick = onRename, enabled = !busy && selected != null && !selected.locked) { Text("重命名") }
        GlasmioButton(onClick = onChangeType, enabled = !busy && selected != null && !selected.locked) { Text("改类型") }
        GlasmioButton(onClick = onApply, enabled = !busy && queueSize > 0) {
            Text(if (queueSize > 0) "应用 ($queueSize)" else "应用")
        }
        GlasmioButton(onClick = onDiscard, enabled = !busy && queueSize > 0) { Text("放弃") }
    }
}

@Composable
private fun PartitionTable(t: DiskTopology, selected: Int?, onSelect: (Int) -> Unit) {
    val colors = LocalGlassColors.current
    GlasmioCard {
        GlasmioCardTitle(title = "分区表")
        Column(Modifier.padding(start = 14.dp, end = 14.dp, top = 40.dp, bottom = 14.dp)) {
            Row(Modifier.fillMaxWidth().padding(bottom = 4.dp)) {
                Text("#", Modifier.width(28.dp), style = GlasmioTheme.typography.bodySmall, color = colors.secondaryContent)
                Text("名称", Modifier.weight(1.5f), style = GlasmioTheme.typography.bodySmall, color = colors.secondaryContent)
                Text("类型", Modifier.weight(1.4f), style = GlasmioTheme.typography.bodySmall, color = colors.secondaryContent)
                Text("文件系统", Modifier.weight(0.9f), style = GlasmioTheme.typography.bodySmall, color = colors.secondaryContent)
                Text("大小", Modifier.weight(0.9f), style = GlasmioTheme.typography.bodySmall, color = colors.secondaryContent)
            }
            t.partitions.forEach { p ->
                val active = p.index == selected
                Row(
                    Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(8.dp))
                        .background(if (active) colors.secondaryContent.copy(alpha = 0.18f) else Color.Transparent)
                        .clickable { onSelect(p.index) }
                        .padding(vertical = 5.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Text("${p.index}", Modifier.width(28.dp), style = GlasmioTheme.typography.bodySmall)
                    Text(
                        (if (p.locked) "🔒 " else "") + DiskTopologyBuilder.displayName(p),
                        Modifier.weight(1.5f),
                        style = GlasmioTheme.typography.bodySmall,
                        fontWeight = if (active) FontWeight.SemiBold else FontWeight.Normal,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    Text(
                        DiskTopologyBuilder.typeLabel(p.typeCode),
                        Modifier.weight(1.4f),
                        style = GlasmioTheme.typography.bodySmall,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    Text(p.fs.label, Modifier.weight(0.9f), style = GlasmioTheme.typography.bodySmall)
                    Text(sizeText(t.bytesOf(p)), Modifier.weight(0.9f), style = GlasmioTheme.typography.bodySmall)
                }
            }
            t.gaps.forEach { g ->
                Row(Modifier.fillMaxWidth().padding(vertical = 3.dp)) {
                    Text("—", Modifier.width(28.dp), style = GlasmioTheme.typography.bodySmall, color = colors.secondaryContent)
                    Text(
                        "未分配 · ${sizeText(t.bytesOf(g))} · LBA ${g.startLba}–${g.endLba}" +
                            if (g.startLba <= t.lockedThroughLba) "（锁定区）" else "（可写）",
                        style = GlasmioTheme.typography.bodySmall,
                        color = colors.secondaryContent,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
            }
        }
    }
}

@Composable
private fun PartitionDetail(t: DiskTopology, p: DiskPartition) {
    GlasmioCard {
        GlasmioCardTitle(title = "分区 ${p.index} · ${DiskTopologyBuilder.displayName(p)}")
        Column(Modifier.padding(start = 14.dp, end = 14.dp, top = 40.dp, bottom = 14.dp)) {
            DetailLine("设备路径", "/dev/block/sda${p.index} · /dev/block/by-name/${p.name.ifBlank { "（无）" }}")
            DetailLine("类型", "${p.typeCode} · ${DiskTopologyBuilder.typeLabel(p.typeCode)}")
            DetailLine("文件系统", p.fs.label)
            DetailLine("起始 LBA", "${p.startLba}（${p.startLba * t.sectorBytes / 1024 / 1024} MiB 偏移）")
            DetailLine("结束 LBA", "${p.endLba}")
            DetailLine("容量", sizeText(t.bytesOf(p)))
            DetailLine("扇区大小", "${t.sectorBytes} B")
            DetailLine("状态", if (p.locked) "系统分区 · 只读（应用不修改 userdata 及之前的分区）" else "可写区（userdata 之后）")
        }
    }
}

@Composable
private fun DetailLine(label: String, value: String) {
    Row(Modifier.fillMaxWidth().padding(vertical = 2.dp)) {
        Text(label, Modifier.width(84.dp), style = GlasmioTheme.typography.bodySmall, color = LocalGlassColors.current.secondaryContent)
        Text(value, Modifier.weight(1f), style = GlasmioTheme.typography.bodySmall)
    }
}

@Composable
private fun QueueList(queue: List<PartitionOp>, onRemove: (Int) -> Unit) {
    GlasmioCard {
        GlasmioCardTitle(title = "待执行操作（${queue.size}）")
        Column(Modifier.padding(start = 14.dp, end = 14.dp, top = 40.dp, bottom = 14.dp)) {
            queue.forEachIndexed { i, op ->
                Row(Modifier.fillMaxWidth().padding(vertical = 3.dp), verticalAlignment = Alignment.CenterVertically) {
                    Text(op.label, Modifier.weight(1f), style = GlasmioTheme.typography.bodySmall)
                    GlasmioButton(onClick = { onRemove(i) }) { Text("移除") }
                }
            }
        }
    }
}

@Composable
private fun DialogPanel(
    dialog: DiskDialog,
    topology: DiskTopology,
    onCancel: () -> Unit,
    onOp: (PartitionOp) -> Unit,
) {
    when (dialog) {
        DiskDialog.NewPartition -> NewPartitionPanel(topology, onCancel, onOp)
        is DiskDialog.Delete -> ConfirmPanel(
            title = "删除分区 ${dialog.p.index}（${DiskTopologyBuilder.displayName(dialog.p)}）？",
            body = "该分区上的数据将不可访问。删除会在「应用」时执行，应用前自动备份 GPT。",
            confirmLabel = "加入删除队列",
            onCancel = onCancel,
            onConfirm = { onOp(PartitionOp.Delete(dialog.p.index, dialog.p.name)) },
        )
        is DiskDialog.Rename -> TextInputPanel(
            title = "重命名分区 ${dialog.p.index}",
            initial = dialog.p.name,
            label = "新分区名（字母/数字/_.-，最多 36）",
            confirmLabel = "加入重命名队列",
            onCancel = onCancel,
            onConfirm = { newName ->
                onOp(PartitionOp.Rename(dialog.p.index, dialog.p.name, newName.trim()))
            },
        )
        is DiskDialog.ChangeType -> TypeChoicePanel(
            title = "修改分区 ${dialog.p.index} 的类型",
            current = dialog.p.typeCode,
            onCancel = onCancel,
            onConfirm = { code -> onOp(PartitionOp.ChangeType(dialog.p.index, dialog.p.typeCode, code)) },
        )
    }
}

@Composable
private fun ConfirmPanel(
    title: String,
    body: String,
    confirmLabel: String,
    onCancel: () -> Unit,
    onConfirm: () -> Unit,
) {
    GlasmioCard {
        GlasmioCardTitle(title = title)
        Column(Modifier.padding(start = 14.dp, end = 14.dp, top = 40.dp, bottom = 14.dp)) {
            Text(body, style = GlasmioTheme.typography.bodySmall)
            Spacer(Modifier.height(10.dp))
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                GlasmioButton(onClick = onConfirm) { Text(confirmLabel) }
                GlasmioButton(onClick = onCancel) { Text("取消") }
            }
        }
    }
}

@Composable
private fun TextInputPanel(
    title: String,
    initial: String,
    label: String,
    confirmLabel: String,
    onCancel: () -> Unit,
    onConfirm: (String) -> Unit,
) {
    var text by remember { mutableStateOf(initial) }
    GlasmioCard {
        GlasmioCardTitle(title = title)
        Column(Modifier.padding(start = 14.dp, end = 14.dp, top = 40.dp, bottom = 14.dp)) {
            OutlinedTextField(
                value = text,
                onValueChange = { text = it },
                label = { Text(label) },
                singleLine = true,
                modifier = Modifier.fillMaxWidth(),
            )
            Spacer(Modifier.height(10.dp))
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                GlasmioButton(onClick = { onConfirm(text) }, enabled = text.isNotBlank()) { Text(confirmLabel) }
                GlasmioButton(onClick = onCancel) { Text("取消") }
            }
        }
    }
}

@Composable
private fun TypeChoicePanel(
    title: String,
    current: String,
    onCancel: () -> Unit,
    onConfirm: (String) -> Unit,
) {
    var code by remember { mutableStateOf(current) }
    GlasmioCard {
        GlasmioCardTitle(title = title)
        Column(Modifier.padding(start = 14.dp, end = 14.dp, top = 40.dp, bottom = 14.dp)) {
            Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                TYPE_CHOICES.forEach { (c, label) ->
                    GlasmioButton(onClick = { code = c }) { Text(if (code == c) "• $label" else label) }
                }
            }
            Spacer(Modifier.height(10.dp))
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                GlasmioButton(onClick = { onConfirm(code) }, enabled = code != current) { Text("加入改类型队列") }
                GlasmioButton(onClick = onCancel) { Text("取消") }
            }
        }
    }
}

@Composable
private fun NewPartitionPanel(
    topology: DiskTopology,
    onCancel: () -> Unit,
    onCreate: (PartitionOp.Create) -> Unit,
) {
    val gaps = topology.writableGaps()
    if (gaps.isEmpty()) return
    var gapIdx by remember { mutableStateOf(0) }
    val gap: DiskGap = gaps[gapIdx.coerceIn(gaps.indices)]
    val maxGib = topology.bytesOf(gap) / (1024.0 * 1024.0 * 1024.0)
    var sizeText by remember(gapIdx) { mutableStateOf("%.1f".format(maxGib)) }
    var name by remember { mutableStateOf("part") }
    var typeCode by remember { mutableStateOf("0700") }
    val number = topology.nextFreeIndex()

    GlasmioCard {
        GlasmioCardTitle(title = "新建分区（未分配 ${sizeText(topology.bytesOf(gap))}）")
        Column(Modifier.padding(start = 14.dp, end = 14.dp, top = 40.dp, bottom = 14.dp)) {
            if (gaps.size > 1) {
                GlasmioButton(onClick = { gapIdx = (gapIdx + 1) % gaps.size }) { Text("换一段未分配空间") }
                Spacer(Modifier.height(6.dp))
            }
            Text("大小（GiB，最大 %.1f）".format(maxGib), style = GlasmioTheme.typography.bodySmall)
            OutlinedTextField(
                value = sizeText,
                onValueChange = { sizeText = it },
                singleLine = true,
                modifier = Modifier.fillMaxWidth(),
            )
            Spacer(Modifier.height(6.dp))
            Text("类型", style = GlasmioTheme.typography.bodySmall, color = LocalGlassColors.current.secondaryContent)
            Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                TYPE_CHOICES.forEach { (c, label) ->
                    GlasmioButton(onClick = { typeCode = c }) { Text(if (typeCode == c) "• $label" else label) }
                }
            }
            Spacer(Modifier.height(6.dp))
            OutlinedTextField(
                value = name,
                onValueChange = { name = it },
                label = { Text("分区名（GPT name）") },
                singleLine = true,
                modifier = Modifier.fillMaxWidth(),
            )
            Spacer(Modifier.height(10.dp))
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                GlasmioButton(
                    enabled = number != null && name.isNotBlank(),
                    onClick = {
                        val gib = sizeText.trim().toDoubleOrNull() ?: return@GlasmioButton
                        val start = DiskTopologyBuilder.alignUp(gap.startLba)
                        val want = (gib * 1024 * 1024 * 1024 / topology.sectorBytes).toLong()
                        val end = (start + want - 1).coerceAtMost(gap.endLba)
                        if (number != null && end >= start) {
                            onCreate(PartitionOp.Create(number, start, end, typeCode, name.trim()))
                        }
                    },
                ) { Text("加入新建队列") }
                GlasmioButton(onClick = onCancel) { Text("取消") }
            }
        }
    }
}

private fun sizeText(bytes: Long): String = when {
    bytes >= 1L shl 30 -> "%.1f GiB".format(bytes / 1073741824.0)
    bytes >= 1L shl 20 -> "%.0f MiB".format(bytes / 1048576.0)
    bytes >= 1L shl 10 -> "${bytes / 1024} KiB"
    else -> "$bytes B"
}
