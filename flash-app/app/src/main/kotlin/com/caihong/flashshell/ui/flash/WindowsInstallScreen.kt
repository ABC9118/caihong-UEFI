package com.caihong.flashshell.ui.flash

import androidx.compose.foundation.layout.Arrangement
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
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.data.WindowsIsoResolver
import com.caihong.flashshell.data.WindowsPartitionPlan
import com.caihong.flashshell.data.WindowsSpacePlan
import com.caihong.flashshell.engine.IsoDownloader
import com.caihong.flashshell.engine.WindowsInstaller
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

private const val GIB = 1073741824L
private const val MIB = 1048576L

private fun gib(bytes: Long): String = "%.1f GiB".format(bytes / 1073741824.0)
private fun mib(bytes: Long): String = "%d MiB".format(bytes / MIB)

/**
 * Windows 安装四步向导（批4 改版）：
 * ① 空间检测（≥80GiB 才下一步）→ ② ISO（官方直链 app 内下载；或用户自带镜像走系统文件管理器）
 * → ③ 分区（可分配空间里自选 ESP / Windows 大小，余量=未分配）→ ④ 确认（ISO + 分区表预览）
 * → 确认后才执行实际安装（建分区、格式化、解包、ESP 启动文件、GUID 继承）。
 */
@Composable
fun WindowsInstallScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val installer = remember { WindowsInstaller(context) }

    var step by remember { mutableStateOf(1) }

    // ① 空间检测
    var plan by remember { mutableStateOf<WindowsSpacePlan.Plan?>(null) }
    var checking by remember { mutableStateOf(true) }
    var planNote by remember { mutableStateOf("正在检查可分配空间…") }

    // ② ISO
    var isoFile by remember { mutableStateOf<File?>(null) }
    var isoNote by remember { mutableStateOf<String?>(null) }
    var isoEdition by remember { mutableStateOf<String?>(null) }
    var resolving by remember { mutableStateOf(false) }
    var downloading by remember { mutableStateOf(false) }
    var downloaded by remember { mutableLongStateOf(0L) }
    var totalBytes by remember { mutableLongStateOf(-1L) }
    var linkUrl by remember { mutableStateOf<String?>(null) }
    var isoError by remember { mutableStateOf<String?>(null) }
    var downloaderRef by remember { mutableStateOf<IsoDownloader?>(null) }

    // ③ 分区
    var espBytes by remember { mutableLongStateOf(WindowsPartitionPlan.DEFAULT_ESP_BYTES) }
    var windowsBytes by remember { mutableLongStateOf(0L) }

    // ④ 安装
    var installing by remember { mutableStateOf(false) }
    var installResult by remember { mutableStateOf<WindowsInstaller.Result?>(null) }

    LaunchedEffect(Unit) {
        val checked = withContext(Dispatchers.IO) {
            runCatching { installer.spacePlan() }.getOrNull()
        }
        plan = checked
        checking = false
        planNote = when {
            checked == null -> "未能解析 userdata 的 GPT/卷容量（需要 root 权限）"
            checked.enough -> "可分配 ${gib(checked.allocatableBytes)}，满足 Windows 安装需求（≥ ${gib(checked.requiredBytes)}）"
            else -> "当前可分配 ${gib(checked.allocatableBytes)}，不足 ${gib(checked.requiredBytes)}；请先回缩容页扩量"
        }
        if (checked != null && checked.enough) {
            val room = checked.allocatableBytes - espBytes
            windowsBytes = (room / GIB) * GIB
        }
    }

    val pickIso = rememberSystemFilePicker { uri ->
        isoError = null
        isoNote = "正在复制所选镜像到应用目录…"
        scope.launch {
            val copied = withContext(Dispatchers.IO) {
                runCatching {
                    pickCopyToPrivate(context, uri, File(context.filesDir, "win-iso"), listOf(".iso", ".img"))
                }.getOrNull()
            }
            if (copied == null) {
                isoNote = null
                isoError = "复制所选镜像失败（空间不足或文件不可读）"
            } else {
                isoFile = copied
                isoEdition = null
                isoNote = "本机镜像 · ${copied.name}"
            }
        }
    }

    val verdict = plan?.let { WindowsPartitionPlan.verify(it.allocatableBytes, espBytes, windowsBytes) }
    val okLayout = (verdict as? WindowsPartitionPlan.Verdict.Ok)?.layout

    AtlasPage(
        title = "安装 Windows",
        subtitle = "四步向导：空间 → ISO → 分区 → 确认",
    ) {
        item(key = "win-step") {
            Row(
                Modifier.fillMaxWidth().padding(vertical = 4.dp),
                horizontalArrangement = Arrangement.spacedBy(6.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                StepChip(1, "空间", step >= 1, step == 1)
                StepChip(2, "ISO", step >= 2, step == 2)
                StepChip(3, "分区", step >= 3, step == 3)
                StepChip(4, "确认", step >= 4, step == 4)
            }
        }

        // ---------------------------------------------------------------- ① 空间
        if (step == 1) {
            item(key = "win-space-label") { AtlasSectionLabel(text = "① 空间检测") }
            item(key = "win-space") {
                GlasmioCard {
                    GlasmioCardTitle(title = "可分配空间")
                    Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                        Text(
                            if (checking) "正在检查可分配空间…" else planNote,
                            style = GlasmioTheme.typography.bodyMedium,
                        )
                        Spacer(Modifier.height(6.dp))
                        plan?.let {
                            Text(
                                "可分配 ${gib(it.allocatableBytes)} · 需求 ≥ ${gib(it.requiredBytes)}",
                                style = GlasmioTheme.typography.bodySmall,
                                color = LocalGlassColors.current.secondaryContent,
                            )
                        }
                    }
                }
            }
            item(key = "win-space-next") {
                GlasmioButton(
                    onClick = { step = 2 },
                    enabled = plan?.enough == true && !checking,
                    modifier = Modifier.fillMaxWidth(),
                ) { Text("下一步：选择 ISO") }
            }
        }

        // ---------------------------------------------------------------- ② ISO
        if (step == 2) {
            item(key = "win-iso-label") { AtlasSectionLabel(text = "② Windows 11 Arm64 ISO") }
            item(key = "win-iso") {
                GlasmioCard {
                    GlasmioCardTitle(title = "官方直链下载")
                    Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                        Text(
                            "自动走微软 windows11arm64 官方接口拿直链并在 app 内下载（约 5 GB）；" +
                                "也支持选择本机自带的 ISO 镜像。",
                            style = GlasmioTheme.typography.bodySmall,
                            color = LocalGlassColors.current.secondaryContent,
                        )
                        Spacer(Modifier.height(10.dp))
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            GlasmioButton(
                                onClick = {
                                    if (resolving || downloading) return@GlasmioButton
                                    resolving = true
                                    isoError = null
                                    scope.launch {
                                        when (val r = withContext(Dispatchers.IO) { WindowsIsoResolver.resolve() }) {
                                            is WindowsIsoResolver.IsoResolve.Link -> {
                                                linkUrl = r.url
                                                isoEdition = "edition ${r.editionId} / SKU ${r.skuId}"
                                            }
                                            is WindowsIsoResolver.IsoResolve.Failed -> isoError = r.reason
                                        }
                                        resolving = false
                                    }
                                },
                                enabled = !resolving && !downloading,
                            ) { Text(if (resolving) "正在获取直链…" else "获取官方直链") }
                            GlasmioButton(
                                onClick = { pickIso() },
                                enabled = !downloading,
                            ) { Text("选择本机 ISO") }
                        }
                        linkUrl?.let { url ->
                            Spacer(Modifier.height(8.dp))
                            Text(
                                isoEdition ?: "直链已获取",
                                style = GlasmioTheme.typography.bodyMedium,
                                fontWeight = FontWeight.SemiBold,
                            )
                            Text(
                                url,
                                style = GlasmioTheme.typography.bodySmall,
                                color = LocalGlassColors.current.secondaryContent,
                            )
                        }
                        if (linkUrl != null && !downloading) {
                            Spacer(Modifier.height(8.dp))
                            GlasmioButton(
                                onClick = {
                                    val url = linkUrl ?: return@GlasmioButton
                                    downloading = true
                                    isoError = null
                                    downloaded = 0L
                                    totalBytes = -1L
                                    scope.launch {
                                        val dl = IsoDownloader(File(context.filesDir, "win-iso"))
                                        downloaderRef = dl
                                        val outcome = withContext(Dispatchers.IO) {
                                            dl.download(url, "win11-arm64.iso") { done, total ->
                                                downloaded = done
                                                totalBytes = total
                                            }
                                        }
                                        downloading = false
                                        when (outcome) {
                                            is IsoDownloader.Outcome.Done -> {
                                                isoFile = outcome.file
                                                isoNote = "官方镜像 · ${outcome.file.name}"
                                            }
                                            is IsoDownloader.Outcome.Failed -> isoError = outcome.message
                                            IsoDownloader.Outcome.Cancelled -> isoError = "已取消"
                                        }
                                    }
                                },
                                modifier = Modifier.fillMaxWidth(),
                            ) { Text("下载到应用目录") }
                        }
                        if (downloading) {
                            Spacer(Modifier.height(8.dp))
                            val total = totalBytes
                            val pct = if (total > 0) (downloaded * 100 / total).toInt() else -1
                            Text(
                                if (pct >= 0) "下载中 $pct% · ${gib(downloaded)} / ${gib(total)}"
                                else "下载中 ${gib(downloaded)}",
                                style = GlasmioTheme.typography.bodySmall,
                            )
                        }
                        isoFile?.let { f ->
                            Spacer(Modifier.height(8.dp))
                            Text(
                                "${isoNote ?: f.name} · ${gib(f.length())}",
                                style = GlasmioTheme.typography.bodyMedium,
                                fontWeight = FontWeight.SemiBold,
                            )
                        }
                        isoNote?.takeIf { it.startsWith("正在") }?.let {
                            Spacer(Modifier.height(4.dp))
                            Text(it, style = GlasmioTheme.typography.bodySmall)
                        }
                        isoError?.let {
                            Spacer(Modifier.height(8.dp))
                            Text("✗ $it", style = GlasmioTheme.typography.bodyMedium)
                        }
                    }
                }
            }
            item(key = "win-iso-nav") {
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    GlasmioButton(onClick = { step = 1 }, enabled = !downloading) { Text("上一步") }
                    GlasmioButton(
                        onClick = { step = 3 },
                        enabled = isoFile != null && !downloading,
                        modifier = Modifier.weight(1f),
                    ) { Text("下一步：分配分区") }
                }
            }
        }

        // ---------------------------------------------------------------- ③ 分区
        if (step == 3) {
            item(key = "win-part-label") { AtlasSectionLabel(text = "③ 分区大小") }
            item(key = "win-part") {
                GlasmioCard {
                    GlasmioCardTitle(title = "可分配空间里自选")
                    Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                        val alloc = plan?.allocatableBytes ?: 0L
                        Text(
                            "可分配 ${gib(alloc)}",
                            style = GlasmioTheme.typography.bodySmall,
                            color = LocalGlassColors.current.secondaryContent,
                        )
                        Spacer(Modifier.height(10.dp))
                        SizeStepper(
                            label = "EFI 系统分区（ESP）",
                            value = "${mib(espBytes)}",
                            canMinus = espBytes - WindowsPartitionPlan.ESP_STEP_BYTES >= WindowsPartitionPlan.MIN_ESP_BYTES,
                            canPlus = espBytes + WindowsPartitionPlan.ESP_STEP_BYTES <= WindowsPartitionPlan.MAX_ESP_BYTES &&
                                espBytes + WindowsPartitionPlan.ESP_STEP_BYTES + windowsBytes <= alloc,
                            onMinus = { espBytes -= WindowsPartitionPlan.ESP_STEP_BYTES },
                            onPlus = { espBytes += WindowsPartitionPlan.ESP_STEP_BYTES },
                        )
                        Spacer(Modifier.height(10.dp))
                        SizeStepper(
                            label = "Windows 分区（NTFS）",
                            value = "${windowsBytes / GIB} GiB",
                            canMinus = windowsBytes - WindowsPartitionPlan.WINDOWS_STEP_BYTES >= WindowsPartitionPlan.MIN_WINDOWS_BYTES,
                            canPlus = windowsBytes + WindowsPartitionPlan.WINDOWS_STEP_BYTES + espBytes <= alloc,
                            onMinus = { windowsBytes -= WindowsPartitionPlan.WINDOWS_STEP_BYTES },
                            onPlus = { windowsBytes += WindowsPartitionPlan.WINDOWS_STEP_BYTES },
                        )
                        Spacer(Modifier.height(12.dp))
                        val remaining = (alloc - espBytes - windowsBytes).coerceAtLeast(0L)
                        Text(
                            "未分配余量：${gib(remaining)}（不建分区、不格式化）",
                            style = GlasmioTheme.typography.bodyMedium,
                        )
                        when (val v = verdict) {
                            is WindowsPartitionPlan.Verdict.Rejected -> {
                                Spacer(Modifier.height(6.dp))
                                Text("✗ ${v.reason}", style = GlasmioTheme.typography.bodySmall)
                            }
                            else -> Unit
                        }
                    }
                }
            }
            item(key = "win-part-nav") {
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    GlasmioButton(onClick = { step = 2 }) { Text("上一步") }
                    GlasmioButton(
                        onClick = { step = 4 },
                        enabled = okLayout != null,
                        modifier = Modifier.weight(1f),
                    ) { Text("下一步：确认") }
                }
            }
        }

        // ---------------------------------------------------------------- ④ 确认
        if (step == 4) {
            item(key = "win-confirm-label") { AtlasSectionLabel(text = "④ 确认") }
            item(key = "win-confirm") {
                GlasmioCard {
                    GlasmioCardTitle(title = "安装摘要")
                    Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                        isoFile?.let { f ->
                            Text(
                                "ISO：${f.name} · ${gib(f.length())}" + (isoEdition?.let { " · $it" } ?: ""),
                                style = GlasmioTheme.typography.bodyMedium,
                                fontWeight = FontWeight.SemiBold,
                            )
                        }
                        Spacer(Modifier.height(10.dp))
                        Text("分区表预览", style = GlasmioTheme.typography.bodyMedium, fontWeight = FontWeight.SemiBold)
                        Spacer(Modifier.height(6.dp))
                        val alloc = plan?.allocatableBytes ?: 0L
                        PreviewRow("userdata", "保持不动（已缩容）", Color(0xFF5E7C8A))
                        PreviewRow("ESP", mib(espBytes) + " · FAT32", Color(0xFF7C8A62))
                        PreviewRow("Windows", "${windowsBytes / GIB} GiB · NTFS", Color(0xFF8A7183))
                        PreviewRow(
                            "未分配",
                            gib((alloc - espBytes - windowsBytes).coerceAtLeast(0L)),
                            Color(0xFFB0764C),
                        )
                        Spacer(Modifier.height(10.dp))
                        Text(
                            "确认后才会执行：新建 ESP 与 Windows 分区 → 格式化 → 挂载 ISO → " +
                                "wimlib 解包 install.wim → 写 ESP 启动文件（bootmgfw/BOOTAA64）→ 继承旧 Windows 分区 GUID。",
                            style = GlasmioTheme.typography.bodySmall,
                            color = LocalGlassColors.current.secondaryContent,
                        )
                    }
                }
            }
            item(key = "win-confirm-nav") {
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    GlasmioButton(onClick = { step = 3 }, enabled = !installing) { Text("上一步") }
                    GlasmioButton(
                        onClick = {
                            val iso = isoFile ?: return@GlasmioButton
                            if (installing || okLayout == null) return@GlasmioButton
                            installing = true
                            installResult = null
                            scope.launch {
                                installResult = withContext(Dispatchers.IO) {
                                    runCatching {
                                        installer.install(iso.absolutePath, espBytes, windowsBytes)
                                    }.getOrElse {
                                        WindowsInstaller.Result.Failed("run", "安装异常：${it.message}")
                                    }
                                }
                                installing = false
                            }
                        },
                        enabled = !installing && okLayout != null && isoFile != null,
                        modifier = Modifier.weight(1f),
                    ) { Text(if (installing) "正在安装…" else "确认并开始安装") }
                }
            }
            installResult?.let { res ->
                item(key = "win-result") {
                    GlasmioCard {
                        GlasmioCardTitle(
                            title = when (res) {
                                is WindowsInstaller.Result.Done -> "安装完成"
                                is WindowsInstaller.Result.Failed -> "安装失败"
                                else -> "进行中"
                            },
                        )
                        Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                            Text(
                                when (res) {
                                    is WindowsInstaller.Result.Done ->
                                        "已安装到 ${res.windowsAlias}，请重启后从 UEFI 菜单选择 Windows"
                                    is WindowsInstaller.Result.Failed -> "${res.stage}: ${res.message}"
                                    else -> "已推进一个阶段：$res"
                                },
                                style = GlasmioTheme.typography.bodyMedium,
                            )
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun StepChip(index: Int, label: String, reached: Boolean, current: Boolean) {
    val colors = LocalGlassColors.current
    Text(
        text = "$index $label",
        style = GlasmioTheme.typography.labelMedium,
        color = when {
            current -> colors.content
            reached -> colors.content.copy(alpha = 0.8f)
            else -> colors.secondaryContent.copy(alpha = 0.6f)
        },
        fontWeight = if (current) FontWeight.Bold else FontWeight.Normal,
    )
}

@Composable
private fun SizeStepper(
    label: String,
    value: String,
    canMinus: Boolean,
    canPlus: Boolean,
    onMinus: () -> Unit,
    onPlus: () -> Unit,
) {
    Column {
        Text(
            label,
            style = GlasmioTheme.typography.bodySmall,
            color = LocalGlassColors.current.secondaryContent,
        )
        Row(
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            GlasmioButton(onClick = onMinus, enabled = canMinus) { Text("−") }
            Text(value, style = GlasmioTheme.typography.titleMedium, fontWeight = FontWeight.Bold)
            GlasmioButton(onClick = onPlus, enabled = canPlus) { Text("+") }
        }
    }
}

@Composable
private fun PreviewRow(name: String, detail: String, tone: Color) {
    Row(
        Modifier.fillMaxWidth().padding(vertical = 3.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            text = name,
            style = GlasmioTheme.typography.bodyMedium,
            fontWeight = FontWeight.SemiBold,
            color = tone,
            modifier = Modifier.weight(1f),
        )
        Text(detail, style = GlasmioTheme.typography.bodySmall)
    }
}
