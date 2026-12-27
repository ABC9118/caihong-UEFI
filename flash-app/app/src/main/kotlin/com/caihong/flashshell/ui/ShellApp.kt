package com.caihong.flashshell.ui

import android.content.res.Configuration
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.ui.designsystem.EffectLayer
import com.caihong.flashshell.ui.designsystem.LocalEffectLayer
import com.caihong.flashshell.ui.designsystem.LocalPageBackdrop
import com.caihong.flashshell.ui.designsystem.ProvideEffectLayer
import com.caihong.flashshell.ui.flash.FlashWizardScreen
import com.caihong.flashshell.ui.home.HomeScreen
import com.caihong.flashshell.ui.manage.ManageScreen
import com.caihong.flashshell.ui.partition.PartitionScreen
import com.caihong.flashshell.ui.settings.SettingsScreen
import com.caihong.flashshell.ui.shell.RootGate
import io.github.suqi8.coui.kmp.basic.FloatingNavigationBar
import io.github.suqi8.coui.kmp.basic.FloatingNavigationBarItem
import io.github.suqi8.coui.kmp.basic.FloatingNavigationBarScrim
import io.github.suqi8.coui.kmp.basic.NavigationRail
import io.github.suqi8.coui.kmp.basic.NavigationRailItem
import io.github.suqi8.coui.kmp.basic.NavigationRailDisplayMode
import io.github.suqi8.coui.kmp.basic.Scaffold
import io.github.suqi8.coui.kmp.basic.SnackbarDuration
import io.github.suqi8.coui.kmp.basic.SnackbarHost
import io.github.suqi8.coui.kmp.basic.SnackbarHostState
import io.github.suqi8.coui.kmp.blur.rememberLayerBackdrop
import io.github.suqi8.coui.kmp.icon.COUIIcons
import io.github.suqi8.coui.kmp.icon.extended.FileDownloads
import io.github.suqi8.coui.kmp.icon.extended.Home
import io.github.suqi8.coui.kmp.icon.extended.Layers
import io.github.suqi8.coui.kmp.icon.extended.Settings
import io.github.suqi8.coui.kmp.icon.extended.VerticalSplit
import io.github.suqi8.coui.kmp.shader.isRuntimeShaderSupported
import io.github.suqi8.coui.kmp.theme.COUITheme
import io.github.suqi8.coui.kmp.theme.ColorSchemeMode
import io.github.suqi8.coui.kmp.theme.DarkStyle
import io.github.suqi8.coui.kmp.theme.ThemeController
import kotlinx.coroutines.launch

/** 全局壳设置（v1 纯状态；真实 App 迁 DataStore/ViewModel）。 */
class ShellSettings {
    var colorMode by mutableStateOf(ColorSchemeMode.System)
    var darkStyle by mutableStateOf<DarkStyle?>(null)
    var screenOn by mutableStateOf(false)
    var mirrorModeIndex by mutableStateOf(0)

    /** 导航形态（用户 2026-12-27：侧边栏与底部悬浮菜单栏可切换显示）。 */
    var navMode by mutableStateOf(NavMode.Auto)

    /** 效果层（v0.2：coui 材质模糊；液态玻璃库按此接缝后续接入）。 */
    var effectLayer by mutableStateOf(EffectLayer.CouiBlur)
}

/** 导航形态三态：侧栏 / 悬浮底栏 / 自动（宽窗 Rail、窄窗 FloatingBar）。 */
enum class NavMode { Rail, FloatingBar, Auto }

/** 生效形态（Auto 按窗口宽度解析）。 */
private enum class NavShape { Rail, FloatingBar }

private fun NavMode.shape(wide: Boolean): NavShape = when (this) {
    NavMode.Rail -> NavShape.Rail
    NavMode.FloatingBar -> NavShape.FloatingBar
    NavMode.Auto -> if (wide) NavShape.Rail else NavShape.FloatingBar
}

enum class Screen {
    Home, Partition, Flash, Manage, Settings;

    @Composable
    fun label(): String = when (this) {
        Home -> stringResource(R.string.nav_home)
        Partition -> stringResource(R.string.nav_partition)
        Flash -> stringResource(R.string.nav_flash)
        Manage -> stringResource(R.string.nav_manage)
        Settings -> stringResource(R.string.nav_settings)
    }

    val icon: androidx.compose.ui.graphics.vector.ImageVector
        @Composable get() = when (this) {
            Home -> COUIIcons.Home
            Partition -> COUIIcons.VerticalSplit
            Flash -> COUIIcons.FileDownloads
            Manage -> COUIIcons.Layers
            Settings -> COUIIcons.Settings
        }
}

/**
 * 平板壳（v0.2）：
 * · 效果层：页记录（rememberLayerBackdrop）+ coui 材质模糊三提供者 + 全局材料开关，
 *   API33+ runtime shader 门控；关/不支持 = coui 原生不透明回落；
 * · 导航三态：Rail（≥600dp/显式）/ FloatingNavigationBar（悬浮底栏，coui 材质模糊随
 *   LocalMaterialBackdrop）/ Auto（宽窗 Rail、窄窗 FloatingBar）；
 * · Root 入口闸包裹全壳（[RootGate]）；每屏自有 Scaffold（Overlay* 弹窗依赖
 *   COUIPopupHost）；界面状态全 rememberSaveable。
 */
@Composable
fun ShellApp() {
    val settings = remember { ShellSettings() }
    val controller = remember(settings.colorMode, settings.darkStyle) {
        ThemeController(settings.colorMode, darkStyle = settings.darkStyle)
    }
    COUITheme(controller = controller) {
        val snackbarHostState = remember { SnackbarHostState() }
        val scope = rememberCoroutineScope()
        val onDemo: (String) -> Unit = { msg ->
            scope.launch {
                snackbarHostState.showSnackbar(msg, duration = SnackbarDuration.Long)
            }
        }
        var route by rememberSaveable { mutableStateOf(Screen.Home) }

        // 效果层：页记录 + coui 材质模糊提供者（顶栏 glow/底栏/弹窗菜单三消费点）
        val pageBackdrop = rememberLayerBackdrop(
            backgroundColor = COUITheme.colorScheme.backgroundWithCard,
        )
        val blurOn = settings.effectLayer == EffectLayer.CouiBlur && isRuntimeShaderSupported()

        RootGate {
            CompositionLocalProvider(
                LocalEffectLayer provides settings.effectLayer,
                LocalPageBackdrop provides pageBackdrop,
            ) {
                ProvideEffectLayer(backdrop = pageBackdrop, enabled = blurOn) {
                    BoxWithConstraints(Modifier.fillMaxSize()) {
                        val wide = maxWidth >= 600.dp
                        val content: @Composable () -> Unit = {
                            when (route) {
                                Screen.Home -> HomeScreen(settings, { route = it }, onDemo, snackbarHostState)
                                Screen.Partition -> PartitionScreen(onDemo, snackbarHostState)
                                Screen.Flash -> FlashWizardScreen(settings, onDemo, snackbarHostState)
                                Screen.Manage -> ManageScreen(onDemo, snackbarHostState)
                                Screen.Settings -> SettingsScreen(settings, onDemo, snackbarHostState)
                            }
                        }
                        when (settings.navMode.shape(wide)) {
                            NavShape.Rail -> {
                                Row(Modifier.fillMaxSize()) {
                                    NavigationRail(mode = NavigationRailDisplayMode.IconAndText) {
                                        Screen.entries.forEach { screen ->
                                            NavigationRailItem(
                                                selected = route == screen,
                                                onClick = { route = screen },
                                                icon = screen.icon,
                                                label = screen.label(),
                                            )
                                        }
                                    }
                                    Box(Modifier.weight(1f).fillMaxHeight()) { content() }
                                }
                            }
                            NavShape.FloatingBar -> {
                                Scaffold(
                                    bottomBar = {
                                        FloatingNavigationBar {
                                            Screen.entries.forEach { screen ->
                                                FloatingNavigationBarItem(
                                                    selected = route == screen,
                                                    onClick = { route = screen },
                                                    icon = screen.icon,
                                                    label = screen.label(),
                                                )
                                            }
                                        }
                                    },
                                ) { padding ->
                                    Box(Modifier.padding(padding)) {
                                        content()
                                        FloatingNavigationBarScrim(Modifier.align(Alignment.BottomCenter))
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

/** 宽窗判定（coui-app skill 口径）：≥840dp，或 ≥600dp 且横屏。 */
@Composable
fun isWideWindow(): Boolean {
    val config = LocalConfiguration.current
    return config.screenWidthDp >= 840 ||
        (config.screenWidthDp >= 600 && config.orientation == Configuration.ORIENTATION_LANDSCAPE)
}
