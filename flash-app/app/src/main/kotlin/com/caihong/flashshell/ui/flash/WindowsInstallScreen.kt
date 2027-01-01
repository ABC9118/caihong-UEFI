package com.caihong.flashshell.ui.flash

import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.animation.togetherWith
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
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.OutlinedTextField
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
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.data.FileBrowserMath
import com.caihong.flashshell.data.WindowsIsoResolver
import com.caihong.flashshell.data.WindowsPartitionPlan
import com.caihong.flashshell.data.WindowsSpacePlan
import com.caihong.flashshell.engine.IsoDownloader
import com.caihong.flashshell.engine.PickedFile
import com.caihong.flashshell.engine.WindowsInstaller
import com.caihong.flashshell.ui.designsystem.AtlasColors
import com.caihong.flashshell.ui.designsystem.AtlasPage
import com.caihong.flashshell.ui.designsystem.AtlasSectionLabel
import com.caihong.flashshell.ui.files.AppFilePickerDialog
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.ui.GlasmioButton
import io.github.neoruaa.glasmio.ui.GlasmioCard
import io.github.neoruaa.glasmio.ui.GlasmioCardTitle
import io.github.neoruaa.glasmio.ui.GlasmioGroupedList
import io.github.neoruaa.glasmio.ui.GlasmioSlider
import io.github.neoruaa.glasmio.ui.GlasmioListRow
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

private const val GIB = 1073741824L
private const val MIB = 1048576L

private fun gib(bytes: Long): String = "%.1f GiB".format(bytes / 1073741824.0)
private fun mib(bytes: Long): String = "%d MiB".format(bytes / MIB)

private const val STEP_SPACE = 1
private const val STEP_ISO = 2
private const val STEP_PARTITION = 3
private const val STEP_CONFIRM = 4

/**
 * Windows 安装四步向导：
 * ① 空间检测（≥80 GiB 才放行）→ ② ISO（拿官方直链，或选本机 ISO）
 * → ③ 分区（自选 ESP / Windows 大小，余量保持未分配）→ ④ 确认（摘要，确认后才开始下载与安装）。
 * 每步按钮固定在页面底部，步骤切换带方向感的滑动淡入。
 */
@Composable
fun WindowsInstallScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val installer = remember { WindowsInstaller(context) }

    var step by remember { mutableStateOf(STEP_SPACE) }

    var plan by remember { mutableStateOf<WindowsSpacePlan.Plan?>(null) }
    var checking by remember { mutableStateOf(true) }
    var planNote by remember { mutableStateOf("正在检查可分配空间…") }

    var linkUrl by remember { mutableStateOf<String?>(null) }
    var linkEdition by remember { mutableStateOf<String?>(null) }
    var resolving by remember { mutableStateOf(false) }
    var picking by remember { mutableStateOf(false) }
    var importing by remember { mutableStateOf(false) }
    var pickedIsoPath by remember { mutableStateOf<String?>(null) }
    var pickedIsoName by remember { mutableStateOf<String?>(null) }
    var pickedIsoSize by remember { mutableStateOf<Long?>(null) }
    var isoFile by remember { mutableStateOf<File?>(null) }
    var isoName by remember { mutableStateOf<String?>(null) }
    var isoError by remember { mutableStateOf<String?>(null) }

    var espBytes by remember { mutableLongStateOf(WindowsPartitionPlan.DEFAULT_ESP_BYTES) }
    var windowsBytes by remember { mutableLongStateOf(0L) }

    var installing by remember { mutableStateOf(false) }
    var downloading by remember { mutableStateOf(false) }
    var downloaded by remember { mutableLongStateOf(0L) }
    var totalBytes by remember { mutableLongStateOf(-1L) }
    var phaseLabel by remember { mutableStateOf("") }
    var installResult by remember { mutableStateOf<WindowsInstaller.Result?>(null) }

    LaunchedEffect(Unit) {
        val checked = withContext(Dispatchers.IO) {
            runCatching { installer.spacePlan() }.getOrNull()
        }
        plan = checked
        checking = false
        planNote = when {
            checked == null -> "没能读取分区信息（需要 root 权限）"
            checked.enough -> "可用空间 ${gib(checked.allocatableBytes)}，够装 Windows（至少需要 ${gib(checked.requiredBytes)}）"
            else -> "可用空间只有 ${gib(checked.allocatableBytes)}，还差 ${gib(checked.requiredBytes - checked.allocatableBytes)}——先回缩容页腾出更多空间"
        }
        if (checked != null && checked.enough) {
            windowsBytes = ((checked.allocatableBytes - espBytes) / GIB) * GIB
        }
    }

    val verdict = plan?.let { WindowsPartitionPlan.verify(it.allocatableBytes, espBytes, windowsBytes) }
    val okLayout = (verdict as? WindowsPartitionPlan.Verdict.Ok)?.layout
    val isoReady = isoFile != null || pickedIsoPath != null || linkUrl != null

    val canNext = when (step) {
        STEP_SPACE -> plan?.enough == true && !checking
        STEP_ISO -> isoReady && !importing && !resolving
        STEP_PARTITION -> okLayout != null
        else -> okLayout != null && isoReady && !installing
    }

    fun startInstall() {
        val layout = okLayout ?: return
        if (installing) return
        installing = true
        installResult = null
        isoError = null
        scope.launch {
            var source: File? = isoFile
            val picked = pickedIsoPath
            if (source == null && picked != null) {
                importing = true
                phaseLabel = "正在把 ISO 复制到应用目录…"
                val copied = withContext(Dispatchers.IO) {
                    runCatching {
                        PickedFile.importToPrivate(context, picked, File(context.filesDir, "win-iso"))
                    }.getOrNull()
                }
                importing = false
                if (copied == null) {
                    isoError = "复制 ISO 失败（空间不足或文件不可读）"
                    installing = false
                    return@launch
                }
                source = copied
                isoFile = copied
                isoName = copied.name
            }
            if (source == null) {
                val url = linkUrl
                if (url == null) {
                    installResult = WindowsInstaller.Result.Failed("iso", "没有可用的 ISO")
                    installing = false
                    return@launch
                }
                downloading = true
                downloaded = 0L
                totalBytes = -1L
                phaseLabel = "正在下载 Windows 镜像…"
                val dl = IsoDownloader(File(context.filesDir, "win-iso"))
                val outcome = withContext(Dispatchers.IO) {
                    dl.download(url, "win11-arm64.iso") { done, total ->
                        downloaded = done
                        totalBytes = total
                    }
                }
                downloading = false
                when (outcome) {
                    is IsoDownloader.Outcome.Done -> {
                        source = outcome.file
                        isoFile = outcome.file
                        isoName = outcome.file.name
                    }
                    is IsoDownloader.Outcome.Failed -> {
                        isoError = "下载失败：${outcome.message}"
                        installing = false
                        return@launch
                    }
                    IsoDownloader.Outcome.Cancelled -> {
                        installing = false
                        return@launch
                    }
                }
            }
            val iso = source ?: run {
                installing = false
                return@launch
            }
            phaseLabel = "正在安装，请勿关机…"
            installResult = withContext(Dispatchers.IO) {
                runCatching { installer.install(iso.absolutePath, espBytes, layout.windowsBytes) }.getOrElse {
                    WindowsInstaller.Result.Failed("run", "安装异常：${it.message}")
                }
            }
            installing = false
            phaseLabel = ""
        }
    }

    if (picking) {
        AppFilePickerDialog(
            title = "选择 Windows ISO",
            hint = "选择手机里的 Windows 11 Arm64 镜像（.iso）。文件会被复制到应用目录，约几分钟。",
            suffixes = listOf(".iso", ".img"),
            onDismiss = { picking = false },
            onPick = { entry ->
                picking = false
                isoError = null
                pickedIsoPath = entry.path
                pickedIsoSize = entry.sizeBytes
                pickedIsoName = entry.name
                isoFile = null
                linkUrl = null
                linkEdition = null
            },
        )
    }

    AtlasPage(
        title = "安装 Windows",
        subtitle = "四步完成：查空间 → 选镜像 → 分空间 → 确认安装",
        footer = {
            WizardFooter(
                step = step,
                canNext = canNext,
                busy = installing,
                onPrev = { if (step > STEP_SPACE) step -= 1 },
                onNext = { if (step < STEP_CONFIRM) step += 1 else startInstall() },
            )
        },
    ) {
        item(key = "win-steps") { StepIndicator(step) }

        item(key = "win-body") {
            AnimatedContent(
                targetState = step,
                transitionSpec = {
                    val forward = targetState > initialState
                    val enter = slideInHorizontally(tween(260)) { if (forward) it / 5 else -it / 5 } +
                        fadeIn(tween(220))
                    val exit = slideOutHorizontally(tween(220)) { if (forward) -it / 6 else it / 6 } +
                        fadeOut(tween(160))
                    enter togetherWith exit
                },
                label = "windows-wizard-step",
            ) { current ->
                Column {
                    when (current) {
                        STEP_SPACE -> StepSpace(
                            checking = checking,
                            plan = plan,
                            note = planNote,
                        )
                        STEP_ISO -> StepIso(
                            resolving = resolving,
                            importing = importing,
                            linkUrl = linkUrl,
                            linkEdition = linkEdition,
                            isoName = isoName,
                            isoFile = isoFile,
                            pickedIsoName = pickedIsoName,
                            pickedIsoSize = pickedIsoSize,
                            error = isoError,
                            onResolve = {
                                if (resolving) return@StepIso
                                resolving = true
                                isoError = null
                                scope.launch {
                                    when (val r = withContext(Dispatchers.IO) { WindowsIsoResolver.resolve() }) {
                                        is WindowsIsoResolver.IsoResolve.Link -> {
                                            linkUrl = r.url
                                            linkEdition = "官方版（edition ${r.editionId} / SKU ${r.skuId}）"
                                        }
                                        is WindowsIsoResolver.IsoResolve.Failed -> isoError = "获取失败：${r.reason}"
                                    }
                                    resolving = false
                                }
                            },
                            onPick = { picking = true },
                        )
                        STEP_PARTITION -> StepPartition(
                            allocatableBytes = plan?.allocatableBytes ?: 0L,
                            espBytes = espBytes,
                            windowsBytes = windowsBytes,
                            verdict = verdict,
                            onEsp = { espBytes = it },
                            onWindows = { windowsBytes = it },
                        )
                        else -> StepConfirm(
                            isoName = isoName ?: pickedIsoName,
                            isoEdition = linkEdition,
                            isoSize = isoFile?.length() ?: pickedIsoSize,
                            allocatableBytes = plan?.allocatableBytes ?: 0L,
                            userdataBytes = plan?.userdataBytes ?: 0L,
                            espBytes = espBytes,
                            windowsBytes = windowsBytes,
                            installing = installing,
                            downloading = downloading,
                            downloaded = downloaded,
                            totalBytes = totalBytes,
                            phaseLabel = phaseLabel,
                            result = installResult,
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun StepIndicator(step: Int) {
    Row(
        Modifier.fillMaxWidth().padding(top = 2.dp, bottom = 10.dp),
        horizontalArrangement = Arrangement.spacedBy(6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        val labels = listOf("1 空间", "2 镜像", "3 分区", "4 确认")
        labels.forEachIndexed { index, label ->
            val number = index + 1
            val active = number == step
            Text(
                text = label,
                style = GlasmioTheme.typography.labelMedium,
                color = when {
                    active -> LocalGlassColors.current.content
                    number < step -> LocalGlassColors.current.content.copy(alpha = 0.75f)
                    else -> LocalGlassColors.current.secondaryContent.copy(alpha = 0.55f)
                },
                fontWeight = if (active) FontWeight.Bold else FontWeight.Normal,
            )
            if (index != labels.lastIndex) {
                Text(
                    text = "›",
                    style = GlasmioTheme.typography.labelMedium,
                    color = LocalGlassColors.current.secondaryContent.copy(alpha = 0.5f),
                )
            }
        }
    }
}

@Composable
private fun WizardFooter(
    step: Int,
    canNext: Boolean,
    busy: Boolean,
    onPrev: () -> Unit,
    onNext: () -> Unit,
) {
    Row(
        Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.spacedBy(10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (step > STEP_SPACE) {
            GlasmioButton(onClick = onPrev, enabled = !busy) { Text("上一步") }
        }
        GlasmioButton(
            onClick = onNext,
            enabled = if (step == STEP_CONFIRM) canNext else canNext && !busy,
            modifier = Modifier.weight(1f),
        ) {
            Text(
                when {
                    step == STEP_CONFIRM && busy -> "正在安装…"
                    step == STEP_CONFIRM -> "确认并开始安装"
                    else -> "下一步"
                },
            )
        }
    }
}

@Composable
private fun StepCard(title: String, content: @Composable () -> Unit) {
    GlasmioCard {
        GlasmioCardTitle(title = title)
        Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) { content() }
    }
}

@Composable
private fun Hint(text: String) {
    Text(
        text = text,
        style = GlasmioTheme.typography.bodySmall,
        color = LocalGlassColors.current.secondaryContent,
    )
}

@Composable
private fun StepSpace(checking: Boolean, plan: WindowsSpacePlan.Plan?, note: String) {
    AtlasSectionLabel(text = "检查可用空间")
    Spacer(Modifier.height(6.dp))
    StepCard(title = "能不能装？") {
        Text(
            when {
                checking -> "正在检查…"
                plan?.enough == true -> "✓ 可以安装"
                else -> "✗ 现在还不能装"
            },
            style = GlasmioTheme.typography.titleMedium,
            fontWeight = FontWeight.Bold,
        )
        Spacer(Modifier.height(6.dp))
        Text(note, style = GlasmioTheme.typography.bodyMedium)
        if (plan?.enough == true) {
            Spacer(Modifier.height(8.dp))
            Hint("下一步选 Windows 镜像。")
        }
    }
}

@Composable
private fun StepIso(
    resolving: Boolean,
    importing: Boolean,
    linkUrl: String?,
    linkEdition: String?,
    isoName: String?,
    isoFile: File?,
    pickedIsoName: String?,
    pickedIsoSize: Long?,
    error: String?,
    onResolve: () -> Unit,
    onPick: () -> Unit,
) {
    AtlasSectionLabel(text = "选择 Windows 11 Arm64 镜像")
    Spacer(Modifier.height(6.dp))
    StepCard(title = "方式一：自动取官网直链") {
        Hint("向微软官网拿当前官方下载直链。下一步确认后才会真正下载，现在不会占流量。")
        Spacer(Modifier.height(10.dp))
        GlasmioButton(onClick = onResolve, enabled = !resolving && !importing, modifier = Modifier.fillMaxWidth()) {
            Text(if (resolving) "正在获取…" else "获取官方直链")
        }
        linkUrl?.let {
            Spacer(Modifier.height(10.dp))
            Text("✓ 已获取官方直链", style = GlasmioTheme.typography.bodyMedium, fontWeight = FontWeight.SemiBold)
            linkEdition?.let { edition -> Hint(edition) }
        }
    }
    Spacer(Modifier.height(10.dp))
    StepCard(title = "方式二：用本机已有的 ISO") {
        Hint("已经提前下载好 Windows 镜像的话，这里从手机存储里选它（.iso 文件）。")
        Spacer(Modifier.height(10.dp))
        GlasmioButton(onClick = onPick, enabled = !importing && !resolving, modifier = Modifier.fillMaxWidth()) {
            Text(if (importing) "正在导入…" else "选择本机 ISO…")
        }
        val pickedName = isoName ?: pickedIsoName
        if (pickedName != null) {
            Spacer(Modifier.height(10.dp))
            Text("✓ 已选：$pickedName", style = GlasmioTheme.typography.bodyMedium, fontWeight = FontWeight.SemiBold)
            val size = isoFile?.length() ?: pickedIsoSize
            if (size != null) Hint("大小 ${gib(size)}" + if (isoFile == null) " · 确认后才复制到应用目录" else "")
        }
    }
    error?.let {
        Spacer(Modifier.height(10.dp))
        Text("✗ $it", style = GlasmioTheme.typography.bodyMedium)
    }
}

@Composable
private fun StepPartition(
    allocatableBytes: Long,
    espBytes: Long,
    windowsBytes: Long,
    verdict: WindowsPartitionPlan.Verdict?,
    onEsp: (Long) -> Unit,
    onWindows: (Long) -> Unit,
) {
    AtlasSectionLabel(text = "分配空间")
    Spacer(Modifier.height(6.dp))
    StepCard(title = "怎么分这 ${gib(allocatableBytes)}？") {
        Hint("ESP 是开机引导用的小分区，最少 1.5 GiB（默认就是最省空间的 1.5 GiB）；剩下的分给 Windows，没用完的部分保持未分配。")
        Spacer(Modifier.height(12.dp))
        val espMax = minOf(WindowsPartitionPlan.MAX_ESP_BYTES, (allocatableBytes - WindowsPartitionPlan.MIN_WINDOWS_BYTES).coerceAtLeast(WindowsPartitionPlan.MIN_ESP_BYTES))
        val winMax = (allocatableBytes - espBytes).coerceAtLeast(WindowsPartitionPlan.MIN_WINDOWS_BYTES)
        SizeControl(
            label = "引导分区（ESP）",
            valueGiB = espBytes / GIB.toDouble(),
            minGiB = WindowsPartitionPlan.MIN_ESP_BYTES / GIB.toDouble(),
            maxGiB = espMax / GIB.toDouble(),
            stepGiB = 0.25,
            onChangeGiB = { onEsp((it * GIB).toLong()) },
        )
        Spacer(Modifier.height(8.dp))
        SizeControl(
            label = "Windows 分区",
            valueGiB = windowsBytes / GIB.toDouble(),
            minGiB = WindowsPartitionPlan.MIN_WINDOWS_BYTES / GIB.toDouble(),
            maxGiB = winMax / GIB.toDouble(),
            stepGiB = 1.0,
            onChangeGiB = { onWindows((it * GIB).toLong()) },
        )
        Spacer(Modifier.height(12.dp))
        val remaining = (allocatableBytes - espBytes - windowsBytes).coerceAtLeast(0L)
        Text(
            "剩下未分配：${gib(remaining)}",
            style = GlasmioTheme.typography.bodyMedium,
            fontWeight = FontWeight.SemiBold,
        )
        Hint("未分配的空间不会被格式化，之后可以再建别的分区。")
        if (verdict is WindowsPartitionPlan.Verdict.Rejected) {
            Spacer(Modifier.height(8.dp))
            Text("✗ ${verdict.reason}", style = GlasmioTheme.typography.bodySmall)
        }
    }
}

@Composable
private fun StepConfirm(
    isoName: String?,
    isoEdition: String?,
    isoSize: Long?,
    allocatableBytes: Long,
    userdataBytes: Long,
    espBytes: Long,
    windowsBytes: Long,
    installing: Boolean,
    downloading: Boolean,
    downloaded: Long,
    totalBytes: Long,
    phaseLabel: String,
    result: WindowsInstaller.Result?,
) {
    AtlasSectionLabel(text = "确认后开始")
    Spacer(Modifier.height(6.dp))
    StepCard(title = "要装的东西") {
        Text(
            isoName ?: "官方直链（确认后先下载）",
            style = GlasmioTheme.typography.bodyMedium,
            fontWeight = FontWeight.SemiBold,
        )
        val detail = buildString {
            isoSize?.let { append("大小 ${gib(it)}") }
            isoEdition?.let { if (isNotEmpty()) append(" · "); append(it) }
        }
        if (detail.isNotEmpty()) {
            Spacer(Modifier.height(2.dp))
            Hint(detail)
        }
        Spacer(Modifier.height(12.dp))
        Text("分区表会怎么变", style = GlasmioTheme.typography.bodyMedium, fontWeight = FontWeight.SemiBold)
        Spacer(Modifier.height(8.dp))
        PartitionChangeBars(
            userdataBytes = userdataBytes,
            allocatableBytes = allocatableBytes,
            espBytes = espBytes,
            windowsBytes = windowsBytes,
        )
        Spacer(Modifier.height(12.dp))
        Hint(
            "点下面的按钮后才开始动：先建两个新分区并格式化，再把镜像解包进去，最后写入开机文件。" +
                "过程中请保持电量充足、不要关机。",
        )
    }

    if (installing) {
        Spacer(Modifier.height(10.dp))
        StepCard(title = "正在安装") {
            if (downloading) {
                val pct = if (totalBytes > 0) (downloaded * 100 / totalBytes).toInt() else -1
                Text(
                    if (pct >= 0) "下载镜像 $pct%（${gib(downloaded)} / ${gib(totalBytes)}）"
                    else "下载镜像 ${gib(downloaded)}",
                    style = GlasmioTheme.typography.bodyMedium,
                )
            } else {
                Text(phaseLabel.ifEmpty { "处理中…" }, style = GlasmioTheme.typography.bodyMedium)
            }
        }
    }

    result?.let { res ->
        Spacer(Modifier.height(10.dp))
        StepCard(
            title = when (res) {
                is WindowsInstaller.Result.Done -> "安装完成"
                is WindowsInstaller.Result.Failed -> "安装失败"
                else -> "进行中"
            },
        ) {
            Text(
                when (res) {
                    is WindowsInstaller.Result.Done -> "Windows 已装进 ${res.windowsAlias}。重启后从开机菜单选 Windows 即可进入。"
                    is WindowsInstaller.Result.Failed -> "失败步骤：${res.stage}\n${res.message}"
                    else -> "已推进一个阶段：$res"
                },
                style = GlasmioTheme.typography.bodyMedium,
            )
        }
    }
}

@Composable
private fun SizeControl(
    label: String,
    valueGiB: Double,
    minGiB: Double,
    maxGiB: Double,
    stepGiB: Double,
    onChangeGiB: (Double) -> Unit,
) {
    val colors = LocalGlassColors.current
    val safeMax = maxGiB.coerceAtLeast(minGiB)
    var text by remember(label) { mutableStateOf(formatGiB(valueGiB)) }
    LaunchedEffect(valueGiB) {
        if (text.toDoubleOrNull()?.let { (it * 100).toLong() } != (valueGiB * 100).toLong()) {
            text = formatGiB(valueGiB)
        }
    }
    Column {
        Hint(label)
        if (safeMax > minGiB + 0.001) {
            GlasmioSlider(
                value = valueGiB.toFloat().coerceIn(minGiB.toFloat(), safeMax.toFloat()),
                onValueChange = { raw -> onChangeGiB(snapGiB(raw.toDouble(), minGiB, safeMax, stepGiB)) },
                valueRange = minGiB.toFloat()..safeMax.toFloat(),
                enabled = true,
                modifier = Modifier.fillMaxWidth(),
            )
        } else {
            Hint("当前没有可调范围（空间不够）")
        }
        Row(verticalAlignment = Alignment.CenterVertically) {
            OutlinedTextField(
                value = text,
                onValueChange = { input ->
                    val cleaned = input.filter { it.isDigit() || it == '.' }
                    if (cleaned.length <= 6) {
                        text = cleaned
                        cleaned.toDoubleOrNull()?.let { typed ->
                            onChangeGiB(snapGiB(typed, minGiB, safeMax, stepGiB))
                        }
                    }
                },
                singleLine = true,
                keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Decimal),
                suffix = { Text("GiB") },
                modifier = Modifier.width(140.dp),
            )
            Spacer(Modifier.width(10.dp))
            Hint("范围 ${formatGiB(minGiB)} – ${formatGiB(safeMax)} GiB，也可以直接输入")
        }
    }
}

private fun formatGiB(value: Double): String =
    if (value >= 100 || value == value.toLong().toDouble()) "%.0f".format(value) else "%.2f".format(value).trimEnd('0').trimEnd('.')

private fun snapGiB(value: Double, min: Double, max: Double, step: Double): Double {
    val clamped = value.coerceIn(min, max)
    val snapped = min + Math.round((clamped - min) / step) * step
    return snapped.coerceIn(min, max)
}

private data class BarSeg(val label: String, val bytes: Long, val color: Color)

private val UserdataTone = Color(0xFF4E7C93)
private val EspTone = Color(0xFF7C8A62)
private val WindowsTone = Color(0xFF8A7183)
private val FreeTone = Color(0xFFB0764C)

@Composable
private fun PartitionChangeBars(
    userdataBytes: Long,
    allocatableBytes: Long,
    espBytes: Long,
    windowsBytes: Long,
) {
    val unallocated = (allocatableBytes - espBytes - windowsBytes).coerceAtLeast(0L)
    val total = (userdataBytes + allocatableBytes).coerceAtLeast(1L)
    val before = listOf(
        BarSeg("Android 数据", userdataBytes, UserdataTone),
        BarSeg("未分配", allocatableBytes, FreeTone),
    )
    val after = listOf(
        BarSeg("Android 数据", userdataBytes, UserdataTone),
        BarSeg("ESP", espBytes, EspTone),
        BarSeg("Windows", windowsBytes, WindowsTone),
        BarSeg("未分配", unallocated, FreeTone),
    )
    Column {
        Hint("改变前")
        Spacer(Modifier.height(4.dp))
        PartitionBar(before, total)
        Spacer(Modifier.height(4.dp))
        BarLegend(before)
        Spacer(Modifier.height(12.dp))
        Hint("改变后")
        Spacer(Modifier.height(4.dp))
        PartitionBar(after, total)
        Spacer(Modifier.height(4.dp))
        BarLegend(after)
    }
}

@Composable
private fun PartitionBar(segments: List<BarSeg>, total: Long) {
    Row(
        Modifier
            .fillMaxWidth()
            .height(22.dp)
            .clip(RoundedCornerShape(7.dp))
            .background(Color(0x22000000)),
    ) {
        segments.filter { it.bytes > 0L }.forEach { seg ->
            Box(
                Modifier
                    .weight((seg.bytes.toFloat() / total).coerceAtLeast(0.0001f))
                    .fillMaxHeight()
                    .background(seg.color),
            )
        }
    }
}

@Composable
private fun BarLegend(segments: List<BarSeg>) {
    Column {
        segments.filter { it.bytes > 0L }.forEach { seg ->
            Row(
                Modifier.fillMaxWidth().padding(vertical = 2.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Box(
                    Modifier
                        .width(10.dp)
                        .height(10.dp)
                        .clip(RoundedCornerShape(3.dp))
                        .background(seg.color),
                )
                Spacer(Modifier.width(8.dp))
                Text(
                    text = seg.label,
                    style = GlasmioTheme.typography.bodySmall,
                    modifier = Modifier.weight(1f),
                )
                Text(
                    text = gib(seg.bytes),
                    style = GlasmioTheme.typography.bodySmall,
                    color = LocalGlassColors.current.secondaryContent,
                )
            }
        }
    }
}
