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
import com.caihong.flashshell.engine.WindowsInstaller
import com.caihong.flashshell.ui.designsystem.AtlasPage
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.ui.GlasmioButton
import io.github.neoruaa.glasmio.ui.GlasmioCard
import io.github.neoruaa.glasmio.ui.GlasmioCardTitle
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

/** 驱动注入独立页：系统文件管理器选 ZIP → 校验 → 解压 → 写 manifest/cmd/任务 XML → 投放 Windows 分区。 */
@Composable
fun DriverInjectScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var stagedZip by remember { mutableStateOf<File?>(null) }
    var picking by remember { mutableStateOf(false) }
    var pickError by remember { mutableStateOf<String?>(null) }
    var dropping by remember { mutableStateOf(false) }
    var driverResult by remember { mutableStateOf<WindowsInstaller.Result?>(null) }

    val pickZip = rememberSystemFilePicker { uri ->
        picking = true
        pickError = null
        driverResult = null
        scope.launch {
            val staged = withContext(Dispatchers.IO) {
                runCatching {
                    pickCopyToPrivate(context, uri, File(context.filesDir, "driver-pick"), listOf(".zip"))
                }.getOrNull()
            }
            if (staged == null) pickError = "复制所选 ZIP 失败" else stagedZip = staged
            picking = false
        }
    }

    AtlasPage(title = "驱动注入", subtitle = "投放驱动包到已安装的 Windows 分区") {
        item(key = "driver-label") { }
        item(key = "driver") {
            GlasmioCard {
                GlasmioCardTitle(title = "投放驱动包")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    Text(
                        "用系统文件管理器选择驱动 ZIP（至少包含一个 .inf）。校验通过后写入 Drivers/ " +
                            "并注册 Windows 首次启动自动 DISM 注入任务。",
                        style = GlasmioTheme.typography.bodySmall,
                        color = LocalGlassColors.current.secondaryContent,
                    )
                    Spacer(Modifier.height(10.dp))
                    GlasmioButton(onClick = { pickZip() }, enabled = !picking && !dropping) {
                        Text(if (picking) "正在复制…" else "选择 ZIP 文件")
                    }
                    stagedZip?.let {
                        Spacer(Modifier.height(8.dp))
                        Text(
                            text = "${it.name} · ${"%.1f".format(it.length() / 1048576.0)} MiB",
                            style = GlasmioTheme.typography.bodyMedium,
                        )
                    }
                    pickError?.let {
                        Spacer(Modifier.height(8.dp))
                        Text("✗ $it", style = GlasmioTheme.typography.bodyMedium)
                    }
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
                        enabled = !dropping && !picking && stagedZip != null,
                        modifier = Modifier.fillMaxWidth(),
                    ) { Text(if (dropping) "正在投放…" else "校验并投放驱动") }
                    driverResult?.let { res ->
                        Spacer(Modifier.height(8.dp))
                        when (res) {
                            is WindowsInstaller.Result.Done -> Text("驱动已投放，重启后 Windows 首次启动自动注入")
                            is WindowsInstaller.Result.Failed -> Text("失败（${res.stage}）：${res.message}")
                            else -> Text("已推进一个阶段：$res")
                        }
                    }
                }
            }
        }
    }
}
