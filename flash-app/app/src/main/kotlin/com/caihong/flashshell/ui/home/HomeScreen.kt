package com.caihong.flashshell.ui.home

import android.os.Build
import android.os.StatFs
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.BuildPropSource
import com.caihong.flashshell.data.PartitionFixture
import com.caihong.flashshell.data.PartitionMath
import com.caihong.flashshell.engine.ProbeState
import com.caihong.flashshell.ui.Screen
import com.caihong.flashshell.ui.designsystem.StaggerItem
import com.caihong.flashshell.ui.designsystem.pageRecorder
import com.caihong.flashshell.ui.isWideWindow
import com.caihong.flashshell.ui.shell.ShellTopBar
import io.github.suqi8.coui.kmp.basic.BasicComponent
import io.github.suqi8.coui.kmp.basic.COUIScrollBehavior
import io.github.suqi8.coui.kmp.basic.Card
import io.github.suqi8.coui.kmp.basic.CardListGroup
import io.github.suqi8.coui.kmp.basic.Scaffold
import io.github.suqi8.coui.kmp.basic.SnackbarHost
import io.github.suqi8.coui.kmp.basic.TopTips
import io.github.suqi8.coui.kmp.basic.rememberTopAppBarState
import io.github.suqi8.coui.kmp.preference.PreferenceCategory
import io.github.suqi8.coui.kmp.utils.PercentWidthType
import io.github.suqi8.coui.kmp.utils.percentWidth

/**
 * 首页（v0.2 批 1：读数口径修正 + 状态卡迁入 + 顶栏模糊；视觉重做=批 2）。
 *
 * 读数口径（用户 2026-12-27 裁定）：
 * · 型号 = ro.vendor.product.oem（原厂值，BuildPropSource live；非移植系统值 Build.MODEL）
 * · 系统版本 = ro.build.display.id（live；非 Android 版本）
 * · /data 可用 = StatFs live（标签=「安卓系统可用」）
 * · GPT 口径 = sgdisk 通道（管理模式探针读回前 fixture 如实标注）
 * · 删除：ABI/CPU/内存/by-name 节点/读取通道/Windows fixture 已用行/底部按钮栏（侧栏已有）
 */
@Composable
fun HomeScreen(
    settings: com.caihong.flashshell.ui.ShellSettings,
    onNavigate: (Screen) -> Unit,
    onDemo: (String) -> Unit,
    snackbarHostState: io.github.suqi8.coui.kmp.basic.SnackbarHostState,
) {
    val wide = isWideWindow()
    val scrollBehavior = COUIScrollBehavior(rememberTopAppBarState())
    val cardModifier = if (wide) {
        Modifier.percentWidth(type = PercentWidthType.CardList)
    } else {
        Modifier
    }

    // live 读数（remember 一次性；build.prop 世界可读零权限）
    val props = remember { BuildPropSource.read() }
    val model = props[BuildPropSource.KEY_OEM_MODEL]
    val systemVersion = props[BuildPropSource.KEY_SYSTEM_VERSION]
    val dataAvail = rememberDataAvail()
    val tailBytes = remember { PartitionFixture.DISK_FREE_TAIL_SECTORS.toLong() * PartitionFixture.SECTOR_BYTES }
    val gptAllocated = remember { PartitionMath.formatGiB(PartitionFixture.TOTAL_BYTES - tailBytes) }
    val gptFree = remember { PartitionMath.formatGiB(tailBytes) }
    val diskTotal = remember { PartitionMath.formatGiB(PartitionFixture.TOTAL_BYTES) }

    Scaffold(
        topBar = { ShellTopBar(title = stringResource(R.string.home_title), wide = wide, scrollBehavior = scrollBehavior) },
        snackbarHost = { SnackbarHost(state = snackbarHostState) },
    ) { padding ->
        LazyColumn(
            modifier = Modifier
                .fillMaxSize()
                .pageRecorder()
                .nestedScroll(scrollBehavior.nestedScrollConnection),
            contentPadding = PaddingValues(start = 16.dp, end = 16.dp, top = 8.dp, bottom = 24.dp),
        ) {
            item {
                TopTips(
                    text = stringResource(R.string.demo_mode),
                    modifier = Modifier.padding(bottom = 16.dp),
                )
            }
            item {
                TopTips(
                    text = stringResource(R.string.home_channel_note),
                    modifier = Modifier.padding(bottom = 16.dp),
                )
            }

            // 状态卡（自管理模式迁入：盘级摘要 + GPT 读回）
            item {
                StaggerItem(0) {
                    PreferenceCategory(title = stringResource(R.string.home_status))
                    Card(modifier = cardModifier.padding(bottom = 16.dp)) {
                        CardListGroup {
                            item {
                                BasicComponent(
                                    title = stringResource(R.string.label_disk_total),
                                    summary = PartitionFixture.Disk.TOTAL_SUMMARY,
                                )
                            }
                            item {
                                BasicComponent(
                                    title = stringResource(R.string.label_partition_count),
                                    summary = PartitionFixture.Disk.PART_COUNT_SUMMARY,
                                )
                            }
                            item {
                                BasicComponent(
                                    title = stringResource(R.string.label_tail_free),
                                    summary = PartitionFixture.Disk.TAIL_FREE_SUMMARY,
                                )
                            }
                            item {
                                BasicComponent(
                                    title = stringResource(R.string.label_gpt_allocated),
                                    summary = "$gptAllocated / $diskTotal（GPT 已分配；fixture）",
                                )
                            }
                            item {
                                BasicComponent(
                                    title = stringResource(R.string.label_gpt_free),
                                    summary = "$gptFree（GPT 空闲，盘尾；fixture）",
                                )
                            }
                            val gpt = ProbeState.gptSummaryText
                            if (gpt != null) {
                                item {
                                    BasicComponent(
                                        title = stringResource(R.string.gpt_readback),
                                        summary = gpt,
                                    )
                                }
                            }
                        }
                    }
                }
            }

            // 安卓信息卡
            item {
                StaggerItem(1) {
                    PreferenceCategory(title = stringResource(R.string.home_device))
                    Card(modifier = cardModifier.padding(bottom = 16.dp)) {
                        CardListGroup {
                            item {
                                BasicComponent(
                                    title = stringResource(R.string.label_model),
                                    summary = model ?: "—",
                                )
                            }
                            item {
                                BasicComponent(
                                    title = stringResource(R.string.label_system_version),
                                    summary = systemVersion ?: "—",
                                )
                            }
                            item {
                                BasicComponent(
                                    title = stringResource(R.string.label_android),
                                    summary = "Android ${Build.VERSION.RELEASE} (API ${Build.VERSION.SDK_INT})",
                                )
                            }
                            item {
                                BasicComponent(
                                    title = stringResource(R.string.label_root_status),
                                    summary = if (ProbeState.rootOk) {
                                        stringResource(R.string.probe_root_ok)
                                    } else {
                                        stringResource(R.string.probe_root_denied)
                                    },
                                )
                            }
                            item {
                                BasicComponent(
                                    title = stringResource(R.string.label_data_avail),
                                    summary = dataAvail,
                                )
                            }
                        }
                    }
                }
            }

            // Windows 卷卡（GPT 口径）
            item {
                StaggerItem(2) {
                    PreferenceCategory(title = stringResource(R.string.home_windows_volume))
                    Card(modifier = cardModifier.padding(bottom = 16.dp)) {
                        CardListGroup {
                            item {
                                BasicComponent(
                                    title = stringResource(R.string.label_esp_partition),
                                    summary = "${PartitionMath.formatGiB(PartitionFixture.PARTITIONS[14].sizeBytes)}（GPT 已分配 = 分区大小；fixture）",
                                )
                            }
                            item {
                                BasicComponent(
                                    title = stringResource(R.string.label_windows_partition),
                                    summary = "${PartitionMath.formatGiB(PartitionFixture.PARTITIONS[16].sizeBytes)}（GPT 已分配 = 分区大小；fixture）",
                                )
                            }
                            item {
                                BasicComponent(
                                    title = stringResource(R.string.label_gpt_allocated),
                                    summary = "$gptAllocated / $diskTotal（fixture）",
                                )
                            }
                            item {
                                BasicComponent(
                                    title = stringResource(R.string.label_gpt_free),
                                    summary = "$gptFree（盘尾；fixture）",
                                )
                            }
                        }
                    }
                }
            }
        }
    }
}

/** /data live 可用/总量（StatFs 零权限）；读失败=「—」如实标注。 */
@Composable
private fun rememberDataAvail(): String = remember {
    runCatching {
        val sf = StatFs("/data")
        "${PartitionMath.formatGiB(sf.availableBytes)} / ${PartitionMath.formatGiB(sf.totalBytes)}"
    }.getOrDefault("—")
}
