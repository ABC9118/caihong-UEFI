package com.caihong.flashshell.ui.files

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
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
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.ArrowBack
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.Close
import androidx.compose.material.icons.filled.Computer
import androidx.compose.material.icons.filled.CreateNewFolder
import androidx.compose.material.icons.filled.Description
import androidx.compose.material.icons.filled.Folder
import androidx.compose.material.icons.filled.Image
import androidx.compose.material.icons.filled.InsertDriveFile
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Search
import androidx.compose.material.icons.filled.Storage
import androidx.compose.material.icons.filled.Terminal
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.BrowserTarget
import com.caihong.flashshell.data.FileBrowserMath
import com.caihong.flashshell.data.FileBrowserRepository
import com.caihong.flashshell.data.FileClipboard
import com.caihong.flashshell.data.FileEntry
import com.caihong.flashshell.data.FileEntryKind
import com.caihong.flashshell.data.MountableVolume
import com.caihong.flashshell.data.MountableVolumeKind
import com.caihong.flashshell.data.PartitionMath
import com.caihong.flashshell.data.VolumeMountState
import com.caihong.flashshell.engine.RootResult
import com.caihong.flashshell.ui.designsystem.AtlasColors
import com.caihong.flashshell.ui.designsystem.AtlasPageHeader
import com.caihong.flashshell.ui.designsystem.AtlasStatusPill
import com.caihong.flashshell.ui.designsystem.LocalShellTopContentPadding
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.scaffold.GlasmioPageBody
import io.github.neoruaa.glasmio.ui.GlasmioAlertButtonRole
import io.github.neoruaa.glasmio.ui.GlasmioAlertButtonSpec
import io.github.neoruaa.glasmio.ui.GlasmioAlertDialog
import io.github.neoruaa.glasmio.ui.GlasmioButton
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

@Composable
fun FilesScreen() {
    val colors = LocalGlassColors.current
    val topPadding = LocalShellTopContentPadding.current
    val context = LocalContext.current
    val scope = rememberCoroutineScope()

    var volumes by remember { mutableStateOf<List<MountableVolume>?>(null) }
    var volumeError by remember { mutableStateOf<String?>(null) }
    var refreshing by remember { mutableStateOf(false) }
    var target by remember { mutableStateOf<BrowserTarget?>(null) }
    var clipboard by remember { mutableStateOf<FileClipboard?>(null) }

    val internalTitle = stringResource(R.string.files_internal_storage)
    val systemTitle = stringResource(R.string.files_system_root)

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

    fun mountAndOpen(volume: MountableVolume) {
        scope.launch {
            val state = VolumeSessionStore.mount(volume)
            if (state is VolumeMountState.Mounted) {
                target = BrowserTarget(
                    id = "volume:${volume.alias}",
                    title = volume.label,
                    rootPath = state.mountPath,
                    readOnly = true,
                    volumeAlias = volume.alias,
                )
            }
        }
    }

    fun unmountVolume(alias: String) {
        scope.launch {
            VolumeSessionStore.unmount(alias)
            if (target?.volumeAlias == alias) target = null
        }
    }

    LaunchedEffect(Unit) {
        VolumeSessionStore.cleanupStaleOnce()
        loadVolumes()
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
                actions = {
                    IconButton(onClick = ::loadVolumes, enabled = !refreshing) {
                        Icon(
                            Icons.Default.Refresh,
                            contentDescription = stringResource(R.string.files_refresh),
                            tint = colors.content,
                            modifier = Modifier.size(20.dp),
                        )
                    }
                },
            )
            BoxWithConstraints(Modifier.fillMaxWidth().weight(1f)) {
                val wide = maxWidth >= 760.dp
                if (wide) {
                    Row(
                        modifier = Modifier.fillMaxSize(),
                        horizontalArrangement = Arrangement.spacedBy(12.dp),
                    ) {
                        VolumePane(
                            volumes = volumes,
                            volumeError = volumeError,
                            refreshing = refreshing,
                            target = target,
                            internalTitle = internalTitle,
                            systemTitle = systemTitle,
                            onRefresh = ::loadVolumes,
                            onOpenInternal = {
                                target = BrowserTarget(
                                    id = "device:internal",
                                    title = internalTitle,
                                    rootPath = FileBrowserMath.InternalStorageRoot,
                                    readOnly = false,
                                )
                            },
                            onOpenSystemRoot = {
                                target = BrowserTarget(
                                    id = "device:system",
                                    title = systemTitle,
                                    rootPath = FileBrowserMath.SystemRoot,
                                    readOnly = true,
                                )
                            },
                            onOpenMounted = { volume ->
                                val state = VolumeSessionStore.stateOf(volume.alias)
                                if (state is VolumeMountState.Mounted) {
                                    target = BrowserTarget(
                                        id = "volume:${volume.alias}",
                                        title = volume.label,
                                        rootPath = state.mountPath,
                                        readOnly = true,
                                        volumeAlias = volume.alias,
                                    )
                                }
                            },
                            onMount = ::mountAndOpen,
                            onUnmount = { unmountVolume(it.alias) },
                            modifier = Modifier.weight(0.34f).fillMaxHeight(),
                        )
                        val current = target
                        if (current == null) {
                            FileEmptyPane(
                                modifier = Modifier.weight(0.66f).fillMaxHeight(),
                            )
                        } else {
                            key(current.id, current.rootPath) {
                                FileBrowserPane(
                                    target = current,
                                    clipboard = clipboard,
                                    onClipboardChange = { clipboard = it },
                                    onClose = { target = null },
                                    onUnmount = current.volumeAlias?.let { alias ->
                                        val action: () -> Unit = { unmountVolume(alias) }
                                        action
                                    },
                                    modifier = Modifier.weight(0.66f).fillMaxHeight(),
                                )
                            }
                        }
                    }
                } else {
                    val current = target
                    if (current == null) {
                        VolumePane(
                            volumes = volumes,
                            volumeError = volumeError,
                            refreshing = refreshing,
                            target = target,
                            internalTitle = internalTitle,
                            systemTitle = systemTitle,
                            onRefresh = ::loadVolumes,
                            onOpenInternal = {
                                target = BrowserTarget(
                                    id = "device:internal",
                                    title = internalTitle,
                                    rootPath = FileBrowserMath.InternalStorageRoot,
                                    readOnly = false,
                                )
                            },
                            onOpenSystemRoot = {
                                target = BrowserTarget(
                                    id = "device:system",
                                    title = systemTitle,
                                    rootPath = FileBrowserMath.SystemRoot,
                                    readOnly = true,
                                )
                            },
                            onOpenMounted = { volume ->
                                val state = VolumeSessionStore.stateOf(volume.alias)
                                if (state is VolumeMountState.Mounted) {
                                    target = BrowserTarget(
                                        id = "volume:${volume.alias}",
                                        title = volume.label,
                                        rootPath = state.mountPath,
                                        readOnly = true,
                                        volumeAlias = volume.alias,
                                    )
                                }
                            },
                            onMount = ::mountAndOpen,
                            onUnmount = { unmountVolume(it.alias) },
                            modifier = Modifier.fillMaxSize(),
                        )
                    } else {
                        key(current.id, current.rootPath) {
                            FileBrowserPane(
                                target = current,
                                clipboard = clipboard,
                                onClipboardChange = { clipboard = it },
                                onClose = { target = null },
                                onUnmount = current.volumeAlias?.let { alias ->
                                    val action: () -> Unit = { unmountVolume(alias) }
                                    action
                                },
                                modifier = Modifier.fillMaxSize(),
                            )
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun VolumePane(
    volumes: List<MountableVolume>?,
    volumeError: String?,
    refreshing: Boolean,
    target: BrowserTarget?,
    internalTitle: String,
    systemTitle: String,
    onRefresh: () -> Unit,
    onOpenInternal: () -> Unit,
    onOpenSystemRoot: () -> Unit,
    onOpenMounted: (MountableVolume) -> Unit,
    onMount: (MountableVolume) -> Unit,
    onUnmount: (MountableVolume) -> Unit,
    modifier: Modifier = Modifier,
) {
    val colors = LocalGlassColors.current
    val volumeList = volumes
    Column(
        modifier = modifier
            .clip(RoundedCornerShape(18.dp))
            .background(colors.content.copy(alpha = 0.045f))
            .padding(12.dp),
    ) {
        Text(
            text = stringResource(R.string.files_devices),
            style = GlasmioTheme.typography.labelLarge,
            color = colors.secondaryContent,
            fontWeight = FontWeight.SemiBold,
        )
        Spacer(Modifier.height(6.dp))
        DeviceEntryRow(
            title = internalTitle,
            subtitle = stringResource(R.string.files_internal_storage_summary),
            icon = Icons.Default.Storage,
            selected = target?.id == "device:internal",
            onClick = onOpenInternal,
        )
        DeviceEntryRow(
            title = systemTitle,
            subtitle = stringResource(R.string.files_system_root_summary),
            icon = Icons.Default.Folder,
            selected = target?.id == "device:system",
            onClick = onOpenSystemRoot,
        )
        Spacer(Modifier.height(14.dp))
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                text = stringResource(R.string.files_mountable),
                style = GlasmioTheme.typography.labelLarge,
                color = colors.secondaryContent,
                fontWeight = FontWeight.SemiBold,
            )
            Spacer(Modifier.weight(1f))
            if (refreshing) {
                CircularProgressIndicator(
                    modifier = Modifier.size(15.dp),
                    strokeWidth = 2.dp,
                    color = colors.secondaryContent,
                )
            }
        }
        Spacer(Modifier.height(6.dp))
        when {
            volumeError != null -> {
                Text(
                    text = volumeError,
                    style = GlasmioTheme.typography.bodySmall,
                    color = AtlasColors.Danger,
                    maxLines = 3,
                    overflow = TextOverflow.Ellipsis,
                )
                TextButton(onClick = onRefresh) {
                    Text(stringResource(R.string.files_retry))
                }
            }
            volumeList == null -> {
                Row(
                    modifier = Modifier.padding(vertical = 10.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    CircularProgressIndicator(
                        modifier = Modifier.size(16.dp),
                        strokeWidth = 2.dp,
                        color = colors.secondaryContent,
                    )
                    Spacer(Modifier.width(8.dp))
                    Text(
                        text = stringResource(R.string.files_loading_volumes),
                        style = GlasmioTheme.typography.bodySmall,
                        color = colors.secondaryContent,
                    )
                }
            }
            volumeList.isEmpty() -> {
                Text(
                    text = stringResource(R.string.files_no_volumes),
                    style = GlasmioTheme.typography.bodySmall,
                    color = colors.secondaryContent,
                    modifier = Modifier.padding(vertical = 10.dp),
                )
            }
            else -> {
                LazyColumn(
                    modifier = Modifier.weight(1f),
                    verticalArrangement = Arrangement.spacedBy(5.dp),
                ) {
                    items(volumeList.orEmpty(), key = { it.alias }) { volume ->
                        VolumeRow(
                            volume = volume,
                            state = VolumeSessionStore.stateOf(volume.alias),
                            selected = target?.volumeAlias == volume.alias,
                            onOpen = { onOpenMounted(volume) },
                            onMount = { onMount(volume) },
                            onUnmount = { onUnmount(volume) },
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun DeviceEntryRow(
    title: String,
    subtitle: String,
    icon: androidx.compose.ui.graphics.vector.ImageVector,
    selected: Boolean,
    onClick: () -> Unit,
) {
    val colors = LocalGlassColors.current
    Row(
        modifier = Modifier.fillMaxWidth()
            .clip(RoundedCornerShape(12.dp))
            .background(if (selected) AtlasColors.Info.copy(alpha = 0.14f) else Color.Transparent)
            .clickable(onClick = onClick)
            .padding(horizontal = 8.dp, vertical = 9.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Icon(
            imageVector = icon,
            contentDescription = null,
            tint = if (selected) AtlasColors.Info else colors.secondaryContent,
            modifier = Modifier.size(20.dp),
        )
        Spacer(Modifier.width(10.dp))
        Column(Modifier.weight(1f)) {
            Text(
                text = title,
                style = GlasmioTheme.typography.bodyMedium,
                color = colors.content,
                fontWeight = FontWeight.Medium,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                text = subtitle,
                style = GlasmioTheme.typography.bodySmall,
                color = colors.secondaryContent,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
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

@Composable
private fun VolumeRow(
    volume: MountableVolume,
    state: VolumeMountState,
    selected: Boolean,
    onOpen: () -> Unit,
    onMount: () -> Unit,
    onUnmount: () -> Unit,
) {
    val colors = LocalGlassColors.current
    val mounted = state is VolumeMountState.Mounted
    val icon = when (volume.kind) {
        MountableVolumeKind.Esp -> Icons.Default.Storage
        MountableVolumeKind.Windows -> Icons.Default.Computer
        MountableVolumeKind.Linux -> Icons.Default.Terminal
    }
    Row(
        modifier = Modifier.fillMaxWidth()
            .clip(RoundedCornerShape(12.dp))
            .background(if (selected) AtlasColors.Info.copy(alpha = 0.14f) else Color.Transparent)
            .clickable(enabled = mounted, onClick = onOpen)
            .padding(horizontal = 8.dp, vertical = 7.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Icon(
            imageVector = icon,
            contentDescription = null,
            tint = when (volume.kind) {
                MountableVolumeKind.Esp -> AtlasColors.Esp
                MountableVolumeKind.Windows -> AtlasColors.Windows
                MountableVolumeKind.Linux -> AtlasColors.Linux
            },
            modifier = Modifier.size(21.dp),
        )
        Spacer(Modifier.width(10.dp))
        Column(Modifier.weight(1f)) {
            Text(
                text = volume.label,
                style = GlasmioTheme.typography.bodyMedium,
                color = colors.content,
                fontWeight = FontWeight.SemiBold,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                text = "${volume.fsType.uppercase().ifBlank { "—" }} · " +
                    PartitionMath.formatPartitionSize(volume.sizeBytes),
                style = GlasmioTheme.typography.bodySmall,
                color = colors.secondaryContent,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            if (state is VolumeMountState.Failed) {
                Text(
                    text = state.message,
                    style = GlasmioTheme.typography.bodySmall,
                    color = AtlasColors.Danger,
                    maxLines = 2,
                    overflow = TextOverflow.Ellipsis,
                )
            }
        }
        when (state) {
            VolumeMountState.Unmounted, is VolumeMountState.Failed -> {
                if (FileBrowserMath.isSupportedMountFs(volume.fsType)) {
                    GlasmioButton(
                        onClick = onMount,
                        modifier = Modifier.height(36.dp),
                    ) {
                        Text(
                            text = stringResource(
                                if (state is VolumeMountState.Failed) R.string.files_retry
                                else R.string.files_mount,
                            ),
                            style = GlasmioTheme.typography.labelMedium,
                        )
                    }
                } else {
                    Text(
                        text = stringResource(R.string.files_unsupported_fs),
                        style = GlasmioTheme.typography.labelSmall,
                        color = colors.secondaryContent,
                    )
                }
            }
            VolumeMountState.Mounting -> {
                CircularProgressIndicator(
                    modifier = Modifier.size(18.dp),
                    strokeWidth = 2.dp,
                    color = colors.secondaryContent,
                )
            }
            VolumeMountState.Unmounting -> {
                CircularProgressIndicator(
                    modifier = Modifier.size(18.dp),
                    strokeWidth = 2.dp,
                    color = colors.secondaryContent,
                )
            }
            is VolumeMountState.Mounted -> {
                TextButton(onClick = onUnmount) {
                    Text(
                        text = stringResource(R.string.files_unmount),
                        style = GlasmioTheme.typography.labelMedium,
                    )
                }
            }
        }
    }
}

@Composable
private fun FileEmptyPane(modifier: Modifier = Modifier) {
    val colors = LocalGlassColors.current
    Box(
        modifier = modifier
            .clip(RoundedCornerShape(18.dp))
            .background(colors.content.copy(alpha = 0.045f)),
        contentAlignment = Alignment.Center,
    ) {
        Column(
            horizontalAlignment = Alignment.CenterHorizontally,
            modifier = Modifier.padding(24.dp),
        ) {
            Icon(
                imageVector = Icons.Default.Folder,
                contentDescription = null,
                tint = colors.secondaryContent,
                modifier = Modifier.size(32.dp),
            )
            Spacer(Modifier.height(12.dp))
            Text(
                text = stringResource(R.string.files_pick_volume_title),
                style = GlasmioTheme.typography.titleMedium,
                color = colors.content,
                fontWeight = FontWeight.SemiBold,
            )
            Spacer(Modifier.height(4.dp))
            Text(
                text = stringResource(R.string.files_pick_volume_body),
                style = GlasmioTheme.typography.bodySmall,
                color = colors.secondaryContent,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
            )
        }
    }
}

@Composable
private fun FileBrowserPane(
    target: BrowserTarget,
    clipboard: FileClipboard?,
    onClipboardChange: (FileClipboard?) -> Unit,
    onClose: () -> Unit,
    onUnmount: (() -> Unit)?,
    modifier: Modifier = Modifier,
) {
    val colors = LocalGlassColors.current
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var path by remember(target.id, target.rootPath) { mutableStateOf(target.rootPath) }
    var entries by remember { mutableStateOf<List<FileEntry>>(emptyList()) }
    var loading by remember { mutableStateOf(true) }
    var error by remember { mutableStateOf<String?>(null) }
    var refreshTick by remember { mutableIntStateOf(0) }
    var selectedPaths by remember { mutableStateOf<Set<String>>(emptySet()) }
    var query by remember { mutableStateOf("") }
    var busy by remember { mutableStateOf(false) }
    var notice by remember { mutableStateOf<String?>(null) }
    var noticeIsError by remember { mutableStateOf(false) }
    var deleteConfirm by remember { mutableStateOf(false) }
    var createFolderOpen by remember { mutableStateOf(false) }
    var folderName by remember { mutableStateOf("") }
    var renameTarget by remember { mutableStateOf<FileEntry?>(null) }
    var renameText by remember { mutableStateOf("") }

    LaunchedEffect(path, refreshTick) {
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

    fun refresh() {
        refreshTick++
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
                refreshTick++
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
    val unmounting = target.volumeAlias?.let {
        VolumeSessionStore.stateOf(it) is VolumeMountState.Unmounting
    } == true

    fun goBack() {
        val root = FileBrowserMath.normalizeAbsolutePath(target.rootPath)
        val current = FileBrowserMath.normalizeAbsolutePath(path)
        if (current == root) {
            onClose()
        } else {
            path = FileBrowserMath.parentPath(current) ?: root
            selectedPaths = emptySet()
            query = ""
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
            query = ""
        } else {
            toggleSelection(entry)
        }
    }

    Column(
        modifier = modifier
            .clip(RoundedCornerShape(18.dp))
            .background(colors.content.copy(alpha = 0.045f))
            .padding(12.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            IconButton(onClick = ::goBack, modifier = Modifier.size(38.dp)) {
                Icon(
                    imageVector = Icons.Default.ArrowBack,
                    contentDescription = stringResource(R.string.nav_back),
                    tint = colors.content,
                    modifier = Modifier.size(19.dp),
                )
            }
            Spacer(Modifier.width(2.dp))
            Column(Modifier.weight(1f)) {
                Text(
                    text = target.title,
                    style = GlasmioTheme.typography.titleMedium,
                    color = colors.content,
                    fontWeight = FontWeight.SemiBold,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                Text(
                    text = path,
                    style = GlasmioTheme.typography.bodySmall,
                    color = colors.secondaryContent,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }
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
            } else if (onUnmount != null) {
                TextButton(onClick = onUnmount) {
                    Text(
                        text = stringResource(R.string.files_unmount),
                        style = GlasmioTheme.typography.labelMedium,
                    )
                }
            }
            IconButton(
                onClick = ::refresh,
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
                            renameText = entry.name
                        }) {
                            Text(stringResource(R.string.files_rename))
                        }
                    }
                    if (!readOnly) {
                        TextButton(onClick = { deleteConfirm = true }) {
                            Text(stringResource(R.string.files_delete))
                        }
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
            Row(
                modifier = Modifier.fillMaxWidth()
                    .height(40.dp)
                    .clip(RoundedCornerShape(12.dp))
                    .background(colors.content.copy(alpha = 0.055f))
                    .padding(horizontal = 10.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Icon(
                    imageVector = Icons.Default.Search,
                    contentDescription = null,
                    tint = colors.secondaryContent,
                    modifier = Modifier.size(17.dp),
                )
                Spacer(Modifier.width(7.dp))
                BasicTextField(
                    value = query,
                    onValueChange = { query = it },
                    singleLine = true,
                    textStyle = GlasmioTheme.typography.bodySmall.copy(color = colors.content),
                    cursorBrush = SolidColor(AtlasColors.Info),
                    modifier = Modifier.weight(1f),
                    decorationBox = { inner ->
                        Box(contentAlignment = Alignment.CenterStart) {
                            if (query.isEmpty()) {
                                Text(
                                    text = stringResource(R.string.files_search_hint),
                                    style = GlasmioTheme.typography.bodySmall,
                                    color = colors.secondaryContent,
                                )
                            }
                            inner()
                        }
                    },
                )
                if (query.isNotEmpty()) {
                    IconButton(onClick = { query = "" }, modifier = Modifier.size(30.dp)) {
                        Icon(
                            imageVector = Icons.Default.Close,
                            contentDescription = stringResource(R.string.search_cancel),
                            tint = colors.secondaryContent,
                            modifier = Modifier.size(16.dp),
                        )
                    }
                }
                if (!readOnly) {
                    IconButton(onClick = {
                        folderName = ""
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
                    TextButton(onClick = ::refresh) {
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
                            onToggle = { toggleSelection(entry) },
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
        AlertDialog(
            onDismissRequest = { createFolderOpen = false },
            title = { Text(stringResource(R.string.files_folder_dialog_title)) },
            text = {
                OutlinedTextField(
                    value = folderName,
                    onValueChange = { folderName = it },
                    singleLine = true,
                    label = { Text(stringResource(R.string.files_name_hint)) },
                )
            },
            confirmButton = {
                TextButton(onClick = {
                    val newPath = FileBrowserMath.childPath(path, folderName)
                    if (newPath == null) {
                        showNotice(context.getString(R.string.files_invalid_name), true)
                    } else {
                        createFolderOpen = false
                        runOperation(context.getString(R.string.files_folder_created)) {
                            FileBrowserRepository.createDirectory(newPath)
                        }
                    }
                }) {
                    Text(stringResource(R.string.confirm))
                }
            },
            dismissButton = {
                TextButton(onClick = { createFolderOpen = false }) {
                    Text(stringResource(R.string.cancel))
                }
            },
        )
    }

    val pendingRename = renameTarget
    if (pendingRename != null) {
        AlertDialog(
            onDismissRequest = { renameTarget = null },
            title = { Text(stringResource(R.string.files_rename_dialog_title)) },
            text = {
                OutlinedTextField(
                    value = renameText,
                    onValueChange = { renameText = it },
                    singleLine = true,
                    label = { Text(stringResource(R.string.files_name_hint)) },
                )
            },
            confirmButton = {
                TextButton(onClick = {
                    val parent = FileBrowserMath.parentPath(pendingRename.path) ?: target.rootPath
                    val newPath = FileBrowserMath.childPath(parent, renameText)
                    if (newPath == null) {
                        showNotice(context.getString(R.string.files_invalid_name), true)
                    } else {
                        renameTarget = null
                        runOperation(context.getString(R.string.files_renamed)) {
                            FileBrowserRepository.rename(pendingRename.path, newPath)
                        }
                    }
                }) {
                    Text(stringResource(R.string.confirm))
                }
            },
            dismissButton = {
                TextButton(onClick = { renameTarget = null }) {
                    Text(stringResource(R.string.cancel))
                }
            },
        )
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun FileRow(
    entry: FileEntry,
    selected: Boolean,
    onOpen: () -> Unit,
    onToggle: () -> Unit,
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
            .combinedClickable(onClick = onOpen, onLongClick = onToggle)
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

private fun errorText(result: RootResult, context: android.content.Context): String = when (result) {
    is RootResult.Ok -> ""
    is RootResult.Denied -> context.getString(R.string.files_operation_failed)
    is RootResult.Failed -> result.message.lineSequence()
        .firstOrNull { it.isNotBlank() }
        ?.take(180)
        ?: context.getString(R.string.files_operation_failed)
}
