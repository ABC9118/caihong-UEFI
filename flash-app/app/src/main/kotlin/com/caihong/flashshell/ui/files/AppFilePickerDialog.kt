package com.caihong.flashshell.ui.files

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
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
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.data.FileBrowserMath
import com.caihong.flashshell.data.FileBrowserRepository
import com.caihong.flashshell.data.FileEntry
import com.caihong.flashshell.engine.RootResult
import com.caihong.flashshell.ui.designsystem.AtlasColors
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.ui.GlasmioAlertButtonRole
import io.github.neoruaa.glasmio.ui.GlasmioAlertButtonSpec
import io.github.neoruaa.glasmio.ui.GlasmioAlertDialog
import io.github.neoruaa.glasmio.ui.GlasmioListRow
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/**
 * 应用内文件浏览器（自家文件管理器口径，不用系统选择器）：从内部存储根开始浏览，
 * 只列出文件夹与后缀匹配的文件，点文件即选中。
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
    var entries by remember { mutableStateOf<List<FileEntry>?>(null) }
    var error by remember { mutableStateOf<String?>(null) }
    val atRoot = FileBrowserMath.normalizeAbsolutePath(path) ==
        FileBrowserMath.normalizeAbsolutePath(FileBrowserMath.InternalStorageRoot)
    val lowerSuffixes = suffixes.map { it.lowercase() }

    LaunchedEffect(path) {
        entries = null
        error = null
        when (val result = withContext(Dispatchers.IO) { FileBrowserRepository.listDirectory(path) }) {
            is RootResult.Ok -> entries = FileBrowserMath.parseDirectoryListing(result.stdout)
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

    val visible = entries?.filter { entry ->
        entry.isDirectory || lowerSuffixes.any { entry.name.lowercase().endsWith(it) }
    }.orEmpty()

    GlasmioAlertDialog(
        onDismissRequest = onDismiss,
        title = title,
        content = {
            Row(verticalAlignment = Alignment.CenterVertically) {
                IconButton(
                    onClick = {
                        FileBrowserMath.parentPath(FileBrowserMath.normalizeAbsolutePath(path))
                            ?.let { path = it }
                    },
                    enabled = !atRoot,
                    modifier = Modifier.size(34.dp),
                ) {
                    Icon(
                        imageVector = Icons.Default.KeyboardArrowUp,
                        contentDescription = "上一级",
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
                text = hint,
                style = GlasmioTheme.typography.bodySmall,
                color = colors.secondaryContent,
                modifier = Modifier.padding(top = 4.dp),
            )
            Spacer(Modifier.height(8.dp))
            Box(
                Modifier.fillMaxWidth().height(260.dp),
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
                    visible.isEmpty() -> Column(horizontalAlignment = Alignment.CenterHorizontally) {
                        Text(
                            text = "这里没有可用的文件",
                            style = GlasmioTheme.typography.bodyMedium,
                            color = colors.secondaryContent,
                        )
                        Text(
                            text = "支持：${suffixes.joinToString(" ")}",
                            style = GlasmioTheme.typography.bodySmall,
                            color = colors.secondaryContent,
                        )
                    }
                    else -> LazyColumn(Modifier.fillMaxWidth()) {
                        items(visible, key = { it.path }) { entry ->
                            if (entry.isDirectory) {
                                GlasmioListRow(
                                    title = entry.name,
                                    leading = {
                                        Icon(
                                            imageVector = Icons.Default.Folder,
                                            contentDescription = null,
                                            tint = AtlasColors.Info,
                                            modifier = Modifier.size(19.dp),
                                        )
                                    },
                                    onClick = { path = entry.path },
                                )
                            } else {
                                GlasmioListRow(
                                    title = entry.name,
                                    subtitle = FileBrowserMath.formatFileSize(entry.sizeBytes),
                                    leading = {
                                        Icon(
                                            imageVector = Icons.Default.Description,
                                            contentDescription = null,
                                            tint = AtlasColors.Success,
                                            modifier = Modifier.size(19.dp),
                                        )
                                    },
                                    onClick = { onPick(entry) },
                                )
                            }
                        }
                    }
                }
            }
        },
        buttons = listOf(
            GlasmioAlertButtonSpec(
                label = "取消",
                onClick = onDismiss,
                role = GlasmioAlertButtonRole.Cancel,
            ),
        ),
    )
}

/** 文件选择按钮下方的当前选择行（文件名 + 大小）。 */
@Composable
fun PickedFileLine(name: String?, sizeBytes: Long?) {
    if (name == null) return
    Text(
        text = if (sizeBytes != null) "$name · ${FileBrowserMath.formatFileSize(sizeBytes)}" else name,
        style = GlasmioTheme.typography.bodyMedium,
        fontWeight = FontWeight.SemiBold,
    )
}
