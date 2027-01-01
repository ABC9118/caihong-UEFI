package com.caihong.flashshell.ui.flash

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.data.FileBrowserMath
import com.caihong.flashshell.engine.PickedFile
import com.caihong.flashshell.engine.WindowsInstaller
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

/** 驱动注入独立页：应用内文件浏览器选 ZIP → 校验 → 解压 → 写 manifest/cmd/任务 XML → 投放 Windows 分区。 */
@Composable
fun DriverInjectScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var stagedZip by remember { mutableStateOf<File?>(null) }
    var picking by remember { mutableStateOf(false) }
    var importing by remember { mutableStateOf(false) }
    var pickError by remember { mutableStateOf<String?>(null) }
    var dropping by remember { mutableStateOf(false) }
    var driverResult by remember { mutableStateOf<WindowsInstaller.Result?>(null) }

    if (picking) {
        AppFilePickerDialog(
            title = "选择驱动包",
            hint = "选择驱动 ZIP（例如高通平台驱动包）。压缩包里至少要有一个 .inf 文件。",
            suffixes = listOf(".zip"),
            onDismiss = { picking = false },
            onPick = { entry ->
                picking = false
                importing = true
                pickError = null
                driverResult = null
                scope.launch {
                    val staged = withContext(Dispatchers.IO) {
                        runCatching {
                            PickedFile.importToPrivate(context, entry.path, File(context.filesDir, "driver-pick"))
                        }.getOrNull()
                    }
                    if (staged == null) pickError = "导入所选 ZIP 失败" else stagedZip = staged
                    importing = false
                }
            },
        )
    }

    AtlasPage(title = "驱动注入", subtitle = "把驱动包放进已装好的 Windows 分区") {
        item(key = "driver-label") { AtlasSectionLabel(text = "驱动包") }
        item(key = "driver") {
            GlasmioCard {
                GlasmioCardTitle(title = "选择驱动 ZIP")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    Text(
                        "从手机存储里选一个驱动 ZIP（里面至少有一个 .inf）。校验通过后会写进 Windows " +
                            "分区的 Drivers/，并登记成 Windows 首次开机自动安装的任务。",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(10.dp))
                    GlasmioButton(
                        onClick = { picking = true },
                        enabled = !importing && !dropping,
                        modifier = Modifier.fillMaxWidth(),
                    ) { Text(if (importing) "正在导入…" else "选择驱动 ZIP…") }
                    stagedZip?.let {
                        Spacer(Modifier.height(10.dp))
                        Text(
                            text = "${it.name} · ${FileBrowserMath.formatFileSize(it.length())}",
                            style = GlasmioTheme.typography.bodyMedium,
                        )
                    }
                    pickError?.let {
                        Spacer(Modifier.height(8.dp))
                        Text("✗ $it", style = GlasmioTheme.typography.bodyMedium)
                    }
                }
            }
        }

        item(key = "driver-run-label") { AtlasSectionLabel(text = "投放") }
        item(key = "driver-run") {
            GlasmioCard {
                GlasmioCardTitle(title = "校验并写入")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    Text(
                        "选好驱动包后点下面的按钮。需要 Windows 分区已经装好。",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(10.dp))
                    GlasmioButton(
                        onClick = {
                            val zip = stagedZip ?: return@GlasmioButton
                            if (dropping) return@GlasmioButton
                            dropping = true
                            driverResult = null
                            scope.launch {
                                driverResult = withContext(Dispatchers.IO) {
                                    runCatching { WindowsInstaller(context).dropDrivers(zip.absolutePath) }.getOrElse {
                                        WindowsInstaller.Result.Failed("run", "投放异常：${it.message}")
                                    }
                                }
                                dropping = false
                            }
                        },
                        enabled = !dropping && !importing && stagedZip != null,
                        modifier = Modifier.fillMaxWidth(),
                    ) { Text(if (dropping) "正在投放…" else "校验并投放驱动") }
                    driverResult?.let { res ->
                        Spacer(Modifier.height(10.dp))
                        when (res) {
                            is WindowsInstaller.Result.Done -> Text("驱动已投放，重启进 Windows 后会自动安装")
                            is WindowsInstaller.Result.Failed -> Text("失败（${res.stage}）：${res.message}")
                            else -> Text("已推进一个阶段：$res")
                        }
                    }
                }
            }
        }
    }
}
