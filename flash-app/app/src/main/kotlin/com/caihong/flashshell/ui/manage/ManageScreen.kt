package com.caihong.flashshell.ui.manage

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.engine.MirrorProbe
import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootProbe
import com.caihong.flashshell.engine.RootResult
import com.caihong.flashshell.ui.shell.GlassListRow
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.scaffold.GlasmioPinnedListPage
import io.github.neoruaa.glasmio.ui.GlasmioCardTitle
import io.github.neoruaa.glasmio.ui.GlasmioGroupedList
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/**
 * 管理模式（BC 形态批：自绘玻璃分段控件+探针/引导两组行；探针执行=手动触发范式——
 * RootProbe.verify / RootExec.SgdiskPrint / MirrorProbe.test 引擎存活件直调，零自动执行）。
 *
 * 分段控件自绘路线：上游 GlasmioSegmentedControl 0.1.7 实机选中指示块溢出父容器边界
 * （两端悬空，媒体读图坐实）——自绘玻璃胶囊轨道+内嵌选中指示（形态对齐示例 segmented
 * 语言）；探针行=GlassListRow 自绘 clickable 路线（GlasmioListRow onClick 黑盒规避）。
 */
@Composable
fun ManageScreen() {
    var scope by rememberSaveable { mutableIntStateOf(0) }
    var rootSummary by remember { mutableStateOf<String?>(null) }
    var gptSummary by remember { mutableStateOf<String?>(null) }
    var mirrorSummary by remember { mutableStateOf<String?>(null) }
    val coroutineScope = rememberCoroutineScope()
    val colors = LocalGlassColors.current

    // 串预取（协程内禁 stringResource——非 Composable 上下文）
    val rootOk = stringResource(R.string.probe_root_ok)
    val rootDenied = stringResource(R.string.probe_root_denied)
    val rootFailed = stringResource(R.string.probe_root_failed)
    val rootUntested = stringResource(R.string.probe_root_untested)
    val gptReadback = stringResource(R.string.gpt_readback)
    val gptCountFmt = stringResource(R.string.manage_gpt_readback_count)
    val mirrorIdle = stringResource(R.string.probe_mirror_idle)
    val mirrorOkFmt = stringResource(R.string.probe_mirror_ok)
    val mirrorFailFmt = stringResource(R.string.probe_mirror_fail)
    val mirrorHttpsOnly = stringResource(R.string.probe_mirror_https_only)

    fun rootTest() {
        coroutineScope.launch {
            val r = RootProbe.verify()
            rootSummary = when (r) {
                is RootResult.Ok -> rootOk
                is RootResult.Denied -> rootDenied
                is RootResult.Failed -> rootFailed
            }
        }
    }

    fun gptReadback() {
        coroutineScope.launch {
            val count = withContext(Dispatchers.IO) {
                when (val r = RootExec.run(RootCommand.SgdiskPrint)) {
                    is RootResult.Ok -> LivePartitionSource.parseSgdiskPrint(r.stdout)?.entries?.size
                    else -> null
                }
            }
            gptSummary = if (count == null) gptReadback else gptCountFmt.format(count)
        }
    }

    fun mirrorTest() {
        coroutineScope.launch {
            val summary = when (val r = MirrorProbe.test("https://github.com")) {
                is MirrorProbe.Result.Ok -> mirrorOkFmt.format(r.millis, r.code)
                is MirrorProbe.Result.Fail -> mirrorFailFmt.format(r.message)
                MirrorProbe.Result.InvalidUrl -> mirrorHttpsOnly
            }
            mirrorSummary = summary
        }
    }

    GlasmioPinnedListPage(
        title = stringResource(R.string.manage_title),
        collapseEnterBreakpoint = 32.dp,
    ) {
        item {
            GlassSegmented(
                items = listOf(
                    0 to stringResource(R.string.manage_group_android),
                    1 to stringResource(R.string.manage_group_windows),
                ),
                selected = scope,
                onSelected = { scope = it },
            )
        }
        if (scope == 0) {
            item {
                Column(Modifier.padding(top = 16.dp)) {
                    GlasmioCardTitle(stringResource(R.string.manage_group_android))
                    GlasmioGroupedList {
                        GlassListRow(
                            title = stringResource(R.string.probe_root_test),
                            subtitle = rootSummary ?: rootUntested,
                            showTopSeparator = false,
                            onClick = { rootTest() },
                        )
                        GlassListRow(
                            title = stringResource(R.string.probe_gpt_btn),
                            subtitle = gptSummary ?: gptReadback,
                            onClick = { gptReadback() },
                        )
                        GlassListRow(
                            title = stringResource(R.string.manage_gpt_backup),
                            subtitle = stringResource(R.string.manage_gpt_backup_summary),
                        )
                        GlassListRow(
                            title = stringResource(R.string.manage_uefi_items),
                            subtitle = stringResource(R.string.manage_uefi_readonly),
                        )
                    }
                }
            }
        } else {
            item {
                Column(Modifier.padding(top = 16.dp)) {
                    GlasmioCardTitle(stringResource(R.string.manage_group_windows))
                    GlasmioGroupedList {
                        GlassListRow(
                            title = stringResource(R.string.manage_ntfs_fix),
                            subtitle = stringResource(R.string.ntfs_statement),
                            showTopSeparator = false,
                        )
                        GlassListRow(
                            title = stringResource(R.string.manage_9008),
                            subtitle = stringResource(R.string.manage_9008_summary),
                        )
                        GlassListRow(
                            title = stringResource(R.string.manage_mirror_test),
                            subtitle = mirrorSummary ?: mirrorIdle,
                            onClick = { mirrorTest() },
                        )
                    }
                }
            }
        }
        item {
            Text(
                text = stringResource(R.string.demo_mode),
                style = GlasmioTheme.typography.bodySmall,
                color = colors.secondaryContent,
                modifier = Modifier.padding(top = 12.dp),
            )
        }
    }
}

/**
 * 自绘玻璃分段控件（BC 形态批：上游 GlasmioSegmentedControl 0.1.7 选中指示块溢出父容器
 * 边界实机坐实——自绘胶囊轨道+内嵌指示，对齐示例 segmented 语言）。
 */
@Composable
private fun GlassSegmented(
    items: List<Pair<Int, String>>,
    selected: Int,
    onSelected: (Int) -> Unit,
) {
    val colors = LocalGlassColors.current
    Row(
        Modifier.fillMaxWidth()
            .padding(horizontal = 20.dp)
            .height(36.dp)
            .clip(RoundedCornerShape(18.dp))
            .background(colors.segmentedControlBackground)
            .padding(3.dp),
        horizontalArrangement = Arrangement.spacedBy(2.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        items.forEach { (value, label) ->
            val isSelected = value == selected
            Box(
                Modifier.weight(1f)
                    .fillMaxHeight()
                    .clip(RoundedCornerShape(15.dp))
                    .then(
                        if (isSelected) Modifier.background(colors.content.copy(alpha = 0.14f)) else Modifier,
                    )
                    .clickable(onClick = { onSelected(value) })
                    .padding(horizontal = 8.dp),
                contentAlignment = Alignment.Center,
            ) {
                Text(
                    text = label,
                    style = GlasmioTheme.typography.bodyLarge,
                    color = if (isSelected) colors.content else colors.secondaryContent,
                )
            }
        }
    }
}
