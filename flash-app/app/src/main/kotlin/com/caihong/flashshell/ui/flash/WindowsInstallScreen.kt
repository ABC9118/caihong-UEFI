package com.caihong.flashshell.ui.flash

import android.content.Intent
import android.net.Uri
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.OutlinedTextField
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
import androidx.compose.foundation.layout.Arrangement
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.data.WindowsIsoResolver
import com.caihong.flashshell.data.WindowsSpacePlan
import com.caihong.flashshell.engine.ShrinkTransaction
import com.caihong.flashshell.engine.WindowsInstaller
import com.caihong.flashshell.ui.designsystem.AtlasPage
import com.caihong.flashshell.ui.designsystem.AtlasSectionLabel
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.ui.GlasmioButton
import io.github.neoruaa.glasmio.ui.GlasmioCard
import io.github.neoruaa.glasmio.ui.GlasmioCardTitle
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

private fun gb(bytes: Long): String = "%.1f GiB".format(bytes / 1073741824.0)

/**
 * 批3 · Windows 安装页：空间检测 → ISO 直链获取（自动 / 手填）→ 安装。
 * 安装主链：新建 NTFS 分区 → mkntfs → loop 挂 ISO → wimlib apply。
 */
@Composable
fun WindowsInstallScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var plan by remember { mutableStateOf<WindowsSpacePlan.Plan?>(null) }
    var planReady by remember { mutableStateOf(false) }
    var planNote by remember { mutableStateOf("正在检查可分配空间…") }
    var resolving by remember { mutableStateOf(false) }
    var isoResult by remember { mutableStateOf<WindowsIsoResolver.IsoResolve?>(null) }
    var manualUrl by remember { mutableStateOf("") }
    var isoPath by remember { mutableStateOf("") }
    var installing by remember { mutableStateOf(false) }
    var installResult by remember { mutableStateOf<WindowsInstaller.Result?>(null) }
    var driverZip by remember { mutableStateOf("") }
    var dropping by remember { mutableStateOf(false) }
    var driverResult by remember { mutableStateOf<WindowsInstaller.Result?>(null) }

    LaunchedEffect(Unit) {
        val checked = withContext(Dispatchers.IO) {
            val journalFile = File(context.applicationContext.filesDir, "shrink-journal.json")
            val inspect = ShrinkTransaction(context, journalFile).inspect()
            val fsBytes = (inspect as? ShrinkTransaction.Inspect.Ok)?.info?.totalBytes ?: 0L
            val tables = LivePartitionSource.readAllGpt()
            var found: WindowsSpacePlan.Plan? = null
            for (t in tables) {
                val p = WindowsSpacePlan.planFromGpt(t, t.diskName, "userdata", null, fsBytes)
                if (p != null) {
                    found = p
                    break
                }
            }
            found
        }
        plan = checked
        planReady = true
        planNote = when {
            checked == null -> "未能解析 userdata 的 GPT/卷容量（需要 root 权限与已完成巡检）"
            checked.enough -> "可分配 ${gb(checked.allocatableBytes)}，满足 Windows 安装需求"
            else -> "当前可分配 ${gb(checked.allocatableBytes)}，不足 ${gb(checked.requiredBytes)}；请先回缩容页扩量"
        }
    }

    AtlasPage(
        title = "安装 Windows",
        subtitle = "Windows 11 Arm64 · 从缩容产出的未分配空间创建 NTFS 并解包镜像",
    ) {
        item(key = "windows-space-label") { AtlasSectionLabel(text = "可分配空间") }
        item(key = "windows-space") {
            GlasmioCard {
                GlasmioCardTitle(title = "空间检测")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    Text(planNote, style = GlasmioTheme.typography.bodyMedium)
                    plan?.let {
                        Spacer(Modifier.height(6.dp))
                        Text(
                            "需 ≥ ${gb(it.requiredBytes)}；当前可分配 ${gb(it.allocatableBytes)}",
                            style = GlasmioTheme.typography.bodySmall,
                            color = LocalGlassColors.current.secondaryContent,
                        )
                    }
                }
            }
        }

        item(key = "windows-iso-label") { AtlasSectionLabel(text = "Windows ISO") }
        item(key = "windows-iso") {
            GlasmioCard {
                GlasmioCardTitle(title = "获取官方 ISO 直链")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    Text(
                        "自动走微软 windows11arm64 官方接口（页面选项 → 校验 → SKU → 直链）。失败时可手填直链。",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(10.dp))
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        GlasmioButton(
                            onClick = {
                                if (resolving) return@GlasmioButton
                                resolving = true
                                isoResult = null
                                scope.launch {
                                    isoResult = withContext(Dispatchers.IO) { WindowsIsoResolver.resolve() }
                                    resolving = false
                                }
                            },
                            enabled = !resolving,
                        ) { Text(if (resolving) "正在获取…" else "自动获取直链") }
                        GlasmioButton(
                            onClick = {
                                val url = (isoResult as? WindowsIsoResolver.IsoResolve.Link)?.url ?: manualUrl.trim()
                                if (WindowsIsoResolver.isValidManualUrl(url)) {
                                    context.startActivity(Intent(Intent.ACTION_VIEW, Uri.parse(url)).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
                                }
                            },
                            enabled = (isoResult as? WindowsIsoResolver.IsoResolve.Link)?.url != null ||
                                WindowsIsoResolver.isValidManualUrl(manualUrl),
                        ) { Text("浏览器打开") }
                    }
                    Spacer(Modifier.height(10.dp))
                    when (val r = isoResult) {
                        is WindowsIsoResolver.IsoResolve.Link -> {
                            Text("直链已获取（edition ${r.editionId} / SKU ${r.skuId}）", fontWeight = FontWeight.SemiBold)
                            Spacer(Modifier.height(4.dp))
                            Text(r.url, style = GlasmioTheme.typography.bodySmall)
                        }
                        is WindowsIsoResolver.IsoResolve.Failed -> {
                            Text("自动获取失败：${r.reason}", style = GlasmioTheme.typography.bodyMedium)
                        }
                        null -> Text(
                            "尚未获取直链",
                            style = GlasmioTheme.typography.bodySmall,
                            color = LocalGlassColors.current.secondaryContent,
                        )
                    }
                    Spacer(Modifier.height(12.dp))
                    OutlinedTextField(
                        value = manualUrl,
                        onValueChange = { manualUrl = it },
                        label = { Text("手动粘贴 https 直链（可选）") },
                        singleLine = true,
                        modifier = Modifier.fillMaxWidth(),
                    )
                }
            }
        }

        item(key = "windows-install-label") { AtlasSectionLabel(text = "安装") }
        item(key = "windows-install") {
            GlasmioCard {
                GlasmioCardTitle(title = "执行安装")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    Text(
                        "请先用浏览器下载 ISO 到设备存储，然后把文件路径填在下面（如 /storage/emulated/0/Download/Win11.iso）。",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(8.dp))
                    OutlinedTextField(
                        value = isoPath,
                        onValueChange = { isoPath = it },
                        label = { Text("ISO 文件路径") },
                        singleLine = true,
                        modifier = Modifier.fillMaxWidth(),
                    )
                    Spacer(Modifier.height(10.dp))
                    GlasmioButton(
                        onClick = {
                            if (installing) return@GlasmioButton
                            installing = true
                            installResult = null
                            scope.launch {
                                installResult = WindowsInstaller(context).install(isoPath.trim())
                                installing = false
                            }
                        },
                        enabled = !installing && isoPath.trim().startsWith("/") && plan?.enough == true,
                        modifier = Modifier.fillMaxWidth(),
                    ) { Text(if (installing) "正在安装…" else "开始安装") }

                    installResult?.let { res ->
                        Spacer(Modifier.height(10.dp))
                        when (res) {
                            is WindowsInstaller.Result.Done -> Text("安装完成：${res.windowsAlias}，请重启后从 UEFI 菜单选择 Windows")
                            is WindowsInstaller.Result.Failed -> Text("失败（${res.stage}）：${res.message}")
                            else -> Text("已推进一个阶段：$res")
                        }
                    }
                }
            }
        }

        item(key = "windows-driver-label") { AtlasSectionLabel(text = "驱动注入") }
        item(key = "windows-driver") {
            GlasmioCard {
                GlasmioCardTitle(title = "投放驱动包")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    Text(
                        "填设备上的驱动 ZIP 路径（至少包含一个 .inf）。校验通过后写入 Drivers/ 与 C:\\Drivers 计划任务，Windows 首次启动自动 DISM 注入。",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(8.dp))
                    OutlinedTextField(
                        value = driverZip,
                        onValueChange = { driverZip = it },
                        label = { Text("驱动 ZIP 路径") },
                        singleLine = true,
                        modifier = Modifier.fillMaxWidth(),
                    )
                    Spacer(Modifier.height(10.dp))
                    GlasmioButton(
                        onClick = {
                            if (dropping) return@GlasmioButton
                            dropping = true
                            driverResult = null
                            scope.launch {
                                driverResult = WindowsInstaller(context).dropDrivers(driverZip.trim())
                                dropping = false
                            }
                        },
                        enabled = !dropping && driverZip.trim().startsWith("/"),
                        modifier = Modifier.fillMaxWidth(),
                    ) { Text(if (dropping) "正在投放…" else "校验并投放驱动") }
                    driverResult?.let { res ->
                        Spacer(Modifier.height(8.dp))
                        when (res) {
                            is WindowsInstaller.Result.Done -> Text("驱动已投放，重启后 Windows 首次启动自动注入（日志 C:\\caihong-driver-inject.log）")
                            is WindowsInstaller.Result.Failed -> Text("失败（${res.stage}）：${res.message}")
                            else -> Text("已推进一个阶段：$res")
                        }
                    }
                }
            }
        }
    }
}
