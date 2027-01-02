package com.caihong.flashshell.ui.files

import android.content.Intent
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.CheckCircle
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.Computer
import androidx.compose.material.icons.filled.ContentCopy
import androidx.compose.material.icons.filled.CreateNewFolder
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.Description
import androidx.compose.material.icons.filled.DriveFileMove
import androidx.compose.material.icons.filled.Edit
import androidx.compose.material.icons.filled.Folder
import androidx.compose.material.icons.filled.FolderOpen
import androidx.compose.material.icons.filled.Image
import androidx.compose.material.icons.filled.InsertDriveFile
import androidx.compose.material.icons.filled.KeyboardArrowUp
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Share
import androidx.compose.material.icons.filled.Storage
import androidx.compose.material.icons.filled.Terminal
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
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
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.core.content.FileProvider
import com.caihong.flashshell.R
import com.caihong.flashshell.data.BrowserTarget
import com.caihong.flashshell.data.FileBrowserMath
import com.caihong.flashshell.data.FileBrowserRepository
import com.caihong.flashshell.data.FileClipboard
import com.caihong.flashshell.data.FileEntry
import com.caihong.flashshell.data.FileEntryKind
import com.caihong.flashshell.data.MountableVolume
import com.caihong.flashshell.data.MountableVolumeKind
import com.caihong.flashshell.data.VolumeMountState
import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootResult
import com.caihong.flashshell.ui.designsystem.AtlasColors
import com.caihong.flashshell.ui.designsystem.AtlasPageHeader
import com.caihong.flashshell.ui.designsystem.AtlasStatusPill
import com.caihong.flashshell.ui.designsystem.LocalShellRefreshTick
import com.caihong.flashshell.ui.designsystem.LocalShellTopContentPadding
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.scaffold.GlasmioPageBody
import io.github.neoruaa.glasmio.ui.GlasmioAlertButtonRole
import io.github.neoruaa.glasmio.ui.GlasmioAlertButtonSpec
import io.github.neoruaa.glasmio.ui.GlasmioAlertDialog
import io.github.neoruaa.glasmio.ui.GlasmioAlertFieldGroup
import io.github.neoruaa.glasmio.ui.GlasmioAlertTextField
import io.github.neoruaa.glasmio.ui.GlasmioListRow
import io.github.neoruaa.glasmio.ui.GlasmioSearchBar
import java.io.File
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/**
 * 文件分页（批 6 双栏重设计，参照 OpenManager 双栏范式——仅设计参考，无代码取自其 GPLv3 源）：
 * 宽幅=左右两个独立 FilePane（各 weight 1f），窄幅=上下堆叠。每 pane 自带位置 chip 行
 * （内部存储/系统根/可挂载卷）+目录浏览+选择/搜索/文件操作；剪贴板提升到 FilesScreen
 * 共享——A pane 复制、B pane 粘贴直接可用；选择栏另有"复制/移动到他栏"快速动作与
 * 单文件分享（批 7）。卷 chip 内独立"挂载"按钮触发挂载（点位置不自动挂载，用户
 * 裁定 2026-12-30），已挂载态点击=打开。chip 为自绘胶囊——上游 0.1.7 无"动态位置
 * 列表+挂载态"控件，此为唯一自绘面。
 * 顶栏刷新（LocalShellRefreshTick）=重扫卷列表；pane 内刷新=重读当前目录。
 */
@Composable
fun FilesScreen() {
    val topPadding = LocalShellTopContentPadding.current
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val refreshTick = LocalShellRefreshTick.current

    var volumes by remember { mutableStateOf<List<MountableVolume>?>(null) }
    var volumeError by remember { mutableStateOf<String?>(null) }
    var refreshing by remember { mutableStateOf(false) }
    var clipboard by remember { mutableStateOf<FileClipboard?>(null) }
    val internalTitle = stringResource(R.string.files_internal_storage)

    fun internalTarget() = BrowserTarget(
        id = "device:internal",
        title = internalTitle,
        rootPath = FileBrowserMath.InternalStorageRoot,
        readOnly = false,
    )

    // 双栏目标提升到页级（批 7）：选择栏"复制/移动到他栏"要读对面栏当前目录；
    // 各 pane 位置切换经 onTargetChange 写回。
    var leftTarget by remember { mutableStateOf(internalTarget()) }
    var rightTarget by remember { mutableStateOf(internalTarget()) }

    fun loadVolumes() {
        if (refreshing) return
        scope.launch {
            refreshing = true
            volumeError = null
            val result = withContext(Dispatchers.IO) { FileBrowserRepository.scanVolumes() }
            result.onSuccess { volumes = it }
                .onFailure { volumeError = it.message ?: context.getString(R.string.files_operation_failed) }
            refreshing = false
        }
    }

    LaunchedEffect(Unit) {
        VolumeSessionStore.cleanupStaleOnce()
        loadVolumes()
    }
    // 顶栏刷新（批 6）：重扫卷列表；0=首次进入已由上方初始加载覆盖。
    LaunchedEffect(refreshTick) {
        if (refreshTick > 0) loadVolumes()
    }

    GlasmioPageBody(
        contentPadding = PaddingValues(start = 24.dp, top = topPadding, end = 24.dp),
        backgroundColor = Color.Transparent,
    ) { padding ->
        Column(
            modifier = Modifier.fillMaxSize()
                .padding(padding)
                .padding(bottom = 14.dp),
        ) {
            AtlasPageHeader(
                title = stringResource(R.string.files_title),
                subtitle = stringResource(R.string.files_subtitle),
            )
            if (volumeError != null) {
                Row(
                    modifier = Modifier.fillMaxWidth().padding(bottom = 8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Text(
                        text = volumeError.orEmpty(),
                        style = GlasmioTheme.typography.bodySmall,
                        color = AtlasColors.Danger,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                        modifier = Modifier.weight(1f),
                    )
                    TextButton(onClick = ::loadVolumes) {
                        Text(stringResource(R.string.files_retry))
                    }
                }
            }
            BoxWithConstraints(Modifier.fillMaxWidth().weight(1f)) {
                val wide = maxWidth >= 760.dp
                if (wide) {
                    Row(
                        modifier = Modifier.fillMaxSize(),
                        horizontalArrangement = Arrangement.spacedBy(12.dp),
                    ) {
                        FilePane(
                            target = leftTarget,
                            onTargetChange = { leftTarget = it },
                            otherTarget = rightTarget,
                            volumes = volumes,
                            clipboard = clipboard,
                            onClipboardChange = { clipboard = it },
                            modifier = Modifier.weight(1f).fillMaxHeight(),
                        )
                        FilePane(
                            target = rightTarget,
                            onTargetChange = { rightTarget = it },
                            otherTarget = leftTarget,
                            volumes = volumes,
                            clipboard = clipboard,
                            onClipboardChange = { clipboard = it },
                            modifier = Modifier.weight(1f).fillMaxHeight(),
                        )
                    }
                } else {
                    Column(
                        modifier = Modifier.fillMaxSize(),
                        verticalArrangement = Arrangement.spacedBy(12.dp),
                    ) {
                        FilePane(
                            target = leftTarget,
                            onTargetChange = { leftTarget = it },
                            otherTarget = rightTarget,
                            volumes = volumes,
                            clipboard = clipboard,
                            onClipboardChange = { clipboard = it },
                            modifier = Modifier.weight(1f).fillMaxWidth(),
                        )
                        FilePane(
                            target = rightTarget,
                            onTargetChange = { rightTarget = it },
                            otherTarget = leftTarget,
                            volumes = volumes,
                            clipboard = clipboard,
                            onClipboardChange = { clipboard = it },
                            modifier = Modifier.weight(1f).fillMaxWidth(),
                        )
                    }
                }
            }
        }
    }
}

/**
 * 双栏卷浏览器（磁盘管理页的「浏览文件」tab 用）：不随宽度退化，竖屏也左右并排。
 * volumes 由调用方给（磁盘拓扑驱动），不再走 by-name 扫描。
 */
@Composable
fun DualPaneVolumeBrowser(volumes: List<MountableVolume>?, modifier: Modifier = Modifier) {
    var clipboard by remember { mutableStateOf<FileClipboard?>(null) }
    val internalTitle = stringResource(R.string.files_internal_storage)
    fun internalTarget() = BrowserTarget(
        id = "device:internal",
        title = internalTitle,
        rootPath = FileBrowserMath.InternalStorageRoot,
        readOnly = false,
    )
    var leftTarget by remember { mutableStateOf(internalTarget()) }
    var rightTarget by remember { mutableStateOf(internalTarget()) }
    Row(
        modifier = modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        FilePane(
            target = leftTarget,
            onTargetChange = { leftTarget = it },
            otherTarget = rightTarget,
            volumes = volumes,
            clipboard = clipboard,
            onClipboardChange = { clipboard = it },
            modifier = Modifier.weight(1f).fillMaxHeight(),
        )
        FilePane(
            target = rightTarget,
            onTargetChange = { rightTarget = it },
            otherTarget = leftTarget,
            volumes = volumes,
            clipboard = clipboard,
            onClipboardChange = { clipboard = it },
            modifier = Modifier.weight(1f).fillMaxHeight(),
        )
    }
}

/**
 * 独立浏览 pane：位置切换+目录列表+文件操作全部内聚；target 切换时 path/选择/搜索/
 * 提示经 remember key 复位。挂载/卸载走 pane 自有 scope（VolumeSessionStore 进程级共享，
 * states 为 mutableStateMapOf——chip 状态跨 pane 自动重组）。
 */
@Composable
private fun FilePane(
    target: BrowserTarget,
    onTargetChange: (BrowserTarget) -> Unit,
    otherTarget: BrowserTarget,
    volumes: List<MountableVolume>?,
    clipboard: FileClipboard?,
    onClipboardChange: (FileClipboard?) -> Unit,
    modifier: Modifier = Modifier,
) {
    val colors = LocalGlassColors.current
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val internalTitle = stringResource(R.string.files_internal_storage)
    val systemTitle = stringResource(R.string.files_system_root)

    fun internalTarget() = BrowserTarget(
        id = "device:internal",
        title = internalTitle,
        rootPath = FileBrowserMath.InternalStorageRoot,
        readOnly = false,
    )
    fun systemTarget() = BrowserTarget(
        id = "device:system",
        title = systemTitle,
        rootPath = FileBrowserMath.SystemRoot,
        readOnly = true,
    )

    var mountingAlias by remember { mutableStateOf<String?>(null) }
    var path by remember(target.id, target.rootPath) { mutableStateOf(target.rootPath) }
    var entries by remember { mutableStateOf<List<FileEntry>>(emptyList()) }
    var loading by remember { mutableStateOf(true) }
    var error by remember { mutableStateOf<String?>(null) }
    var dirTick by remember { mutableIntStateOf(0) }
    var selectedPaths by remember(target.id, target.rootPath) {
        mutableStateOf<Set<String>>(emptySet())
    }
    // 批 8：搜索框换上游 GlasmioSearchBar（TextFieldValue 口径，光标不跳）。
    var queryField by remember(target.id, target.rootPath) {
        mutableStateOf(TextFieldValue(""))
    }
    // 批 8 修复：搜索框默认不激活，点击才激活（避免自动弹输入法）。
    var searchActive by remember(target.id, target.rootPath) { mutableStateOf(false) }
    val query = queryField.text
    var busy by remember { mutableStateOf(false) }
    var notice by remember(target.id, target.rootPath) { mutableStateOf<String?>(null) }
    var noticeIsError by remember { mutableStateOf(false) }
    var deleteConfirm by remember { mutableStateOf(false) }
    var createFolderOpen by remember { mutableStateOf(false) }
    // 批 9：命名对话框换 GlasmioAlertTextField（TextFieldValue 口径），与上游控件语言一致。
    var folderField by remember { mutableStateOf(TextFieldValue("")) }
    var renameTarget by remember { mutableStateOf<FileEntry?>(null) }
    var renameField by remember { mutableStateOf(TextFieldValue("")) }
    // 长按操作窗（批 8，OpenManager 范式）：非多选态长按弹玻璃对话框动作列表。
    var contextMenuTarget by remember { mutableStateOf<FileEntry?>(null) }

    LaunchedEffect(path, dirTick) {
        loading = true
        error = null
        val result = withContext(Dispatchers.IO) { FileBrowserRepository.listDirectory(path) }
        when (result) {
            is RootResult.Ok -> {
                entries = FileBrowserMath.parseDirectoryListing(result.stdout)
            }
            is RootResult.Denied -> {
                entries = emptyList()
                error = result.message
            }
            is RootResult.Failed -> {
                entries = emptyList()
                error = result.message.lineSequence().firstOrNull { it.isNotBlank() }
                    ?: context.getString(R.string.files_operation_failed)
            }
        }
        loading = false
    }

    fun showNotice(message: String, isError: Boolean = false) {
        notice = message
        noticeIsError = isError
    }

    fun runOperation(
        successMessage: String,
        onSuccess: (() -> Unit)? = null,
        operation: () -> RootResult,
    ) {
        if (busy) return
        scope.launch {
            busy = true
            val result = withContext(Dispatchers.IO) { operation() }
            busy = false
            if (result is RootResult.Ok) {
                selectedPaths = emptySet()
                showNotice(successMessage)
                onSuccess?.invoke()
                dirTick++
            } else {
                showNotice(errorText(result, context), true)
            }
        }
    }

    fun openVolume(volume: MountableVolume, mountPath: String) {
        onTargetChange(
            BrowserTarget(
                id = "volume:${volume.alias}",
                title = volume.label,
                rootPath = mountPath,
                readOnly = true,
                volumeAlias = volume.alias,
            ),
        )
    }

    /** 已挂载卷 chip 点击=打开（批 7：挂载改 chip 内独立按钮，点位置不再自动挂载）。 */
    fun openMountedVolume(volume: MountableVolume) {
        val state = VolumeSessionStore.stateOf(volume.alias)
        if (state is VolumeMountState.Mounted) openVolume(volume, state.mountPath)
    }

    /** chip 内挂载按钮：挂载成功后打开（VolumeSessionStore 进程级共享）。 */
    fun mountAndOpenVolume(volume: MountableVolume) {
        if (!FileBrowserMath.isSupportedMountFs(volume.fsType)) return
        scope.launch {
            mountingAlias = volume.alias
            val mounted = VolumeSessionStore.mount(volume)
            mountingAlias = null
            if (mounted is VolumeMountState.Mounted) {
                openVolume(volume, mounted.mountPath)
            } else if (mounted is VolumeMountState.Failed) {
                // 批 8：失败原因进通知条（旧口径 spinner 消失即静默，看不到原因）。
                showNotice(mounted.message, true)
            }
        }
    }

    fun unmountCurrent() {
        val alias = target.volumeAlias ?: return
        scope.launch {
            VolumeSessionStore.unmount(alias)
            if (target.volumeAlias == alias) onTargetChange(internalTarget())
        }
    }

    fun goUp() {
        val root = FileBrowserMath.normalizeAbsolutePath(target.rootPath)
        val current = FileBrowserMath.normalizeAbsolutePath(path)
        if (current != root) {
            path = FileBrowserMath.parentPath(current) ?: root
            selectedPaths = emptySet()
            queryField = TextFieldValue("")
        }
    }

    fun toggleSelection(entry: FileEntry) {
        selectedPaths = if (entry.path in selectedPaths) {
            selectedPaths - entry.path
        } else {
            selectedPaths + entry.path
        }
    }

    fun openEntry(entry: FileEntry) {
        if (entry.isDirectory) {
            path = entry.path
            selectedPaths = emptySet()
            queryField = TextFieldValue("")
        } else {
            toggleSelection(entry)
        }
    }

    /** 分享（批 7）：root 复制到缓存 share/ 并移交属主，FileProvider 临时授权发出。 */
    fun shareEntry(entry: FileEntry) {
        if (busy) return
        scope.launch {
            busy = true
            val shareDir = File(context.cacheDir, "share")
            val dest = File(shareDir, entry.name)
            val result = withContext(Dispatchers.IO) {
                RootExec.run(
                    RootCommand.PrepareShare(
                        entry.path,
                        dest.absolutePath,
                        context.applicationInfo.uid,
                    ),
                )
            }
            busy = false
            if (result is RootResult.Ok) {
                val uri = FileProvider.getUriForFile(
                    context,
                    "${context.packageName}.fileprovider",
                    dest,
                )
                val send = Intent(Intent.ACTION_SEND).apply {
                    type = "application/octet-stream"
                    putExtra(Intent.EXTRA_STREAM, uri)
                    addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                }
                runCatching {
                    context.startActivity(
                        Intent.createChooser(send, context.getString(R.string.files_share)),
                    )
                }
            } else {
                showNotice(errorText(result, context), true)
            }
        }
    }

    val selectedEntries = entries.filter { it.path in selectedPaths }
    val filteredEntries = if (query.isBlank()) {
        entries
    } else {
        entries.filter { it.name.contains(query.trim(), ignoreCase = true) }
    }
    val readOnly = target.readOnly
    val atRoot = FileBrowserMath.normalizeAbsolutePath(path) ==
        FileBrowserMath.normalizeAbsolutePath(target.rootPath)
    val unmounting = target.volumeAlias?.let {
        VolumeSessionStore.stateOf(it) is VolumeMountState.Unmounting
    } == true

    Column(
        modifier = modifier
            .clip(RoundedCornerShape(18.dp))
            .background(colors.content.copy(alpha = 0.045f))
            .padding(12.dp),
    ) {
        // 位置 chip 行：内部存储/系统根/可挂载卷，横向可滑；不支持的文件系统禁用并标注。
        Row(
            modifier = Modifier.fillMaxWidth()
                .horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(6.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            LocationChip(
                label = internalTitle,
                icon = Icons.Default.Storage,
                iconTint = AtlasColors.Android,
                selected = target.id == "device:internal",
                onClick = { onTargetChange(internalTarget()) },
            )
            LocationChip(
                label = systemTitle,
                icon = Icons.Default.Folder,
                iconTint = colors.secondaryContent,
                selected = target.id == "device:system",
                onClick = { onTargetChange(systemTarget()) },
            )
            for (volume in volumes.orEmpty()) {
                val state = VolumeSessionStore.stateOf(volume.alias)
                val supported = FileBrowserMath.isSupportedMountFs(volume.fsType)
                val mounted = state is VolumeMountState.Mounted
                val mountBusy = state is VolumeMountState.Mounting ||
                    state is VolumeMountState.Unmounting
                LocationChip(
                    label = if (supported) {
                        volume.label
                    } else {
                        volume.label + " · " + stringResource(R.string.files_unsupported_fs)
                    },
                    icon = when (volume.kind) {
                        MountableVolumeKind.Esp -> Icons.Default.Storage
                        MountableVolumeKind.Windows -> Icons.Default.Computer
                        MountableVolumeKind.Linux -> Icons.Default.Terminal
                    },
                    iconTint = when (volume.kind) {
                        MountableVolumeKind.Esp -> AtlasColors.Esp
                        MountableVolumeKind.Windows -> AtlasColors.Windows
                        MountableVolumeKind.Linux -> AtlasColors.Linux
                    },
                    selected = target.volumeAlias == volume.alias,
                    // 批 7（用户裁定）：chip 本体不点击即挂载——未挂载态由 chip 内
                    // 独立"挂载"按钮触发；已挂载态点击=打开。
                    mounting = mountingAlias == volume.alias || mountBusy,
                    onMount = if (!mounted && supported && !mountBusy) {
                        { mountAndOpenVolume(volume) }
                    } else {
                        null
                    },
                    onClick = if (mounted) {
                        { openMountedVolume(volume) }
                    } else {
                        null
                    },
                )
            }
        }
        Spacer(Modifier.height(8.dp))
        // 导航行：上一级（根处禁用）+当前路径+只读状态+卸载+目录刷新。
        Row(verticalAlignment = Alignment.CenterVertically) {
            IconButton(
                onClick = ::goUp,
                enabled = !atRoot,
                modifier = Modifier.size(38.dp),
            ) {
                Icon(
                    imageVector = Icons.Default.KeyboardArrowUp,
                    contentDescription = stringResource(R.string.files_up),
                    tint = colors.content,
                    modifier = Modifier.size(19.dp),
                )
            }
            Spacer(Modifier.width(2.dp))
            Text(
                text = path,
                style = GlasmioTheme.typography.bodySmall,
                color = colors.secondaryContent,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.weight(1f),
            )
            AtlasStatusPill(
                text = stringResource(if (readOnly) R.string.files_read_only else R.string.files_writable),
                color = if (readOnly) AtlasColors.Warning else AtlasColors.Success,
            )
            if (unmounting) {
                CircularProgressIndicator(
                    modifier = Modifier.size(17.dp),
                    strokeWidth = 2.dp,
                    color = colors.secondaryContent,
                )
            } else if (target.volumeAlias != null) {
                TextButton(onClick = ::unmountCurrent) {
                    Text(
                        text = stringResource(R.string.files_unmount),
                        style = GlasmioTheme.typography.labelMedium,
                    )
                }
            }
            IconButton(
                onClick = { dirTick++ },
                enabled = !busy,
                modifier = Modifier.size(38.dp),
            ) {
                Icon(
                    imageVector = Icons.Default.Refresh,
                    contentDescription = stringResource(R.string.files_refresh),
                    tint = colors.content,
                    modifier = Modifier.size(18.dp),
                )
            }
        }
        Spacer(Modifier.height(4.dp))
        AnimatedVisibility(visible = selectedPaths.isNotEmpty()) {
            Row(
                modifier = Modifier.fillMaxWidth().padding(vertical = 3.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    text = stringResource(R.string.files_selected_count, selectedPaths.size),
                    style = GlasmioTheme.typography.labelMedium,
                    color = colors.secondaryContent,
                    modifier = Modifier.weight(1f),
                )
                if (selectedEntries.isNotEmpty()) {
                    TextButton(onClick = {
                        onClipboardChange(FileClipboard(selectedEntries.map { it.path }, cut = false))
                        showNotice(context.getString(R.string.files_copied, selectedEntries.size))
                    }) {
                        Text(stringResource(R.string.files_copy))
                    }
                    if (!readOnly) {
                        TextButton(onClick = {
                            onClipboardChange(FileClipboard(selectedEntries.map { it.path }, cut = true))
                            showNotice(context.getString(R.string.files_cut_ready, selectedEntries.size))
                        }) {
                            Text(stringResource(R.string.files_cut))
                        }
                    }
                    if (!readOnly && selectedEntries.size == 1) {
                        TextButton(onClick = {
                            val entry = selectedEntries.first()
                            renameTarget = entry
                            renameField = TextFieldValue(entry.name)
                        }) {
                            Text(stringResource(R.string.files_rename))
                        }
                    }
                    if (!readOnly) {
                        TextButton(onClick = { deleteConfirm = true }) {
                            Text(stringResource(R.string.files_delete))
                        }
                    }
                    TextButton(onClick = { selectedPaths = emptySet() }) {
                        Text(stringResource(R.string.cancel))
                    }
                }
            }
        }
        // 跨栏快速操作（批 7）：复制/移动到他栏 + 单文件分享；目标栏只读时禁写入面。
        AnimatedVisibility(visible = selectedPaths.isNotEmpty()) {
            Row(
                modifier = Modifier.fillMaxWidth().padding(bottom = 3.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                TextButton(
                    onClick = {
                        val sources = selectedEntries.map { it.path }
                        if (sources.isNotEmpty()) {
                            runOperation(context.getString(R.string.files_copied, sources.size)) {
                                // 批 9：只读 pane 出卷复制修属主，复制结果应用侧立即可读。
                                FileBrowserRepository.copy(
                                    sources,
                                    otherTarget.rootPath,
                                    ownerUid = if (readOnly) context.applicationInfo.uid else null,
                                )
                            }
                        }
                    },
                    enabled = !busy && !otherTarget.readOnly,
                ) {
                    Text(stringResource(R.string.files_copy_to_other))
                }
                if (!readOnly) {
                    TextButton(
                        onClick = {
                            val sources = selectedEntries.map { it.path }
                            if (sources.isNotEmpty()) {
                                runOperation(
                                    context.getString(R.string.files_moved_other, sources.size),
                                ) {
                                    FileBrowserRepository.move(sources, otherTarget.rootPath)
                                }
                            }
                        },
                        enabled = !busy && !otherTarget.readOnly,
                    ) {
                        Text(stringResource(R.string.files_move_to_other))
                    }
                }
                if (selectedEntries.size == 1) {
                    TextButton(
                        onClick = { shareEntry(selectedEntries.first()) },
                        enabled = !busy,
                    ) {
                        Text(stringResource(R.string.files_share))
                    }
                }
            }
        }
        if (notice != null) {
            Text(
                text = notice.orEmpty(),
                style = GlasmioTheme.typography.bodySmall,
                color = if (noticeIsError) AtlasColors.Danger else AtlasColors.Success,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.padding(bottom = 4.dp),
            )
        }
        if (selectedPaths.isEmpty()) {
            // 搜索框换上游 GlasmioSearchBar（批 8：控件语言统一，不再自绘玻璃场）。
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                GlasmioSearchBar(
                    query = queryField,
                    onQueryChange = { queryField = it },
                    active = searchActive,
                    onActiveChange = { searchActive = it },
                    onClose = { queryField = TextFieldValue(""); searchActive = false },
                    placeholder = stringResource(R.string.files_search_hint),
                    closeContentDescription = stringResource(R.string.search_cancel),
                    modifier = Modifier.weight(1f),
                )
                if (!readOnly) {
                    Spacer(Modifier.width(6.dp))
                    IconButton(onClick = {
                        folderField = TextFieldValue("")
                        createFolderOpen = true
                    }, modifier = Modifier.size(36.dp)) {
                        Icon(
                            imageVector = Icons.Default.CreateNewFolder,
                            contentDescription = stringResource(R.string.files_new_folder),
                            tint = colors.content,
                            modifier = Modifier.size(18.dp),
                        )
                    }
                }
                if (clipboard != null && !readOnly) {
                    TextButton(
                        onClick = {
                            clipboard?.let { pending ->
                                val success = context.getString(R.string.files_pasted)
                                runOperation(
                                    successMessage = success,
                                    onSuccess = { if (pending.cut) onClipboardChange(null) },
                                ) {
                                    if (pending.cut) {
                                        FileBrowserRepository.move(pending.paths, path)
                                    } else {
                                        FileBrowserRepository.copy(pending.paths, path)
                                    }
                                }
                            }
                        },
                        enabled = !busy,
                    ) {
                        Text(
                            text = stringResource(R.string.files_paste),
                            style = GlasmioTheme.typography.labelMedium,
                        )
                    }
                }
            }
            Spacer(Modifier.height(5.dp))
        }
        when {
            loading -> {
                Box(Modifier.fillMaxWidth().weight(1f), contentAlignment = Alignment.Center) {
                    CircularProgressIndicator(
                        modifier = Modifier.size(20.dp),
                        strokeWidth = 2.dp,
                        color = colors.secondaryContent,
                    )
                }
            }
            error != null -> {
                Column(
                    modifier = Modifier.fillMaxWidth().weight(1f),
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.Center,
                ) {
                    Text(
                        text = stringResource(R.string.files_directory_failed),
                        style = GlasmioTheme.typography.bodyMedium,
                        color = AtlasColors.Danger,
                    )
                    Spacer(Modifier.height(4.dp))
                    Text(
                        text = error.orEmpty(),
                        style = GlasmioTheme.typography.bodySmall,
                        color = colors.secondaryContent,
                        maxLines = 3,
                        overflow = TextOverflow.Ellipsis,
                    )
                    TextButton(onClick = { dirTick++ }) {
                        Text(stringResource(R.string.files_retry))
                    }
                }
            }
            filteredEntries.isEmpty() -> {
                Box(Modifier.fillMaxWidth().weight(1f), contentAlignment = Alignment.Center) {
                    Text(
                        text = stringResource(R.string.files_empty_folder),
                        style = GlasmioTheme.typography.bodyMedium,
                        color = colors.secondaryContent,
                    )
                }
            }
            else -> {
                LazyColumn(
                    modifier = Modifier.fillMaxWidth().weight(1f),
                    verticalArrangement = Arrangement.spacedBy(1.dp),
                ) {
                    items(filteredEntries, key = { it.path }) { entry ->
                        FileRow(
                            entry = entry,
                            selected = entry.path in selectedPaths,
                            onOpen = { openEntry(entry) },
                            // 批 8：多选态长按=勾选切换（快速多选）；非多选态长按=弹操作窗。
                            onLongPress = {
                                if (selectedPaths.isNotEmpty()) {
                                    toggleSelection(entry)
                                } else {
                                    contextMenuTarget = entry
                                }
                            },
                        )
                    }
                }
            }
        }
    }

    if (deleteConfirm) {
        GlasmioAlertDialog(
            onDismissRequest = { deleteConfirm = false },
            title = stringResource(R.string.files_delete_title),
            message = stringResource(R.string.files_delete_message, selectedPaths.size),
            buttons = listOf(
                GlasmioAlertButtonSpec(
                    label = stringResource(R.string.cancel),
                    onClick = { deleteConfirm = false },
                    role = GlasmioAlertButtonRole.Cancel,
                ),
                GlasmioAlertButtonSpec(
                    label = stringResource(R.string.files_delete),
                    onClick = {
                        deleteConfirm = false
                        val targets = selectedPaths.toList()
                        runOperation(context.getString(R.string.files_deleted)) {
                            FileBrowserRepository.delete(targets)
                        }
                    },
                    role = GlasmioAlertButtonRole.Destructive,
                ),
            ),
        )
    }

    if (createFolderOpen) {
        // 批 9：上游玻璃对话框 + 玻璃输入组（原 Material3 形态为最后残留的谷歌风格）。
        GlasmioAlertDialog(
            onDismissRequest = { createFolderOpen = false },
            title = stringResource(R.string.files_folder_dialog_title),
            content = {
                GlasmioAlertFieldGroup {
                    GlasmioAlertTextField(
                        value = folderField,
                        onValueChange = { folderField = it },
                        placeholder = stringResource(R.string.files_name_hint),
                    )
                }
            },
            buttons = listOf(
                GlasmioAlertButtonSpec(
                    label = stringResource(R.string.cancel),
                    onClick = { createFolderOpen = false },
                    role = GlasmioAlertButtonRole.Cancel,
                ),
                GlasmioAlertButtonSpec(
                    label = stringResource(R.string.confirm),
                    onClick = {
                        val newPath = FileBrowserMath.childPath(path, folderField.text)
                        if (newPath == null) {
                            showNotice(context.getString(R.string.files_invalid_name), true)
                        } else {
                            createFolderOpen = false
                            runOperation(context.getString(R.string.files_folder_created)) {
                                FileBrowserRepository.createDirectory(newPath)
                            }
                        }
                    },
                ),
            ),
        )
    }

    val pendingRename = renameTarget
    if (pendingRename != null) {
        GlasmioAlertDialog(
            onDismissRequest = { renameTarget = null },
            title = stringResource(R.string.files_rename_dialog_title),
            content = {
                GlasmioAlertFieldGroup {
                    GlasmioAlertTextField(
                        value = renameField,
                        onValueChange = { renameField = it },
                        placeholder = stringResource(R.string.files_name_hint),
                    )
                }
            },
            buttons = listOf(
                GlasmioAlertButtonSpec(
                    label = stringResource(R.string.cancel),
                    onClick = { renameTarget = null },
                    role = GlasmioAlertButtonRole.Cancel,
                ),
                GlasmioAlertButtonSpec(
                    label = stringResource(R.string.confirm),
                    onClick = {
                        val parent =
                            FileBrowserMath.parentPath(pendingRename.path) ?: target.rootPath
                        val newPath = FileBrowserMath.childPath(parent, renameField.text)
                        if (newPath == null) {
                            showNotice(context.getString(R.string.files_invalid_name), true)
                        } else {
                            renameTarget = null
                            runOperation(context.getString(R.string.files_renamed)) {
                                FileBrowserRepository.rename(pendingRename.path, newPath)
                            }
                        }
                    },
                ),
            ),
        )
    }

    val menuTarget = contextMenuTarget
    if (menuTarget != null) {
        // 长按操作窗（批 8，OpenManager 范式）：上游玻璃对话框 + iOS 风格行；
        // 目录才有"打开"；写入面动作仅可写 pane 显示；删除走既有确认对话框。
        val showOpen = menuTarget.isDirectory
        var separator = !showOpen
        GlasmioAlertDialog(
            onDismissRequest = { contextMenuTarget = null },
            title = menuTarget.name,
            content = {
                if (showOpen) {
                    FileMenuRow(
                        label = stringResource(R.string.files_menu_open),
                        icon = Icons.Default.FolderOpen,
                        showTopSeparator = false,
                        onClick = {
                            contextMenuTarget = null
                            path = menuTarget.path
                            selectedPaths = emptySet()
                            queryField = TextFieldValue("")
                        },
                    )
                }
                FileMenuRow(
                    label = stringResource(R.string.files_copy_to_other),
                    icon = Icons.Default.ContentCopy,
                    enabled = !otherTarget.readOnly,
                    showTopSeparator = separator,
                    onClick = {
                        contextMenuTarget = null
                        val sources = listOf(menuTarget.path)
                        runOperation(context.getString(R.string.files_copied, sources.size)) {
                            // 批 9：只读 pane 出卷复制修属主（与选择栏口径一致）。
                            FileBrowserRepository.copy(
                                sources,
                                otherTarget.rootPath,
                                ownerUid = if (readOnly) context.applicationInfo.uid else null,
                            )
                        }
                    },
                )
                separator = true
                if (!readOnly) {
                    FileMenuRow(
                        label = stringResource(R.string.files_move_to_other),
                        icon = Icons.Default.DriveFileMove,
                        enabled = !otherTarget.readOnly,
                        showTopSeparator = separator,
                        onClick = {
                            contextMenuTarget = null
                            val sources = listOf(menuTarget.path)
                            runOperation(
                                context.getString(R.string.files_moved_other, sources.size),
                            ) {
                                FileBrowserRepository.move(sources, otherTarget.rootPath)
                            }
                        },
                    )
                    separator = true
                    FileMenuRow(
                        label = stringResource(R.string.files_rename),
                        icon = Icons.Default.Edit,
                        showTopSeparator = separator,
                        onClick = {
                            contextMenuTarget = null
                            renameTarget = menuTarget
                            renameField = TextFieldValue(menuTarget.name)
                        },
                    )
                    separator = true
                    FileMenuRow(
                        label = stringResource(R.string.files_delete),
                        icon = Icons.Default.Delete,
                        destructive = true,
                        showTopSeparator = separator,
                        onClick = {
                            contextMenuTarget = null
                            selectedPaths = setOf(menuTarget.path)
                            deleteConfirm = true
                        },
                    )
                    separator = true
                }
                FileMenuRow(
                    label = stringResource(R.string.files_share),
                    icon = Icons.Default.Share,
                    showTopSeparator = separator,
                    onClick = {
                        contextMenuTarget = null
                        shareEntry(menuTarget)
                    },
                )
                FileMenuRow(
                    label = stringResource(R.string.files_menu_multiselect),
                    icon = Icons.Default.CheckCircle,
                    onClick = {
                        contextMenuTarget = null
                        selectedPaths = setOf(menuTarget.path)
                    },
                )
            },
        )
    }
}

/**
 * 位置 chip（自绘胶囊）：图标+标签，选中=Info 着色，挂载/卸载中=spinner 替图标。
 * onClick=null 时本体不可点（未挂载卷）；onMount 非空时尾部挂"挂载"小按钮
 * （批 7：挂载必须显式点击，点位置不触发）。
 */
@Composable
private fun LocationChip(
    label: String,
    icon: ImageVector,
    iconTint: Color,
    selected: Boolean,
    mounting: Boolean = false,
    onMount: (() -> Unit)? = null,
    onClick: (() -> Unit)? = null,
) {
    val colors = LocalGlassColors.current
    Row(
        modifier = Modifier
            .clip(RoundedCornerShape(percent = 50))
            .background(
                if (selected) {
                    AtlasColors.Info.copy(alpha = 0.16f)
                } else {
                    colors.content.copy(
                        alpha = if (onClick != null || onMount != null) 0.05f else 0.03f,
                    )
                },
            )
            .clickable(enabled = onClick != null) { onClick?.invoke() }
            .padding(
                start = 12.dp,
                end = if (onMount != null) 6.dp else 12.dp,
                top = 7.dp,
                bottom = 7.dp,
            ),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (mounting) {
            CircularProgressIndicator(
                modifier = Modifier.size(14.dp),
                strokeWidth = 2.dp,
                color = colors.secondaryContent,
            )
        } else {
            Icon(
                imageVector = icon,
                contentDescription = null,
                tint = if (selected) AtlasColors.Info else iconTint,
                modifier = Modifier.size(16.dp),
            )
        }
        Spacer(Modifier.width(6.dp))
        Text(
            text = label,
            style = GlasmioTheme.typography.labelMedium,
            color = if (selected) AtlasColors.Info else colors.content,
            fontWeight = if (selected) FontWeight.SemiBold else FontWeight.Medium,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
        if (onMount != null) {
            Spacer(Modifier.width(2.dp))
            Text(
                text = stringResource(R.string.files_mount),
                style = GlasmioTheme.typography.labelMedium,
                color = AtlasColors.Info,
                fontWeight = FontWeight.SemiBold,
                maxLines = 1,
                modifier = Modifier
                    .clip(RoundedCornerShape(percent = 50))
                    .clickable(onClick = onMount)
                    .padding(horizontal = 8.dp, vertical = 3.dp),
            )
        }
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun FileRow(
    entry: FileEntry,
    selected: Boolean,
    onOpen: () -> Unit,
    onLongPress: () -> Unit,
) {
    val colors = LocalGlassColors.current
    val icon = when {
        entry.isDirectory -> Icons.Default.Folder
        entry.kind == FileEntryKind.Image -> Icons.Default.Image
        entry.kind == FileEntryKind.Document -> Icons.Default.Description
        else -> Icons.Default.InsertDriveFile
    }
    Row(
        modifier = Modifier.fillMaxWidth()
            .clip(RoundedCornerShape(10.dp))
            .background(if (selected) AtlasColors.Info.copy(alpha = 0.13f) else Color.Transparent)
            .combinedClickable(onClick = onOpen, onLongClick = onLongPress)
            .padding(horizontal = 6.dp, vertical = 7.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Icon(
            imageVector = icon,
            contentDescription = null,
            tint = if (entry.isDirectory) AtlasColors.Info else colors.secondaryContent,
            modifier = Modifier.size(20.dp),
        )
        Spacer(Modifier.width(9.dp))
        Column(Modifier.weight(1f)) {
            Text(
                text = entry.name,
                style = GlasmioTheme.typography.bodyMedium,
                color = colors.content,
                fontWeight = if (selected) FontWeight.SemiBold else FontWeight.Normal,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            if (!entry.isDirectory) {
                Text(
                    text = FileBrowserMath.formatFileSize(entry.sizeBytes),
                    style = GlasmioTheme.typography.bodySmall,
                    color = colors.secondaryContent,
                    maxLines = 1,
                )
            }
        }
        if (selected) {
            Icon(
                imageVector = Icons.Default.Check,
                contentDescription = null,
                tint = AtlasColors.Info,
                modifier = Modifier.size(17.dp),
            )
        }
    }
}

/** 长按操作行（批 8）：GlasmioListRow 封装——图标+标签，破坏性动作红字。 */
@Composable
private fun FileMenuRow(
    label: String,
    icon: ImageVector,
    enabled: Boolean = true,
    destructive: Boolean = false,
    showTopSeparator: Boolean = true,
    onClick: () -> Unit,
) {
    val colors = LocalGlassColors.current
    GlasmioListRow(
        title = label,
        titleColor = if (destructive) AtlasColors.Danger else Color.Unspecified,
        leading = {
            Icon(
                imageVector = icon,
                contentDescription = null,
                tint = if (destructive) AtlasColors.Danger else colors.content,
                modifier = Modifier.size(19.dp),
            )
        },
        enabled = enabled,
        onClick = onClick,
        showTopSeparator = showTopSeparator,
    )
}

private fun errorText(result: RootResult, context: android.content.Context): String = when (result) {
    is RootResult.Ok -> ""
    is RootResult.Denied -> context.getString(R.string.files_operation_failed)
    is RootResult.Failed -> result.message.lineSequence()
        .firstOrNull { it.isNotBlank() }
        ?.take(180)
        ?: context.getString(R.string.files_operation_failed)
}
