package com.caihong.flashshell.ui.shell

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Text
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
import androidx.compose.ui.draw.clip
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.engine.ProbeState
import com.caihong.flashshell.engine.RootProbe
import com.caihong.flashshell.engine.RootResult
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.ui.GlasmioButton
import kotlinx.coroutines.launch

/**
 * Root 入口闸（用户 2026-12-27 裁定：拿到 Root 才能进入 App；未过=引导页+重试按钮）。
 *
 * 探针逻辑逐字保留批 1 口径（冷启动自动 su -c id，[RootProbe] 组件 IO 调度；
 * KernelSU/Magisk 系统授权框=人闸，首次允许后记住，二次启动静默）。
 * 批 A 仅 UI 面迁 Glasmio：检测中=ActivityIndicator；未过=玻璃卡引导页+
 * GlasmioButton 重试（iOS 语言无 toast/对话框泛滥，说明与证据行进内呈现）。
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

/** 检测中：不确定态页（指示器+说明；无按钮防误触）。 */
@Composable
private fun GateChecking() {
    val contentColor = LocalGlassColors.current.content
    Box(
        Modifier.fillMaxSize()
            .background(LocalGlassColors.current.groupedBackground),
        contentAlignment = Alignment.Center,
    ) {
        Column(
            horizontalAlignment = Alignment.CenterHorizontally,
            modifier = Modifier.padding(24.dp),
        ) {
            // 0.1.7 AAR 发布面无 ActivityIndicator 类（源码 main 领先发布面）且
            // GlasmioProgressView 仅 determinate——检测中不确定态过渡用 material3
            // 进度圈；上游发布 Glasmio 原生指示器后切换（蓝图风险 R10）。
            CircularProgressIndicator(
                modifier = Modifier.size(36.dp),
                color = contentColor,
            )
            Spacer(Modifier.height(16.dp))
            Text(
                text = stringResource(R.string.root_gate_checking),
                style = GlasmioTheme.typography.bodyLarge,
                color = contentColor.copy(alpha = 0.7f),
            )
        }
    }
}

/** 未通过：引导页（说明 + 最近探针证据 + 重试按钮；主界面不可达）。 */
@Composable
private fun GateOnboarding(evidence: String, onRetry: () -> Unit) {
    val colors = LocalGlassColors.current
    val contentColor = colors.content
    Box(Modifier.fillMaxSize().background(colors.groupedBackground)) {
        Column(
            Modifier.fillMaxSize()
                .padding(24.dp)
                .verticalScroll(rememberScrollState()),
        ) {
            Text(
                text = stringResource(R.string.root_gate_title),
                style = GlasmioTheme.typography.headlineLarge,
                color = contentColor,
            )
            Spacer(Modifier.height(8.dp))
            Text(
                text = stringResource(R.string.root_gate_summary),
                style = GlasmioTheme.typography.bodyLarge,
                color = contentColor.copy(alpha = 0.7f),
            )
            Spacer(Modifier.height(16.dp))
            Box(
                Modifier.fillMaxWidth()
                    .clip(RoundedCornerShape(12.dp))
                    .background(contentColor.copy(alpha = 0.06f))
                    .padding(16.dp),
            ) {
                Column {
                    Text(
                        text = stringResource(R.string.root_gate_evidence),
                        style = GlasmioTheme.typography.labelLarge,
                        color = contentColor.copy(alpha = 0.6f),
                    )
                    Spacer(Modifier.height(4.dp))
                    Text(
                        text = evidence.ifEmpty { "—" },
                        style = GlasmioTheme.typography.bodyMedium,
                        color = contentColor,
                    )
                }
            }
            Spacer(Modifier.height(16.dp))
            GlasmioButton(
                onClick = onRetry,
                modifier = Modifier.fillMaxWidth(),
            ) {
                Text(text = stringResource(R.string.root_gate_retry))
            }
            Spacer(Modifier.height(12.dp))
            Text(
                text = stringResource(R.string.root_gate_hint),
                style = GlasmioTheme.typography.bodySmall,
                color = contentColor.copy(alpha = 0.6f),
            )
        }
    }
}
