package com.caihong.flashshell.ui.home

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.IconButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.graphics.vector.rememberVectorPainter
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.HomeMath
import com.caihong.flashshell.data.HomeMath.DonutSegment
import com.caihong.flashshell.data.PartitionMath
import com.caihong.flashshell.ui.designsystem.StaggerItem
import io.github.neoruaa.glasmio.core.GlassColors
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.scaffold.GlasmioPageBody
import io.github.neoruaa.glasmio.scaffold.glasmioHorizontalContentPadding
import io.github.neoruaa.glasmio.scaffold.glasmioHorizontalEdgeToEdge
import io.github.neoruaa.glasmio.scaffold.rememberGlasmioFlingBehavior
import io.github.neoruaa.glasmio.scaffold.rememberGlasmioHeaderCollapseState
import io.github.neoruaa.glasmio.scaffold.rememberGlasmioHeaderScrollEdgeState
import io.github.neoruaa.glasmio.ui.GlasmioCard

/**
 * 首页（批 B：双栏+donut 交互化+读数单源；数据/引擎层存活件零改；fixup15：状态卡+
 * 构成条角色细分）。
 *
 * 布局（用户裁定+健康 App 参考图语言）：
 * · 折叠大标题=设备型号（字号随 rememberGlasmioHeaderCollapseState 收缩）+系统版本副标题
 *   +root 徽标（accent 胶囊）+刷新动作（header 行尾；PullToRefreshBox 属 R12 规避面）；
 * · 状态卡=KernelSU 管理器式实色填充（fixup15：Windows 安装状态主导色——已安装绿/
 *   未安装红；Linux/macOS 行=三 OS 部署工具接口预留，partRole 识别驱动上屏）；
 * · 双栏=左 Android（型号/系统版本/Android/data 可用/root 状态）右分区构成
 *   （角色细分 donut：小分区/super/userdata/ESP/Windows/Linux/macOS/其他八色；
 *   中心默认=盘总量、选中段=该段详情——GPT allocated% 中心口径随 fixup15 撤）；
 *   宽窗（≥720dp）并排、窄窗堆叠；
 * · donut=自绘 Canvas（点按段高亮+中心详情+图例；数字等宽；角色色经 colorFor 注入）；
 * · 诊断 footer=通道+proc/sysfs 行数+by-name 在位+口径标注（如实，不编造）。
 */
@Composable
fun HomeScreen() {
    var refreshKey by remember { mutableIntStateOf(0) }
    val reading = rememberHomeReading(refreshKey)
    val listState = rememberLazyListState()
    val collapse by rememberGlasmioHeaderCollapseState(listState)
    val scrollEdge by rememberGlasmioHeaderScrollEdgeState(listState)
    val contentColor = LocalGlassColors.current.content
    val wide = LocalConfiguration.current.screenWidthDp >= 720

    GlasmioPageBody(
        contentPadding = PaddingValues(horizontal = 20.dp),
        scrollBarState = listState,
        topBarBlurProgress = { scrollEdge },
    ) { padding ->
        LazyColumn(
            state = listState,
            flingBehavior = rememberGlasmioFlingBehavior(),
            modifier = Modifier.fillMaxSize()
                .glasmioHorizontalEdgeToEdge()
                .consumeWindowInsets(padding),
            contentPadding = glasmioHorizontalContentPadding(padding),
        ) {
            item {
                HomeHeader(
                    reading = reading,
                    collapse = collapse,
                    contentColor = contentColor,
                    onRefresh = { refreshKey++ },
                )
            }
            if (reading == null) {
                item { LoadingBlock(contentColor) }
            } else {
                val r = reading!!
                item {
                    StaggerItem(0) {
                        DeployStatusCard(r)
                        Spacer(Modifier.height(16.dp))
                        if (wide) {
                            Row(verticalAlignment = Alignment.Top) {
                                AndroidCard(r, Modifier.weight(1f))
                                Spacer(Modifier.width(16.dp))
                                WindowsCard(r, Modifier.weight(1f))
                            }
                        } else {
                            Column {
                                AndroidCard(r, Modifier.fillMaxWidth())
                                Spacer(Modifier.height(16.dp))
                                WindowsCard(r, Modifier.fillMaxWidth())
                            }
                        }
                    }
                }
                item { DiagnosticFooter(r, contentColor) }
            }
        }
    }
}

@Composable
private fun HomeHeader(
    reading: HomeReading?,
    collapse: Float,
    contentColor: Color,
    onRefresh: () -> Unit,
) {
    Row(
        verticalAlignment = Alignment.CenterVertically,
        modifier = Modifier.statusBarsPadding(),
    ) {
        Column(Modifier.weight(1f)) {
            Text(
                text = reading?.model
                    ?: if (reading == null) stringResource(R.string.home_loading) else "—",
                style = GlasmioTheme.typography.headlineLarge,
                color = contentColor,
                fontSize = (28f - collapse * 10f).coerceAtLeast(18f).sp,
            )
            reading?.let { r ->
                Text(
                    text = listOfNotNull(
                        r.systemVersion,
                        "Android ${r.androidRelease}",
                    ).joinToString(" · "),
                    style = GlasmioTheme.typography.bodyLarge,
                    color = contentColor.copy(alpha = 0.6f),
                )
            }
        }
        if (reading?.rootOk == true) {
            RootBadge()
        }
        IconButton(onClick = onRefresh) {
            // foundation.Image+rememberVectorPainter（material.Icon 不在 classpath——
            // miuix 传递不带入 material 主件，轮 30 实证；与 ShellApp 侧栏同路线）
            Image(
                rememberVectorPainter(Icons.Default.Refresh),
                contentDescription = stringResource(R.string.home_refresh),
                colorFilter = ColorFilter.tint(contentColor),
                modifier = Modifier.size(20.dp),
            )
        }
    }
}

@Composable
private fun RootBadge() {
    val colors = LocalGlassColors.current
    Box(
        Modifier.padding(start = 8.dp)
            .clip(RoundedCornerShape(6.dp))
            .background(colors.accent.copy(alpha = 0.18f))
            .padding(horizontal = 8.dp, vertical = 3.dp),
    ) {
        Text(
            text = "ROOT",
            color = colors.accent,
            style = GlasmioTheme.typography.labelLarge,
            fontWeight = FontWeight.SemiBold,
        )
    }
}

/**
 * 部署状态卡（fixup15：用户裁定「KernelSU 管理器式实色填充卡」）——Windows 安装
 * 状态主导卡色（已安装绿/未安装红）；Linux/macOS 行=三 OS 部署工具接口预留
 * （App 愿景=Windows/Linux/macOS 部署工具，partRole 识别到即上屏「已安装」）。
 */
@Composable
private fun DeployStatusCard(r: HomeReading) {
    val fill = if (r.windowsInstalled) StatusPalette.Installed else StatusPalette.NotInstalled
    Column(
        Modifier.fillMaxWidth()
            .clip(RoundedCornerShape(20.dp))
            .background(fill)
            .padding(20.dp),
    ) {
        Text(
            text = stringResource(R.string.home_deploy_status),
            style = GlasmioTheme.typography.labelLarge,
            color = Color.White.copy(alpha = 0.8f),
        )
        Spacer(Modifier.height(6.dp))
        Text(
            text = "Windows · ${statusText(r.windowsInstalled)}",
            style = GlasmioTheme.typography.titleLarge,
            color = Color.White,
            fontWeight = FontWeight.SemiBold,
        )
        Spacer(Modifier.height(4.dp))
        Text(
            text = "Linux · ${statusText(r.linuxInstalled)}",
            style = GlasmioTheme.typography.bodyMedium,
            color = Color.White.copy(alpha = 0.85f),
        )
        Text(
            text = "macOS · ${statusText(r.macosInstalled)}",
            style = GlasmioTheme.typography.bodyMedium,
            color = Color.White.copy(alpha = 0.85f),
        )
    }
}

@Composable
private fun statusText(installed: Boolean): String =
    stringResource(if (installed) R.string.status_installed else R.string.status_not_installed)

private object StatusPalette {
    val Installed = Color(0xFF30D158) // iOS 系统绿
    val NotInstalled = Color(0xFFFF453A) // iOS 系统红
}

@Composable
private fun AndroidCard(r: HomeReading, modifier: Modifier = Modifier) {
    val colors = LocalGlassColors.current
    GlasmioCard(modifier) {
        Column(Modifier.padding(16.dp)) {
            CardTitle(stringResource(R.string.home_device), colors)
            ReadoutRow(stringResource(R.string.label_model), r.model ?: "—", colors)
            ReadoutRow(stringResource(R.string.label_system_version), r.systemVersion ?: "—", colors)
            ReadoutRow(stringResource(R.string.label_android), "Android ${r.androidRelease}", colors)
            ReadoutRow(
                stringResource(R.string.label_data_avail),
                if (r.dataAvailBytes != null && r.dataTotalBytes != null) {
                    "${PartitionMath.formatGiB(r.dataAvailBytes)} / ${PartitionMath.formatGiB(r.dataTotalBytes)}"
                } else {
                    "—"
                },
                colors,
            )
            ReadoutRow(
                stringResource(R.string.label_root_status),
                if (r.rootOk) stringResource(R.string.probe_root_ok) else stringResource(R.string.probe_root_denied),
                colors,
                valueColor = if (r.rootOk) colors.accent else colors.destructive,
            )
        }
    }
}

@Composable
private fun WindowsCard(r: HomeReading, modifier: Modifier = Modifier) {
    val colors = LocalGlassColors.current
    GlasmioCard(modifier) {
        Column(Modifier.padding(16.dp)) {
            CardTitle(stringResource(R.string.home_partition_layout), colors)
            DonutView(
                segments = r.roleSegments,
                modifier = Modifier.fillMaxWidth().padding(vertical = 8.dp),
                ringDiameter = 168.dp,
                colorFor = { seg -> roleColor(seg.role) },
            ) { selected ->
                DonutCenter(selected, r, colors)
            }
            ReadoutRow(stringResource(R.string.label_disk_total), PartitionMath.formatGiB(r.diskTotalBytes), colors)
            ReadoutRow(
                stringResource(R.string.label_gpt_allocated),
                "${PartitionMath.formatGiB(r.gptAllocatedBytes)} / ${PartitionMath.formatGiB(r.diskTotalBytes)}",
                colors,
            )
            ReadoutRow(stringResource(R.string.label_gpt_free), PartitionMath.formatGiB(r.gptFreeBytes), colors)
            ReadoutRow(stringResource(R.string.label_partition_count), r.partitionCount.toString(), colors)
            ReadoutRow(
                stringResource(R.string.label_esp_partition),
                "${PartitionMath.formatGiB(r.espBytes)} · ${stringResource(R.string.home_gpt_basis_note)}",
                colors,
            )
            ReadoutRow(stringResource(R.string.label_windows_partition), PartitionMath.formatGiB(r.windowsBytes), colors)
        }
    }
}

@Composable
private fun DonutCenter(selected: DonutSegment?, r: HomeReading, colors: GlassColors) {
    Column(horizontalAlignment = Alignment.CenterHorizontally) {
        if (selected == null) {
            // 中心默认=盘总量（fixup15：GPT allocated% 中心口径随构成条角色细分撤——
            // 用户裁定「不要再显示分区表已经分配了百分之多少那个」）
            Text(
                text = formatDisk(r.diskTotalBytes),
                style = GlasmioTheme.typography.headlineLarge.copy(fontFamily = FontFamily.Monospace),
                color = colors.content,
                fontWeight = FontWeight.SemiBold,
            )
            Text(
                text = stringResource(R.string.label_disk_total),
                style = GlasmioTheme.typography.labelLarge,
                color = colors.secondaryContent,
            )
        } else {
            Text(
                text = selected.label,
                style = GlasmioTheme.typography.titleMedium,
                color = roleColor(selected.role),
            )
            Text(
                text = PartitionMath.formatGiB(selected.bytes),
                style = GlasmioTheme.typography.headlineLarge.copy(fontFamily = FontFamily.Monospace),
                color = colors.content,
            )
            val pct = (HomeMath.fraction(selected.bytes, r.diskTotalBytes) * 100).toInt()
            Text(
                text = "$pct% ${stringResource(R.string.home_selected_of_total)}",
                style = GlasmioTheme.typography.labelLarge,
                color = colors.secondaryContent,
            )
        }
    }
}

@Composable
private fun DiagnosticFooter(r: HomeReading, contentColor: Color) {
    val channelLabel = when (r.channel) {
        com.caihong.flashshell.data.LivePartitionSource.PartitionSource.Proc -> "live /proc/partitions"
        com.caihong.flashshell.data.LivePartitionSource.PartitionSource.Sysfs -> "live /sys/block/sda"
        com.caihong.flashshell.data.LivePartitionSource.PartitionSource.Fixture -> "fixture"
    }
    Text(
        text = stringResource(
            R.string.home_diag_note,
            channelLabel,
            r.diag.procRows,
            r.diag.sysfsRows,
            if (r.diag.byNameOk) "OK" else "需 root",
        ),
        style = GlasmioTheme.typography.bodySmall,
        color = contentColor.copy(alpha = 0.55f),
        modifier = Modifier.padding(top = 12.dp),
    )
}

@Composable
private fun CardTitle(text: String, colors: GlassColors) {
    Text(
        text = text,
        style = GlasmioTheme.typography.labelLarge,
        color = colors.secondaryContent,
        modifier = Modifier.padding(bottom = 8.dp),
    )
}

@Composable
private fun ReadoutRow(
    title: String,
    value: String,
    colors: GlassColors,
    valueColor: Color = colors.content,
) {
    Row(
        Modifier.fillMaxWidth().padding(vertical = 5.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(title, style = GlasmioTheme.typography.bodyLarge, color = colors.secondaryContent)
        Spacer(Modifier.weight(1f))
        Text(
            text = value,
            style = GlasmioTheme.typography.bodyLarge,
            color = valueColor,
            fontFamily = FontFamily.Monospace,
            textAlign = TextAlign.End,
        )
    }
}

@Composable
private fun LoadingBlock(contentColor: Color) {
    Column(
        horizontalAlignment = Alignment.CenterHorizontally,
        modifier = Modifier.fillMaxWidth().padding(32.dp),
    ) {
        CircularProgressIndicator(color = contentColor, modifier = Modifier.size(28.dp))
        Spacer(Modifier.height(12.dp))
        Text(
            text = stringResource(R.string.home_loading),
            style = GlasmioTheme.typography.bodyLarge,
            color = contentColor.copy(alpha = 0.6f),
        )
    }
}
