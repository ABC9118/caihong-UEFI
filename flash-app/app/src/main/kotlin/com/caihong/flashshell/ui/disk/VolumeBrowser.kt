package com.caihong.flashshell.ui.disk

import android.content.Intent
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.content.FileProvider
import com.caihong.flashshell.data.BrowserTarget
import com.caihong.flashshell.data.FileBrowserMath
import com.caihong.flashshell.data.FileBrowserRepository
import com.caihong.flashshell.data.FileClipboard
import com.caihong.flashshell.data.FileEntry
import com.caihong.flashshell.data.MountableVolume
import com.caihong.flashshell.data.VolumeMountState
import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootResult
import com.caihong.flashshell.ui.files.VolumeSessionStore
import io.github.neoruaa.glasmio.core.LocalGlassColors
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

private enum class VolumeSort(val label: String) { Name("名称"), Size("大小"), Time("时间") }

@Stable
private class VolumePaneState(initial: BrowserTarget) {
    var target by mutableStateOf(initial)
    var path by mutableStateOf(initial.rootPath)
    var entries by mutableStateOf<List<FileEntry>>(emptyList())
    var loading by mutableStateOf(true)
    var error by mutableStateOf<String?>(null)
    var selected by mutableStateOf<Set<String>>(emptySet())
    var sort by mutableStateOf(VolumeSort.Name)
    var query by mutableStateOf("")
    var tick by mutableIntStateOf(0)
    var notice by mutableStateOf<String?>(null)
    var busy by mutableStateOf(false)
}

/**
 * 双栏卷浏览器（磁盘管理页「浏览文件」tab）：两栏各持一个 VolumePaneState，
 * 始终左右并排；卷列表由磁盘拓扑给（volumesFromTopology）。
 */
@Composable
fun VolumeBrowser(volumes: List<MountableVolume>?, modifier: Modifier = Modifier) {
    val internal = BrowserTarget(
        id = "device:internal",
        title = "内部存储",
        rootPath = FileBrowserMath.InternalStorageRoot,
        readOnly = false,
    )
    val left = remember { VolumePaneState(internal) }
    val right = remember { VolumePaneState(internal) }
    var clipboard by remember { mutableStateOf<FileClipboard?>(null) }
    Row(modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        VolumePane(left, right, volumes, clipboard, { clipboard = it }, Modifier.weight(1f).fillMaxHeight())
        Box(
            Modifier
                .width(1.dp)
                .fillMaxHeight()
                .background(LocalGlassColors.current.secondaryContent.copy(alpha = 0.18f)),
        )
        VolumePane(right, left, volumes, clipboard, { clipboard = it }, Modifier.weight(1f).fillMaxHeight())
    }
}

@Composable
private fun VolumePane(
    pane: VolumePaneState,
    other: VolumePaneState,
    volumes: List<MountableVolume>?,
    clipboard: FileClipboard?,
    onClipboardChange: (FileClipboard?) -> Unit,
    modifier: Modifier = Modifier,
) {
    val colors = LocalGlassColors.current
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var locationMenu by remember { mutableStateOf(false) }
    var sortMenu by remember { mutableStateOf(false) }
    var contextEntry by remember { mutableStateOf<FileEntry?>(null) }
    var renameEntry by remember { mutableStateOf<FileEntry?>(null) }
    var newFolderOpen by remember { mutableStateOf(false) }
    var confirmDelete by remember { mutableStateOf(false) }

    LaunchedEffect(pane.path, pane.tick) {
        pane.loading = true
        pane.error = null
        val result = withContext(Dispatchers.IO) { FileBrowserRepository.listDirectory(pane.path) }
        when (result) {
            is RootResult.Ok -> pane.entries = FileBrowserMath.parseDirectoryListing(result.stdout)
            is RootResult.Denied -> {
                pane.entries = emptyList()
                pane.error = result.message
            }
            is RootResult.Failed -> {
                pane.entries = emptyList()
                pane.error = result.message.lineSequence().firstOrNull { it.isNotBlank() } ?: "读取失败"
            }
        }
        pane.loading = false
    }

    fun goTo(path: String) {
        pane.path = path
        pane.selected = emptySet()
        pane.query = ""
    }

    fun internalTarget() = BrowserTarget(
        id = "device:internal",
        title = "内部存储",
        rootPath = FileBrowserMath.InternalStorageRoot,
        readOnly = false,
    )

    fun openInternal() {
        pane.target = internalTarget()
        goTo(FileBrowserMath.InternalStorageRoot)
    }

    fun openSystem() {
        pane.target = BrowserTarget(
            id = "device:system",
            title = "系统根",
            rootPath = FileBrowserMath.SystemRoot,
            readOnly = true,
        )
        goTo(FileBrowserMath.SystemRoot)
    }

    fun openVolume(v: MountableVolume) {
        scope.launch {
            val current = VolumeSessionStore.stateOf(v.alias)
            val mounted = if (current is VolumeMountState.Mounted) current else VolumeSessionStore.mount(v)
            if (mounted is VolumeMountState.Mounted) {
                pane.target = BrowserTarget(
                    id = "volume:${v.alias}",
                    title = v.label,
                    rootPath = mounted.mountPath,
                    readOnly = true,
                    volumeAlias = v.alias,
                )
                goTo(mounted.mountPath)
            } else if (mounted is VolumeMountState.Failed) {
                pane.notice = mounted.message
            }
        }
    }

    fun runOp(okMessage: String, op: () -> RootResult) {
        if (pane.busy) return
        scope.launch {
            pane.busy = true
            val r = withContext(Dispatchers.IO) { op() }
            pane.busy = false
            if (r is RootResult.Ok) {
                pane.notice = okMessage
                pane.selected = emptySet()
                pane.tick++
                other.tick++
            } else {
                pane.notice = errorText(r)
            }
        }
    }

    val filtered = remember(pane.entries, pane.query, pane.sort) {
        val q = pane.query.trim()
        val base = if (q.isEmpty()) pane.entries else pane.entries.filter { it.name.contains(q, ignoreCase = true) }
        when (pane.sort) {
            VolumeSort.Name -> base.sortedWith(compareBy<FileEntry>({ !it.isDirectory }, { it.name.lowercase(Locale.ROOT) }))
            VolumeSort.Size -> base.sortedWith(compareBy<FileEntry>({ !it.isDirectory }, { -it.sizeBytes }))
            VolumeSort.Time -> base.sortedWith(compareBy<FileEntry>({ !it.isDirectory }, { -it.modifiedEpochSeconds }))
        }
    }

    fun paste() {
        val clip = clipboard ?: return
        val destDir = pane.path
        val uid = if (destDir.startsWith(FileBrowserMath.InternalStorageRoot)) context.applicationInfo.uid else null
        val op = if (clip.cut) {
            { FileBrowserRepository.move(clip.paths, destDir) }
        } else {
            { FileBrowserRepository.copy(clip.paths, destDir, uid) }
        }
        runOp(if (clip.cut) "已移动 ${clip.paths.size} 项" else "已复制 ${clip.paths.size} 项") { op() }
        if (clip.cut) onClipboardChange(null)
    }

    Column(modifier) {
        // ── 工具行：位置 / 上级 / 路径 / 排序 ──────────────────────────────
        Row(
            Modifier.fillMaxWidth().height(32.dp).padding(horizontal = 4.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Box(Modifier.clickable { locationMenu = true }.padding(horizontal = 4.dp)) {
                Text("位置 ▾", fontSize = 12.sp, color = colors.content, fontWeight = FontWeight.SemiBold)
                DropdownMenu(expanded = locationMenu, onDismissRequest = { locationMenu = false }) {
                    DropdownMenuItem(text = { Text("内部存储") }, onClick = { locationMenu = false; openInternal() })
                    DropdownMenuItem(text = { Text("系统根") }, onClick = { locationMenu = false; openSystem() })
                    volumes.orEmpty().forEach { v ->
                        DropdownMenuItem(
                            text = { Text("${v.label} · ${v.alias} · ${FileBrowserMath.formatFileSize(v.sizeBytes)}") },
                            onClick = { locationMenu = false; openVolume(v) },
                        )
                    }
                }
            }
            Box(Modifier.clickable { FileBrowserMath.parentPath(pane.path)?.let { goTo(it) } }.padding(horizontal = 4.dp)) {
                Text("↑", fontSize = 13.sp, color = colors.content)
            }
            Text(
                pane.path,
                Modifier.weight(1f),
                fontSize = 11.sp,
                color = colors.secondaryContent,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Box(Modifier.clickable { sortMenu = true }.padding(horizontal = 4.dp)) {
                Text("${pane.sort.label} ▾", fontSize = 12.sp, color = colors.content)
                DropdownMenu(expanded = sortMenu, onDismissRequest = { sortMenu = false }) {
                    VolumeSort.entries.forEach { s ->
                        DropdownMenuItem(text = { Text(s.label) }, onClick = { pane.sort = s; sortMenu = false })
                    }
                }
            }
            Box(Modifier.clickable { newFolderOpen = true }.padding(horizontal = 4.dp)) {
                Text("+目录", fontSize = 12.sp, color = colors.content)
            }
        }

        // ── 搜索 ──────────────────────────────────────────────────────────
        Box(
            Modifier
                .fillMaxWidth()
                .height(26.dp)
                .padding(horizontal = 4.dp)
                .clip(RoundedCornerShape(6.dp))
                .background(colors.secondaryContent.copy(alpha = 0.12f))
                .padding(horizontal = 6.dp),
            contentAlignment = Alignment.CenterStart,
        ) {
            BasicTextField(
                value = pane.query,
                onValueChange = { pane.query = it },
                singleLine = true,
                textStyle = TextStyle(color = colors.content, fontSize = 12.sp),
                modifier = Modifier.fillMaxWidth(),
                decorationBox = { inner ->
                    if (pane.query.isEmpty()) {
                        Text("搜索", fontSize = 12.sp, color = colors.secondaryContent.copy(alpha = 0.7f))
                    }
                    inner()
                },
            )
        }
        Spacer(Modifier.height(2.dp))

        // ── 列表 ──────────────────────────────────────────────────────────
        when {
            pane.loading -> Text("加载中…", fontSize = 12.sp, color = colors.secondaryContent, modifier = Modifier.padding(8.dp))
            pane.error != null -> Text(pane.error.orEmpty(), fontSize = 12.sp, color = colors.secondaryContent, modifier = Modifier.padding(8.dp))
            filtered.isEmpty() -> Text("（空）", fontSize = 12.sp, color = colors.secondaryContent, modifier = Modifier.padding(8.dp))
            else -> LazyColumn(Modifier.weight(1f).fillMaxWidth()) {
                items(filtered, key = { it.path }) { e ->
                    FileRow(
                        entry = e,
                        selected = e.path in pane.selected,
                        onClick = {
                            if (e.isDirectory) goTo(e.path) else {
                                pane.selected = if (e.path in pane.selected) pane.selected - e.path else pane.selected + e.path
                            }
                        },
                        onLongClick = { contextEntry = e },
                    )
                }
            }
        }

        // ── 选中条 / 剪贴板 ────────────────────────────────────────────────
        if (pane.selected.isNotEmpty()) {
            Row(
                Modifier.fillMaxWidth().height(30.dp).padding(horizontal = 4.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text("已选 ${pane.selected.size}", fontSize = 12.sp, color = colors.content)
                Spacer(Modifier.weight(1f))
                Btn("复制") { onClipboardChange(FileClipboard(pane.selected.toList(), cut = false)); pane.notice = "已复制 ${pane.selected.size} 项" }
                Btn("移动") { onClipboardChange(FileClipboard(pane.selected.toList(), cut = true)); pane.notice = "待移动 ${pane.selected.size} 项" }
                Btn("删除") { confirmDelete = true }
            }
        } else if (clipboard != null) {
            Row(
                Modifier.fillMaxWidth().height(30.dp).padding(horizontal = 4.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text("剪贴板 ${clipboard.paths.size} 项", fontSize = 12.sp, color = colors.secondaryContent)
                Spacer(Modifier.weight(1f))
                Btn("粘贴到这里") { paste() }
                Btn("清空") { onClipboardChange(null) }
            }
        }
        pane.notice?.let {
            Text(
                it,
                fontSize = 11.sp,
                color = colors.secondaryContent,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.padding(horizontal = 4.dp),
            )
        }

        // ── 对话框 ────────────────────────────────────────────────────────
        contextEntry?.let { e ->
            AlertDialog(
                onDismissRequest = { contextEntry = null },
                confirmButton = { TextButton(onClick = { contextEntry = null }) { Text("关闭") } },
                text = {
                    Column {
                        MenuItem("复制") { onClipboardChange(FileClipboard(listOf(e.path), false)); contextEntry = null }
                        MenuItem("移动") { onClipboardChange(FileClipboard(listOf(e.path), true)); contextEntry = null }
                        MenuItem("重命名") { renameEntry = e; contextEntry = null }
                        MenuItem("删除") { pane.selected = setOf(e.path); confirmDelete = true; contextEntry = null }
                        MenuItem("复制到另一栏") {
                            contextEntry = null
                            runOp("已复制") { FileBrowserRepository.copy(listOf(e.path), other.path, context.applicationInfo.uid) }
                        }
                        MenuItem("移动到另一栏") {
                            contextEntry = null
                            runOp("已移动") { FileBrowserRepository.move(listOf(e.path), other.path) }
                        }
                        MenuItem("分享") {
                            contextEntry = null
                            shareEntry(e, context, pane)
                        }
                    }
                },
                title = { Text(e.name, fontSize = 14.sp) },
            )
        }

        renameEntry?.let { e ->
            TextInputDialog(
                title = "重命名",
                initial = e.name,
                onDismiss = { renameEntry = null },
                onConfirm = { name ->
                    renameEntry = null
                    val dest = FileBrowserMath.childPath(pane.path, name)
                    if (dest != null) runOp("已重命名") { FileBrowserRepository.rename(e.path, dest) }
                },
            )
        }

        if (newFolderOpen) {
            TextInputDialog(
                title = "新建文件夹",
                initial = "",
                onDismiss = { newFolderOpen = false },
                onConfirm = { name ->
                    newFolderOpen = false
                    val dest = FileBrowserMath.childPath(pane.path, name)
                    if (dest != null) runOp("已新建文件夹") { FileBrowserRepository.createDirectory(dest) }
                },
            )
        }

        if (confirmDelete) {
            AlertDialog(
                onDismissRequest = { confirmDelete = false },
                confirmButton = {
                    TextButton(onClick = {
                        confirmDelete = false
                        val paths = pane.selected.toList()
                        runOp("已删除 ${paths.size} 项") { FileBrowserRepository.delete(paths) }
                    }) { Text("确认删除") }
                },
                dismissButton = { TextButton(onClick = { confirmDelete = false }) { Text("取消") } },
                title = { Text("删除 ${pane.selected.size} 项？") },
                text = { Text("删除后不可恢复。", fontSize = 12.sp) },
            )
        }
    }
}

@Composable
private fun Btn(text: String, onClick: () -> Unit) {
    val colors = LocalGlassColors.current
    Box(
        Modifier
            .padding(start = 6.dp)
            .clip(RoundedCornerShape(6.dp))
            .background(colors.secondaryContent.copy(alpha = 0.18f))
            .clickable(onClick = onClick)
            .padding(horizontal = 8.dp, vertical = 4.dp),
    ) {
        Text(text, fontSize = 12.sp, color = colors.content)
    }
}

@Composable
private fun MenuItem(text: String, onClick: () -> Unit) {
    Text(
        text,
        fontSize = 14.sp,
        color = LocalGlassColors.current.content,
        modifier = Modifier.fillMaxWidth().clickable(onClick = onClick).padding(vertical = 8.dp),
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
        title = { Text(title) },
        text = {
            OutlinedTextField(value = text, onValueChange = { text = it }, singleLine = true)
        },
        confirmButton = { TextButton(onClick = { onConfirm(text.trim()) }, enabled = text.isNotBlank()) { Text("确定") } },
        dismissButton = { TextButton(onClick = onDismiss) { Text("取消") } },
    )
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun FileRow(
    entry: FileEntry,
    selected: Boolean,
    onClick: () -> Unit,
    onLongClick: () -> Unit,
) {
    val colors = LocalGlassColors.current
    Row(
        Modifier
            .fillMaxWidth()
            .height(32.dp)
            .background(if (selected) colors.secondaryContent.copy(alpha = 0.2f) else Color.Transparent)
            .combinedClickable(onClick = onClick, onLongClick = onLongClick)
            .padding(horizontal = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(if (entry.isDirectory) "📁" else "📄", fontSize = 12.sp)
        Spacer(Modifier.width(5.dp))
        Text(
            entry.name,
            Modifier.weight(1f),
            fontSize = 12.sp,
            color = colors.content,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
        if (!entry.isDirectory) {
            Text(FileBrowserMath.formatFileSize(entry.sizeBytes), fontSize = 11.sp, color = colors.secondaryContent)
            Spacer(Modifier.width(8.dp))
        }
        Text(
            SimpleDateFormat("MM-dd HH:mm", Locale.ROOT).format(Date(entry.modifiedEpochSeconds * 1000L)),
            fontSize = 11.sp,
            color = colors.secondaryContent,
        )
    }
}

private fun shareEntry(entry: FileEntry, context: android.content.Context, pane: VolumePaneState) {
    val shareDir = File(context.cacheDir, "share")
    val dest = File(shareDir, entry.name)
    val result = RootExec.run(RootCommand.PrepareShare(entry.path, dest.absolutePath, context.applicationInfo.uid))
    if (result is RootResult.Ok) {
        val uri = FileProvider.getUriForFile(context, "${context.packageName}.fileprovider", dest)
        val send = Intent(Intent.ACTION_SEND).apply {
            type = "application/octet-stream"
            putExtra(Intent.EXTRA_STREAM, uri)
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
        runCatching { context.startActivity(Intent.createChooser(send, "分享")) }
    } else {
        pane.notice = errorText(result)
    }
}

private fun errorText(result: RootResult): String = when (result) {
    is RootResult.Ok -> ""
    is RootResult.Denied -> result.message
    is RootResult.Failed -> result.message.lineSequence().firstOrNull { it.isNotBlank() }?.take(160) ?: "操作失败"
}
