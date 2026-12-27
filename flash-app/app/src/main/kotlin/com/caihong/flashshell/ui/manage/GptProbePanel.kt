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
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.engine.ProbeState
import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootResult
import io.github.suqi8.coui.kmp.basic.BasicComponent
import io.github.suqi8.coui.kmp.basic.Button
import io.github.suqi8.coui.kmp.basic.Card
import io.github.suqi8.coui.kmp.basic.CardListGroup
import io.github.suqi8.coui.kmp.basic.Text
import io.github.suqi8.coui.kmp.basic.TopTips
import io.github.suqi8.coui.kmp.preference.PreferenceCategory
import io.github.suqi8.coui.kmp.theme.COUITheme
import kotlinx.coroutines.launch

/**
 * GPT 探针（0.1）：root 门控的 sgdisk --print 只读解析（设备自带 sgdisk 权威）。
 * 门控=ProbeState.rootOk（root 授权测试通过）；未过=TopTips 引导先去探针。
 */
@Composable
fun GptProbePanel(onDemo: (String) -> Unit, snackbarHostState: io.github.suqi8.coui.kmp.basic.SnackbarHostState) {
    val scope = rememberCoroutineScope()
    var testing by remember { mutableStateOf(false) }
    var summary by remember { mutableStateOf<LivePartitionSource.GptSummary?>(null) }
    var errMsg by remember { mutableStateOf<String?>(null) }
    // stringResource 仅 Composable 上下文可调用；协程回调内消费的文案在此预取
    // （模板闭包捕获，launch 内只做数据填充）。
    val gptParseFail = stringResource(R.string.probe_gpt_parse_fail)

    Column {
        PreferenceCategory(title = stringResource(R.string.probe_gpt))
        Card(modifier = Modifier.fillMaxWidth().padding(bottom = 16.dp)) {
            Column(Modifier.padding(16.dp)) {
                Button(
                    onClick = {
                        testing = true
                        scope.launch {
                            when (val r = RootExec.run(RootCommand.SgdiskPrint)) {
                                is RootResult.Ok -> {
                                    summary = LivePartitionSource.parseSgdiskPrint(r.stdout)
                                    errMsg = if (summary == null) {
                                        gptParseFail
                                    } else null
                                    ProbeState.gptSummaryText = summary?.let {
                                        "${it.totalEntries} entries"
                                    }
                                }
                                is RootResult.Denied -> errMsg = r.message
                                is RootResult.Failed -> errMsg = r.message
                            }
                            testing = false
                        }
                    },
                    enabled = ProbeState.rootOk && !testing,
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Text(stringResource(R.string.probe_gpt_btn))
                }
                Spacer(Modifier.height(8.dp))
                if (!ProbeState.rootOk) {
                    TopTips(text = stringResource(R.string.probe_gpt_need_root))
                }
                errMsg?.let {
                    Text(
                        text = it,
                        style = COUITheme.textStyles.bodyXS,
                        color = COUITheme.colorScheme.error,
                        modifier = Modifier.padding(top = 8.dp),
                    )
                }
            }
        }

        val s = summary
        if (s != null) {
            Card(modifier = Modifier.fillMaxWidth().padding(bottom = 16.dp)) {
                CardListGroup {
                    item {
                        BasicComponent(
                            title = stringResource(R.string.probe_gpt_disk),
                            summary = s.diskSizeText,
                        )
                    }
                    item {
                        BasicComponent(
                            title = stringResource(R.string.probe_gpt_sector),
                            summary = s.sectorSizeText,
                        )
                    }
                    item {
                        BasicComponent(
                            title = stringResource(R.string.label_partition_count),
                            summary = "${s.totalEntries}",
                        )
                    }
                    item {
                        BasicComponent(
                            title = stringResource(R.string.label_tail_free),
                            summary = s.freeTailText,
                        )
                    }
                }
            }
            Card(modifier = Modifier.fillMaxWidth().padding(bottom = 16.dp)) {
                CardListGroup {
                    s.entries.forEachIndexed { i, e ->
                        item(key = "gpt$i") {
                            BasicComponent(
                                title = e.name,
                                summary = "${e.startSector}–${e.endSector} · ${e.sizeText} · ${e.code}",
                                endActions = {
                                    Text(
                                        text = "#${e.index}",
                                        style = COUITheme.textStyles.bodyXS,
                                        color = COUITheme.colorScheme.labelTertiary,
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
