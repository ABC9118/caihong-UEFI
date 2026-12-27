package com.caihong.flashshell.ui.manage

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.material3.SnackbarHostState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.PartitionFixture
import com.caihong.flashshell.engine.ProbeState
import com.caihong.flashshell.ui.isWideWindow
import io.github.suqi8.coui.kmp.basic.BasicComponent
import io.github.suqi8.coui.kmp.basic.Card
import io.github.suqi8.coui.kmp.basic.CardListGroup
import io.github.suqi8.coui.kmp.basic.COUIScrollBehavior
import io.github.suqi8.coui.kmp.basic.PreferenceCategory
import io.github.suqi8.coui.kmp.basic.Scaffold
import io.github.suqi8.coui.kmp.basic.SmallTopAppBar
import io.github.suqi8.coui.kmp.basic.SnackbarHost
import io.github.suqi8.coui.kmp.basic.TabRowWithContour
import io.github.suqi8.coui.kmp.basic.Text
import io.github.suqi8.coui.kmp.basic.TextButton
import io.github.suqi8.coui.kmp.basic.TopAppBar
import io.github.suqi8.coui.kmp.basic.TopTips
import io.github.suqi8.coui.kmp.basic.rememberTopAppBarState
import io.github.suqi8.coui.kmp.layout.DialogButtonBarAction
import io.github.suqi8.coui.kmp.layout.ListDialogItem
import io.github.suqi8.coui.kmp.overlay.OverlayDialog
import io.github.suqi8.coui.kmp.overlay.OverlaySecurityDialog
import io.github.suqi8.coui.kmp.overlay.OverlaySingleChoiceDialog
import io.github.suqi8.coui.kmp.preference.ArrowPreference
import io.github.suqi8.coui.kmp.preference.PreferenceCategory
import io.github.suqi8.coui.kmp.theme.COUITheme

/**
 * 管理模式（0.1：状态/探针/操作三 Tab）。
 * · 状态=只读摘要（GPT 读回行 root 探针成功后出现）；
 * · 探针=root 授权测试 / GPT 详情（root 门控）/ 镜像连接测试；
 * · 操作=安全确认 mock（NTFS 修复/默认启动槽/9008；UEFI 变量面置灰如实标注）。
 */
@Composable
fun ManageScreen(onDemo: (String) -> Unit, snackbarHostState: SnackbarHostState) {
    val wide = isWideWindow()
    val scroll = remember { COUIScrollBehavior(rememberTopAppBarState()) }
    var tab by rememberSaveable { mutableIntStateOf(0) }
    var showNtfs by rememberSaveable { mutableStateOf(false) }
    var showSlot by rememberSaveable { mutableStateOf(false) }
    var show9008 by rememberSaveable { mutableStateOf(false) }
    var slotIndex by rememberSaveable { mutableIntStateOf(0) }

    val slotAndroid = stringResource(R.string.manage_slot_android)
    val slotWindows = stringResource(R.string.manage_slot_windows)
    val ntfsDone = stringResource(R.string.manage_ntfs_done)
    val slotDone = stringResource(R.string.slot_done)

    Scaffold(
        topBar = {
            if (wide) {
                SmallTopAppBar(title = stringResource(R.string.manage_title))
            } else {
                TopAppBar(
                    title = stringResource(R.string.manage_title),
                    largeTitle = stringResource(R.string.manage_title),
                    scrollBehavior = scroll,
                )
            }
        },
        snackbarHost = { SnackbarHost(state = snackbarHostState) },
    ) { padding ->
        Column(Modifier.fillMaxSize().padding(padding)) {
            TabRowWithContour(
                tabs = listOf(
                    stringResource(R.string.tab_status),
                    stringResource(R.string.tab_probe),
                    stringResource(R.string.tab_ops),
                ),
                selectedTabIndex = tab,
                onTabSelected = { tab = it },
                modifier = Modifier.padding(bottom = 8.dp),
            )
            when (tab) {
                0 -> statusTab()
                1 -> probeTab(onDemo, snackbarHostState)
                else -> opsTab(
                    showNtfs = showNtfs,
                    showSlot = showSlot,
                    show9008 = show9008,
                    onNtfs = { showNtfs = true },
                    onSlot = { showSlot = true },
                    on9008 = { show9008 = true },
                )
            }
        }
    }

    OverlaySecurityDialog(
        show = showNtfs,
        title = stringResource(R.string.manage_ntfs_fix),
        summary = "目标：windows 分区（sda17，fixture）。",
        statement = stringResource(R.string.ntfs_statement),
        statementLinkText = "ntfsfix",
        checkboxText = "我已了解风险，不再提醒",
        onConfirm = { onDemo(ntfsDone) },
        onCancel = { showNtfs = false },
    )

    OverlaySingleChoiceDialog(
        show = showSlot,
        title = stringResource(R.string.manage_slot_switch),
        items = listOf(
            ListDialogItem(text = slotAndroid),
            ListDialogItem(text = slotWindows),
        ),
        selectedIndex = slotIndex,
        onSelectedIndexChange = { slotIndex = it },
        negative = DialogButtonBarAction(text = stringResource(R.string.cancel)) { showSlot = false },
        positive = DialogButtonBarAction(
            text = stringResource(R.string.confirm),
            recommended = true,
        ) {
            showSlot = false
            onDemo(slotDone + if (slotIndex == 0) slotAndroid else slotWindows)
        },
        onDismissRequest = { showSlot = false },
    )

    OverlayDialog(
        show = show9008,
        title = stringResource(R.string.manage_9008),
        summary = "EDL 9008 救砖需电脑 + 工具，本 App 仅做提示与教程跳转（mock）。",
        onDismissRequest = { show9008 = false },
    ) {
        TextButton(
            text = stringResource(R.string.done),
            onClick = { show9008 = false },
            modifier = Modifier.fillMaxWidth(),
        )
    }
}

// region 状态 Tab（只读摘要）

private fun androidx.compose.foundation.lazy.LazyListScope.statusCards() {
    item { PreferenceCategory(title = stringResource(R.string.manage_table_summary)) }
    item {
        Card(modifier = Modifier.padding(bottom = 16.dp)) {
            CardListGroup {
                item { BasicComponent(title = stringResource(R.string.label_disk_total), summary = PartitionFixture.Disk.TOTAL_SUMMARY) }
                item { BasicComponent(title = stringResource(R.string.label_partition_count), summary = PartitionFixture.Disk.PART_COUNT_SUMMARY) }
                item { BasicComponent(title = stringResource(R.string.label_tail_free), summary = PartitionFixture.Disk.TAIL_FREE_SUMMARY) }
                item { BasicComponent(title = "GPT", summary = PartitionFixture.Disk.GPT_SUMMARY) }
            }
        }
    }
    item { PreferenceCategory(title = stringResource(R.string.manage_windows_usage)) }
    item {
        Card(modifier = Modifier.padding(bottom = 16.dp)) {
            CardListGroup {
                item { BasicComponent(title = stringResource(R.string.label_total), summary = PartitionFixture.WindowsVolume.TOTAL_SUMMARY) }
                item { BasicComponent(title = stringResource(R.string.label_vol_tail_margin), summary = PartitionFixture.WindowsVolume.TAIL_MARGIN_SUMMARY) }
                item { BasicComponent(title = stringResource(R.string.label_read_channel), summary = PartitionFixture.WindowsVolume.READ_CHANNEL) }
                item { BasicComponent(title = stringResource(R.string.label_status), summary = PartitionFixture.WindowsVolume.STATUS_SUMMARY) }
            }
        }
    }
    if (ProbeState.gptSummaryText != null) {
        item {
            PreferenceCategory(title = stringResource(R.string.gpt_readback))
            Card(modifier = Modifier.padding(bottom = 16.dp)) {
                CardListGroup {
                    item {
                        BasicComponent(
                            title = stringResource(R.string.gpt_readback),
                            summary = ProbeState.gptSummaryText ?: "",
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun statusTab() {
    LazyColumn(
        modifier = Modifier.fillMaxSize(),
        contentPadding = PaddingValues(start = 16.dp, end = 16.dp, top = 8.dp, bottom = 24.dp),
    ) {
        statusCards()
    }
}

// endregion

// region 探针 Tab

@Composable
private fun probeTab(onDemo: (String) -> Unit, snackbarHostState: SnackbarHostState) {
    LazyColumn(
        modifier = Modifier.fillMaxSize(),
        contentPadding = PaddingValues(start = 16.dp, end = 16.dp, top = 8.dp, bottom = 24.dp),
    ) {
        item { RootProbePanel(onDemo, snackbarHostState) }
        item { GptProbePanel(onDemo, snackbarHostState) }
        item { MirrorProbePanel(onDemo, snackbarHostState) }
    }
}

// endregion

// region 操作 Tab（安全确认 mock）

private fun androidx.compose.foundation.lazy.LazyListScope.opsCards(
    showNtfs: Boolean,
    showSlot: Boolean,
    show9008: Boolean,
    onNtfs: () -> Unit,
    onSlot: () -> Unit,
    on9008: () -> Unit,
) {
    item { PreferenceCategory(title = stringResource(R.string.manage_actions)) }
    item {
        Card(modifier = Modifier.padding(bottom = 16.dp)) {
            CardListGroup {
                item {
                    ArrowPreference(
                        title = stringResource(R.string.manage_ntfs_fix),
                        summary = "目标：windows 分区（sda17，fixture）",
                        onClick = onNtfs,
                        holdDownState = showNtfs,
                    )
                }
                item {
                    ArrowPreference(
                        title = stringResource(R.string.manage_slot_switch),
                        summary = "CHSB 请求页 target 写入（mock）",
                        onClick = onSlot,
                        holdDownState = showSlot,
                        endActions = {
                            Text(
                                text = "_b",
                                style = COUITheme.textStyles.bodyS,
                                color = COUITheme.colorScheme.labelSecondary,
                            )
                        },
                    )
                }
                item {
                    BasicComponent(
                        title = stringResource(R.string.manage_uefi_items),
                        summary = stringResource(R.string.manage_uefi_readonly),
                        enabled = false,
                    )
                }
                item {
                    ArrowPreference(
                        title = stringResource(R.string.manage_9008),
                        summary = "教程与救砖技能提示（mock）",
                        onClick = on9008,
                        holdDownState = show9008,
                    )
                }
            }
        }
    }
    item {
        TopTips(
            text = stringResource(R.string.manage_uefi_readonly),
            modifier = Modifier.padding(bottom = 16.dp),
        )
    }
}

@Composable
private fun opsTab(
    showNtfs: Boolean,
    showSlot: Boolean,
    show9008: Boolean,
    onNtfs: () -> Unit,
    onSlot: () -> Unit,
    on9008: () -> Unit,
) {
    LazyColumn(
        modifier = Modifier.fillMaxSize(),
        contentPadding = PaddingValues(start = 16.dp, end = 16.dp, top = 8.dp, bottom = 24.dp),
    ) {
        opsCards(showNtfs, showSlot, show9008, onNtfs, onSlot, on9008)
    }
}

// endregion
