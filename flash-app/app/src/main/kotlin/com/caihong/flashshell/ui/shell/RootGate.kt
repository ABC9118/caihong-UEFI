package com.caihong.flashshell.ui.shell

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.engine.ProbeState
import com.caihong.flashshell.engine.RootProbe
import com.caihong.flashshell.engine.RootResult
import io.github.suqi8.coui.kmp.basic.BasicComponent
import io.github.suqi8.coui.kmp.basic.Card
import io.github.suqi8.coui.kmp.basic.CardListGroup
import io.github.suqi8.coui.kmp.basic.Icon
import io.github.suqi8.coui.kmp.basic.LinearProgressIndicator
import io.github.suqi8.coui.kmp.basic.LoadingButton
import io.github.suqi8.coui.kmp.basic.Text
import io.github.suqi8.coui.kmp.basic.TopTips
import io.github.suqi8.coui.kmp.icon.COUIIcons
import io.github.suqi8.coui.kmp.icon.extended.Unlock
import io.github.suqi8.coui.kmp.theme.COUITheme
import kotlinx.coroutines.launch

/**
 * Root 入口闸（用户 2026-12-27 裁定：拿到 Root 才能进入 App；未过=引导页+重试按钮）。
 * 冷启动自动 su -c id（[RootProbe] 组件，IO 调度）；KernelSU/Magisk 系统授权框=人闸
 * （首次允许后记住，二次启动静默）。未通过时主界面不可达。
 */
@Composable
fun RootGate(content: @Composable () -> Unit) {
    var passed by remember { mutableStateOf(ProbeState.rootOk) }
    var checking by rememberSaveable { mutableStateOf(false) }
    var denied by rememberSaveable { mutableStateOf(false) }
    var evidence by remember { mutableStateOf("") }
    val scope = rememberCoroutineScope()

    fun runProbe() {
        checking = true
        denied = false
        scope.launch {
            when (val r = RootProbe.verify()) {
                is RootResult.Ok -> {
                    ProbeState.rootOk = true
                    ProbeState.rootEvidence = r.stdout
                    passed = true
                }
                is RootResult.Denied -> {
                    evidence = r.message
                    denied = true
                }
                is RootResult.Failed -> {
                    evidence = r.message
                    denied = true
                }
            }
            checking = false
        }
    }

    LaunchedEffect(Unit) {
        if (ProbeState.rootOk) passed = true else runProbe()
    }

    when {
        passed -> content()
        checking -> GateChecking()
        else -> GateOnboarding(evidence = evidence, onRetry = { runProbe() })
    }
}

/** 检测中：不确定态页（进度条+说明；无按钮防误触）。 */
@Composable
private fun GateChecking() {
    Box(
        Modifier.fillMaxSize().background(COUITheme.colorScheme.backgroundWithCard),
        contentAlignment = Alignment.Center,
    ) {
        Column(
            horizontalAlignment = Alignment.CenterHorizontally,
            modifier = Modifier.padding(24.dp),
        ) {
            Icon(
                imageVector = COUIIcons.Unlock,
                contentDescription = null,
                tint = COUITheme.colorScheme.labelTertiary,
            )
            Spacer(Modifier.height(16.dp))
            Text(
                text = stringResource(R.string.root_gate_checking),
                style = COUITheme.textStyles.bodyS,
                color = COUITheme.colorScheme.labelSecondary,
            )
            Spacer(Modifier.height(12.dp))
            LinearProgressIndicator(
                progress = null,
                modifier = Modifier.fillMaxWidth().padding(horizontal = 48.dp),
            )
        }
    }
}

/** 未通过：引导页（说明 + 最近探针证据 + 重试按钮；主界面不可达）。 */
@Composable
private fun GateOnboarding(evidence: String, onRetry: () -> Unit) {
    Box(
        Modifier.fillMaxSize().background(COUITheme.colorScheme.backgroundWithCard),
        contentAlignment = Alignment.Center,
    ) {
        Column(
            horizontalAlignment = Alignment.CenterHorizontally,
            modifier = Modifier.padding(24.dp),
        ) {
            Icon(
                imageVector = COUIIcons.Unlock,
                contentDescription = null,
                tint = COUITheme.colorScheme.primary,
            )
            Spacer(Modifier.height(16.dp))
            Text(
                text = stringResource(R.string.root_gate_title),
                style = COUITheme.textStyles.headlineXS,
                color = COUITheme.colorScheme.labelPrimary,
            )
            Spacer(Modifier.height(8.dp))
            Text(
                text = stringResource(R.string.root_gate_summary),
                style = COUITheme.textStyles.bodyS,
                color = COUITheme.colorScheme.labelSecondary,
            )
            Spacer(Modifier.height(16.dp))
            Card(Modifier.fillMaxWidth()) {
                CardListGroup {
                    item {
                        BasicComponent(
                            title = stringResource(R.string.root_gate_evidence),
                            summary = evidence.ifEmpty { "—" },
                        )
                    }
                }
            }
            Spacer(Modifier.height(16.dp))
            LoadingButton(
                text = stringResource(R.string.root_gate_retry),
                loadingText = stringResource(R.string.root_gate_retry_testing),
                isLoading = false,
                onClick = onRetry,
                modifier = Modifier.fillMaxWidth(),
            )
            Spacer(Modifier.height(12.dp))
            TopTips(
                text = stringResource(R.string.root_gate_hint),
                modifier = Modifier.fillMaxWidth(),
            )
        }
    }
}
