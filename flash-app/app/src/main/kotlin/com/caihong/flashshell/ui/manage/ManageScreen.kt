package com.caihong.flashshell.ui.manage

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Build
import androidx.compose.material.icons.filled.Info
import androidx.compose.material.icons.filled.Lock
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material.icons.filled.Storage
import androidx.compose.material.icons.filled.Warning
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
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
import io.github.neoruaa.glasmio.ui.GlasmioSegmentedControl
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

@Composable
fun ManageScreen() {
    var scope by rememberSaveable { mutableIntStateOf(0) }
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
                when (val result = RootExec.run(RootCommand.SgdiskPrint)) {
                    is RootResult.Ok ->
                        LivePartitionSource.parseSgdiskPrint(result.stdout)?.entries?.size
                    else -> null
                }
            }
            gptSummary = if (count == null) gptReadback else gptCountFmt.format(count)
        }
    }

    AtlasPage(
        title = stringResource(R.string.manage_title),
        subtitle = stringResource(R.string.manage_subtitle),
        actions = {
            GlasmioSegmentedControl(
                items = listOf(
                    0 to stringResource(R.string.manage_group_android),
                    1 to stringResource(R.string.manage_group_windows),
                ),
                selected = scope,
                onSelected = { scope = it },
                modifier = Modifier.widthIn(max = 320.dp),
            )
        },
    ) {
        item(key = "manage-content") {
            if (scope == 0) {
                AndroidActions(
                    rootSummary = rootSummary,
                    gptSummary = gptSummary,
                    rootOk = rootOk,
                    onRootTest = ::rootTest,
                    onGptRead = ::gptReadback,
                )
            } else {
                WindowsActions()
            }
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
) {
    val colors = io.github.neoruaa.glasmio.core.LocalGlassColors.current
    Column(Modifier.fillMaxWidth().padding(top = 4.dp)) {
        AtlasSectionLabel(stringResource(R.string.manage_available))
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
        AtlasSectionLabel(stringResource(R.string.manage_reference))
        GlasmioGroupedList {
            AtlasActionRow(
                title = stringResource(R.string.manage_uefi_title),
                summary = stringResource(R.string.manage_uefi_summary),
                icon = Icons.Default.Settings,
                tone = colors.secondaryContent,
                status = stringResource(R.string.manage_read_only),
                showTopSeparator = false,
                onClick = null,
            )
            AtlasActionRow(
                title = stringResource(R.string.manage_gpt_backup),
                summary = stringResource(R.string.manage_gpt_backup_summary_short),
                icon = Icons.Default.Info,
                tone = AtlasColors.Warning,
                status = stringResource(R.string.manage_coming_soon),
                onClick = null,
            )
        }
    }
}

@Composable
private fun WindowsActions() {
    Column(Modifier.fillMaxWidth().padding(top = 4.dp)) {
        AtlasSectionLabel(stringResource(R.string.manage_coming_soon))
        GlasmioGroupedList {
            AtlasActionRow(
                title = stringResource(R.string.manage_ntfs_title),
                summary = stringResource(R.string.manage_ntfs_summary_short),
                icon = Icons.Default.Build,
                tone = AtlasColors.Windows,
                status = stringResource(R.string.manage_coming_soon),
                showTopSeparator = false,
                onClick = null,
            )
            AtlasActionRow(
                title = stringResource(R.string.manage_9008),
                summary = stringResource(R.string.manage_9008_summary_short),
                icon = Icons.Default.Warning,
                tone = AtlasColors.Warning,
                status = stringResource(R.string.manage_coming_soon),
                onClick = null,
            )
        }
    }
}
