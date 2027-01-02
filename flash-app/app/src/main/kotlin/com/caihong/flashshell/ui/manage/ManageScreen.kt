package com.caihong.flashshell.ui.manage

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Build
import androidx.compose.material.icons.filled.Info
import androidx.compose.material.icons.filled.Lock
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.filled.Storage
import androidx.compose.material.icons.filled.Warning
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootProbe
import com.caihong.flashshell.engine.RootResult
import com.caihong.flashshell.ui.designsystem.AtlasActionRow
import com.caihong.flashshell.ui.designsystem.AtlasColors
import com.caihong.flashshell.ui.designsystem.AtlasPage
import com.caihong.flashshell.ui.designsystem.AtlasSectionLabel
import io.github.neoruaa.glasmio.ui.GlasmioGroupedList
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/**
 * 管理页只承载动作与动作前规划；安卓/Windows 范围切换已并入壳顶栏子菜单
 * （ShellApp 的 manage.scope GlasmioMenu），页面只读 scope，不再放内嵌分段控件。
 */
@Composable
fun ManageScreen(onNavigate: (String) -> Unit) {
    var rootSummary by remember { mutableStateOf<String?>(null) }
    var gptSummary by remember { mutableStateOf<String?>(null) }
    val coroutineScope = rememberCoroutineScope()

    val rootOk = stringResource(R.string.probe_root_ok)
    val rootDenied = stringResource(R.string.probe_root_denied)
    val rootFailed = stringResource(R.string.probe_root_failed)
    val gptReadback = stringResource(R.string.gpt_readback)
    val gptCountFmt = stringResource(R.string.manage_gpt_readback_count)

    fun rootTest() {
        coroutineScope.launch {
            val result = withContext(Dispatchers.IO) { RootProbe.verify() }
            rootSummary = when (result) {
                is RootResult.Ok -> rootOk
                is RootResult.Denied -> rootDenied
                is RootResult.Failed -> rootFailed
            }
        }
    }

    fun gptReadback() {
        coroutineScope.launch {
            val count = withContext(Dispatchers.IO) {
                LivePartitionSource.readAllGpt()
                    .takeIf { it.isNotEmpty() }
                    ?.sumOf { it.entries.size }
            }
            gptSummary = if (count == null) gptReadback else gptCountFmt.format(count)
        }
    }

    AtlasPage(
        title = stringResource(R.string.manage_title),
        subtitle = stringResource(R.string.manage_subtitle),
    ) {
        item(key = "manage-general") {
            Column(Modifier.fillMaxWidth().padding(top = 4.dp)) {
                AtlasSectionLabel(stringResource(R.string.manage_group_general))
                GlasmioGroupedList {
                    AtlasActionRow(
                        title = stringResource(R.string.manage_disk_title),
                        summary = stringResource(R.string.manage_disk_summary),
                        icon = Icons.Default.Storage,
                        tone = AtlasColors.Info,
                        showTopSeparator = false,
                        onClick = { onNavigate(DISK_MANAGER_KEY) },
                    )
                }
            }
        }
        item(key = "manage-android") {
            AndroidActions(
                rootSummary = rootSummary,
                gptSummary = gptSummary,
                rootOk = rootOk,
                onRootTest = ::rootTest,
                onGptRead = ::gptReadback,
                onNavigate = onNavigate,
            )
        }
        item(key = "manage-windows") {
            WindowsActions()
        }
    }
}

@Composable
private fun AndroidActions(
    rootSummary: String?,
    gptSummary: String?,
    rootOk: String,
    onRootTest: () -> Unit,
    onGptRead: () -> Unit,
    onNavigate: (String) -> Unit,
) {
    val colors = io.github.neoruaa.glasmio.core.LocalGlassColors.current
    Column(Modifier.fillMaxWidth().padding(top = 4.dp)) {
        AtlasSectionLabel(stringResource(R.string.manage_group_android))
        Spacer(Modifier.height(4.dp))
        AtlasSectionLabel(stringResource(R.string.manage_group_checks))
        GlasmioGroupedList {
            AtlasActionRow(
                title = stringResource(R.string.manage_root_title),
                summary = rootSummary ?: stringResource(R.string.manage_root_summary),
                icon = Icons.Default.Lock,
                tone = AtlasColors.Android,
                status = when {
                    rootSummary == null -> stringResource(R.string.manage_run)
                    rootSummary == rootOk -> stringResource(R.string.manage_ok)
                    else -> stringResource(R.string.manage_review)
                },
                showTopSeparator = false,
                onClick = onRootTest,
            )
            AtlasActionRow(
                title = stringResource(R.string.manage_gpt_title),
                summary = gptSummary ?: stringResource(R.string.manage_gpt_summary),
                icon = Icons.Default.Storage,
                tone = AtlasColors.Super,
                status = if (gptSummary == null) {
                    stringResource(R.string.manage_run)
                } else {
                    stringResource(R.string.manage_ok)
                },
                onClick = onGptRead,
            )
        }
        Spacer(Modifier.height(18.dp))
        AtlasSectionLabel(stringResource(R.string.manage_group_recovery))
        GlasmioGroupedList {
            AtlasActionRow(
                title = stringResource(R.string.manage_uefi_title),
                summary = stringResource(R.string.manage_uefi_summary),
                icon = Icons.Default.Settings,
                tone = colors.secondaryContent,
                trailing = stringResource(R.string.manage_read_only),
                showTopSeparator = false,
                // 批 5：激活只读详情（Manage tab 内 push，ShellApp '#' 前缀路由）。
                onClick = { onNavigate(UEFI_DETAIL_KEY) },
            )
            AtlasActionRow(
                title = stringResource(R.string.manage_gpt_backup),
                summary = stringResource(R.string.manage_gpt_backup_summary_short),
                icon = Icons.Default.Info,
                tone = AtlasColors.Warning,
                trailing = stringResource(R.string.manage_coming_soon),
                onClick = null,
            )
        }
    }
}

@Composable
private fun WindowsActions() {
    Column(Modifier.fillMaxWidth().padding(top = 4.dp)) {
        AtlasSectionLabel(stringResource(R.string.manage_group_windows))
        Spacer(Modifier.height(4.dp))
        AtlasSectionLabel(stringResource(R.string.manage_group_recovery))
        GlasmioGroupedList {
            AtlasActionRow(
                title = stringResource(R.string.manage_ntfs_title),
                summary = stringResource(R.string.manage_ntfs_summary_short),
                icon = Icons.Default.Build,
                tone = AtlasColors.Windows,
                trailing = stringResource(R.string.manage_coming_soon),
                showTopSeparator = false,
                onClick = null,
            )
            AtlasActionRow(
                title = stringResource(R.string.manage_9008),
                summary = stringResource(R.string.manage_9008_summary_short),
                icon = Icons.Default.Warning,
                tone = AtlasColors.Warning,
                trailing = stringResource(R.string.manage_coming_soon),
                onClick = null,
            )
        }
    }
}

/** UEFI 启动项详情的 detail 路由键（Manage tab 内 push）。 */
private const val UEFI_DETAIL_KEY = "Manage#uefi"

/** 磁盘管理入口（Manage tab 内 push）。 */
private const val DISK_MANAGER_KEY = "Manage#disk"
