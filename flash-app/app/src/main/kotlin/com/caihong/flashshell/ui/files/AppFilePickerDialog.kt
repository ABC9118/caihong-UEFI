package com.caihong.flashshell.ui.files

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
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
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Description
import androidx.compose.material.icons.filled.Folder
import androidx.compose.material.icons.filled.KeyboardArrowUp
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import com.caihong.flashshell.data.FileBrowserMath
import com.caihong.flashshell.data.FileBrowserRepository
import com.caihong.flashshell.data.FileEntry
import com.caihong.flashshell.engine.RootResult
import com.caihong.flashshell.ui.designsystem.AtlasColors
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.ui.GlasmioButton
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/**
 * 应用内文件浏览器（自家文件管理器口径，不用系统选择器）：从内部存储根开始浏览，
 * 只列出文件夹与后缀匹配的文件，点文件即选中。
 *
 * 目录列表走一次 su（每目录一次进程启动），所以打开时先出「正在读取」再出结果，
 * 并把读过的目录记在本次会话的缓存里——返回上一级/重复进入是瞬时的。
 */
@Composable
fun AppFilePickerDialog(
    title: String,
    hint: String,
    suffixes: List<String>,
    onDismiss: () -> Unit,
    onPick: (FileEntry) -> Unit,
) {
    val colors = LocalGlassColors.current
    var path by remember { mutableStateOf(FileBrowserMath.InternalStorageRoot) }
    var loading by remember { mutableStateOf(true) }
    var error by remember { mutableStateOf<String?>(null) }
    val cache = remember { mutableStateMapOf<String, List<FileEntry>>() }
    var entries by remember { mutableStateOf<List<FileEntry>>(emptyList()) }
    val atRoot = FileBrowserMath.normalizeAbsolutePath(path) ==
        FileBrowserMath.normalizeAbsolutePath(FileBrowserMath.InternalStorageRoot)
    val lowerSuffixes = suffixes.map { it.lowercase() }

    LaunchedEffect(path) {
        val cached = cache[path]
        if (cached != null) {
            entries = cached
            error = null
            loading = false
            return@LaunchedEffect
        }
        loading = true
        error = null
        when (val result = withContext(Dispatchers.IO) { FileBrowserRepository.listDirectory(path) }) {
            is RootResult.Ok -> {
                val parsed = FileBrowserMath.parseDirectoryListing(result.stdout)
                cache[path] = parsed
                entries = parsed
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
        loading = false
    }

    val visible = entries.filter { entry ->
        entry.isDirectory || lowerSuffixes.any { entry.name.lowercase().endsWith(it) }
    }

    Dialog(
        onDismissRequest = onDismiss,
        properties = DialogProperties(usePlatformDefaultWidth = false),
    ) {
        Box(
            Modifier.fillMaxSize().padding(horizontal = 32.dp, vertical = 40.dp),
            contentAlignment = Alignment.Center,
        ) {
            Column(
                Modifier
                    .fillMaxWidth()
                    .fillMaxHeight()
                    .clip(RoundedCornerShape(28.dp))
                    .background(colors.elevatedBackground)
                    .padding(20.dp),
            ) {
            Text(
                text = title,
                style = GlasmioTheme.typography.titleLarge,
                color = colors.content,
                fontWeight = FontWeight.Bold,
            )
            Spacer(Modifier.height(6.dp))
            Row(verticalAlignment = Alignment.CenterVertically) {
                IconButton(
                    onClick = {
                        FileBrowserMath.parentPath(FileBrowserMath.normalizeAbsolutePath(path))
                            ?.let { path = it }
                    },
                    enabled = !atRoot && !loading,
                    modifier = Modifier.size(36.dp),
                ) {
                    Icon(
                        imageVector = Icons.Default.KeyboardArrowUp,
                        contentDescription = "上一级",
                        tint = if (atRoot) colors.secondaryContent else colors.content,
                        modifier = Modifier.size(20.dp),
                    )
                }
                Text(
                    text = path,
                    style = GlasmioTheme.typography.bodyMedium,
                    color = colors.secondaryContent,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f),
                )
            }
            Text(
                text = hint,
                style = GlasmioTheme.typography.bodySmall,
                color = colors.secondaryContent,
                modifier = Modifier.padding(top = 2.dp, bottom = 8.dp),
            )
            Box(
                Modifier
                    .fillMaxWidth()
                    .weight(1f)
                    .clip(RoundedCornerShape(14.dp)),
                contentAlignment = Alignment.Center,
            ) {
                when {
                    loading -> Column(horizontalAlignment = Alignment.CenterHorizontally) {
                        CircularProgressIndicator(
                            modifier = Modifier.size(22.dp),
                            strokeWidth = 2.dp,
                            color = colors.secondaryContent,
                        )
                        Spacer(Modifier.height(8.dp))
                        Text(
                            text = "正在读取…",
                            style = GlasmioTheme.typography.bodySmall,
                            color = colors.secondaryContent,
                        )
                    }
                    error != null -> Text(
                        text = error.orEmpty(),
                        style = GlasmioTheme.typography.bodySmall,
                        color = AtlasColors.Danger,
                        maxLines = 3,
                        overflow = TextOverflow.Ellipsis,
                    )
                    visible.isEmpty() -> Column(horizontalAlignment = Alignment.CenterHorizontally) {
                        Text(
                            text = "这个文件夹里没有可用文件",
                            style = GlasmioTheme.typography.bodyMedium,
                            color = colors.secondaryContent,
                        )
                        Spacer(Modifier.height(4.dp))
                        Text(
                            text = "支持：${suffixes.joinToString(" ")}",
                            style = GlasmioTheme.typography.bodySmall,
                            color = colors.secondaryContent,
                        )
                    }
                    else -> LazyColumn(Modifier.fillMaxWidth()) {
                        items(visible, key = { it.path }) { entry ->
                            FilePickerRow(
                                entry = entry,
                                isDirectory = entry.isDirectory,
                                onClick = {
                                    if (entry.isDirectory) path = entry.path else onPick(entry)
                                },
                            )
                        }
                    }
                }
            }
            Spacer(Modifier.height(12.dp))
            GlasmioButton(onClick = onDismiss, modifier = Modifier.fillMaxWidth()) { Text("取消") }
            }
        }
    }
}

@Composable
private fun FilePickerRow(entry: FileEntry, isDirectory: Boolean, onClick: () -> Unit) {
    val colors = LocalGlassColors.current
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clickable(onClick = onClick)
            .padding(vertical = 9.dp, horizontal = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(
            modifier = Modifier
                .size(32.dp)
                .clip(RoundedCornerShape(10.dp))
                .background(if (isDirectory) AtlasColors.Info.copy(alpha = 0.14f) else AtlasColors.Success.copy(alpha = 0.14f)),
            contentAlignment = Alignment.Center,
        ) {
            Icon(
                imageVector = if (isDirectory) Icons.Default.Folder else Icons.Default.Description,
                contentDescription = null,
                tint = if (isDirectory) AtlasColors.Info else AtlasColors.Success,
                modifier = Modifier.size(18.dp),
            )
        }
        Spacer(Modifier.width(10.dp))
        Column(Modifier.weight(1f)) {
            Text(
                text = entry.name,
                style = GlasmioTheme.typography.bodyMedium,
                color = colors.content,
                fontWeight = FontWeight.Medium,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                text = if (isDirectory) "文件夹" else FileBrowserMath.formatFileSize(entry.sizeBytes),
                style = GlasmioTheme.typography.bodySmall,
                color = colors.secondaryContent,
            )
        }
    }
}
