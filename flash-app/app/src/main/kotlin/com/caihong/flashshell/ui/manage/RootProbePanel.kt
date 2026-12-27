package com.caihong.flashshell.ui.manage

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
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
import com.caihong.flashshell.engine.ProbeState
import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootResult
import io.github.suqi8.coui.kmp.basic.BasicComponent
import io.github.suqi8.coui.kmp.basic.Button
import io.github.suqi8.coui.kmp.basic.Card
import io.github.suqi8.coui.kmp.basic.CardListGroup
import io.github.suqi8.coui.kmp.basic.LoadingButton
import io.github.suqi8.coui.kmp.basic.SnackbarHostState
import io.github.suqi8.coui.kmp.basic.Text
import io.github.suqi8.coui.kmp.basic.TopTips
import io.github.suqi8.coui.kmp.preference.PreferenceCategory
import io.github.suqi8.coui.kmp.theme.COUITheme
import kotlinx.coroutines.launch
import java.io.File

/**
 * Root 探针（0.1）：环境只读探测 + su 授权测试。
 * 人闸双保险：①按钮人点触发（compose/启动期零执行）②su 系统授权框。
 */
@Composable
fun RootProbePanel(onDemo: (String) -> Unit, snackbarHostState: SnackbarHostState) {
    val scope = rememberCoroutineScope()
    var testing by remember { mutableStateOf(false) }
    var result by remember { mutableStateOf("") }
    // stringResource 仅 Composable 上下文可调用；协程回调内消费的文案在此预取
    // （模板闭包捕获，launch 内只做赋值）。
    val rootOkText = stringResource(R.string.probe_root_ok)
    val rootDeniedText = stringResource(R.string.probe_root_denied)
    val rootFailedText = stringResource(R.string.probe_root_failed)

    // 环境只读探测（File.exists 统计级，零权限）
    val envRows = remember {
        listOf(
            "su /system/bin/su" to runCatching { File("/system/bin/su").exists() }.getOrDefault(false),
            "su /system/xbin/su" to runCatching { File("/system/xbin/su").exists() }.getOrDefault(false),
            "KernelSU /sys/kernel/kernelsu" to runCatching { File("/sys/kernel/kernelsu").exists() }.getOrDefault(false),
            "KernelSU /proc/ksud" to runCatching { File("/proc/ksud").exists() }.getOrDefault(false),
            "Magisk /sbin/.magisk" to runCatching { File("/sbin/.magisk").exists() }.getOrDefault(false),
            "Magisk /data/adb" to runCatching { File("/data/adb").exists() }.getOrDefault(false),
        )
    }

    Column {
        PreferenceCategory(title = stringResource(R.string.probe_root_env))
        Card(modifier = Modifier.fillMaxWidth().padding(bottom = 16.dp)) {
            CardListGroup {
                envRows.forEachIndexed { i, row ->
                    item(key = "env$i") {
                        BasicComponent(
                            title = row.first,
                            summary = if (row.second) "在位" else "未发现",
                            endActions = {
                                Text(
                                    text = if (row.second) "✓" else "—",
                                    style = COUITheme.textStyles.bodyS,
                                    color = if (row.second) COUITheme.colorScheme.success
                                    else COUITheme.colorScheme.labelTertiary,
                                )
                            },
                        )
                    }
                }
            }
        }

        PreferenceCategory(title = stringResource(R.string.probe_root))
        Card(modifier = Modifier.fillMaxWidth().padding(bottom = 16.dp)) {
            Column(Modifier.padding(16.dp)) {
                LoadingButton(
                    text = stringResource(R.string.probe_root_test),
                    loadingText = stringResource(R.string.probe_root_testing),
                    isLoading = testing,
                    onClick = {
                        testing = true
                        scope.launch {
                            when (val r = RootExec.run(RootCommand.SuId)) {
                                is RootResult.Ok -> {
                                    ProbeState.rootOk = true
                                    ProbeState.rootEvidence = rootOkText
                                    result = r.stdout
                                }
                                is RootResult.Denied -> {
                                    ProbeState.rootOk = false
                                    ProbeState.rootEvidence = rootDeniedText
                                    result = r.message
                                }
                                is RootResult.Failed -> {
                                    ProbeState.rootOk = false
                                    ProbeState.rootEvidence = rootFailedText
                                    result = r.message
                                }
                            }
                            testing = false
                        }
                    },
                    colors = io.github.suqi8.coui.kmp.basic.ButtonDefaults.textButtonColorsPrimary(),
                    modifier = Modifier.fillMaxWidth(),
                )
                Spacer(Modifier.height(8.dp))
                if (result.isNotEmpty()) {
                    Text(
                        text = result,
                        style = COUITheme.textStyles.bodyXS,
                        color = COUITheme.colorScheme.labelSecondary,
                    )
                }
            }
        }

        TopTips(
            text = stringResource(R.string.probe_root_hint),
            modifier = Modifier.fillMaxWidth().padding(bottom = 16.dp),
        )
    }
}
