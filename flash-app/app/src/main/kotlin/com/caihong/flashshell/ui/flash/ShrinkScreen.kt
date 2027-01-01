package com.caihong.flashshell.ui.flash

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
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
import io.github.neoruaa.glasmio.ui.GlasmioSlider
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File
import kotlin.math.roundToLong

private val AndroidTone = Color(0xFF5E7C8A)
private val FreeTone = Color(0xFFB0764C)
private val BarTrack = Color(0x22000000)

private fun gib(bytes: Long): String = "%.1f GiB".format(bytes / 1073741824.0)

/**
 * 缩容及分区页面（批2；PLAN-02 §3）：
 * 只读巡检 → 容量/安全下界 + 分区线性条 → 目标容量 → 人闸 → 事务执行。
 * 护栏未过或巡检失败时只显示原因，不提供写盘入口。
 */
@Composable
fun ShrinkScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val journalFile = remember(context) {
        File(context.applicationContext.filesDir, "shrink-journal.json")
    }
    var journal by remember(journalFile) { mutableStateOf(ShrinkJournal.load(journalFile)) }
    var inspect by remember { mutableStateOf<ShrinkTransaction.Inspect?>(null) }
    var inspecting by remember { mutableStateOf(false) }
    var targetGib by remember { mutableLongStateOf(0L) }
    var targetReady by remember { mutableStateOf(false) }
    var result by remember { mutableStateOf<ShrinkTransaction.Result?>(null) }
    var running by remember { mutableStateOf(false) }

    fun runInspect() {
        if (inspecting || running) return
        inspecting = true
        scope.launch {
            val r = withContext(Dispatchers.IO) {
                runCatching { ShrinkTransaction(context, journalFile).inspect() }.getOrElse {
                    ShrinkTransaction.Inspect.Failed("巡检异常：${it.message}")
                }
            }
            inspect = r
            if (r is ShrinkTransaction.Inspect.Ok) {
                val totalGib = r.info.totalBytes shr 30
                val minGib = (r.minimumBytes + (1L shl 30) - 1) shr 30
                val lo = minGib.coerceAtLeast(1L)
                val hi = totalGib.coerceAtLeast(lo)
                if (!targetReady) {
                    targetGib = (totalGib - 80).coerceIn(lo, hi)
                    targetReady = true
                } else {
                    targetGib = targetGib.coerceIn(lo, hi)
                }
            }
            inspecting = false
        }
    }

    LaunchedEffect(Unit) { runInspect() }

    val ok = inspect as? ShrinkTransaction.Inspect.Ok
    val totalGib = ok?.let { it.info.totalBytes shr 30 } ?: 0L
    val minGib = ok?.let { (it.minimumBytes + (1L shl 30) - 1) shr 30 } ?: 0L
    val maxFreeGib = (totalGib - minGib).coerceAtLeast(0L)
    val targetBytes = targetGib shl 30
    val guardrailBlocked = ok?.violations?.isNotEmpty() == true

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
                        journal!!.complete -> stringResource(R.string.shrink_journal_complete)
                        else -> stringResource(R.string.shrink_journal_partial)
                    },
                    systemName = "internaldrive",
                )
            }
        }

        item(key = "shrink-capacity-label") {
            AtlasSectionLabel(text = "容量与可缩容范围")
        }
        item(key = "shrink-capacity") {
            GlasmioCard {
                GlasmioCardTitle(title = "userdata 容量分布")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    when {
                        inspecting && inspect == null -> Text("正在读取分区信息…")
                        inspect is ShrinkTransaction.Inspect.Failed ->
                            Text("巡检失败：${(inspect as ShrinkTransaction.Inspect.Failed).message}")
                        ok != null -> {
                            PartitionBar(totalBytes = ok.info.totalBytes, keepBytes = targetBytes)
                            Spacer(Modifier.height(10.dp))
                            LegendRow(color = AndroidTone, text = "缩容后 Android 保留：${gib(targetBytes)}")
                            Spacer(Modifier.height(4.dp))
                            LegendRow(
                                color = FreeTone,
                                text = "将释放的未分配空间：${gib((ok.info.totalBytes - targetBytes).coerceAtLeast(0L))}",
                            )
                            Spacer(Modifier.height(12.dp))
                            Text(
                                "当前卷容量：${gib(ok.info.totalBytes)}（已用 ${gib(ok.info.usedBytes)}）",
                                style = GlasmioTheme.typography.bodyMedium,
                            )
                            Text(
                                "最小可保留：${gib(ok.minimumBytes)}；最多可释放：${gib(maxFreeGib shl 30)}",
                                style = GlasmioTheme.typography.bodyMedium,
                                color = LocalGlassColors.current.secondaryContent,
                            )
                        }
                        else -> Text("等待巡检")
                    }
                }
            }
        }

        item(key = "shrink-target-label") {
            AtlasSectionLabel(text = stringResource(R.string.shrink_target))
        }
        item(key = "shrink-target") {
            GlasmioCard {
                GlasmioCardTitle(title = stringResource(R.string.shrink_target_title))
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    Text(
                        text = "$targetGib GiB",
                        style = GlasmioTheme.typography.titleLarge,
                        fontWeight = FontWeight.Bold,
                    )
                    Spacer(Modifier.height(6.dp))
                    val adjustable = ok != null && totalGib > minGib
                    if (ok != null) {
                        // GlasmioSlider 要求起点 < 终点：范围退化时给一个 1 GiB 的禁用槽，避免抛异常。
                        val rangeEnd = if (adjustable) totalGib else minGib + 1
                        GlasmioSlider(
                            value = if (adjustable) targetGib.toFloat().coerceIn(minGib.toFloat(), totalGib.toFloat())
                            else minGib.toFloat(),
                            onValueChange = { raw ->
                                if (adjustable) {
                                    targetGib = raw.toDouble().roundToLong().coerceIn(minGib, totalGib)
                                }
                            },
                            valueRange = minGib.toFloat()..rangeEnd.toFloat(),
                            enabled = adjustable && !running,
                            modifier = Modifier.fillMaxWidth(),
                        )
                        if (!adjustable) {
                            Text(
                                text = "当前读数下没有可缩容的空间（最小可保留 = 当前容量）",
                                style = GlasmioTheme.typography.bodySmall,
                                color = LocalGlassColors.current.secondaryContent,
                            )
                        }
                    } else {
                        Text(
                            text = when (inspect) {
                                is ShrinkTransaction.Inspect.Failed -> "巡检失败，读不到可缩容范围"
                                else -> "正在巡检，稍候可拖动"
                            },
                            style = GlasmioTheme.typography.bodySmall,
                            color = LocalGlassColors.current.secondaryContent,
                        )
                    }
                    Spacer(Modifier.height(4.dp))
                    Text(
                        text = "$minGib GiB（最小保留） — $totalGib GiB（当前）",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(8.dp))
                    Text(
                        text = stringResource(R.string.shrink_target_hint),
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                }
            }
        }

        item(key = "shrink-guardrail-label") {
            AtlasSectionLabel(text = "前置护栏")
        }
        item(key = "shrink-guardrail") {
            GlasmioCard {
                Column(Modifier.padding(16.dp)) {
                    when {
                        inspecting && inspect == null -> Text("正在采集…")
                        ok == null -> Text("等待巡检")
                        ok.violations.isEmpty() -> Text("六项护栏全部通过（电量 / 活动槽 / 解锁态 / OTA 快照 / holders / 引导摘要）")
                        else -> ok.violations.forEach { v ->
                            Text("✗ ${v.message}", style = GlasmioTheme.typography.bodyMedium)
                            Spacer(Modifier.height(4.dp))
                        }
                    }
                }
            }
        }

        item(key = "shrink-action-label") {
            AtlasSectionLabel(text = "操作")
        }
        item(key = "shrink-actions") {
            Column(Modifier.fillMaxWidth()) {
                GlasmioButton(
                    onClick = { runInspect() },
                    enabled = !running && !inspecting,
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Text(if (inspecting) "正在巡检…" else "只读巡检（不写盘）")
                }
                Spacer(Modifier.height(8.dp))
                GlasmioButton(
                    onClick = {
                        if (running) return@GlasmioButton
                        running = true
                        result = null
                        scope.launch {
                            val res = withContext(Dispatchers.IO) {
                                runCatching { ShrinkTransaction(context, journalFile).execute(targetBytes) }.getOrElse {
                                    ShrinkTransaction.Result.Failed("run", "执行异常：${it.message}")
                                }
                            }
                            result = res
                            journal = withContext(Dispatchers.IO) { ShrinkJournal.load(journalFile) }
                            running = false
                        }
                    },
                    enabled = !running && !inspecting && ok != null && !guardrailBlocked,
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Text(if (running) stringResource(R.string.shrink_running) else stringResource(R.string.shrink_start))
                }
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
                    Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                        Text(
                            text = when (res) {
                                is ShrinkTransaction.Result.Done ->
                                    stringResource(R.string.shrink_done_detail, res.targetBytes shr 30)
                                is ShrinkTransaction.Result.Failed -> "${res.stage}: ${res.message}"
                                else -> ""
                            },
                            style = GlasmioTheme.typography.bodyMedium,
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun PartitionBar(totalBytes: Long, keepBytes: Long) {
    val total = totalBytes.coerceAtLeast(1L)
    val keep = keepBytes.coerceIn(0L, total)
    val free = total - keep
    Row(
        Modifier
            .fillMaxWidth()
            .height(18.dp)
            .clip(RoundedCornerShape(6.dp))
            .background(BarTrack),
    ) {
        if (keep > 0) {
            Box(
                Modifier
                    .weight(keep.toFloat())
                    .fillMaxHeight()
                    .background(AndroidTone),
            )
        }
        if (free > 0) {
            Box(
                Modifier
                    .weight(free.toFloat())
                    .fillMaxHeight()
                    .background(FreeTone),
            )
        }
    }
}

@Composable
private fun LegendRow(color: Color, text: String) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        Box(
            Modifier
                .width(12.dp)
                .height(12.dp)
                .clip(RoundedCornerShape(3.dp))
                .background(color),
        )
        Spacer(Modifier.width(8.dp))
        Text(text, style = GlasmioTheme.typography.bodyMedium)
    }
}
