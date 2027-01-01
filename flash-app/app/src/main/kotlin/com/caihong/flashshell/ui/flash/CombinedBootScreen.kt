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
import com.caihong.flashshell.data.CombinedBootPatcher
import com.caihong.flashshell.data.FileBrowserMath
import com.caihong.flashshell.data.FileEntry
import com.caihong.flashshell.engine.CombinedBootTransaction
import com.caihong.flashshell.engine.PickedFile
import com.caihong.flashshell.ui.designsystem.AtlasPage
import com.caihong.flashshell.ui.designsystem.AtlasSectionLabel
import com.caihong.flashshell.ui.files.AppFilePickerDialog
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
 * 合体 boot 修补（部署页组 A）：给活动槽的 boot 分区装上「双系统选择器」——
 * 开机时可以选择进 Android 或进 UEFI。原厂内核与 AVB 校验一个字节都不改，
 * 只在零填充区追加请求页 + 选择器 + BootShim + UEFI 固件。
 *
 * 三步走：选 boot 来源（当前槽 / 本机镜像）→ 检查镜像 → 确认写入（写前备份 + 写后校验）。
 */
@Composable
fun CombinedBootScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val tx = remember { CombinedBootTransaction(context) }

    var alias by remember { mutableStateOf<String?>(null) }
    var slot by remember { mutableStateOf<String?>(null) }
    var slotLoaded by remember { mutableStateOf(false) }
    var inspecting by remember { mutableStateOf(false) }
    var snapshot by remember { mutableStateOf<CombinedBootTransaction.Snapshot?>(null) }
    var inspectError by remember { mutableStateOf<String?>(null) }
    var picking by remember { mutableStateOf(false) }
    var fdPicking by remember { mutableStateOf(false) }
    var fdFile by remember { mutableStateOf<File?>(null) }
    var fdBytes by remember { mutableStateOf<ByteArray?>(null) }
    var fdProblem by remember { mutableStateOf<String?>(null) }
    var fdImporting by remember { mutableStateOf(false) }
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
        slotLoaded = true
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

    fun importPicked(entry: FileEntry) {
        val target = alias
        picking = false
        if (target == null) {
            inspectError = "无法识别当前启动槽，不能确定写入位置"
            return
        }
        inspecting = true
        result = null
        confirming = false
        scope.launch {
            val r = withContext(Dispatchers.IO) {
                runCatching {
                    val file = PickedFile.importToPrivate(context, entry.path, File(context.filesDir, "boot-pick"))
                    tx.inspectFile(target, file)
                }.getOrElse { CombinedBootTransaction.Inspect.Failed("导入所选文件失败：${it.message}") }
            }
            accept(r)
            inspecting = false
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
                val fd = fdBytes ?: throw IllegalStateException("还没有选择 UEFI 固件")
                runCatching { tx.apply(snap, DEFAULT_TARGET, fd) }
                    .getOrElse { CombinedBootTransaction.Result.Failed("apply", "修补异常：${it.message}") }
            }
            result = r
            running = false
        }
    }

    if (picking) {
        AppFilePickerDialog(
            title = "选择 boot 镜像",
            hint = "选择手机里的 Android boot 分区镜像（.img）。不知道选哪个就用页面上的「读取当前启动槽」。",
            suffixes = listOf(".img", ".bin"),
            onDismiss = { picking = false },
            onPick = { entry -> importPicked(entry) },
        )
    }

    if (fdPicking) {
        AppFilePickerDialog(
            title = "选择 UEFI 固件",
            hint = "选择 UEFI 固件文件（.fd，大小必须正好 4 MiB，例如 Mu-caihong-diagnostic-xxxx.fd）。",
            suffixes = listOf(".fd"),
            onDismiss = { fdPicking = false },
            onPick = { entry ->
                fdPicking = false
                fdImporting = true
                fdProblem = null
                scope.launch {
                    val loaded = withContext(Dispatchers.IO) {
                        runCatching {
                            val file = PickedFile.importToPrivate(context, entry.path, File(context.filesDir, "fd-pick"))
                            val bytes = file.readBytes()
                            file to bytes
                        }.getOrNull()
                    }
                    fdImporting = false
                    if (loaded == null) {
                        fdProblem = "导入所选固件失败（文件不可读或空间不足）"
                    } else {
                        fdFile = loaded.first
                        fdBytes = loaded.second
                        fdProblem = CombinedBootPatcher.fdProblem(loaded.second)
                        if (fdProblem != null) {
                            fdFile = null
                            fdBytes = null
                        }
                    }
                }
            },
        )
    }

    AtlasPage(
        title = "合体 boot 修补",
        subtitle = "装双系统选择器：开机时可选择 Android 或 UEFI",
    ) {
        item(key = "combined-target-label") { AtlasSectionLabel(text = "写入位置") }
        item(key = "combined-target") {
            GlasmioGroupedList {
                GlasmioListRow(
                    title = when {
                        alias != null -> "当前启动槽：${alias!!.removePrefix("boot_")}（$alias）"
                        slotLoaded -> "读不到当前启动槽"
                        else -> "正在读取当前启动槽…"
                    },
                    subtitle = when {
                        alias != null -> "只会改写这个槽，另一个槽保持原样，可随时切回"
                        slotLoaded -> "系统没有返回 ro.boot.slot_suffix，暂时不能安全写入"
                        else -> ""
                    },
                    systemName = "internaldrive",
                )
            }
        }

        item(key = "combined-source-label") { AtlasSectionLabel(text = "第 1 步 · 选原厂 boot 来源") }
        item(key = "combined-source") {
            GlasmioCard {
                GlasmioCardTitle(title = "要修补哪个 boot？")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    Text(
                        "推荐直接读取当前启动槽里的 boot 分区——那是系统正在用的原厂镜像。",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(10.dp))
                    GlasmioButton(
                        onClick = { readActiveSlot() },
                        enabled = !inspecting && !running && alias != null,
                        modifier = Modifier.fillMaxWidth(),
                    ) { Text(if (inspecting) "正在读取…" else "读取当前启动槽") }

                    Spacer(Modifier.height(14.dp))
                    Text(
                        "或者用本机保存的 boot 镜像文件（.img）——例如之前备份出来的 boot_b.img。" +
                            "文件不对会直接提示，不会写盘。",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(10.dp))
                    GlasmioButton(
                        onClick = { picking = true },
                        enabled = !inspecting && !running && alias != null,
                        modifier = Modifier.fillMaxWidth(),
                    ) { Text("选择本机 boot 镜像…") }

                    snapshot?.let { snap ->
                        Spacer(Modifier.height(12.dp))
                        Text(
                            text = "已载入：${snap.source.name}（${snap.layout.size shr 20} MiB，" +
                                (if (snap.fromDevice) "来自当前启动槽" else "来自本机文件") + "）",
                            style = GlasmioTheme.typography.bodyMedium,
                            fontWeight = FontWeight.SemiBold,
                        )
                        Text(
                            text = "校验码 ${snap.sha256.take(16)}…",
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

        item(key = "combined-fd-label") { AtlasSectionLabel(text = "第 2 步 · 选 UEFI 固件") }
        item(key = "combined-fd") {
            GlasmioCard {
                GlasmioCardTitle(title = "要装进去的 UEFI 固件")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    Text(
                        "从手机存储里选一个 UEFI 固件文件（.fd）。它必须是 4 MiB 的原始固件，" +
                            "例如 build-uefi 产出的 Mu-caihong-diagnostic-xxxx.fd。",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(10.dp))
                    GlasmioButton(
                        onClick = { fdPicking = true },
                        enabled = !fdImporting && !running && !inspecting,
                        modifier = Modifier.fillMaxWidth(),
                    ) { Text(if (fdImporting) "正在导入…" else "选择 UEFI 固件（.fd）…") }

                    fdFile?.let { file ->
                        Spacer(Modifier.height(10.dp))
                        Text(
                            text = "已选：${file.name} · ${"%.1f".format(file.length() / 1048576.0)} MiB",
                            style = GlasmioTheme.typography.bodyMedium,
                            fontWeight = FontWeight.SemiBold,
                        )
                        Text(
                            text = "校验码 ${CombinedBootPatcher.sha256Hex(fdBytes ?: ByteArray(0)).take(16)}…",
                            style = GlasmioTheme.typography.bodySmall,
                            color = LocalGlassColors.current.secondaryContent,
                        )
                    }
                    fdProblem?.let {
                        Spacer(Modifier.height(10.dp))
                        Text("✗ $it", style = GlasmioTheme.typography.bodyMedium)
                    }
                }
            }
        }

        item(key = "combined-layout-label") { AtlasSectionLabel(text = "第 3 步 · 检查镜像") }
        item(key = "combined-layout") {
            GlasmioCard {
                GlasmioCardTitle(title = "这镜像能装选择器吗？")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    val snap = snapshot
                    if (snap == null) {
                        Text(
                            "还没读取镜像。先在上面选一个 boot 来源。",
                            style = GlasmioTheme.typography.bodySmall,
                            color = LocalGlassColors.current.secondaryContent,
                        )
                    } else {
                        val l = snap.layout
                        Text(
                            "✓ 是原厂 v4 格式的 boot 镜像，尾部有足够的空白空间放选择器。",
                            style = GlasmioTheme.typography.bodyMedium,
                        )
                        Spacer(Modifier.height(8.dp))
                        InfoLine("原厂内核大小", "${"%.1f".format(l.kernelSize / 1048576.0)} MiB")
                        InfoLine("内核内存跨度", "${"%.1f".format(l.span / 1048576.0)} MiB")
                        InfoLine("内核入口偏移", "0x${l.stext.toString(16)}")
                        InfoLine("选择器落点", "第 ${l.requestSector} 扇区")
                        InfoLine("可用空白空间", "${"%.1f".format(l.payloadAvailable / 1048576.0)} MiB")
                        Spacer(Modifier.height(6.dp))
                        Text(
                            "修补后内核大小会变成约 ${"%.1f".format((l.reqFile + 2L * 65536 + 4194304 + 4096) / 1048576.0)} MiB，" +
                                "AVB 校验信息保持原样。",
                            style = GlasmioTheme.typography.bodySmall,
                            color = LocalGlassColors.current.secondaryContent,
                        )
                    }
                }
            }
        }

        item(key = "combined-action-label") { AtlasSectionLabel(text = "第 4 步 · 写入") }
        item(key = "combined-actions") {
            Column(Modifier.fillMaxWidth()) {
                when {
                    running -> {
                        Text(
                            "正在修补并写回 ${alias ?: "boot"}…完成后会自动校验，请勿关机。",
                            style = GlasmioTheme.typography.bodyMedium,
                        )
                    }
                    confirming -> {
                        Text(
                            "即将改写 ${alias ?: "boot"}：写入开机选择器与你选的 UEFI 固件、放大内核区。" +
                                "原厂镜像会先备份到应用目录，写完逐字节校验。",
                            style = GlasmioTheme.typography.bodySmall,
                            color = LocalGlassColors.current.secondaryContent,
                        )
                        Spacer(Modifier.height(8.dp))
                        GlasmioButton(
                            onClick = { runApply() },
                            enabled = !running,
                            modifier = Modifier.fillMaxWidth(),
                        ) { Text("确认写入 ${alias ?: "boot"}") }
                        Spacer(Modifier.height(8.dp))
                        GlasmioButton(
                            onClick = { confirming = false },
                            enabled = !running,
                            modifier = Modifier.fillMaxWidth(),
                        ) { Text("再想想") }
                    }
                    else -> {
                        Text(
                            "镜像检查通过后再写。写入前会自动把原厂镜像备份到应用目录。",
                            style = GlasmioTheme.typography.bodySmall,
                            color = LocalGlassColors.current.secondaryContent,
                        )
                        Spacer(Modifier.height(8.dp))
                        GlasmioButton(
                            onClick = { confirming = true },
                            enabled = snapshot != null && fdBytes != null && fdProblem == null && !inspecting,
                            modifier = Modifier.fillMaxWidth(),
                        ) { Text("准备写入") }
                        if (snapshot == null || fdBytes == null) {
                            Spacer(Modifier.height(6.dp))
                            Text(
                                "还需要：${buildList { if (snapshot == null) add("原厂 boot 镜像"); if (fdBytes == null) add("UEFI 固件") }.joinToString("、")}",
                                style = GlasmioTheme.typography.bodySmall,
                                color = LocalGlassColors.current.secondaryContent,
                            )
                        }
                    }
                }
            }
        }

        result?.let { res ->
            item(key = "combined-result-label") { AtlasSectionLabel(text = "结果") }
            item(key = "combined-result") {
                GlasmioCard {
                    GlasmioCardTitle(
                        title = when (res) {
                            is CombinedBootTransaction.Result.Done -> "写入成功"
                            is CombinedBootTransaction.Result.Failed -> "写入失败"
                        },
                    )
                    Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                        when (res) {
                            is CombinedBootTransaction.Result.Done -> {
                                Text("${res.alias} 已装好启动选择器，重启后即可选择 Android 或 UEFI。")
                                Spacer(Modifier.height(4.dp))
                                Text(
                                    "写入内容校验通过（${res.sha256.take(24)}…）",
                                    style = GlasmioTheme.typography.bodySmall,
                                    color = LocalGlassColors.current.secondaryContent,
                                )
                                res.backup?.let {
                                    Spacer(Modifier.height(4.dp))
                                    Text(
                                        "原厂备份：${FileBrowserMath.formatFileSize(it.length())}，位于应用目录 boot-backups/",
                                        style = GlasmioTheme.typography.bodySmall,
                                        color = LocalGlassColors.current.secondaryContent,
                                    )
                                }
                            }
                            is CombinedBootTransaction.Result.Failed -> {
                                Text("失败步骤：${res.stage}")
                                Spacer(Modifier.height(4.dp))
                                Text(res.message, style = GlasmioTheme.typography.bodySmall)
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
