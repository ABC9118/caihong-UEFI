package com.caihong.flashshell.ui.flash

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.engine.CombinedBootTransaction
import com.caihong.flashshell.ui.designsystem.AtlasPage
import com.caihong.flashshell.ui.designsystem.AtlasSectionLabel
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.ui.GlasmioButton
import io.github.neoruaa.glasmio.ui.GlasmioCard
import io.github.neoruaa.glasmio.ui.GlasmioCardTitle
import io.github.neoruaa.glasmio.ui.GlasmioGroupedList
import io.github.neoruaa.glasmio.ui.GlasmioListRow
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

/**
 * 合体 boot 修补（部署页组 A）：原厂 boot 一字节不改内核/AVB，只在零填充区追加
 * 请求页 + 选择器 + BootShim + UEFI FD，放大 kernel_size 并把 code1 跳到选择器。
 * 源=活动槽 boot 分区或用户文件；写前有原厂备份，写后 sha256 回读校验。
 */
@Composable
fun CombinedBootScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val tx = remember { CombinedBootTransaction(context) }

    var alias by remember { mutableStateOf<String?>(null) }
    var slot by remember { mutableStateOf<String?>(null) }
    var inspecting by remember { mutableStateOf(false) }
    var snapshot by remember { mutableStateOf<CombinedBootTransaction.Snapshot?>(null) }
    var inspectError by remember { mutableStateOf<String?>(null) }
    var running by remember { mutableStateOf(false) }
    var confirming by remember { mutableStateOf(false) }
    var result by remember { mutableStateOf<CombinedBootTransaction.Result?>(null) }

    LaunchedEffect(Unit) {
        val (s, a) = withContext(Dispatchers.IO) {
            val slotValue = tx.activeSlot()
            slotValue to tx.activeBootAlias()
        }
        slot = s
        alias = a
    }

    fun accept(inspect: CombinedBootTransaction.Inspect) {
        when (inspect) {
            is CombinedBootTransaction.Inspect.Ok -> {
                snapshot = inspect.snapshot
                inspectError = null
            }
            is CombinedBootTransaction.Inspect.Failed -> {
                snapshot = null
                inspectError = inspect.message
            }
        }
    }

    fun readActiveSlot() {
        val target = alias
        if (inspecting || running || target == null) return
        inspecting = true
        result = null
        confirming = false
        scope.launch {
            val r = withContext(Dispatchers.IO) {
                runCatching { tx.inspectDevice(target) }
                    .getOrElse { CombinedBootTransaction.Inspect.Failed("读取异常：${it.message}") }
            }
            accept(r)
            inspecting = false
        }
    }

    val pickBootImage = rememberSystemFilePicker { uri ->
        val target = alias
        if (target == null) {
            inspectError = "无法识别活动槽，不能确定写入目标"
        } else {
            inspecting = true
            result = null
            confirming = false
            scope.launch {
                val r = withContext(Dispatchers.IO) {
                    runCatching {
                        val file = pickCopyToPrivate(
                            context,
                            uri,
                            File(context.filesDir, "boot-pick"),
                            listOf(".img"),
                        )
                        tx.inspectFile(target, file)
                    }.getOrElse { CombinedBootTransaction.Inspect.Failed("读取所选文件失败：${it.message}") }
                }
                accept(r)
                inspecting = false
            }
        }
    }

    fun runApply() {
        val snap = snapshot ?: return
        if (running) return
        running = true
        confirming = false
        result = null
        scope.launch {
            val r = withContext(Dispatchers.IO) {
                runCatching { tx.apply(snap, DEFAULT_TARGET) }
                    .getOrElse { CombinedBootTransaction.Result.Failed("apply", "修补异常：${it.message}") }
            }
            result = r
            running = false
        }
    }

    AtlasPage(
        title = "合体 boot 修补",
        subtitle = "选择器 + UEFI 与 Android 双启动，内核与 AVB 不动",
    ) {
        item(key = "combined-target-label") { AtlasSectionLabel(text = "写入目标") }
        item(key = "combined-target") {
            GlasmioGroupedList {
                GlasmioListRow(
                    title = alias?.let { "活动槽 boot 分区：$it" } ?: "正在识别活动槽…",
                    subtitle = when {
                        alias != null -> "写入只针对活动槽；另一槽不受影响"
                        slot == null -> "读不到 ro.boot.slot_suffix，无法写入 boot 分区"
                        else -> ""
                    },
                    systemName = "internaldrive",
                )
            }
        }

        item(key = "combined-source-label") { AtlasSectionLabel(text = "修补源") }
        item(key = "combined-source") {
            GlasmioCard {
                GlasmioCardTitle(title = "原厂 boot 镜像")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    Text(
                        "默认直接读活动槽里的 boot 镜像；也可以选一份本机 .img（例如原厂备份）。" +
                            "读取会整份复制到应用私有目录，约 192 MiB。",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(10.dp))
                    Row {
                        GlasmioButton(
                            onClick = { readActiveSlot() },
                            enabled = !inspecting && !running && alias != null,
                        ) { Text(if (inspecting) "正在读取…" else "读取活动槽") }
                        Spacer(Modifier.padding(4.dp))
                        GlasmioButton(
                            onClick = { pickBootImage() },
                            enabled = !inspecting && !running && alias != null,
                        ) { Text("选择文件") }
                    }
                    snapshot?.let { snap ->
                        Spacer(Modifier.height(10.dp))
                        Text(
                            text = "${snap.source.name} · ${snap.layout.size shr 20} MiB" +
                                " · ${if (snap.fromDevice) "活动槽" else "本机文件"}",
                            style = GlasmioTheme.typography.bodyMedium,
                            fontWeight = FontWeight.SemiBold,
                        )
                        Text(
                            text = "sha256 ${snap.sha256.take(16)}…",
                            style = GlasmioTheme.typography.bodySmall,
                            color = LocalGlassColors.current.secondaryContent,
                        )
                    }
                    inspectError?.let {
                        Spacer(Modifier.height(10.dp))
                        Text("✗ $it", style = GlasmioTheme.typography.bodyMedium)
                    }
                }
            }
        }

        item(key = "combined-layout-label") { AtlasSectionLabel(text = "布局巡检（只读）") }
        item(key = "combined-layout") {
            GlasmioCard {
                GlasmioCardTitle(title = "boot 镜像布局")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    val snap = snapshot
                    if (snap == null) {
                        Text(
                            "尚未读取镜像",
                            style = GlasmioTheme.typography.bodySmall,
                            color = LocalGlassColors.current.secondaryContent,
                        )
                    } else {
                        val l = snap.layout
                        InfoLine("kernel_size", "${l.kernelSize}（${"%.1f".format(l.kernelSize / 1048576.0)} MiB）")
                        InfoLine("内核内存跨度 span", "${l.span}（${"%.1f".format(l.span / 1048576.0)} MiB）")
                        InfoLine("stext", "0x${l.stext.toString(16)}")
                        InfoLine("请求页（文件偏移）", "0x${l.reqFile.toString(16)}（扇区 ${l.requestSector}）")
                        InfoLine("选择器槽", "0x${l.selFile.toString(16)}")
                        InfoLine("BootShim 位置", "0x${l.shimFile.toString(16)}")
                        InfoLine("vbmeta", "0x${l.vbmetaOffset.toString(16)} / ${l.vbmetaSize} B")
                        InfoLine("零填充可用", "${"%.1f".format(l.payloadAvailable / 1048576.0)} MiB")
                    }
                }
            }
        }

        item(key = "combined-action-label") { AtlasSectionLabel(text = "操作") }
        item(key = "combined-actions") {
            Column(Modifier.fillMaxWidth()) {
                if (!confirming) {
                    GlasmioButton(
                        onClick = { confirming = true },
                        enabled = snapshot != null && !running && !inspecting,
                        modifier = Modifier.fillMaxWidth(),
                    ) { Text("应用合体修补") }
                } else {
                    Text(
                        "将改写 ${alias ?: "boot"}：写入请求页 / 选择器 / BootShim / UEFI FD，" +
                            "放大 kernel_size 并改 code1。原厂镜像先留备份，写完做 sha256 回读校验。",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(8.dp))
                    Row {
                        GlasmioButton(
                            onClick = { runApply() },
                            enabled = !running,
                        ) { Text(if (running) "正在写入…" else "确认写入") }
                        Spacer(Modifier.padding(4.dp))
                        GlasmioButton(
                            onClick = { confirming = false },
                            enabled = !running,
                        ) { Text("取消") }
                    }
                }
                if (running) {
                    Spacer(Modifier.height(8.dp))
                    Text("正在修补并写回 boot 分区…", style = GlasmioTheme.typography.bodySmall)
                }
            }
        }

        result?.let { res ->
            item(key = "combined-result-label") { AtlasSectionLabel(text = "结果") }
            item(key = "combined-result") {
                GlasmioCard {
                    GlasmioCardTitle(
                        title = when (res) {
                            is CombinedBootTransaction.Result.Done -> "合体 boot 已写入"
                            is CombinedBootTransaction.Result.Failed -> "修补失败"
                        },
                    )
                    Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                        when (res) {
                            is CombinedBootTransaction.Result.Done -> {
                                Text("已写入 ${res.alias}：kernel_size=${res.newKernelSize}，请求页 seq=${res.seq}")
                                Spacer(Modifier.height(4.dp))
                                Text(
                                    "回读 sha256 与本地一致：${res.sha256.take(24)}…",
                                    style = GlasmioTheme.typography.bodySmall,
                                    color = LocalGlassColors.current.secondaryContent,
                                )
                                res.backup?.let {
                                    Spacer(Modifier.height(4.dp))
                                    Text(
                                        "原厂备份：${it.absolutePath}",
                                        style = GlasmioTheme.typography.bodySmall,
                                        color = LocalGlassColors.current.secondaryContent,
                                    )
                                }
                            }
                            is CombinedBootTransaction.Result.Failed -> {
                                Text("${res.stage}: ${res.message}")
                            }
                        }
                    }
                }
            }
        }
    }
}

private const val DEFAULT_TARGET = 0

@Composable
private fun InfoLine(label: String, value: String) {
    Row(Modifier.fillMaxWidth().padding(vertical = 2.dp)) {
        Text(
            text = label,
            style = GlasmioTheme.typography.bodySmall,
            color = LocalGlassColors.current.secondaryContent,
            modifier = Modifier.weight(1f),
        )
        Text(text = value, style = GlasmioTheme.typography.bodySmall)
    }
}
