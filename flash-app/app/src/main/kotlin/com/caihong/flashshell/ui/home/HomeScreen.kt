package com.caihong.flashshell.ui.home

import android.os.Build
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.PartitionFixture
import com.caihong.flashshell.engine.ProbeState
import com.caihong.flashshell.ui.Screen
import com.caihong.flashshell.ui.isWideWindow
import io.github.suqi8.coui.kmp.basic.BasicComponent
import io.github.suqi8.coui.kmp.basic.Card
import io.github.suqi8.coui.kmp.basic.CardListGroup
import io.github.suqi8.coui.kmp.basic.COUIScrollBehavior
import io.github.suqi8.coui.kmp.basic.Icon
import io.github.suqi8.coui.kmp.basic.ResponsiveGrid
import io.github.suqi8.coui.kmp.basic.ResponsiveGridSpec
import io.github.suqi8.coui.kmp.basic.Scaffold
import io.github.suqi8.coui.kmp.basic.SmallTopAppBar
import io.github.suqi8.coui.kmp.basic.SnackbarHost
import io.github.suqi8.coui.kmp.basic.Text
import io.github.suqi8.coui.kmp.basic.TopAppBar
import io.github.suqi8.coui.kmp.basic.TopTips
import io.github.suqi8.coui.kmp.basic.rememberTopAppBarState
import io.github.suqi8.coui.kmp.icon.COUIIcons
import io.github.suqi8.coui.kmp.icon.extended.FileDownloads
import io.github.suqi8.coui.kmp.icon.extended.Layers
import io.github.suqi8.coui.kmp.icon.extended.Settings
import io.github.suqi8.coui.kmp.icon.extended.VerticalSplit
import io.github.suqi8.coui.kmp.preference.PreferenceCategory

import io.github.suqi8.coui.kmp.theme.COUITheme
import io.github.suqi8.coui.kmp.utils.PercentWidthType
import io.github.suqi8.coui.kmp.utils.percentWidth

@Composable
fun HomeScreen(
    settings: com.caihong.flashshell.ui.ShellSettings,
    onNavigate: (Screen) -> Unit,
    onDemo: (String) -> Unit,
    snackbarHostState: io.github.suqi8.coui.kmp.basic.SnackbarHostState,
) {
    val wide = isWideWindow()
    val scrollBehavior = remember { COUIScrollBehavior(rememberTopAppBarState()) }
    // 宽窗走 percentWidth 居中限宽（调研文档 §2.2 布局哲学②）
    val cardModifier = if (wide) {
        Modifier.percentWidth(type = PercentWidthType.CardList)
    } else {
        Modifier
    }

    Scaffold(
        topBar = {
            if (wide) {
                SmallTopAppBar(title = stringResource(R.string.home_title))
            } else {
                TopAppBar(
                    title = stringResource(R.string.home_title),
                    largeTitle = stringResource(R.string.home_title),
                    scrollBehavior = scrollBehavior,
                )
            }
        },
        snackbarHost = { SnackbarHost(state = snackbarHostState) },
    ) { padding ->
        LazyColumn(
            modifier = Modifier.fillMaxSize(),
            contentPadding = PaddingValues(start = 16.dp, end = 16.dp, top = 8.dp, bottom = 24.dp),
        ) {
            item {
                TopTips(
                    text = stringResource(R.string.demo_mode),
                    modifier = Modifier.padding(bottom = 16.dp),
                )
            }

            item {
                PreferenceCategory(title = stringResource(R.string.home_device))
                Card(modifier = cardModifier.padding(bottom = 16.dp)) {
                    CardListGroup {
                        item { BasicComponent(title = stringResource(R.string.label_model), summary = "${Build.MODEL}（Build 读数）") }
                        item { BasicComponent(title = stringResource(R.string.label_android), summary = "Android ${Build.VERSION.RELEASE} (API ${Build.VERSION.SDK_INT})") }
                        item { BasicComponent(title = stringResource(R.string.label_abi), summary = Build.SUPPORTED_ABIS.getOrNull(0) ?: "—") }
                        item {
                            BasicComponent(
                                title = stringResource(R.string.label_root_status),
                                summary = ProbeState.rootEvidence.ifEmpty {
                                    stringResource(R.string.probe_root_untested)
                                },
                            )
                        }
                        item { BasicComponent(title = stringResource(R.string.label_model_truth), summary = PartitionFixture.Device.MODEL) }
                        item { BasicComponent(title = stringResource(R.string.label_data_avail), summary = PartitionFixture.Device.DATA_AVAIL) }
                        item { BasicComponent(title = stringResource(R.string.label_cpu_mem), summary = "${PartitionFixture.Device.CPU} / ${PartitionFixture.Device.MEM}") }
                        item { BasicComponent(title = stringResource(R.string.label_byname_nodes), summary = "${PartitionFixture.Device.BY_NAME_NODES} 个（枚举交叉验证通道）") }
                    }
                }
            }

            item {
                // 型号口径（探测报告 §1.1 终裁）：Build.MODEL 读数=用户自做移植系统
                // 属性，非硬件真值；真值=口径页写死行（上）。UI 如实双行展示。
                TopTips(
                    text = stringResource(R.string.device_model_reading),
                    modifier = cardModifier.padding(bottom = 16.dp),
                )
            }

            item {
                PreferenceCategory(title = stringResource(R.string.home_windows_volume))
                Card(modifier = cardModifier.padding(bottom = 16.dp)) {
                    CardListGroup {
                        item { BasicComponent(title = stringResource(R.string.label_total), summary = PartitionFixture.WindowsVolume.TOTAL_SUMMARY) }
                        item { BasicComponent(title = stringResource(R.string.home_usage_summary), summary = "17.49 GB 数据 / 143.2 GB 零填（fixture）") }
                        item { BasicComponent(title = stringResource(R.string.label_read_channel), summary = PartitionFixture.WindowsVolume.READ_CHANNEL) }
                    }
                }
            }

            item {
                ResponsiveGrid(
                    spec = ResponsiveGridSpec.Grid(childGridNumber = 2),
                    verticalGap = 12.dp,
                    childHeight = 96.dp,
                    modifier = Modifier.padding(bottom = 16.dp),
                ) {
                    entryTile(stringResource(R.string.home_entry_partitions), COUIIcons.VerticalSplit, onNavigate, Screen.Partition)
                    entryTile(stringResource(R.string.home_entry_flash), COUIIcons.FileDownloads, onNavigate, Screen.Flash)
                    entryTile(stringResource(R.string.home_entry_manage), COUIIcons.Layers, onNavigate, Screen.Manage)
                    entryTile(stringResource(R.string.home_entry_settings), COUIIcons.Settings, onNavigate, Screen.Settings)
                }
            }
        }
    }
}

@Composable
private fun entryTile(
    label: String,
    icon: ImageVector,
    onNavigate: (Screen) -> Unit,
    target: Screen,
) {
    Card(
        modifier = Modifier.padding(horizontal = 4.dp),
        onClick = { onNavigate(target) },
        insideMargin = PaddingValues(12.dp),
    ) {
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            Icon(imageVector = icon, contentDescription = null, tint = COUITheme.colorScheme.primary)
            Text(label, style = COUITheme.textStyles.bodyS)
        }
    }
}
