package com.caihong.flashshell.ui.flash

import android.content.Context
import android.view.HapticFeedbackConstants
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Check
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.vector.rememberVectorPainter
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.MirrorSites
import com.caihong.flashshell.data.PartitionFixture
import com.caihong.flashshell.data.PartitionMath
import com.caihong.flashshell.ui.designsystem.StaggerItem
import com.caihong.flashshell.ui.shell.GlassListRow
import com.caihong.flashshell.ui.shell.GlassReadoutRow
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.glass.GlassEmphasis
import io.github.neoruaa.glasmio.scaffold.GlasmioContentUnavailableAction
import io.github.neoruaa.glasmio.scaffold.GlasmioContentUnavailableConfiguration
import io.github.neoruaa.glasmio.scaffold.GlasmioContentUnavailableView
import io.github.neoruaa.glasmio.scaffold.GlasmioPinnedListPage
import io.github.neoruaa.glasmio.ui.GlasmioAlertButtonRole
import io.github.neoruaa.glasmio.ui.GlasmioAlertButtonSpec
import io.github.neoruaa.glasmio.ui.GlasmioAlertDialog
import io.github.neoruaa.glasmio.ui.GlasmioButton
import io.github.neoruaa.glasmio.ui.GlasmioCard
import io.github.neoruaa.glasmio.ui.GlasmioCardTitle
import io.github.neoruaa.glasmio.ui.GlasmioGroupedList
import io.github.neoruaa.glasmio.ui.GlasmioListRow
import io.github.neoruaa.glasmio.ui.GlasmioProgressView
import io.github.neoruaa.glasmio.ui.GlasmioProgressViewStyle
import io.github.neoruaa.glasmio.ui.GlasmioSwitch
import kotlinx.coroutines.delay

/**
 * 刷写向导（BC 框架：七步事务流骨架；写操作面零——Noop mock 口径延续批 1）。
 *
 * 步骤=Intro（风险+15s 倒计时+NTFS 确认门控）→Target（目标卷+预算门）→Source（镜像通道）
 * →Manifest（变更清单）→[危险确认对话框]→Download（进度占位）→Execute（锁定不可回退）
 * →Verify（完成态 success 空态+完成动作）。门控纯函数=FlashWizardSteps（JVM 可测）。
 * 框架期占位面：镜像选择/下载引擎/真实执行=批 CD。
 */
@Composable
fun FlashWizardScreen(
    onFinish: () -> Unit,
    onCancel: () -> Unit,
) {
    var step by rememberSaveable { mutableStateOf(WizardStep.Intro) }
    var countdown by rememberSaveable { mutableIntStateOf(FlashWizardSteps.CountdownSeconds) }
    var ntfsConfirmed by rememberSaveable { mutableStateOf(false) }
    var confirmVisible by rememberSaveable { mutableStateOf(false) }
    val colors = LocalGlassColors.current
    val view = LocalView.current

    LaunchedEffect(step) {
        if (step == WizardStep.Intro) {
            countdown = FlashWizardSteps.CountdownSeconds
            while (countdown > 0) {
                delay(1000L)
                countdown--
            }
        }
    }

    val userdataBytes = PartitionFixture.PARTITIONS.first { it.index == 14 }.sizeBytes
    val budget = PartitionMath.budget(0, userdataBytes)
    val canAdvance = FlashWizardSteps.canAdvance(step, countdown, ntfsConfirmed, budget.ok)
    val navigateBack: () -> Unit = {
        when (step) {
            WizardStep.Intro -> onCancel()
            WizardStep.Execute -> Unit
            WizardStep.Verify -> onFinish()
            else -> step = FlashWizardSteps.previous(step) ?: WizardStep.Intro
        }
    }
    BackHandler(enabled = true, onBack = navigateBack)

    GlasmioPinnedListPage(
        title = stringResource(R.string.flash_title),
        collapseEnterBreakpoint = 32.dp,
        subtitle = stringResource(
            R.string.wiz_step_indicator,
            FlashWizardSteps.order(step) + 1,
            FlashWizardSteps.TotalSteps,
        ),
        onNavigateBack = if (step == WizardStep.Execute) null else navigateBack,
        navigateBackContentDescription = stringResource(R.string.nav_back),
    ) {
        item { WizardStepIndicator(step) }
        when (step) {
            WizardStep.Intro -> item(key = "intro") {
                StaggerItem(0) {
                    GlasmioCard(Modifier.fillMaxWidth()) {
                        Column(Modifier.padding(16.dp)) {
                            GlasmioCardTitle(stringResource(R.string.confirm_title))
                            Text(
                                text = stringResource(R.string.confirm_summary),
                                style = GlasmioTheme.typography.bodyLarge,
                                color = colors.content,
                            )
                            Spacer(Modifier.height(8.dp))
                            Text(
                                text = stringResource(R.string.confirm_statement),
                                style = GlasmioTheme.typography.bodySmall,
                                color = colors.secondaryContent,
                            )
                            Spacer(Modifier.height(10.dp))
                            Text(
                                text = stringResource(R.string.confirm_countdown, countdown),
                                style = GlasmioTheme.typography.bodyLarge,
                                color = colors.content,
                            )
                            Spacer(Modifier.height(6.dp))
                            NtfsConfirmRow(ntfsConfirmed) { ntfsConfirmed = it }
                        }
                    }
                }
            }

            WizardStep.Target -> item(key = "target") {
                StaggerItem(0) {
                    GlasmioCard(Modifier.fillMaxWidth()) {
                        Column(Modifier.padding(16.dp)) {
                            GlasmioCardTitle(stringResource(R.string.step_prepare))
                            GlassReadoutRow(
                                stringResource(R.string.label_windows_partition),
                                "${PartitionMath.formatPartitionSize(PartitionFixture.PARTITIONS.first { it.index == 17 }.sizeBytes)} · NTFS 4Kn",
                                colors,
                            )
                            GlassReadoutRow(stringResource(R.string.budget_keep), PartitionMath.formatPartitionSize(0L), colors)
                            GlassReadoutRow(stringResource(R.string.budget_esp), PartitionMath.formatPartitionSize(PartitionMath.ESP_BYTES), colors)
                            GlassReadoutRow(stringResource(R.string.budget_margin), PartitionMath.formatPartitionSize(PartitionMath.MARGIN_BYTES), colors)
                            GlassReadoutRow(stringResource(R.string.budget_windows), PartitionMath.formatPartitionSize(budget.windowsBytes), colors)
                            Text(
                                text = if (budget.ok) {
                                    stringResource(R.string.budget_ok)
                                } else {
                                    stringResource(R.string.budget_short, PartitionMath.formatPartitionSize(budget.shortageBytes))
                                },
                                style = GlasmioTheme.typography.bodyLarge,
                                color = if (budget.ok) colors.accent else colors.destructive,
                                modifier = Modifier.padding(top = 6.dp),
                            )
                        }
                    }
                }
            }

            WizardStep.Source -> item(key = "source") {
                // 镜像站选择（批 7）：读设置页持久化的选中站（默认直连）。
                val context = LocalContext.current
                val mirrorSite = remember(context) {
                    MirrorSites.byId(
                        context.getSharedPreferences("caihong_ui", Context.MODE_PRIVATE)
                            .getString("mirror_site", null),
                    )
                }
                StaggerItem(0) {
                    GlasmioCard(Modifier.fillMaxWidth()) {
                        Column(Modifier.padding(16.dp)) {
                            GlasmioCardTitle(stringResource(R.string.mirror_source))
                            GlassReadoutRow(
                                stringResource(R.string.mirror_source),
                                stringResource(MirrorSites.labelResId(mirrorSite)),
                                colors,
                            )
                            GlassReadoutRow(
                                stringResource(R.string.mirror_site_url),
                                mirrorSite.baseUrl,
                                colors,
                            )
                            Spacer(Modifier.height(8.dp))
                            Text(
                                text = stringResource(R.string.wiz_source_placeholder),
                                style = GlasmioTheme.typography.bodySmall,
                                color = colors.secondaryContent,
                            )
                        }
                    }
                }
            }

            WizardStep.Manifest -> item(key = "manifest") {
                StaggerItem(0) {
                    Column {
                        GlasmioCardTitle(stringResource(R.string.segments_card))
                        GlasmioGroupedList {
                            WizardPhaseRow(stringResource(R.string.execute_phase_carve), 0)
                            WizardPhaseRow(stringResource(R.string.execute_phase_format), 1)
                            WizardPhaseRow(stringResource(R.string.execute_phase_download), 2)
                            WizardPhaseRow(stringResource(R.string.execute_phase_data), 3)
                            WizardPhaseRow(stringResource(R.string.execute_phase_zero), 4)
                            WizardPhaseRow(stringResource(R.string.execute_phase_fix), 5)
                        }
                        Text(
                            text = stringResource(R.string.wiz_manifest_note),
                            style = GlasmioTheme.typography.bodySmall,
                            color = colors.secondaryContent,
                            modifier = Modifier.padding(top = 10.dp),
                        )
                    }
                }
            }

            WizardStep.Download -> item(key = "download") {
                StaggerItem(0) {
                    GlasmioCard(Modifier.fillMaxWidth()) {
                        Column(Modifier.padding(16.dp)) {
                            GlasmioCardTitle(stringResource(R.string.step_execute))
                            GlasmioProgressView(
                                progress = 0f,
                                progressViewStyle = GlasmioProgressViewStyle.Bar,
                                modifier = Modifier.fillMaxWidth().padding(vertical = 10.dp),
                            )
                            GlassReadoutRow(stringResource(R.string.rate_suffix), "—", colors)
                            GlassReadoutRow(stringResource(R.string.segment_ready), "—", colors)
                        }
                    }
                }
            }

            WizardStep.Execute -> item(key = "execute") {
                StaggerItem(0) {
                    Column {
                        GlasmioCardTitle(stringResource(R.string.execute_phase_prepare))
                        GlasmioGroupedList {
                            WizardPhaseRow(stringResource(R.string.execute_phase_carve), 0)
                            WizardPhaseRow(stringResource(R.string.execute_phase_format), 1)
                            WizardPhaseRow(stringResource(R.string.execute_phase_data), 2)
                            WizardPhaseRow(stringResource(R.string.execute_phase_zero), 3)
                            WizardPhaseRow(stringResource(R.string.execute_phase_fix), 4)
                        }
                        Text(
                            text = stringResource(R.string.wiz_lock_note),
                            style = GlasmioTheme.typography.bodySmall,
                            color = colors.secondaryContent,
                            modifier = Modifier.padding(top = 10.dp),
                        )
                    }
                }
            }

            WizardStep.Verify -> item(key = "verify") {
                StaggerItem(0) {
                    Column {
                        Text(
                            text = stringResource(R.string.wiz_verify_note),
                            style = GlasmioTheme.typography.bodySmall,
                            color = colors.secondaryContent,
                            modifier = Modifier.padding(bottom = 12.dp),
                        )
                        GlasmioContentUnavailableView(
                            GlasmioContentUnavailableConfiguration.empty(
                                stringResource(R.string.complete_title),
                                stringResource(R.string.complete_subtitle),
                            ).copy(
                                image = rememberVectorPainter(Icons.Default.Check),
                                button = GlasmioContentUnavailableAction(stringResource(R.string.done), onFinish),
                            ),
                            Modifier.fillMaxWidth().padding(vertical = 24.dp),
                        )
                    }
                }
            }
        }
        item(key = "buttons") {
            WizardButtonBar(
                step = step,
                canAdvance = canAdvance,
                onBack = { FlashWizardSteps.previous(step)?.let { step = it } },
                onAdvance = {
                    when (step) {
                        // 步骤提交触觉（批 4）：普通推进 VirtualKey；Manifest 开确认
                        // 对话框=提交时刻，ContextClick。
                        WizardStep.Manifest -> {
                            view.performHapticFeedback(HapticFeedbackConstants.CONTEXT_CLICK)
                            confirmVisible = true
                        }
                        WizardStep.Verify -> Unit
                        else -> FlashWizardSteps.next(step)?.let {
                            view.performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY)
                            step = it
                        }
                    }
                },
                onFinish = onFinish,
            )
        }
        item(key = "footer") {
            Text(
                text = stringResource(R.string.demo_mode),
                style = GlasmioTheme.typography.bodySmall,
                color = colors.secondaryContent,
                modifier = Modifier.padding(top = 12.dp),
            )
        }
    }

    if (confirmVisible) {
        GlasmioAlertDialog(
            onDismissRequest = { confirmVisible = false },
            title = stringResource(R.string.confirm_title),
            message = stringResource(R.string.confirm_statement),
            buttons = listOf(
                GlasmioAlertButtonSpec(
                    label = stringResource(R.string.cancel),
                    onClick = { confirmVisible = false },
                    role = GlasmioAlertButtonRole.Cancel,
                ),
                GlasmioAlertButtonSpec(
                    label = stringResource(R.string.start_flash),
                    onClick = {
                        view.performHapticFeedback(HapticFeedbackConstants.CONTEXT_CLICK)
                        confirmVisible = false
                        step = WizardStep.Download
                    },
                    role = GlasmioAlertButtonRole.Destructive,
                ),
            ),
        )
    }
}

/** 七步事务步骤（框架期占位内容+真实门控；写操作面零）。 */
internal enum class WizardStep { Intro, Target, Source, Manifest, Download, Execute, Verify }

internal object FlashWizardSteps {
    const val CountdownSeconds = 15
    const val TotalSteps = 7

    fun order(step: WizardStep): Int = step.ordinal

    fun next(step: WizardStep): WizardStep? = WizardStep.entries.getOrNull(step.ordinal + 1)

    fun previous(step: WizardStep): WizardStep? = WizardStep.entries.getOrNull(step.ordinal - 1)

    /**
     * 事务化门控（蓝图 §5.4）：Intro=15s 倒计时完+NTFS 确认；Target=预算公式通过；
     * Source/Manifest/Download/Execute=框架期占位通过（真实镜像/下载/执行面=批 CD）；
     * Verify=完成态（无下一步，完成动作直返）。
     */
    fun canAdvance(
        step: WizardStep,
        countdown: Int,
        ntfsConfirmed: Boolean,
        budgetOk: Boolean,
    ): Boolean = when (step) {
        WizardStep.Intro -> countdown <= 0 && ntfsConfirmed
        WizardStep.Target -> budgetOk
        WizardStep.Source, WizardStep.Manifest, WizardStep.Download, WizardStep.Execute -> true
        WizardStep.Verify -> false
    }

    /** 执行期锁定不可回退（蓝图 §5.4 安全点纪律）；Intro 为第一步无回退。 */
    fun canGoBack(step: WizardStep): Boolean =
        step != WizardStep.Intro && step != WizardStep.Execute
}

@Composable
private fun WizardStepIndicator(current: WizardStep) {
    val colors = LocalGlassColors.current
    Row(
        Modifier.fillMaxWidth().padding(vertical = 10.dp),
        horizontalArrangement = Arrangement.spacedBy(6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        WizardStep.entries.forEach { s ->
            val done = s.ordinal < current.ordinal
            val isCurrent = s == current
            Box(
                Modifier.size(if (isCurrent) 16.dp else 10.dp)
                    .clip(RoundedCornerShape(50.dp))
                    .background(
                        when {
                            isCurrent -> colors.accent
                            done -> colors.accent.copy(alpha = 0.45f)
                            else -> colors.separator
                        },
                    ),
            )
        }
    }
}

@Composable
private fun WizardPhaseRow(label: String, index: Int) {
    GlasmioListRow(
        title = label,
        detail = "—",
        showTopSeparator = index > 0,
        showDisclosure = false,
    )
}

/** NTFS 确认=玻璃开关行（控件语言统一示例 app；自绘 checkbox 退役——批 BC 形态裁定）。 */
@Composable
private fun NtfsConfirmRow(confirmed: Boolean, onToggle: (Boolean) -> Unit) {
    GlassListRow(
        title = stringResource(R.string.wiz_ntfs_confirm),
        trailing = {
            GlasmioSwitch(
                checked = confirmed,
                onCheckedChange = onToggle,
            )
        },
            showTopSeparator = false,
            onClick = { onToggle(!confirmed) },
        )
}

@Composable
private fun WizardButtonBar(
    step: WizardStep,
    canAdvance: Boolean,
    onBack: () -> Unit,
    onAdvance: () -> Unit,
    onFinish: () -> Unit,
) {
    Row(
        Modifier.fillMaxWidth().padding(vertical = 16.dp),
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        if (FlashWizardSteps.canGoBack(step)) {
            GlasmioButton(
                onClick = onBack,
                modifier = Modifier.weight(1f),
            ) {
                Text(stringResource(R.string.wiz_back))
            }
        }
        when (step) {
            WizardStep.Verify -> GlasmioButton(
                onClick = onFinish,
                emphasis = GlassEmphasis.Prominent,
                modifier = Modifier.weight(1f),
            ) {
                Text(stringResource(R.string.done))
            }

            else -> GlasmioButton(
                onClick = onAdvance,
                enabled = canAdvance,
                emphasis = GlassEmphasis.Prominent,
                modifier = Modifier.weight(1f),
            ) {
                Text(
                    if (step == WizardStep.Manifest) stringResource(R.string.start_flash)
                    else stringResource(R.string.wiz_next),
                )
            }
        }
    }
}
