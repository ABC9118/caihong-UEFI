package com.caihong.flashshell.ui.manage

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.engine.MirrorProbe
import io.github.suqi8.coui.kmp.basic.BasicComponent
import io.github.suqi8.coui.kmp.basic.Card
import io.github.suqi8.coui.kmp.basic.CardListGroup
import io.github.suqi8.coui.kmp.basic.SnackbarHostState
import io.github.suqi8.coui.kmp.basic.TextField
import io.github.suqi8.coui.kmp.basic.Text
import io.github.suqi8.coui.kmp.basic.TextButton
import io.github.suqi8.coui.kmp.preference.PreferenceCategory
import io.github.suqi8.coui.kmp.theme.COUITheme
import kotlinx.coroutines.launch

/** GitHub 端点预设（连接测试默认集；镜像站列表=用户配置，随 v1.1 下载通道批；管理模式延迟测试复用）。 */
val GITHUB_ENDPOINTS = listOf(
    "https://github.com",
    "https://api.github.com",
    "https://codeload.github.com",
    "https://objects.githubusercontent.com",
)

private data class MirrorRow(val url: String, val summary: String, val ok: Boolean)

/**
 * 镜像站连接测试（0.1）：GitHub 端点预设 + 自定义 https URL。
 * GET 取响应码即 disconnect（测试非下载）；超时 5s；结果行实时追加。
 */
@Composable
fun MirrorProbePanel(onDemo: (String) -> Unit, snackbarHostState: SnackbarHostState) {
    val scope = rememberCoroutineScope()
    var customUrl by rememberSaveable { mutableStateOf("") }
    val results = remember { mutableStateListOf<MirrorRow>() }
    // stringResource 仅 Composable 上下文可调用；协程回调内消费的文案在此预取
    // （模板闭包捕获，launch 内只做 format 填充）。
    val okTemplate = stringResource(R.string.probe_mirror_ok)
    val failTemplate = stringResource(R.string.probe_mirror_fail)
    val invalidUrlText = stringResource(R.string.probe_mirror_https_only)

    fun test(url: String) {
        val u = url.trim()
        if (u.isEmpty()) return
        scope.launch {
            val r = MirrorProbe.test(u)
            val (summary, ok) = when (r) {
                is MirrorProbe.Result.Ok ->
                    (okTemplate.format(r.millis, r.code)) to true
                is MirrorProbe.Result.Fail ->
                    (failTemplate.format(r.message)) to false
                MirrorProbe.Result.InvalidUrl ->
                    invalidUrlText to false
            }
            results += MirrorRow(u, summary, ok)
        }
    }

    Column {
        PreferenceCategory(title = stringResource(R.string.probe_mirror))

        Card(modifier = Modifier.fillMaxWidth().padding(bottom = 16.dp)) {
            CardListGroup {
                GITHUB_ENDPOINTS.forEachIndexed { i, ep ->
                    item(key = "ep$i") {
                        BasicComponent(
                            title = ep,
                            summary = results.lastOrNull { it.url == ep }?.summary
                                ?: stringResource(R.string.probe_mirror_idle),
                            endActions = {
                                TextButton(
                                    text = stringResource(R.string.probe_mirror_test),
                                    onClick = { test(ep) },
                                )
                            },
                        )
                    }
                }
            }
        }

        Card(modifier = Modifier.fillMaxWidth().padding(bottom = 16.dp)) {
            Column(Modifier.padding(16.dp)) {
                TextField(
                    value = customUrl,
                    onValueChange = { customUrl = it },
                    label = stringResource(R.string.probe_mirror_custom),
                    maxLines = 1,
                    modifier = Modifier.fillMaxWidth(),
                )
                Spacer(Modifier.height(8.dp))
                TextButton(
                    text = stringResource(R.string.probe_mirror_test),
                    onClick = { test(customUrl) },
                    modifier = Modifier.fillMaxWidth(),
                )
            }
        }

        if (results.isNotEmpty()) {
            Card(modifier = Modifier.fillMaxWidth().padding(bottom = 16.dp)) {
                CardListGroup {
                    results.forEachIndexed { i, row ->
                        item(key = "res$i") {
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
                }
            }
        }
    }
}
