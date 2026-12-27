package com.caihong.flashshell.ui.flash

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.PartitionFixture
import com.caihong.flashshell.data.PartitionMath
import com.caihong.flashshell.engine.DeviceEngine
import com.caihong.flashshell.engine.FlashEvent
import com.caihong.flashshell.engine.NoopDeviceEngine
import com.caihong.flashshell.ui.ShellSettings
import com.caihong.flashshell.ui.designsystem.pageRecorder
import com.caihong.flashshell.ui.isWideWindow
import com.caihong.flashshell.ui.shell.ShellTopBar
import androidx.compose.ui.state.ToggleableState
import com.caihong.flashshell.ui.partition.LineSeg
import com.caihong.flashshell.ui.partition.PartitionLineView
import io.github.suqi8.coui.kmp.basic.BasicComponent
import io.github.suqi8.coui.kmp.basic.Button
import io.github.suqi8.coui.kmp.basic.Card
import io.github.suqi8.coui.kmp.basic.CardListGroup
import io.github.suqi8.coui.kmp.basic.Checkbox
import io.github.suqi8.coui.kmp.basic.COUIScrollBehavior
import io.github.suqi8.coui.kmp.basic.CompleteState
import io.github.suqi8.coui.kmp.basic.CompleteStateType
import io.github.suqi8.coui.kmp.basic.Icon
import io.github.suqi8.coui.kmp.basic.InstallLoadProgress
import io.github.suqi8.coui.kmp.basic.InstallLoadState
import io.github.suqi8.coui.kmp.basic.InstallLoadStyle
import io.github.suqi8.coui.kmp.basic.LinearProgressIndicator
import io.github.suqi8.coui.kmp.basic.Scaffold
import io.github.suqi8.coui.kmp.basic.SnackbarHost
import io.github.suqi8.coui.kmp.basic.TabRowWithContour
import io.github.suqi8.coui.kmp.basic.Text
import io.github.suqi8.coui.kmp.basic.TextButton
import io.github.suqi8.coui.kmp.basic.TopTips
import io.github.suqi8.coui.kmp.basic.rememberTopAppBarState
import io.github.suqi8.coui.kmp.icon.COUIIcons
import io.github.suqi8.coui.kmp.icon.extended.Ok
import io.github.suqi8.coui.kmp.layout.DialogButtonBar
import io.github.suqi8.coui.kmp.layout.DialogButtonBarAction
import io.github.suqi8.coui.kmp.overlay.OverlayDialog
import io.github.suqi8.coui.kmp.preference.OverlayDropdownPreference
import io.github.suqi8.coui.kmp.preference.PreferenceCategory
import io.github.suqi8.coui.kmp.theme.COUITheme
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch

private enum class Phase { Idle, Running, Done }

private const val SEGMENT_COUNT = 9
private const val CONFIRM_SECONDS = 15

/**
 * 刷写向导（v0.2 批 1：壳顶栏+页记录接线；新流程重做=批 4）。
 * 安全件口径（调研文档 §6）：15s 红色倒计时 + 备份勾选双闸；破坏性确认标题走 error 色槽；
 * 执行中不可取消（对话框外无取消入口）；分阶段进度（数据段百分比 / 零填段速率）。
 */
@Composable
fun FlashWizardScreen(
    settings: ShellSettings,
    onDemo: (String) -> Unit,
    snackbarHostState: io.github.suqi8.coui.kmp.basic.SnackbarHostState,
) {
    val wide = isWideWindow()
    val scrollBehavior = COUIScrollBehavior(rememberTopAppBarState())
    val engine: DeviceEngine = remember { NoopDeviceEngine() }
    val scope = rememberCoroutineScope()

    var step by rememberSaveable { mutableIntStateOf(0) }
    var phase by remember { mutableStateOf(Phase.Idle) }
    var showConfirm by rememberSaveable { mutableStateOf(false) }

    // 执行时间线状态
    var progress by remember { mutableFloatStateOf(0f) }
    var phaseLabel by remember { mutableStateOf("") }
    var rate by remember { mutableFloatStateOf(0f) }
    val logs = remember { mutableStateListOf<String>() }
    val logState = rememberLazyListState()

    // 步骤 1：保留量 + 预算
    var keepGb by rememberSaveable { mutableIntStateOf(150) }
    val budget = remember(keepGb) { PartitionMath.budget(keepGb, PartitionFixture.PARTITIONS[13].sizeBytes) }

    // 步骤 0：分卷下载 mock
    val segUi = remember {
        mutableStateListOf(*Array(SEGMENT_COUNT) { SegUi() })
    }

    fun startMockFlash() {
        logs.clear()
        progress = 0f
        phase = Phase.Running
        scope.launch {
            engine.flashEvents().collect { event ->
                when (event) {
                    is FlashEvent.Log -> logs += event.line
                    is FlashEvent.Progress -> {
                        progress = event.fraction
                        phaseLabel = event.phase
                        rate = event.rateMiBs ?: 0f
                    }
                    FlashEvent.Complete -> phase = Phase.Done
                }
            }
        }
    }

    Scaffold(
        topBar = { ShellTopBar(title = stringResource(R.string.flash_title), wide = wide, scrollBehavior = scrollBehavior) },
        snackbarHost = { SnackbarHost(state = snackbarHostState) },
        floatingToolbar = {
            if (phase == Phase.Idle) {
                Row(
                    modifier = Modifier.padding(horizontal = 16.dp, vertical = 12.dp),
                ) {
                    TextButton(
                        text = stringResource(R.string.prev),
                        onClick = { if (step > 0) step-- },
                        enabled = step > 0,
                        modifier = Modifier.weight(1f),
                    )
                    Spacer(Modifier.width(12.dp))
                    Button(
                        onClick = {
                            if (step < 2) step++ else { showConfirm = true }
                        },
                        enabled = step != 2 || budget.ok, // 预算门：不过则「开始刷写」不可点
                        modifier = Modifier.weight(1f),
                    ) {
                        Text(if (step < 2) stringResource(R.string.next) else stringResource(R.string.start_flash))
                    }
                }
            }
        },
    ) { padding ->
        when (phase) {
            Phase.Idle -> LazyColumn(
                modifier = Modifier
                    .fillMaxSize()
                    .pageRecorder()
                    .nestedScroll(scrollBehavior.nestedScrollConnection),
                contentPadding = PaddingValues(start = 16.dp, end = 16.dp, top = 8.dp, bottom = 96.dp),
            ) {
                item {
                    TabRowWithContour(
                        tabs = listOf(
                            stringResource(R.string.step_prepare),
                            stringResource(R.string.step_partition),
                            stringResource(R.string.step_confirm),
                        ),
                        selectedTabIndex = step,
                        onTabSelected = { step = it },
                        modifier = Modifier.padding(bottom = 16.dp),
                    )
                }
                when (step) {
                    0 -> prepareStep(settings, segUi) { index ->
                        // mock 下载：Loading → 就绪
                        segUi[index].loading = true
                        scope.launch {
                            delay(1200)
                            segUi[index].loading = false
                            segUi[index].done = true
                        }
                    }
                    1 -> partitionStep(keepGb, budget) { keepGb = it }
                    2 -> confirmStep(onDemo)
                }
            }

            Phase.Running -> runningPhase(progress, phaseLabel, rate, logs, logState, padding)

            Phase.Done -> donePhase(
                onFinish = {
                    phase = Phase.Idle
                    step = 0
                    showConfirm = false
                },
                padding = padding,
            )
        }
    }

    // 15s 红色二次确认框（调研文档 §5.4/§6）
    if (showConfirm && phase == Phase.Idle) {
        var countdown by rememberSaveable { mutableIntStateOf(CONFIRM_SECONDS) }
        var backupChecked by rememberSaveable { mutableStateOf(false) }
        LaunchedEffect(Unit) {
            while (countdown > 0) {
                delay(1000L)
                countdown--
            }
        }
        OverlayDialog(
            show = showConfirm,
            title = stringResource(R.string.confirm_title),
            titleColor = COUITheme.colorScheme.error,
            summary = stringResource(R.string.confirm_summary),
            onDismissRequest = { showConfirm = false },
            content = {
                Column {
                    Text(
                        text = stringResource(R.string.confirm_statement),
                        style = COUITheme.textStyles.bodyS,
                        color = COUITheme.colorScheme.labelSecondary,
                    )
                    Spacer(Modifier.height(12.dp))
                    Text(
                        text = if (countdown > 0) {
                            stringResource(R.string.confirm_countdown, countdown)
                        } else {
                            stringResource(R.string.confirm_backup)
                        },
                        color = if (countdown > 0) COUITheme.colorScheme.labelSecondary else COUITheme.colorScheme.success,
                    )
                    Spacer(Modifier.height(12.dp))
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Checkbox(
                            state = ToggleableState(backupChecked),
                            onClick = { backupChecked = !backupChecked },
                        )
                        Text(stringResource(R.string.confirm_backup))
                    }
                    Spacer(Modifier.height(12.dp))
                    DialogButtonBar(
                        negative = DialogButtonBarAction(
                            text = stringResource(R.string.cancel),
                            onClick = { showConfirm = false },
                        ),
                        positive = DialogButtonBarAction(
                            text = stringResource(R.string.start_flash),
                            enabled = countdown <= 0 && backupChecked,
                            recommended = true,
                            onClick = {
                                showConfirm = false
                                startMockFlash()
                            },
                        ),
                    )
                }
            },
        )
    }
}

// region 步骤 0：准备（镜像来源 + 分卷清单 mock）

private class SegUi {
    var loading by mutableStateOf(false)
    var done by mutableStateOf(false)
}

private fun androidx.compose.foundation.lazy.LazyListScope.prepareStep(
    settings: ShellSettings,
    segUi: List<SegUi>,
    onSegmentClick: (Int) -> Unit,
) {
    item {
        PreferenceCategory(title = stringResource(R.string.mirror_source))
        Card(modifier = Modifier.padding(bottom = 16.dp)) {
            CardListGroup {
                item {
                    OverlayDropdownPreference(
                        title = stringResource(R.string.mirror_source),
                        items = listOf(
                            stringResource(R.string.mirror_default),
                            stringResource(R.string.mirror_direct),
                        ),
                        selectedIndex = settings.mirrorModeIndex,
                        onSelectedIndexChange = { settings.mirrorModeIndex = it },
                    )
                }
            }
        }
    }
    item {
        PreferenceCategory(title = stringResource(R.string.segments_card))
        Card(modifier = Modifier.padding(bottom = 16.dp)) {
            CardListGroup {
                for (i in 0 until SEGMENT_COUNT) {
                    val ui = segUi[i]
                    item(key = "seg$i") {
                        BasicComponent(
                            title = "windows-img-part-${i + 1}.zst",
                            summary = "sha256 a1b2c3d4…（pin）· 2.1 GiB",
                            endActions = {
                                InstallLoadProgress(
                                    text = when {
                                        ui.loading -> stringResource(R.string.segment_downloading)
                                        ui.done -> stringResource(R.string.segment_ready)
                                        else -> "P$i"
                                    },
                                    onClick = { if (!ui.loading && !ui.done) onSegmentClick(i) },
                                    state = if (ui.loading) InstallLoadState.Loading else InstallLoadState.Idle,
                                    progress = if (ui.done) 1f else 0.35f,
                                    style = InstallLoadStyle.Small,
                                )
                            },
                        )
                    }
                }
            }
        }
    }
}

// endregion

// region 步骤 1：分区（保留量 Stepper + 预算公式门 + 三区线图）

private fun androidx.compose.foundation.lazy.LazyListScope.partitionStep(
    keepGb: Int,
    budget: PartitionMath.Budget,
    onKeepChange: (Int) -> Unit,
) {
    item {
        PreferenceCategory(title = stringResource(R.string.keep_userdata))
        Card(modifier = Modifier.padding(bottom = 16.dp)) {
            CardListGroup {
                item {
                    BasicComponent(
                        title = stringResource(R.string.keep_userdata),
                        summary = "$keepGb GB",
                        endActions = {
                            io.github.suqi8.coui.kmp.basic.Stepper(
                                value = keepGb,
                                onValueChange = { onKeepChange(it.coerceIn(30, 280)) },
                                minValue = 30,
                                maxValue = 280,
                                step = 10,
                            )
                        },
                    )
                }
            }
        }
    }
    item {
        PreferenceCategory(title = stringResource(R.string.budget_title))
        Card(modifier = Modifier.padding(bottom = 16.dp)) {
            CardListGroup {
                item {
                    BasicComponent(
                        title = stringResource(R.string.budget_keep),
                        summary = PartitionMath.formatGiB(budget.keepBytes),
                        endActions = {
                            Text(
                                text = PartitionMath.formatGiB(budget.keepBytes),
                                style = COUITheme.textStyles.bodyS,
                                color = COUITheme.colorScheme.labelSecondary,
                            )
                        },
                    )
                }
                item {
                    BasicComponent(
                        title = stringResource(R.string.budget_esp),
                        summary = PartitionMath.formatGiB(budget.espBytes),
                    )
                }
                item {
                    BasicComponent(
                        title = stringResource(R.string.budget_windows),
                        summary = PartitionMath.formatGiB(budget.windowsBytes),
                        endActions = {
                            Text(
                                text = PartitionMath.formatGiB(budget.windowsBytes),
                                style = COUITheme.textStyles.bodyS,
                                color = if (budget.ok) COUITheme.colorScheme.success else COUITheme.colorScheme.error,
                            )
                        },
                    )
                }
                item {
                    BasicComponent(
                        title = stringResource(R.string.budget_margin),
                        summary = PartitionMath.formatGiB(budget.marginBytes),
                    )
                }
            }
        }
    }
    item {
        PartitionLineView(
            segments = listOf(
                LineSeg("保留", budget.keepBytes, COUITheme.colorScheme.container16),
                LineSeg("esp", budget.espBytes, COUITheme.colorScheme.success),
                LineSeg("windows", budget.windowsBytes.coerceAtLeast(0L), COUITheme.colorScheme.primary),
                LineSeg("余量", budget.marginBytes, COUITheme.colorScheme.container12),
            ),
            modifier = Modifier.padding(horizontal = 16.dp, vertical = 8.dp),
        )
    }
    item {
        if (budget.ok) {
            TopTips(
                text = stringResource(R.string.model_lock_ok),
                modifier = Modifier.padding(bottom = 16.dp),
            )
        } else {
            TopTips(
                text = stringResource(R.string.budget_short, PartitionMath.formatGiB(budget.shortageBytes)),
                title = stringResource(R.string.budget_title),
                modifier = Modifier.padding(bottom = 16.dp),
            )
        }
    }
}

// endregion

// region 步骤 2：确认清单

private fun androidx.compose.foundation.lazy.LazyListScope.confirmStep(onDemo: (String) -> Unit) {
    item {
        PreferenceCategory(title = stringResource(R.string.step_confirm))
        Card(modifier = Modifier.padding(bottom = 16.dp)) {
            CardListGroup {
                val ops = listOf(
                    "GPT 全量备份 → staging",
                    "rename 消歧（windows-legacy / esp-legacy）",
                    "GPT 雕刻（gptwrite apply）",
                    "格式化 esp（mkfs.fat）",
                    "格式化 windows（mkntfs 4Kn）",
                    "格式化 userdata（mkfs.f2fs，最后执行）",
                    "重启进选择器（3s 窗手选 Windows）",
                )
                ops.forEachIndexed { i, op ->
                    item(key = "op$i") {
                        BasicComponent(
                            title = op,
                            startAction = {
                                Icon(
                                    imageVector = COUIIcons.Ok,
                                    contentDescription = null,
                                    tint = COUITheme.colorScheme.success,
                                    modifier = Modifier.padding(end = 16.dp),
                                )
                            },
                        )
                    }
                }
            }
        }
    }
    item {
        Card(modifier = Modifier.padding(bottom = 16.dp)) {
            Column(Modifier.padding(16.dp)) {
                Text(
                    text = stringResource(R.string.confirm_statement),
                    style = COUITheme.textStyles.bodyS,
                    color = COUITheme.colorScheme.error,
                )
            }
        }
    }
    item {
        val aboutDemoText = stringResource(R.string.about_demo_text)
        TextButton(
            text = stringResource(R.string.about_demo),
            onClick = { onDemo(aboutDemoText) },
            modifier = Modifier.padding(horizontal = 16.dp),
        )
    }
}

// endregion

// region 执行/完成

@Composable
private fun runningPhase(
    progress: Float,
    phaseLabel: String,
    rate: Float,
    logs: List<String>,
    logState: androidx.compose.foundation.lazy.LazyListState,
    padding: PaddingValues,
) {
    Column(
        modifier = Modifier
            .fillMaxSize()
            .pageRecorder()
            .padding(padding)
            .padding(16.dp),
    ) {
        LinearProgressIndicator(
            progress = progress,
            modifier = Modifier.fillMaxWidth().padding(bottom = 8.dp),
        )
        Text(
            text = "$phaseLabel · ${"%.0f".format(progress * 100)}% · ${"%.0f".format(rate)} ${stringResource(R.string.rate_suffix)}",
            style = COUITheme.textStyles.bodyS,
            color = COUITheme.colorScheme.labelSecondary,
        )
        Spacer(Modifier.height(12.dp))
        Card(Modifier.fillMaxWidth().weight(1f)) {
            LazyColumn(state = logState, contentPadding = PaddingValues(16.dp)) {
                items(logs.size) { i ->
                    Text(
                        text = logs[i],
                        style = COUITheme.textStyles.bodyXS,
                        color = COUITheme.colorScheme.labelSecondary,
                        modifier = Modifier.padding(vertical = 2.dp),
                    )
                }
            }
        }
    }
    LaunchedEffect(logs.size) {
        if (logs.isNotEmpty()) logState.animateScrollToItem(logs.size - 1)
    }
}

@Composable
private fun donePhase(onFinish: () -> Unit, padding: PaddingValues) {
    Column(
        modifier = Modifier
            .fillMaxSize()
            .pageRecorder()
            .padding(padding)
            .padding(16.dp),
    ) {
        CompleteState(
            type = CompleteStateType.Success,
            title = stringResource(R.string.complete_title),
            subtitle = stringResource(R.string.complete_subtitle),
            modifier = Modifier.fillMaxWidth().padding(vertical = 24.dp),
        )
        TopTips(
            text = stringResource(R.string.firstboot_tips),
            modifier = Modifier.padding(bottom = 16.dp),
        )
        Button(onClick = onFinish, modifier = Modifier.fillMaxWidth()) {
            Text(stringResource(R.string.done))
        }
    }
}

// endregion
