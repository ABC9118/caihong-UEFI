package com.caihong.flashshell.ui.manage

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.engine.MirrorProbe
import com.caihong.flashshell.ui.designsystem.pageRecorder
import com.caihong.flashshell.ui.isWideWindow
import com.caihong.flashshell.ui.shell.ShellTopBar
import io.github.suqi8.coui.kmp.basic.BasicComponent
import io.github.suqi8.coui.kmp.basic.COUIScrollBehavior
import io.github.suqi8.coui.kmp.basic.Card
import io.github.suqi8.coui.kmp.basic.CardListGroup
import io.github.suqi8.coui.kmp.basic.Scaffold
import io.github.suqi8.coui.kmp.basic.SegmentButton
import io.github.suqi8.coui.kmp.basic.SnackbarHost
import io.github.suqi8.coui.kmp.basic.SnackbarHostState
import io.github.suqi8.coui.kmp.basic.Text
import io.github.suqi8.coui.kmp.basic.TextButton
import io.github.suqi8.coui.kmp.basic.TopTips
import io.github.suqi8.coui.kmp.basic.rememberTopAppBarState
import io.github.suqi8.coui.kmp.overlay.OverlayDialog
import io.github.suqi8.coui.kmp.overlay.OverlaySecurityDialog
import io.github.suqi8.coui.kmp.preference.ArrowPreference
import io.github.suqi8.coui.kmp.preference.PreferenceCategory
import io.github.suqi8.coui.kmp.theme.COUITheme
import kotlinx.coroutines.launch

/**
 * 管理模式（v0.2 批 1：SegmentButton 新样式 + 安卓/Windows 操作分组）。
 * · 探针页：root 授权测试 / GPT 详情（root 门控）/ 镜像连接测试（不变）；
 * · 操作页：安卓操作（GPT 备份引导 / 镜像延迟测试 / UEFI 只读说明）+
 *   Windows 操作（NTFS 修复 / 9008 教程）；默认启动槽操作按用户裁定删除；
 * · 状态显示迁首页（本页=管理工作，非显示工作）。
 */
@Composable
fun ManageScreen(onDemo: (String) -> Unit, snackbarHostState: SnackbarHostState) {
    val wide = isWideWindow()
    var tab by rememberSaveable { mutableIntStateOf(0) }
    var showNtfs by rememberSaveable { mutableStateOf(false) }
    var show9008 by rememberSaveable { mutableStateOf(false) }
    var showBackup by rememberSaveable { mutableStateOf(false) }
    val scrollBehavior = COUIScrollBehavior(rememberTopAppBarState())
    val scope = rememberCoroutineScope()
    val mirrorResults = remember { mutableStateListOf<MirrorLatencyRow>() }
    var testingMirrors by remember { mutableStateOf(false) }

    // stringResource 仅 Composable 上下文可调用；协程回调内消费的文案在此预取
    // （模板闭包捕获，launch 内只做数据填充——CI 第八轮纪律）。
    val httpsOnlyText = stringResource(R.string.probe_mirror_https_only)
    val ntfsDone = stringResource(R.string.manage_ntfs_done)

    fun testMirrors() {
        testingMirrors = true
        scope.launch {
            mirrorResults.clear()
            GITHUB_ENDPOINTS.forEach { ep ->
                val row = when (val r = MirrorProbe.test(ep)) {
                    is MirrorProbe.Result.Ok -> MirrorLatencyRow(ep, "${r.millis} ms · HTTP ${r.code}", true)
                    is MirrorProbe.Result.Fail -> MirrorLatencyRow(ep, r.message, false)
                    MirrorProbe.Result.InvalidUrl -> MirrorLatencyRow(ep, httpsOnlyText, false)
                }
                mirrorResults += row
            }
            testingMirrors = false
        }
    }

    Scaffold(
        topBar = { ShellTopBar(title = stringResource(R.string.manage_title), wide = wide, scrollBehavior = scrollBehavior) },
        snackbarHost = { SnackbarHost(state = snackbarHostState) },
    ) { padding ->
        LazyColumn(
            modifier = Modifier
                .fillMaxSize()
                .pageRecorder()
                .nestedScroll(scrollBehavior.nestedScrollConnection),
            contentPadding = PaddingValues(start = 16.dp, end = 16.dp, top = 8.dp, bottom = 24.dp),
        ) {
            item {
                SegmentButton(
                    items = listOf(
                        stringResource(R.string.tab_probe),
                        stringResource(R.string.tab_ops),
                    ),
                    selectedIndex = tab,
                    onSelectedIndexChange = { tab = it },
                    modifier = Modifier.fillMaxWidth().padding(bottom = 8.dp),
                )
            }
            when (tab) {
                0 -> {
                    item { RootProbePanel(onDemo, snackbarHostState) }
                    item { GptProbePanel(onDemo, snackbarHostState) }
                    item { MirrorProbePanel(onDemo, snackbarHostState) }
                }
                else -> {
                    // region 安卓操作
                    item { PreferenceCategory(title = stringResource(R.string.manage_group_android)) }
                    item {
                        Card(modifier = Modifier.padding(bottom = 16.dp)) {
                            CardListGroup {
                                item {
                                    ArrowPreference(
                                        title = stringResource(R.string.manage_gpt_backup),
                                        summary = stringResource(R.string.manage_gpt_backup_summary),
                                        onClick = { showBackup = true },
                                        holdDownState = showBackup,
                                    )
                                }
                                item {
                                    BasicComponent(
                                        title = stringResource(R.string.manage_mirror_test),
                                        summary = if (mirrorResults.isEmpty()) {
                                            stringResource(R.string.probe_mirror_idle)
                                        } else {
                                            stringResource(R.string.mirror_results_count, mirrorResults.size)
                                        },
                                        endActions = {
                                            TextButton(
                                                text = if (testingMirrors) {
                                                    stringResource(R.string.probe_mirror_testing)
                                                } else {
                                                    stringResource(R.string.manage_mirror_test_btn)
                                                },
                                                onClick = { testMirrors() },
                                            )
                                        },
                                    )
                                }
                                mirrorResults.forEachIndexed { i, row ->
                                    item(key = "mr$i") {
                                        BasicComponent(
                                            title = row.url,
                                            summary = row.summary,
                                            endActions = {
                                                Text(
                                                    text = if (row.ok) "✓" else "✗",
                                                    style = COUITheme.textStyles.bodyS,
                                                    color = if (row.ok) COUITheme.colorScheme.success
                                                    else COUITheme.colorScheme.error,
                                                )
                                            },
                                        )
                                    }
                                }
                                item {
                                    BasicComponent(
                                        title = stringResource(R.string.manage_uefi_items),
                                        summary = stringResource(R.string.manage_uefi_readonly),
                                        enabled = false,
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
                    // endregion

                    // region Windows 操作
                    item { PreferenceCategory(title = stringResource(R.string.manage_group_windows)) }
                    item {
                        Card(modifier = Modifier.padding(bottom = 16.dp)) {
                            CardListGroup {
                                item {
                                    ArrowPreference(
                                        title = stringResource(R.string.manage_ntfs_fix),
                                        summary = "目标：windows 分区（sda17，fixture）",
                                        onClick = { showNtfs = true },
                                        holdDownState = showNtfs,
                                    )
                                }
                                item {
                                    ArrowPreference(
                                        title = stringResource(R.string.manage_9008),
                                        summary = "教程与救砖技能提示（mock）",
                                        onClick = { show9008 = true },
                                        holdDownState = show9008,
                                    )
                                }
                            }
                        }
                    }
                    // endregion
                }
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

    OverlayDialog(
        show = showBackup,
        title = stringResource(R.string.manage_gpt_backup),
        summary = stringResource(R.string.manage_gpt_backup_summary),
        onDismissRequest = { showBackup = false },
    ) {
        Column {
            Spacer(Modifier.height(4.dp))
            TextButton(
                text = stringResource(R.string.done),
                onClick = { showBackup = false },
                modifier = Modifier.fillMaxWidth(),
            )
        }
    }
}

/** 镜像延迟测试行（镜像站 URL → 延迟/响应码；失败=原始消息）。 */
private data class MirrorLatencyRow(val url: String, val summary: String, val ok: Boolean)
