package com.caihong.flashshell.ui

import android.content.res.Configuration
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.ui.flash.FlashWizardScreen
import com.caihong.flashshell.ui.home.HomeScreen
import com.caihong.flashshell.ui.manage.ManageScreen
import com.caihong.flashshell.ui.partition.PartitionScreen
import com.caihong.flashshell.ui.settings.SettingsScreen
import io.github.suqi8.coui.kmp.basic.Icon
import io.github.suqi8.coui.kmp.basic.NavigationBar
import io.github.suqi8.coui.kmp.basic.NavigationBarItem
import io.github.suqi8.coui.kmp.basic.NavigationRail
import io.github.suqi8.coui.kmp.basic.NavigationRailItem
import io.github.suqi8.coui.kmp.basic.NavigationRailDisplayMode
import io.github.suqi8.coui.kmp.basic.Scaffold
import io.github.suqi8.coui.kmp.basic.SnackbarDuration
import io.github.suqi8.coui.kmp.basic.SnackbarHost
import io.github.suqi8.coui.kmp.basic.SnackbarHostState
import io.github.suqi8.coui.kmp.basic.Text
import io.github.suqi8.coui.kmp.icon.COUIIcons
import io.github.suqi8.coui.kmp.icon.extended.FileDownloads
import io.github.suqi8.coui.kmp.icon.extended.Home
import io.github.suqi8.coui.kmp.icon.extended.Layers
import io.github.suqi8.coui.kmp.icon.extended.Settings
import io.github.suqi8.coui.kmp.icon.extended.VerticalSplit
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
 * 平板壳（调研文档 §3）：
 * ≥600dp = NavigationRail + 屏自有 Scaffold；<600dp = NavigationBar 回落。
 * 每屏自有 Scaffold（Overlay* 弹窗依赖 COUIPopupHost）；界面状态全 rememberSaveable。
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
            if (wide) {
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
            } else {
                Scaffold(
                    bottomBar = {
                        NavigationBar {
                            Screen.entries.forEachIndexed { index, screen ->
                                NavigationBarItem(
                                    selected = route.ordinal == index,
                                    onClick = { route = Screen.entries[index] },
                                    icon = screen.icon,
                                    label = screen.label(),
                                )
                            }
                        }
                    },
                ) { padding ->
                    Box(Modifier.padding(padding)) { content() }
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
