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
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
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
import androidx.compose.ui.platform.LocalConfiguration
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
import com.caihong.flashshell.data.FsKind
import com.caihong.flashshell.data.MountableVolume
import com.caihong.flashshell.data.PartitionOp
import com.caihong.flashshell.engine.DiskPartitionEngine
import com.caihong.flashshell.engine.NativeToolbox
import com.caihong.flashshell.ui.designsystem.AtlasColors
import com.caihong.flashshell.ui.designsystem.LocalShellTopContentPadding
import com.caihong.flashshell.ui.files.VolumeSessionStore
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.scaffold.GlasmioPageBody
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

private enum class DiskTab(val label: String) { Params("分区参数"), Files("浏览文件") }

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
    val colors = LocalGlassColors.current
    val wide = LocalConfiguration.current.screenWidthDp >= 900

    var topology by remember { mutableStateOf<DiskTopology?>(null) }
    var volumes by remember { mutableStateOf<List<MountableVolume>?>(null) }
    var loading by remember { mutableStateOf(true) }
    var loadError by remember { mutableStateOf<String?>(null) }
    var selected by remember { mutableStateOf<Int?>(null) }
    var tab by remember { mutableStateOf(DiskTab.Params) }
    var queue by remember { mutableStateOf<List<PartitionOp>>(emptyList()) }
    var busy by remember { mutableStateOf(false) }
    var notice by remember { mutableStateOf<String?>(null) }
    var newFor by remember { mutableStateOf<DiskGap?>(null) }
    var renameFor by remember { mutableStateOf<DiskPartition?>(null) }
    var retypeFor by remember { mutableStateOf<DiskPartition?>(null) }
    var deleteFor by remember { mutableStateOf<DiskPartition?>(null) }
    var menuFor by remember { mutableStateOf<Int?>(null) }

    fun reload() {
        scope.launch {
            loading = true
            val result = withContext(Dispatchers.IO) { DiskPartitionEngine.loadTopology(tools) }
            result.onSuccess { t ->
                topology = t
                volumes = FileBrowserRepository.volumesFromTopology(t)
                loadError = null
                if (selected == null || t.partitionAt(selected ?: -1) == null) {
                    selected = t.visiblePartitions.firstOrNull { it.name.equals("windows", ignoreCase = true) }?.index
                        ?: t.visiblePartitions.lastOrNull()?.index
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
        contentPadding = PaddingValues(start = 12.dp, top = topPadding, end = 12.dp),
        backgroundColor = Color.Transparent,
    ) { padding ->
        Column(Modifier.fillMaxSize().padding(padding)) {
            val t = topology
            // ── 顶部：标题 + 磁盘信息 + 工具栏 ─────────────────────────────
            Row(
                Modifier.fillMaxWidth().height(34.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text("磁盘管理", fontSize = 16.sp, fontWeight = FontWeight.SemiBold, color = colors.content)
                Spacer(Modifier.width(10.dp))
                Text(
                    if (t == null) "" else "${t.diskPath} · ${sizeText(t.totalBytes)} · ${t.sectorBytes / 1024}K 扇区 · GPT",
                    Modifier.weight(1f),
                    fontSize = 11.sp,
                    color = colors.secondaryContent,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                if (t != null) {
                    Row(
                        Modifier.horizontalScroll(rememberScrollState()),
                        horizontalArrangement = Arrangement.spacedBy(4.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        MiniBtn("应用", accent = true, enabled = queue.isNotEmpty() && !busy, onClick = ::applyQueue)
                        MiniBtn("快速分区", enabled = false) {}
                        MiniBtn("新建分区", enabled = !busy && t.writableGaps().isNotEmpty()) {
                            newFor = t.writableGaps().maxByOrNull { it.endLba - it.startLba }
                        }
                        MiniBtn("格式化", enabled = false) {}
                        MiniBtn("删除分区", enabled = !busy && selected?.let { t.partitionAt(it) }?.locked == false) {
                            deleteFor = selected?.let { t.partitionAt(it) }
                        }
                        MiniBtn("备份分区", enabled = false) {}
                        MiniBtn("刷新") { reload() }
                    }
                }
            }
            if (notice != null) {
                Text(
                    notice.orEmpty(),
                    fontSize = 11.sp,
                    color = colors.secondaryContent,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }
            when {
                t == null && loading -> Text("正在读取磁盘…", fontSize = 12.sp, color = colors.secondaryContent)
                t == null -> {
                    Text(loadError ?: "读取磁盘失败", fontSize = 12.sp, color = colors.content)
                    Spacer(Modifier.height(6.dp))
                    MiniBtn("重试") { reload() }
                }
                else -> {
                    Spacer(Modifier.height(4.dp))
                    val segments = remember(t) { mapSegments(t) }
                    DiskMap(
                        segments = segments,
                        selectedKey = selected,
                        onSelect = { key ->
                            if (key >= 0) selected = key else selected = null
                        },
                        modifier = Modifier.fillMaxWidth().height(72.dp),
                        onLongPress = { seg ->
                            if (seg.key >= 0) {
                                selected = seg.key
                                menuFor = seg.key
                            } else {
                                newFor = t.writableGaps().getOrNull(-seg.key - 1)
                            }
                        },
                    )
                    Spacer(Modifier.height(4.dp))
                    TabBar(tab) { tab = it }
                    Spacer(Modifier.height(4.dp))
                    when (tab) {
                        DiskTab.Params -> Row(Modifier.weight(1f).fillMaxWidth()) {
                            if (wide) {
                                TreeColumn(t, selected, Modifier.width(190.dp).fillMaxHeight()) { key ->
                                    selected = key.takeIf { it >= 0 }
                                    if (key < 0) newFor = t.writableGaps().getOrNull(-key - 1)
                                }
                                VDivider()
                            }
                            if (!wide) {
                                // 窄屏：树收成一行 chip，放表上方
                            }
                            Column(Modifier.weight(1f).fillMaxHeight()) {
                                if (!wide) {
                                    TreeChips(t, Modifier.fillMaxWidth().height(28.dp)) { key ->
                                        selected = key.takeIf { it >= 0 }
                                        if (key < 0) newFor = t.writableGaps().getOrNull(-key - 1)
                                    }
                                }
                                PartitionTable(t, selected, Modifier.weight(1f).fillMaxWidth()) { key ->
                                    selected = key.takeIf { it >= 0 }
                                }
                                if (!wide) {
                                    HDivider()
                                    Column(Modifier.weight(0.6f).verticalScroll(rememberScrollState())) {
                                        DetailPanel(t, selected?.let { t.partitionAt(it) })
                                    }
                                }
                            }
                            if (wide) {
                                VDivider()
                                Column(Modifier.weight(0.85f).fillMaxHeight().verticalScroll(rememberScrollState())) {
                                    DetailPanel(t, selected?.let { t.partitionAt(it) })
                                }
                            }
                        }
                        DiskTab.Files -> Box(Modifier.weight(1f)) {
                            VolumeBrowser(volumes, Modifier.fillMaxSize())
                        }
                    }
                    if (queue.isNotEmpty()) {
                        Spacer(Modifier.height(4.dp))
                        Row(
                            Modifier.fillMaxWidth().height(30.dp),
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Text(
                                "待执行 ${queue.size} 项：${queue.joinToString("；") { it.label }}",
                                Modifier.weight(1f),
                                fontSize = 11.sp,
                                color = colors.content,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                            MiniBtn("应用", accent = true, enabled = !busy, onClick = ::applyQueue)
                            MiniBtn("放弃", enabled = !busy) { queue = emptyList() }
                        }
                    }
                }
            }
        }
    }

    // ── 对话框 ────────────────────────────────────────────────────────────
    val t0 = topology
    if (newFor != null && t0 != null) {
        NewPartitionDialog(
            topology = t0,
            gap = newFor!!,
            onDismiss = { newFor = null },
            onCreate = { op ->
                queue = queue + op
                newFor = null
            },
        )
    }
    renameFor?.let { p ->
        TextInputDialog(
            title = "重命名分区 ${p.index}",
            initial = p.name,
            onDismiss = { renameFor = null },
            onConfirm = { name ->
                renameFor = null
                queue = queue + PartitionOp.Rename(p.index, p.name, name)
            },
        )
    }
    retypeFor?.let { p ->
        TypeDialog(
            partition = p,
            onDismiss = { retypeFor = null },
            onConfirm = { code ->
                retypeFor = null
                queue = queue + PartitionOp.ChangeType(p.index, p.typeCode, code)
            },
        )
    }
    deleteFor?.let { p ->
        AlertDialog(
            onDismissRequest = { deleteFor = null },
            title = { Text("删除分区 ${p.index}（${DiskTopologyBuilder.displayName(p)}）？") },
            text = { Text("该分区上的数据将不可访问。会加入待执行队列，应用前自动备份 GPT。", fontSize = 12.sp) },
            confirmButton = {
                TextButton(onClick = {
                    queue = queue + PartitionOp.Delete(p.index, p.name)
                    deleteFor = null
                }) { Text("加入删除队列") }
            },
            dismissButton = { TextButton(onClick = { deleteFor = null }) { Text("取消") } },
        )
    }
    menuFor?.let { idx ->
        val p = t0?.partitionAt(idx)
        if (p != null) {
            AlertDialog(
                onDismissRequest = { menuFor = null },
                title = { Text("分区 ${p.index} · ${DiskTopologyBuilder.displayName(p)}", fontSize = 14.sp) },
                confirmButton = { TextButton(onClick = { menuFor = null }) { Text("关闭") } },
                text = {
                    Column {
                        if (!p.locked) {
                            CtxItem("删除分区") { menuFor = null; deleteFor = p }
                            CtxItem("重命名") { menuFor = null; renameFor = p }
                            CtxItem("改类型") { menuFor = null; retypeFor = p }
                            CtxItem("格式化（待 M3）") { }
                            CtxItem("备份分区（待 M5）") { }
                        } else {
                            Text("系统分区（userdata 及之前）· 仅只读查看", fontSize = 12.sp, color = colors.secondaryContent)
                        }
                    }
                },
            )
        }
    }
}

private fun mapSegments(t: DiskTopology): List<DiskMapSegment> {
    val gaps = t.writableGaps()
    val entries = (t.visiblePartitions.map { it.startLba to it } + gaps.mapIndexed { i, g -> g.startLba to i }).sortedBy { it.first }
    val out = mutableListOf<DiskMapSegment>()
    for ((start, v) in entries) {
        when (v) {
            is DiskPartition -> out += DiskMapSegment(
                key = v.index,
                startLba = v.startLba,
                endLba = v.endLba,
                label = v.name.ifBlank { "#${v.index}" },
                detail = "${v.fs.label} · ${sizeText(t.bytesOf(v))}",
                color = partColor(v),
                locked = v.locked,
            )
            is Int -> {
                val g = gaps[v]
                out += DiskMapSegment(
                    key = -(v + 1),
                    startLba = g.startLba,
                    endLba = g.endLba,
                    label = "未分配",
                    detail = sizeText(t.bytesOf(g)),
                    color = Color(0xFF6B7280),
                )
            }
        }
    }
    return out
}

private fun partColor(p: DiskPartition): Color = when {
    p.locked -> Color(0xFF4B5563)
    p.typeCode == "EF00" -> AtlasColors.Esp
    p.fs == FsKind.Ntfs -> AtlasColors.Windows
    p.fs == FsKind.Ext4 -> AtlasColors.Linux
    else -> AtlasColors.Other
}

@Composable
private fun MiniBtn(
    text: String,
    enabled: Boolean = true,
    accent: Boolean = false,
    onClick: () -> Unit,
) {
    val colors = LocalGlassColors.current
    Box(
        Modifier
            .clip(RoundedCornerShape(6.dp))
            .background(
                when {
                    !enabled -> colors.secondaryContent.copy(alpha = 0.08f)
                    accent -> AtlasColors.Info.copy(alpha = 0.85f)
                    else -> colors.secondaryContent.copy(alpha = 0.18f)
                },
            )
            .clickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = 8.dp, vertical = 5.dp),
    ) {
        Text(
            text,
            fontSize = 12.sp,
            color = if (enabled) colors.content else colors.secondaryContent.copy(alpha = 0.45f),
        )
    }
}

@Composable
private fun TabBar(tab: DiskTab, onChange: (DiskTab) -> Unit) {
    val colors = LocalGlassColors.current
    Row(Modifier.fillMaxWidth().height(28.dp), verticalAlignment = Alignment.CenterVertically) {
        DiskTab.entries.forEach { t ->
            val active = t == tab
            Column(
                Modifier.clickable { onChange(t) }.padding(horizontal = 8.dp, vertical = 2.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
            ) {
                Text(
                    t.label,
                    fontSize = 12.sp,
                    color = if (active) colors.content else colors.secondaryContent,
                    fontWeight = if (active) FontWeight.SemiBold else FontWeight.Normal,
                )
                Box(
                    Modifier
                        .width(28.dp)
                        .height(2.dp)
                        .background(if (active) AtlasColors.Info else Color.Transparent),
                )
            }
        }
    }
}

@Composable
private fun VDivider() {
    Box(
        Modifier.width(1.dp).fillMaxHeight().background(LocalGlassColors.current.secondaryContent.copy(alpha = 0.16f)),
    )
}

@Composable
private fun HDivider() {
    Box(
        Modifier.fillMaxWidth().height(1.dp).background(LocalGlassColors.current.secondaryContent.copy(alpha = 0.16f)),
    )
}

@Composable
private fun TreeColumn(
    t: DiskTopology,
    selected: Int?,
    modifier: Modifier = Modifier,
    onPick: (Int) -> Unit,
) {
    val colors = LocalGlassColors.current
    Column(modifier.verticalScroll(rememberScrollState())) {
        Text("▾ sda", fontSize = 12.sp, color = colors.content, fontWeight = FontWeight.SemiBold, modifier = Modifier.padding(vertical = 3.dp))
        t.visiblePartitions.forEach { p ->
            val active = p.index == selected
            Row(
                Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(4.dp))
                    .background(if (active) colors.secondaryContent.copy(alpha = 0.2f) else Color.Transparent)
                    .clickable { onPick(p.index) }
                    .padding(vertical = 3.dp, horizontal = 4.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    (if (p.locked) "🔒 " else "├ ") + DiskTopologyBuilder.displayName(p),
                    fontSize = 12.sp,
                    color = if (p.locked) colors.secondaryContent else colors.content,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }
        }
        t.writableGaps().forEachIndexed { i, g ->
            Row(
                Modifier
                    .fillMaxWidth()
                    .clickable { onPick(-(i + 1)) }
                    .padding(vertical = 3.dp, horizontal = 4.dp),
            ) {
                Text(
                    "└ 未分配 ${sizeText(t.bytesOf(g))}",
                    fontSize = 12.sp,
                    color = colors.secondaryContent,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }
        }
    }
}

@Composable
private fun TreeChips(t: DiskTopology, modifier: Modifier, onPick: (Int) -> Unit) {
    val colors = LocalGlassColors.current
    Row(
        modifier.horizontalScroll(rememberScrollState()),
        horizontalArrangement = Arrangement.spacedBy(4.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        t.visiblePartitions.forEach { p ->
            Box(
                Modifier
                    .clip(RoundedCornerShape(6.dp))
                    .background(colors.secondaryContent.copy(alpha = 0.14f))
                    .clickable { onPick(p.index) }
                    .padding(horizontal = 6.dp, vertical = 3.dp),
            ) {
                Text((if (p.locked) "🔒" else "") + DiskTopologyBuilder.displayName(p), fontSize = 11.sp, color = colors.content)
            }
        }
        t.writableGaps().forEachIndexed { i, g ->
            Box(
                Modifier
                    .clip(RoundedCornerShape(6.dp))
                    .background(colors.secondaryContent.copy(alpha = 0.08f))
                    .clickable { onPick(-(i + 1)) }
                    .padding(horizontal = 6.dp, vertical = 3.dp),
            ) {
                Text("未分配 ${sizeText(t.bytesOf(g))}", fontSize = 11.sp, color = colors.secondaryContent)
            }
        }
    }
}

@Composable
private fun PartitionTable(
    t: DiskTopology,
    selected: Int?,
    modifier: Modifier = Modifier,
    onSelect: (Int) -> Unit,
) {
    val colors = LocalGlassColors.current
    Column(modifier) {
        Row(Modifier.fillMaxWidth().height(22.dp), verticalAlignment = Alignment.CenterVertically) {
            HCell("#", 0.35f)
            HCell("名称", 1.3f)
            HCell("类型", 1.3f)
            HCell("文件系统", 0.8f)
            HCell("起始 LBA", 1.0f)
            HCell("大小", 0.9f)
        }
        HDivider()
        LazyColumn(Modifier.weight(1f).fillMaxWidth()) {
            items(t.visiblePartitions, key = { it.index }) { p ->
                val active = p.index == selected
                Row(
                    Modifier
                        .fillMaxWidth()
                        .height(26.dp)
                        .background(if (active) colors.secondaryContent.copy(alpha = 0.2f) else Color.Transparent)
                        .clickable { onSelect(p.index) },
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Cell("${p.index}", 0.35f, secondary = true)
                    Cell((if (p.locked) "🔒 " else "") + DiskTopologyBuilder.displayName(p), 1.3f, bold = active)
                    Cell(DiskTopologyBuilder.typeLabel(p.typeCode), 1.3f)
                    Cell(p.fs.label, 0.8f)
                    Cell("${p.startLba}", 1.0f, secondary = true)
                    Cell(sizeText(t.bytesOf(p)), 0.9f)
                }
            }
            items(t.writableGaps().mapIndexed { i, g -> i to g }) { (_, g) ->
                Row(Modifier.fillMaxWidth().height(26.dp), verticalAlignment = Alignment.CenterVertically) {
                    Cell("—", 0.35f, secondary = true)
                    Cell("未分配 ${sizeText(t.bytesOf(g))} · LBA ${g.startLba}–${g.endLba}", 4.4f, secondary = true)
                }
            }
        }
    }
}

@Composable
private fun androidx.compose.foundation.layout.RowScope.HCell(text: String, weight: Float) {
    Text(
        text,
        Modifier.weight(weight).padding(horizontal = 4.dp),
        fontSize = 11.sp,
        color = LocalGlassColors.current.secondaryContent,
        maxLines = 1,
    )
}

@Composable
private fun androidx.compose.foundation.layout.RowScope.Cell(text: String, weight: Float, secondary: Boolean = false, bold: Boolean = false) {
    val colors = LocalGlassColors.current
    Text(
        text,
        Modifier.weight(weight).padding(horizontal = 4.dp),
        fontSize = 12.sp,
        color = if (secondary) colors.secondaryContent else colors.content,
        fontWeight = if (bold) FontWeight.SemiBold else FontWeight.Normal,
        maxLines = 1,
        overflow = TextOverflow.Ellipsis,
    )
}

@Composable
private fun DetailPanel(t: DiskTopology, p: DiskPartition?) {
    val colors = LocalGlassColors.current
    if (p == null) {
        Text("未选中分区", fontSize = 12.sp, color = colors.secondaryContent, modifier = Modifier.padding(8.dp))
        return
    }
    Column(Modifier.fillMaxWidth().padding(6.dp)) {
        Text(
            "分区 ${p.index} · ${DiskTopologyBuilder.displayName(p)}",
            fontSize = 13.sp,
            fontWeight = FontWeight.SemiBold,
            color = colors.content,
            modifier = Modifier.padding(bottom = 4.dp),
        )
        DetailLine("设备", "/dev/block/sda${p.index}")
        DetailLine("类型", "${p.typeCode} · ${DiskTopologyBuilder.typeLabel(p.typeCode)}")
        DetailLine("文件系统", p.fs.label)
        DetailLine("起始 LBA", "${p.startLba}")
        DetailLine("结束 LBA", "${p.endLba}")
        DetailLine("容量", sizeText(t.bytesOf(p)))
        DetailLine("扇区大小", "${t.sectorBytes} B")
        DetailLine("状态", if (p.locked) "系统分区 · 只读" else "可写区（userdata 之后）")
    }
}

@Composable
private fun DetailLine(label: String, value: String) {
    val colors = LocalGlassColors.current
    Row(Modifier.fillMaxWidth().padding(vertical = 2.dp)) {
        Text(label, Modifier.width(64.dp), fontSize = 11.sp, color = colors.secondaryContent)
        Text(value, Modifier.weight(1f), fontSize = 12.sp, color = colors.content, maxLines = 1, overflow = TextOverflow.Ellipsis)
    }
}

@Composable
private fun CtxItem(text: String, onClick: () -> Unit) {
    Text(
        text,
        fontSize = 14.sp,
        color = LocalGlassColors.current.content,
        modifier = Modifier
            .fillMaxWidth()
            .clickable(onClick = onClick)
            .padding(vertical = 8.dp),
    )
}

@Composable
private fun TextInputDialog(
    title: String,
    initial: String,
    onDismiss: () -> Unit,
    onConfirm: (String) -> Unit,
) {
    var text by remember { mutableStateOf(initial) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(title, fontSize = 14.sp) },
        text = { OutlinedTextField(value = text, onValueChange = { text = it }, singleLine = true) },
        confirmButton = {
            TextButton(onClick = { onConfirm(text.trim()) }, enabled = text.isNotBlank()) { Text("确定") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("取消") } },
    )
}

@Composable
private fun TypeDialog(
    partition: DiskPartition,
    onDismiss: () -> Unit,
    onConfirm: (String) -> Unit,
) {
    var code by remember { mutableStateOf(partition.typeCode) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("分区 ${partition.index} 的类型", fontSize = 14.sp) },
        text = {
            Column {
                TYPE_CHOICES.forEach { (c, label) ->
                    Text(
                        if (c == code) "• $c  $label" else "   $c  $label",
                        fontSize = 13.sp,
                        color = LocalGlassColors.current.content,
                        modifier = Modifier.fillMaxWidth().clickable { code = c }.padding(vertical = 6.dp),
                    )
                }
            }
        },
        confirmButton = {
            TextButton(onClick = { onConfirm(code) }, enabled = code != partition.typeCode) { Text("加入改类型队列") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("取消") } },
    )
}

@Composable
private fun NewPartitionDialog(
    topology: DiskTopology,
    gap: DiskGap,
    onDismiss: () -> Unit,
    onCreate: (PartitionOp.Create) -> Unit,
) {
    val maxGib = topology.bytesOf(gap) / (1024.0 * 1024.0 * 1024.0)
    var sizeText by remember { mutableStateOf("%.1f".format(maxGib)) }
    var name by remember { mutableStateOf("part") }
    var typeCode by remember { mutableStateOf("0700") }
    val number = topology.nextFreeIndex()
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("新建分区（未分配 ${sizeText(topology.bytesOf(gap))}）", fontSize = 14.sp) },
        text = {
            Column {
                OutlinedTextField(
                    value = sizeText,
                    onValueChange = { sizeText = it },
                    label = { Text("大小（GiB，最大 %.1f）".format(maxGib)) },
                    singleLine = true,
                )
                Spacer(Modifier.height(6.dp))
                OutlinedTextField(
                    value = name,
                    onValueChange = { name = it },
                    label = { Text("分区名") },
                    singleLine = true,
                )
                Spacer(Modifier.height(6.dp))
                Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    TYPE_CHOICES.forEach { (c, label) ->
                        MiniBtn(label, accent = c == typeCode) { typeCode = c }
                    }
                }
            }
        },
        confirmButton = {
            TextButton(
                enabled = number != null && name.isNotBlank(),
                onClick = {
                    val gib = sizeText.trim().toDoubleOrNull() ?: return@TextButton
                    val start = DiskTopologyBuilder.alignUp(gap.startLba)
                    val want = (gib * 1024 * 1024 * 1024 / topology.sectorBytes).toLong()
                    val end = (start + want - 1).coerceAtMost(gap.endLba)
                    if (number != null && end >= start) {
                        onCreate(PartitionOp.Create(number, start, end, typeCode, name.trim()))
                    }
                },
            ) { Text("加入新建队列") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("取消") } },
    )
}

private fun sizeText(bytes: Long): String = when {
    bytes >= 1L shl 30 -> "%.1f GiB".format(bytes / 1073741824.0)
    bytes >= 1L shl 20 -> "%.0f MiB".format(bytes / 1048576.0)
    bytes >= 1L shl 10 -> "${bytes / 1024} KiB"
    else -> "$bytes B"
}
