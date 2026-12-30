package com.caihong.flashshell.ui.manage

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.UefiBootEntries
import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootResult
import com.caihong.flashshell.ui.designsystem.AtlasPage
import com.caihong.flashshell.ui.designsystem.AtlasSectionLabel
import com.caihong.flashshell.ui.shell.GlassReadoutRow
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.scaffold.GlasmioContentUnavailableConfiguration
import io.github.neoruaa.glasmio.scaffold.GlasmioContentUnavailableView
import io.github.neoruaa.glasmio.ui.GlasmioCard
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/**
 * UEFI 启动项只读详情（批 5）：root 通道读 efivars 的 BootOrder + Boot####，
 * 零写入；无 UEFI 运行时的设备如实回落「无变量运行时」。返回键继承 detail 形态
 * （ShellApp '#' 前缀路由），页面结构与分区详情同范式（AtlasPage + 卡片 readout）。
 */
@Composable
fun ManageUefiScreen() {
    val colors = LocalGlassColors.current
    var read by remember { mutableStateOf<UefiBootEntries.Read>(UefiBootEntries.Read.Loading) }
    LaunchedEffect(Unit) {
        read = withContext(Dispatchers.IO) {
            when (val result = RootExec.run(RootCommand.ReadUefiBootEntries)) {
                is RootResult.Ok ->
                    UefiBootEntries.parse(result.stdout)?.let { UefiBootEntries.Read.Ok(it) }
                        ?: UefiBootEntries.Read.NoRuntime
                else -> UefiBootEntries.Read.Failed
            }
        }
    }
    AtlasPage(
        title = stringResource(R.string.manage_uefi_title),
        subtitle = stringResource(R.string.manage_uefi_summary),
    ) {
        val current = read
        when (current) {
            UefiBootEntries.Read.Loading -> item(key = "uefi-loading") {
                GlasmioContentUnavailableView(
                    configuration = GlasmioContentUnavailableConfiguration.loading(),
                )
            }
            UefiBootEntries.Read.NoRuntime,
            UefiBootEntries.Read.Failed -> item(key = "uefi-unavailable") {
                GlasmioContentUnavailableView(
                    configuration = GlasmioContentUnavailableConfiguration.empty(
                        stringResource(
                            if (current is UefiBootEntries.Read.Failed) {
                                R.string.manage_uefi_read_failed
                            } else {
                                R.string.manage_uefi_no_runtime
                            },
                        ),
                    ),
                )
            }
            is UefiBootEntries.Read.Ok -> {
                val snapshot = current.snapshot
                val byLabel = snapshot.entries.associateBy { it.label }
                val orderedLabels = snapshot.order.map(::uefiBootLabel).distinct()
                if (snapshot.entries.isEmpty() && orderedLabels.isEmpty()) {
                    item(key = "uefi-empty") {
                        GlasmioContentUnavailableView(
                            configuration = GlasmioContentUnavailableConfiguration.empty(
                                stringResource(R.string.manage_uefi_empty),
                            ),
                        )
                    }
                }
                if (orderedLabels.isNotEmpty()) {
                    item(key = "uefi-order") {
                        Column(Modifier.fillMaxWidth()) {
                            AtlasSectionLabel(stringResource(R.string.manage_uefi_order_group))
                            GlasmioCard(Modifier.fillMaxWidth()) {
                                Column(Modifier.fillMaxWidth().padding(18.dp)) {
                                    orderedLabels.forEachIndexed { index, label ->
                                        GlassReadoutRow(
                                            title = "#${index + 1}",
                                            value = byLabel[label]?.name?.ifBlank { label }
                                                ?: label,
                                            colors = colors,
                                        )
                                    }
                                }
                            }
                        }
                    }
                    val rest = snapshot.entries
                        .filterNot { it.label in orderedLabels }
                        .sortedBy { it.label }
                    if (rest.isNotEmpty()) {
                        item(key = "uefi-rest") {
                            Column(Modifier.fillMaxWidth()) {
                                AtlasSectionLabel(stringResource(R.string.manage_uefi_rest_group))
                                GlasmioCard(Modifier.fillMaxWidth()) {
                                    Column(Modifier.fillMaxWidth().padding(18.dp)) {
                                        rest.forEach { entry ->
                                            GlassReadoutRow(
                                                title = entry.label,
                                                value = entry.name.ifBlank { "—" },
                                                colors = colors,
                                            )
                                        }
                                    }
                                }
                            }
                        }
                    }
                } else if (snapshot.entries.isNotEmpty()) {
                    item(key = "uefi-all") {
                        Column(Modifier.fillMaxWidth()) {
                            AtlasSectionLabel(stringResource(R.string.manage_uefi_entries_group))
                            GlasmioCard(Modifier.fillMaxWidth()) {
                                Column(Modifier.fillMaxWidth().padding(18.dp)) {
                                    snapshot.entries.sortedBy { it.label }.forEach { entry ->
                                        GlassReadoutRow(
                                            title = entry.label,
                                            value = entry.name.ifBlank { "—" },
                                            colors = colors,
                                        )
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

/** 启动编号 → efivars 变量名（Boot0001 形态）。 */
private fun uefiBootLabel(boot: Int): String =
    "Boot" + boot.toString(16).uppercase().padStart(4, '0')
