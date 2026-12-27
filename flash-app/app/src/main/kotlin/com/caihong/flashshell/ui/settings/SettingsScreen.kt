package com.caihong.flashshell.ui.settings

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import io.github.suqi8.coui.kmp.basic.SnackbarHostState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.nestedscroll.nestedScroll
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.PartitionFixture
import com.caihong.flashshell.ui.NavMode
import com.caihong.flashshell.ui.ShellSettings
import com.caihong.flashshell.ui.designsystem.EffectLayer
import com.caihong.flashshell.ui.designsystem.pageRecorder
import com.caihong.flashshell.ui.isWideWindow
import com.caihong.flashshell.ui.shell.ShellTopBar
import io.github.suqi8.coui.kmp.basic.COUIScrollBehavior
import io.github.suqi8.coui.kmp.basic.Card
import io.github.suqi8.coui.kmp.basic.CardListGroup
import io.github.suqi8.coui.kmp.basic.Scaffold
import io.github.suqi8.coui.kmp.basic.SidePaneLayout
import io.github.suqi8.coui.kmp.basic.SidePaneLayoutDefaults
import io.github.suqi8.coui.kmp.basic.SnackbarHost
import io.github.suqi8.coui.kmp.basic.Text
import io.github.suqi8.coui.kmp.basic.TextButton
import io.github.suqi8.coui.kmp.basic.TopTips
import io.github.suqi8.coui.kmp.basic.rememberSidePaneState
import io.github.suqi8.coui.kmp.basic.rememberTopAppBarState
import io.github.suqi8.coui.kmp.layout.DialogButtonBarAction
import io.github.suqi8.coui.kmp.layout.ListDialogItem
import io.github.suqi8.coui.kmp.overlay.OverlayDialog
import io.github.suqi8.coui.kmp.overlay.OverlayListDialog
import io.github.suqi8.coui.kmp.preference.ArrowPreference
import io.github.suqi8.coui.kmp.preference.OverlayDropdownPreference
import io.github.suqi8.coui.kmp.preference.PreferenceCategory
import io.github.suqi8.coui.kmp.preference.SwitchPreference
import io.github.suqi8.coui.kmp.theme.COUITheme
import io.github.suqi8.coui.kmp.theme.ColorSchemeMode
import io.github.suqi8.coui.kmp.theme.DarkStyle

private val THEME_MODES = listOf(ColorSchemeMode.System, ColorSchemeMode.Light, ColorSchemeMode.Dark)
private val DARK_STYLES: List<DarkStyle?> = listOf(null, DarkStyle.Enhanced, DarkStyle.Medium, DarkStyle.Gentle)
private val MIRRORS = listOf("镜像站 A（默认）", "镜像站 B", "github.com 直连")

/**
 * 设置页（v0.2 批 1）：
 * · 白块修复：SidePaneLayout pane 区原无任何背景绘制（露出 activity 窗口白底）——
 *   壳层铺 backgroundWithCard + pane 行改 Card+CardListGroup+ArrowPreference 分组卡形态
 *   （coui 设置纪律；裸 BasicComponent 独立行=自带底色块=白块根因之二）；
 * · 新增：导航形态（侧栏/悬浮底栏/自动）+ 效果层（coui 模糊/关）双偏好；
 * · SidePaneLayout 双栏（≥600dp split；窄屏 coverStyle 滑盖）。
 */
@Composable
fun SettingsScreen(
    settings: ShellSettings,
    onDemo: (String) -> Unit,
    snackbarHostState: SnackbarHostState,
) {
    val wide = isWideWindow()
    val scrollBehavior = COUIScrollBehavior(rememberTopAppBarState())
    var group by rememberSaveable { mutableIntStateOf(0) }
    var showMirrors by rememberSaveable { mutableStateOf(false) }
    var showAbout by rememberSaveable { mutableStateOf(false) }
    var showLicense by rememberSaveable { mutableStateOf(false) }
    var showDemo by rememberSaveable { mutableStateOf(false) }
    var autoSpeed by rememberSaveable { mutableStateOf(true) }

    val paneState = rememberSidePaneState(initialOpen = true)
    val demoPrefix = stringResource(R.string.demo_action_prefix)
    val navModeLabels = listOf(
        stringResource(R.string.nav_mode_rail),
        stringResource(R.string.nav_mode_floating),
        stringResource(R.string.nav_mode_auto),
    )
    val effectLabels = listOf(
        stringResource(R.string.effect_none),
        stringResource(R.string.effect_coui_blur),
    )

    BoxWithConstraints(Modifier.fillMaxSize()) {
        val split = SidePaneLayoutDefaults.isSplitMode(maxWidth, maxHeight)
        SidePaneLayout(
            modifier = Modifier
                .fillMaxSize()
                .background(COUITheme.colorScheme.backgroundWithCard),
            state = paneState,
            coverStyle = !split,
            pane = {
                Column(Modifier.fillMaxSize().padding(top = 16.dp)) {
                    // groupTitles()=@Composable：须在 Column 直接内容级调用（CardListGroup 内深层
                    // lambda 组合上下文跟踪不稳定——CI 批 1 第 1 轮实证）；titles 普通列表内层消费。
                    val titles = groupTitles()
                    Card(Modifier.padding(horizontal = 12.dp)) {
                        CardListGroup {
                            titles.forEachIndexed { i, label ->
                                item(key = "g$i") {
                                    ArrowPreference(
                                        title = label,
                                        selected = group == i,
                                        onClick = { group = i },
                                    )
                                }
                            }
                        }
                    }
                }
            },
        ) {
            Scaffold(
                topBar = {
                    // SidePaneLayout 开关图标占内容标题行起始 72dp（coui_side_pane_layout_toolbar_margin_start）。
                    ShellTopBar(
                        title = stringResource(R.string.settings_title),
                        wide = wide,
                        scrollBehavior = scrollBehavior,
                        navigationIcon = { Spacer(Modifier.width(72.dp)) },
                    )
                },
                snackbarHost = { SnackbarHost(state = snackbarHostState) },
            ) { padding ->
                LazyColumn(
                    modifier = Modifier
                        .fillMaxSize()
                        .pageRecorder()
                        .nestedScroll(scrollBehavior.nestedScrollConnection),
                    contentPadding = PaddingValues(start = 16.dp, end = 16.dp, top = 8.dp, bottom = 24.dp),
                ) {
                    when (group) {
                        0 -> downloadGroup(
                            settings = settings,
                            autoSpeed = autoSpeed,
                            onAutoSpeedChange = { autoSpeed = it },
                            mirrorsExpanded = showMirrors,
                            onOpenMirrors = { showMirrors = true },
                        )
                        1 -> interfaceGroup(settings, navModeLabels, effectLabels)
                        else -> aboutGroup(
                            onAbout = { showAbout = true },
                            onLicense = { showLicense = true },
                            onDemoInfo = { showDemo = true },
                            showAbout = showAbout,
                            showLicense = showLicense,
                            showDemoInfo = showDemo,
                        )
                    }
                }
            }
        }
    }

    OverlayListDialog(
        show = showMirrors,
        title = stringResource(R.string.pref_mirrors),
        items = MIRRORS.map { ListDialogItem(text = it) },
        onItemClick = {
            showMirrors = false
            onDemo(demoPrefix + it)
        },
        negative = DialogButtonBarAction(text = stringResource(R.string.cancel)) { showMirrors = false },
        onDismissRequest = { showMirrors = false },
    )

    OverlayDialog(
        show = showAbout,
        title = stringResource(R.string.about_version),
        summary = stringResource(R.string.version_text),
        onDismissRequest = { showAbout = false },
    ) {
        Column {
            Text(
                text = "设备 fixture：${PartitionFixture.Device.MODEL} · ${PartitionFixture.Device.ANDROID}",
                style = COUITheme.textStyles.bodyS,
                color = COUITheme.colorScheme.labelSecondary,
            )
            Spacer(Modifier.height(12.dp))
            TextButton(
                text = stringResource(R.string.done),
                onClick = { showAbout = false },
                modifier = Modifier.fillMaxWidth(),
            )
        }
    }

    OverlayDialog(
        show = showLicense,
        title = stringResource(R.string.about_license),
        summary = stringResource(R.string.license_text),
        onDismissRequest = { showLicense = false },
    ) {
        TextButton(
            text = stringResource(R.string.done),
            onClick = { showLicense = false },
            modifier = Modifier.fillMaxWidth(),
        )
    }

    OverlayDialog(
        show = showDemo,
        title = stringResource(R.string.about_demo),
        summary = stringResource(R.string.about_demo_text),
        onDismissRequest = { showDemo = false },
    ) {
        TextButton(
            text = stringResource(R.string.done),
            onClick = { showDemo = false },
            modifier = Modifier.fillMaxWidth(),
        )
    }
}

@Composable
private fun groupTitles(): List<String> = listOf(
    stringResource(R.string.group_download),
    stringResource(R.string.group_interface),
    stringResource(R.string.group_about),
)

private fun androidx.compose.foundation.lazy.LazyListScope.downloadGroup(
    settings: ShellSettings,
    autoSpeed: Boolean,
    onAutoSpeedChange: (Boolean) -> Unit,
    mirrorsExpanded: Boolean,
    onOpenMirrors: () -> Unit,
) {
    item { PreferenceCategory(title = stringResource(R.string.group_download)) }
    item {
        Card(modifier = Modifier.padding(bottom = 16.dp)) {
            CardListGroup {
                item {
                    OverlayDropdownPreference(
                        title = stringResource(R.string.pref_mirror_mode),
                        items = listOf(stringResource(R.string.mirror_default), stringResource(R.string.mirror_direct)),
                        selectedIndex = settings.mirrorModeIndex,
                        onSelectedIndexChange = { settings.mirrorModeIndex = it },
                    )
                }
                item {
                    ArrowPreference(
                        title = stringResource(R.string.pref_mirrors),
                        summary = MIRRORS[settings.mirrorModeIndex.coerceIn(0, MIRRORS.lastIndex)],
                        onClick = onOpenMirrors,
                        holdDownState = mirrorsExpanded,
                    )
                }
                item {
                    SwitchPreference(
                        title = stringResource(R.string.pref_autospeed),
                        summary = "测速后自动选最快镜像（v1 仅偏好模型）",
                        checked = autoSpeed,
                        onCheckedChange = onAutoSpeedChange,
                    )
                }
            }
        }
    }
}

private fun androidx.compose.foundation.lazy.LazyListScope.interfaceGroup(
    settings: ShellSettings,
    navModeLabels: List<String>,
    effectLabels: List<String>,
) {
    item { PreferenceCategory(title = stringResource(R.string.group_interface)) }
    item {
        Card(modifier = Modifier.padding(bottom = 16.dp)) {
            CardListGroup {
                item {
                    OverlayDropdownPreference(
                        title = stringResource(R.string.pref_theme_mode),
                        items = listOf(
                            stringResource(R.string.theme_system),
                            stringResource(R.string.theme_light),
                            stringResource(R.string.theme_dark),
                        ),
                        selectedIndex = THEME_MODES.indexOf(settings.colorMode).coerceAtLeast(0),
                        onSelectedIndexChange = { settings.colorMode = THEME_MODES[it] },
                    )
                }
                item {
                    OverlayDropdownPreference(
                        title = stringResource(R.string.pref_dark_style),
                        summary = "仅深色模式生效（ColorOS 增强/适中/柔和）",
                        items = listOf(
                            stringResource(R.string.theme_system),
                            stringResource(R.string.dark_enhanced),
                            stringResource(R.string.dark_medium),
                            stringResource(R.string.dark_gentle),
                        ),
                        selectedIndex = DARK_STYLES.indexOf(settings.darkStyle).coerceAtLeast(0),
                        onSelectedIndexChange = { settings.darkStyle = DARK_STYLES[it] },
                    )
                }
                item {
                    SwitchPreference(
                        title = stringResource(R.string.pref_screen_on),
                        summary = "执行页 WakeLock（v1 仅偏好模型）",
                        checked = settings.screenOn,
                        onCheckedChange = { settings.screenOn = it },
                    )
                }
                item {
                    OverlayDropdownPreference(
                        title = stringResource(R.string.pref_nav_mode),
                        items = navModeLabels,
                        selectedIndex = settings.navMode.ordinal,
                        onSelectedIndexChange = { settings.navMode = NavMode.entries[it] },
                    )
                }
                item {
                    OverlayDropdownPreference(
                        title = stringResource(R.string.pref_effect_layer),
                        items = effectLabels,
                        selectedIndex = if (settings.effectLayer == EffectLayer.None) 0 else 1,
                        onSelectedIndexChange = { settings.effectLayer = if (it == 0) EffectLayer.None else EffectLayer.CouiBlur },
                    )
                }
            }
        }
    }
    item {
        TopTips(
            text = stringResource(R.string.effect_layer_note),
            modifier = Modifier.padding(bottom = 16.dp),
        )
    }
}

private fun androidx.compose.foundation.lazy.LazyListScope.aboutGroup(
    onAbout: () -> Unit,
    onLicense: () -> Unit,
    onDemoInfo: () -> Unit,
    showAbout: Boolean,
    showLicense: Boolean,
    showDemoInfo: Boolean,
) {
    item { PreferenceCategory(title = stringResource(R.string.group_about)) }
    item {
        Card(modifier = Modifier.padding(bottom = 16.dp)) {
            CardListGroup {
                item {
                    ArrowPreference(
                        title = stringResource(R.string.about_version),
                        summary = stringResource(R.string.version_text),
                        onClick = onAbout,
                        holdDownState = showAbout,
                    )
                }
                item {
                    ArrowPreference(
                        title = stringResource(R.string.about_license),
                        onClick = onLicense,
                        holdDownState = showLicense,
                    )
                }
                item {
                    ArrowPreference(
                        title = stringResource(R.string.about_demo),
                        onClick = onDemoInfo,
                        holdDownState = showDemoInfo,
                    )
                }
            }
        }
    }
}
