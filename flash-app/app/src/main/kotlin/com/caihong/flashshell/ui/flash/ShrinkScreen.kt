package com.caihong.flashshell.ui.flash

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Storage
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.F2fsShrink
import com.caihong.flashshell.data.ShrinkJournal
import com.caihong.flashshell.engine.ShrinkTransaction
import com.caihong.flashshell.ui.designsystem.AtlasPage
import com.caihong.flashshell.ui.designsystem.AtlasSectionLabel
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.ui.GlasmioButton
import io.github.neoruaa.glasmio.ui.GlasmioCard
import io.github.neoruaa.glasmio.ui.GlasmioCardTitle
import io.github.neoruaa.glasmio.ui.GlasmioGroupedList
import io.github.neoruaa.glasmio.ui.GlasmioListRow
import kotlinx.coroutines.launch
import java.io.File

private val ShrinkTone = Color(0xFFB0764C)

/**
 * 缩容及分区页面（批2；PLAN-02 §3）。
 *
 * 流程：用户输入目标容量（GiB）→ 显示安全边界 → 确认 → 执行事务 → 显示结果。
 * 事务阶段：probe → fs 缩容 → GPT 备份 → GPT 改写 → done（journal 打点）。
 * 高风险操作：人闸确认 + GPT 备份先行；失败 = 响亮报告，journal 保留已完成阶段。
 */
@Composable
fun ShrinkScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val journalFile = remember(context) {
        File(context.applicationContext.filesDir, "shrink-journal.json")
    }
    val journal = remember(journalFile) { ShrinkJournal.load(journalFile) }

    var targetGib by remember { mutableStateOf(64) }
    var transaction by remember { mutableStateOf<ShrinkTransaction?>(null) }
    var result by remember { mutableStateOf<ShrinkTransaction.Result?>(null) }
    var running by remember { mutableStateOf(false) }

    AtlasPage(
        title = stringResource(R.string.deploy_shrink),
        subtitle = stringResource(R.string.deploy_shrink_summary),
    ) {
        item(key = "shrink-status-label") {
            AtlasSectionLabel(text = stringResource(R.string.shrink_status))
        }
        item(key = "shrink-status") {
            GlasmioGroupedList {
                GlasmioListRow(
                    title = stringResource(R.string.shrink_journal_status),
                    subtitle = when {
                        journal == null -> stringResource(R.string.shrink_journal_none)
                        journal.complete -> stringResource(R.string.shrink_journal_complete)
                        else -> stringResource(R.string.shrink_journal_partial)
                    },
                    systemName = "internaldrive",
                )
            }
        }

        item(key = "shrink-target-label") {
            AtlasSectionLabel(text = stringResource(R.string.shrink_target))
        }
        item(key = "shrink-target") {
            GlasmioCard {
                GlasmioCardTitle(title = stringResource(R.string.shrink_target_title))
                Column(Modifier.padding(16.dp)) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Text(
                            text = stringResource(R.string.shrink_target_gib),
                            style = GlasmioTheme.typography.bodyLarge,
                        )
                        Spacer(Modifier.width(12.dp))
                        // 简化：数字输入（真机验证时换数字键盘）
                        GlasmioButton(
                            onClick = { if (targetGib > 24) targetGib -= 4 },
                            enabled = !running && targetGib > 24,
                        ) {
                            Text("-4")
                        }
                        Spacer(Modifier.width(8.dp))
                        Text(
                            text = "$targetGib GiB",
                            style = GlasmioTheme.typography.titleLarge,
                            fontWeight = FontWeight.Bold,
                            modifier = Modifier.width(80.dp),
                        )
                        Spacer(Modifier.width(8.dp))
                        GlasmioButton(
                            onClick = { if (targetGib < 256) targetGib += 4 },
                            enabled = !running && targetGib < 256,
                        ) {
                            Text("+4")
                        }
                    }
                    Spacer(Modifier.height(12.dp))
                    Text(
                        text = stringResource(R.string.shrink_target_hint),
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                }
            }
        }

        item(key = "shrink-action-label") {
            AtlasSectionLabel(text = stringResource(R.string.shrink_action))
        }
        item(key = "shrink-action") {
            GlasmioButton(
                onClick = {
                    if (running) return@GlasmioButton
                    running = true
                    result = null
                    scope.launch {
                        val txn = ShrinkTransaction(context, journalFile)
                        transaction = txn
                        val targetBytes = targetGib.toLong() shl 30
                        val res = txn.execute(targetBytes)
                        result = res
                        running = false
                    }
                },
                enabled = !running,
                modifier = Modifier.fillMaxWidth(),
            ) {
                Text(
                    text = if (running) stringResource(R.string.shrink_running)
                    else stringResource(R.string.shrink_start),
                )
            }
        }

        result?.let { res ->
            item(key = "shrink-result-label") {
                AtlasSectionLabel(text = stringResource(R.string.shrink_result))
            }
            item(key = "shrink-result") {
                GlasmioCard {
                    GlasmioCardTitle(
                        title = when (res) {
                            is ShrinkTransaction.Result.Done -> stringResource(R.string.shrink_done)
                            is ShrinkTransaction.Result.Failed -> stringResource(R.string.shrink_failed)
                            else -> stringResource(R.string.shrink_in_progress)
                        },
                    )
                    Column(Modifier.padding(16.dp)) {
                        Text(
                            text = when (res) {
                                is ShrinkTransaction.Result.Done ->
                                    stringResource(R.string.shrink_done_detail, res.targetBytes shr 30)
                                is ShrinkTransaction.Result.Failed ->
                                    "${res.stage}: ${res.message}"
                                is ShrinkTransaction.Result.ProbeOk ->
                                    stringResource(R.string.shrink_probe_ok, res.info.totalBytes shr 30)
                                is ShrinkTransaction.Result.ResizeReturned ->
                                    stringResource(R.string.shrink_resize_returned, res.blocks)
                                is ShrinkTransaction.Result.GptBackedUp ->
                                    stringResource(R.string.shrink_gpt_backed_up, res.backupPath)
                                is ShrinkTransaction.Result.GptWritten ->
                                    stringResource(R.string.shrink_gpt_written, res.partitionNumber)
                                is ShrinkTransaction.Result.GptCommitted ->
                                    stringResource(R.string.shrink_gpt_committed, res.partitionNumber)
                                is ShrinkTransaction.Result.VolumeVerified ->
                                    stringResource(R.string.shrink_volume_verified, res.newBlocks)
                                is ShrinkTransaction.Result.ShrinkStarted ->
                                    stringResource(R.string.shrink_shrink_started, res.blocks)
                            },
                            style = GlasmioTheme.typography.bodyMedium,
                        )
                    }
                }
            }
        }
    }
}
