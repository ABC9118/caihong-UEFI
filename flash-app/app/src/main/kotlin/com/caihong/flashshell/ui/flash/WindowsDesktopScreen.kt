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
import com.caihong.flashshell.data.FileEntry
import com.caihong.flashshell.engine.PickedFile
import com.caihong.flashshell.engine.WindowsDesktop
import com.caihong.flashshell.ui.designsystem.AtlasPage
import com.caihong.flashshell.ui.designsystem.AtlasSectionLabel
import com.caihong.flashshell.ui.files.AppFilePickerDialog
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.ui.GlasmioButton
import io.github.neoruaa.glasmio.ui.GlasmioCard
import io.github.neoruaa.glasmio.ui.GlasmioCardTitle
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

/**
 * Windows 安装/进桌面流水线（2027-01-02 实测口径）：
 * 写镜像（mkntfs + wimlib apply + 剥 SpBcd + oc.cmd）→ 建 ESP（新）→ 状态机三步（每步重启）。
 */
@Composable
fun WindowsDesktopScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val engine = remember { WindowsDesktop(context) }

    var picking by remember { mutableStateOf(false) }
    var wim by remember { mutableStateOf<File?>(null) }
    var isoPath by remember { mutableStateOf<String?>(null) }
    var busy by remember { mutableStateOf(false) }
    var log by remember { mutableStateOf<String?>(null) }
    var stage by remember { mutableStateOf<WindowsDesktop.Stage?>(null) }

    fun refreshStage() {
        scope.launch {
            stage = withContext(Dispatchers.IO) { runCatching { engine.readStage() }.getOrNull() }
        }
    }
    LaunchedEffect(Unit) { refreshStage() }

    if (picking) {
        AppFilePickerDialog(
            title = "选择 Windows 镜像",
            hint = "选择 install.wim（已解包/已注入驱动的镜像文件）。",
            suffixes = listOf(".wim", ".esd", ".iso"),
            onDismiss = { picking = false },
            onPick = { entry: FileEntry ->
                picking = false
                if (entry.name.endsWith(".iso", ignoreCase = true)) {
                    isoPath = entry.path
                    wim = null
                    log = "已选 ISO：${entry.name}（点「解包 ISO」抽 install.wim）"
                } else {
                    busy = true
                    scope.launch {
                        wim = withContext(Dispatchers.IO) {
                            runCatching { PickedFile.importToPrivate(context, entry.path, File(context.filesDir, "win-wim")) }.getOrNull()
                        }
                        busy = false
                        log = if (wim == null) "导入 WIM 失败" else "已选 ${wim?.name}"
                    }
                }
            },
        )
    }

    AtlasPage(title = "安装 Windows（新流程）", subtitle = "写镜像 → 建 ESP → 三次重启进桌面") {
        item(key = "wd-layout-label") { AtlasSectionLabel(text = "⓪ 一键布局") }
        item(key = "wd-layout") {
            GlasmioCard {
                GlasmioCardTitle(title = "按推荐布局建分区")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    Text(
                        "esp 1.66 GiB + msr 16 MiB + windows（剩余，尾部留 60 GiB 给 Linux）。" +
                            "会先备份 GPT，会删除现有的 esp/msr/windows 分区。",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(8.dp))
                    GlasmioButton(
                        onClick = {
                            busy = true; log = "正在按推荐布局建分区…"
                            scope.launch {
                                val r = withContext(Dispatchers.IO) { runCatching { engine.createRecommendedLayout() }.getOrNull() }
                                log = r ?: "已按推荐布局建好 esp / msr / windows"
                                busy = false
                            }
                        },
                        enabled = !busy,
                        modifier = Modifier.fillMaxWidth(),
                    ) { Text("一键建分区") }
                }
            }
        }

        item(key = "wd-wim-label") { AtlasSectionLabel(text = "① 镜像文件（wim）") }
        item(key = "wd-wim") {
            GlasmioCard {
                GlasmioCardTitle(title = "选择镜像")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    Text(
                        "这台设备内核不能挂 ISO：请先在 PC 上抽出 install.wim（或用 Dism++ 处理好）再选这里。",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(8.dp))
                    GlasmioButton(onClick = { picking = true }, enabled = !busy, modifier = Modifier.fillMaxWidth()) {
                        Text(wim?.name ?: "选择 wim 文件")
                    }
                    Spacer(Modifier.height(8.dp))
                    isoPath?.let { p ->
                        Spacer(Modifier.height(8.dp))
                        Text("已选 ISO：$p", style = GlasmioTheme.typography.bodySmall)
                        Spacer(Modifier.height(4.dp))
                        GlasmioButton(
                            onClick = {
                                busy = true; log = "正在从 ISO 解包 install.wim（7zz）…"
                                scope.launch {
                                    val r = withContext(Dispatchers.IO) { runCatching { engine.extractWim(p) }.getOrNull() }
                                    if (r is File) { wim = r; log = "已解包到 ${r.absolutePath}" }
                                    else log = r?.toString() ?: "解包失败"
                                    busy = false
                                }
                            },
                            enabled = !busy,
                            modifier = Modifier.fillMaxWidth(),
                        ) { Text("解包 ISO → install.wim") }
                    }
                    Spacer(Modifier.height(8.dp))
                    GlasmioButton(
                        onClick = {
                            val f = wim ?: return@GlasmioButton
                            busy = true
                            log = "正在写镜像（mkntfs + wimlib apply + 剥 SpBcd + oc.cmd）…"
                            scope.launch {
                                val r = withContext(Dispatchers.IO) { runCatching { engine.applyImage(f) }.getOrNull() }
                                log = r ?: "镜像已写入（含 Specialize.xml 剥 SpBcd、oc.cmd、证书）"
                                busy = false
                                refreshStage()
                            }
                        },
                        enabled = !busy && wim != null,
                        modifier = Modifier.fillMaxWidth(),
                    ) { Text("写入镜像到 windows 分区（sda17）") }
                }
            }
        }

        item(key = "wd-esp-label") { AtlasSectionLabel(text = "② ESP（现做）") }
        item(key = "wd-esp") {
            GlasmioCard {
                GlasmioCardTitle(title = "重建 ESP 并写入引导")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    Text(
                        "mkfs.fat 格式化 sda15 → 从卷里取 bootmgfw.efi / Fonts → 写入 BCD（实测能过的那份）。",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(8.dp))
                    GlasmioButton(
                        onClick = {
                            busy = true
                            log = "正在重建 ESP…"
                            scope.launch {
                                val r = withContext(Dispatchers.IO) { runCatching { engine.buildEsp() }.getOrNull() }
                                log = r ?: "ESP 已重建（bootmgfw + Fonts + BCD）"
                                busy = false
                            }
                        },
                        enabled = !busy,
                        modifier = Modifier.fillMaxWidth(),
                    ) { Text("重建 ESP") }
                }
            }
        }

        item(key = "wd-stage-label") { AtlasSectionLabel(text = "③ 引导状态机") }
        item(key = "wd-stage") {
            GlasmioCard {
                GlasmioCardTitle(title = "Setup 状态机")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    val s = stage
                    if (s == null) {
                        Text("（需要先进入 Android 才能读 hive）", style = GlasmioTheme.typography.bodySmall)
                    } else {
                        Text("GeneralizationState = ${s.genState ?: "?"}", style = GlasmioTheme.typography.bodyMedium)
                        Text("ChildCompletion\\setup.exe = ${s.setupExe ?: "?"}", style = GlasmioTheme.typography.bodyMedium)
                        Text("Setup\\CmdLine = ${s.cmdLine ?: "?"}", style = GlasmioTheme.typography.bodyMedium)
                    }
                    Spacer(Modifier.height(8.dp))
                    Text(
                        "1) 原样重启 → OOBE 弹「无法更新计算机的启动配置」\n" +
                            "2) 点下面「置 setup.exe=3」→ 重启 → OOBE「请稍等」卡住 → 自动重启\n" +
                            "3) 点「置 CmdLine→oc.cmd」→ 重启 → 控制台跑 oc.cmd → 自动重启 → 桌面",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(8.dp))
                    Row {
                        GlasmioButton(
                            onClick = {
                                busy = true; log = null
                                scope.launch {
                                    val r = withContext(Dispatchers.IO) { runCatching { engine.stageSetupExe3() }.getOrNull() }
                                    log = r ?: "已置 ChildCompletion\\setup.exe = 3"
                                    busy = false; refreshStage()
                                }
                            },
                            enabled = !busy,
                        ) { Text("置 setup.exe=3") }
                        Spacer(Modifier.padding(4.dp))
                        GlasmioButton(
                            onClick = {
                                busy = true; log = null
                                scope.launch {
                                    val r = withContext(Dispatchers.IO) { runCatching { engine.stageCmdLine() }.getOrNull() }
                                    log = r ?: "已置 Setup\\CmdLine = cmd /c C:\\oc.cmd"
                                    busy = false; refreshStage()
                                }
                            },
                            enabled = !busy,
                        ) { Text("置 CmdLine→oc.cmd") }
                    }
                    Spacer(Modifier.height(6.dp))
                    Row {
                        GlasmioButton(
                            onClick = {
                                busy = true; log = null
                                scope.launch {
                                    val r = withContext(Dispatchers.IO) { runCatching { engine.stageGenState7() }.getOrNull() }
                                    log = r ?: "已置 GeneralizationState = 7"
                                    busy = false; refreshStage()
                                }
                            },
                            enabled = !busy,
                        ) { Text("GenState→7") }
                        Spacer(Modifier.padding(4.dp))
                        GlasmioButton(
                            onClick = {
                                busy = true; log = null
                                scope.launch {
                                    val r = withContext(Dispatchers.IO) { runCatching { engine.cleanSetupState() }.getOrNull() }
                                    log = r ?: "已清 Setup 状态（CmdLine/OOBE 标志）"
                                    busy = false; refreshStage()
                                }
                            },
                            enabled = !busy,
                        ) { Text("清 Setup 状态") }
                    }
                    Spacer(Modifier.height(6.dp))
                    Row {
                        GlasmioButton(
                            onClick = {
                                busy = true; log = null
                                scope.launch {
                                    val r = withContext(Dispatchers.IO) { runCatching { engine.snapshotHive() }.getOrNull() }
                                    log = r ?: "已备份 SYSTEM hive 快照"
                                    busy = false
                                }
                            },
                            enabled = !busy,
                        ) { Text("备份 hive") }
                        Spacer(Modifier.padding(4.dp))
                        GlasmioButton(
                            onClick = {
                                busy = true; log = null
                                scope.launch {
                                    val r = withContext(Dispatchers.IO) { runCatching { engine.restoreHive() }.getOrNull() }
                                    log = r ?: "已还原 SYSTEM hive 快照"
                                    busy = false; refreshStage()
                                }
                            },
                            enabled = !busy,
                        ) { Text("还原 hive") }
                    }
                    Spacer(Modifier.height(6.dp))
                    GlasmioButton(onClick = { refreshStage() }, enabled = !busy, modifier = Modifier.fillMaxWidth()) {
                        Text("刷新状态")
                    }
                }
            }
        }

        log?.let { text ->
            item(key = "wd-log") {
                GlasmioCard {
                    GlasmioCardTitle(title = "结果")
                    Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                        Text(text, style = GlasmioTheme.typography.bodyMedium, fontWeight = FontWeight.Medium)
                    }
                }
            }
        }
    }
}
