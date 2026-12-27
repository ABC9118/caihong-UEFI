package com.caihong.flashshell.ui

import android.content.res.Configuration
import androidx.compose.animation.AnimatedContentTransitionScope
import androidx.compose.animation.ContentTransform
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.size
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.ArrowBack
import androidx.compose.material.icons.filled.Build
import androidx.compose.material.icons.filled.Download
import androidx.compose.material.icons.filled.Home
import androidx.compose.material.icons.filled.Layers
import androidx.compose.material.icons.filled.Settings
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.listSaver
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshots.SnapshotStateList
import androidx.compose.runtime.toMutableStateList
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.graphics.vector.rememberVectorPainter
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import androidx.navigation3.runtime.NavEntry
import androidx.navigation3.runtime.rememberDecoratedNavEntries
import androidx.navigation3.runtime.rememberSaveableStateHolderNavEntryDecorator
import androidx.navigation3.scene.Scene
import com.caihong.flashshell.R
import com.caihong.flashshell.ui.flash.FlashWizardScreen
import com.caihong.flashshell.ui.home.HomeScreen
import com.caihong.flashshell.ui.manage.ManageScreen
import com.caihong.flashshell.ui.partition.PartitionScreen
import com.caihong.flashshell.ui.settings.SettingsScreen
import com.caihong.flashshell.ui.shell.RootGate
import com.caihong.flashshell.ui.shell.ShellSidebar
import io.github.neoruaa.glasmio.core.DefaultGlassDiffusion
import io.github.neoruaa.glasmio.core.GlassAppearance
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.core.glasmioTypography
import io.github.neoruaa.glasmio.glass.GlasmioBackdropHost
import io.github.neoruaa.glasmio.glass.render.backdrops.rememberLayerBackdrop
import io.github.neoruaa.glasmio.scaffold.GlasmioAdaptiveNavigationScaffold
import io.github.neoruaa.glasmio.scaffold.GlasmioAdaptiveNavigationState
import io.github.neoruaa.glasmio.scaffold.GlasmioHeaderAction
import io.github.neoruaa.glasmio.scaffold.GlasmioHeaderGroup
import io.github.neoruaa.glasmio.scaffold.GlasmioHeaderSpec
import io.github.neoruaa.glasmio.scaffold.GlasmioNavigationOperation
import io.github.neoruaa.glasmio.scaffold.GlasmioNavigationScaffold
import io.github.neoruaa.glasmio.scaffold.glasmioNavigationLayout
import io.github.neoruaa.glasmio.scaffold.navigation.GlasmioDecoratedNavDisplay
import io.github.neoruaa.glasmio.scaffold.navigation.GlasmioNavHeaderMotion
import io.github.neoruaa.glasmio.scaffold.navigation.iosPredictivePopTransitionSpec
import io.github.neoruaa.glasmio.scaffold.navigation.iosPopTransitionSpec
import io.github.neoruaa.glasmio.scaffold.navigation.iosTransitionSpec
import io.github.neoruaa.glasmio.scaffold.rememberGlasmioAdaptiveNavigationState

/**
 * 平板壳（v0.2 批 C-1：nav3 场景模型接壳；批 BC：分区页 detail push 接线）。
 *
 * 导航=GlasmioAdaptiveNavigationScaffold 全自适应（D6）+nav3 场景模型（sample 范式裁剪）：
 * 每根 tab 独立 SnapshotStateList 栈+entry key 持久化；根 tab 切换=Tab fade；detail push
 * （分区详情 key=Partition#<分区号>）=iOS slide（glasmio scaffold.navigation iosTransitionSpec
 * 套件）+swipe back+predictive pop；GlasmioNavHeaderMotion 驱动 GlasmioNavigationScaffold
 * header（折叠大标题槽位——占位期 scrollState 不联动，批 CD 分区页深化时注册表化）；
 * operationFor 一次到位 Push/Pop/Tab 三分（key 根归属=substringBefore('#')）。
 * detail 形态 header leading=返回动作（自绘向量，规避 SfIcon 链 R12）。
 *
 * 玻璃宿主纪律：外层 GlasmioBackdropHost 包 RootGate 全部门面（Gate 玻璃按钮宿主——
 * 无宿主抛 IllegalStateException，轮 24 真机闪退根因）；NavigationScaffold
 * contentBackdrop=壳级 rememberLayerBackdrop。图标=material 向量直接渲染（D2-B；SfIcon
 * 链 stripped assets 首帧崩规避 R12）。
 */
@Composable
fun ShellApp() {
    val configuration = LocalConfiguration.current
    val systemDark =
        (configuration.uiMode and Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES
    val layoutDirection = LocalLayoutDirection.current
    val navigationDensity = LocalDensity.current.density
    val navigationBackdrop = rememberLayerBackdrop()
    // 平板工作台主形态=宽横屏：侧栏常显（initiallyExpanded=true）使五目的地直接可达；
    // 窄窗 BottomBar 形态的导航入口接线（GlasmioTabBar 自适应落位）随批 CD 闭合。
    val adaptiveNavigation = rememberGlasmioAdaptiveNavigationState(initiallyExpanded = true)

    val topLevelKeys = rememberSaveable(
        saver = listSaver<Map<String, String>, String>(
            save = { m -> m.entries.flatMap { listOf(it.key, it.value) } },
            restore = { l ->
                val saved = l.chunked(2).associate { (k, v) -> k to v }
                Screen.entries.associate { it.name to (saved[it.name] ?: it.name) }
            },
        ),
    ) { Screen.entries.associate { it.name to it.name } }
    val retainedKeys = remember(topLevelKeys) { topLevelKeys.values.toSet() }
    var selectedRoot by rememberSaveable { mutableStateOf(Screen.Home.name) }
    val tabStacks = rememberSaveable(
        saver = listSaver<Map<String, SnapshotStateList<String>>, String>(
            save = { s -> Screen.entries.map { s.getValue(it.name).joinToString("\n") } },
            restore = { l ->
                Screen.entries.associate { sc ->
                    val keys = l.getOrNull(Screen.entries.indexOf(sc))?.split("\n")
                    sc.name to (keys?.takeIf { it.firstOrNull() == sc.name } ?: listOf(sc.name)).toMutableStateList()
                }
            },
        ),
    ) { Screen.entries.associate { it.name to mutableStateListOf(it.name) } }
    val activeStack = tabStacks.getValue(selectedRoot)
    val currentKey by rememberUpdatedState(activeStack.last())

    fun navigate(route: String) {
        if (activeStack.last() != route) activeStack.add(route)
    }
    val navigateBack: () -> Unit = {
        if (activeStack.size > 1) activeStack.removeAt(activeStack.lastIndex)
    }
    fun selectTab(route: String) {
        if (route == selectedRoot) {
            if (activeStack.size > 1) activeStack.subList(1, activeStack.size).clear()
        } else {
            selectedRoot = route
        }
    }
    val headerMotion = remember {
        GlasmioNavHeaderMotion(currentKey) { from, to, pop ->
            when {
                pop -> GlasmioNavigationOperation.Pop
                (from as String).rootOf() == (to as String).rootOf() -> GlasmioNavigationOperation.Push
                else -> GlasmioNavigationOperation.Tab
            }
        }
    }
    // detail 形态（key 含 '#'=分区详情等 push 页）header leading 返回动作；图标自绘向量
    // （HeaderAction content lambda 自控渲染，visualKey 仅语义键——SfIcon 链 R12 规避）。
    val backAction = GlasmioHeaderAction(
        key = "nav.back",
        visualKey = "chevron.backward",
        contentDescription = stringResource(R.string.nav_back),
        onClick = navigateBack,
    ) {
        Image(
            rememberVectorPainter(Icons.Default.ArrowBack),
            contentDescription = null,
            colorFilter = ColorFilter.tint(LocalGlassColors.current.content),
            modifier = Modifier.size(18.dp),
        )
    }
    val entryProvider: (String) -> NavEntry<String> = { entryKey ->
        NavEntry(key = entryKey, contentKey = entryKey) {
            when (entryKey.rootOf()) {
                Screen.Home.name -> HomeScreen()
                Screen.Partition.name -> PartitionScreen(entryKey, onNavigate = ::navigate)
                Screen.Flash.name -> FlashWizardScreen()
                Screen.Manage.name -> ManageScreen()
                Screen.Settings.name -> SettingsScreen()
            }
        }
    }

    GlasmioTheme(
        isDark = systemDark,
        typography = glasmioTypography(),
        appearance = GlassAppearance(reduceTransparency = false, glassDiffusion = DefaultGlassDiffusion),
    ) {
        GlasmioBackdropHost(
            sampledColor = LocalGlassColors.current.groupedBackground,
            modifier = Modifier.fillMaxSize(),
        ) {
            RootGate {
                Box(
                    Modifier.fillMaxSize()
                        .background(LocalGlassColors.current.groupedBackground),
                ) {
                    GlasmioAdaptiveNavigationScaffold(
                        state = adaptiveNavigation,
                        contentBackdrop = navigationBackdrop,
                        layout = glasmioNavigationLayout(),
                        sidebar = { ShellSidebar(adaptiveNavigation, selectedRoot) { selectTab(it) } },
                    ) {
                        GlasmioNavigationScaffold(
                            motion = headerMotion,
                            contentBackdrop = navigationBackdrop,
                            header = { entryKey ->
                                val isDetail = (entryKey as? String)?.contains('#') == true
                                GlasmioHeaderSpec(
                                    title = entryTitle(entryKey),
                                    leading = if (isDetail) {
                                        listOf(GlasmioHeaderGroup("navigation", listOf(backAction)))
                                    } else {
                                        emptyList()
                                    },
                                )
                            },
                        ) { padding ->
                            val tabEntries = Screen.entries.associate { screen ->
                                screen.name to key(screen.name) {
                                    rememberDecoratedNavEntries(
                                        backStack = tabStacks.getValue(screen.name),
                                        entryDecorators = listOf(rememberSaveableStateHolderNavEntryDecorator()),
                                        entryProvider = entryProvider,
                                    )
                                }
                            }
                            // 占位期五根 tab 单层栈=不垫底（批 CD detail push 深化起评估共享
                            // 元素基准垫底——sample 范式 listOf(Home 栈末位)+selected）。
                            GlasmioDecoratedNavDisplay<String>(
                                motion = headerMotion,
                                entries = tabEntries.getValue(selectedRoot),
                                modifier = Modifier.fillMaxSize(),
                                retainedTabKeys = retainedKeys,
                                onBack = navigateBack,
                                transitionSpec = {
                                    if (crossesRoot()) rootFade()
                                    else iosTransitionSpec<String>(layoutDirection, navigationDensity).invoke(this)
                                },
                                popTransitionSpec = {
                                    if (crossesRoot()) rootFade()
                                    else iosPopTransitionSpec<String>(layoutDirection, navigationDensity).invoke(this)
                                },
                                predictivePopTransitionSpec = { swipeEdge ->
                                    if (crossesRoot()) rootFade()
                                    else iosPredictivePopTransitionSpec<String>(layoutDirection, navigationDensity).invoke(this, swipeEdge)
                                },
                            )
                        }
                    }
                }
            }
        }
    }
}

/** 五目的地（批 B 起逐屏迁移内容；数据/引擎层零动）。图标=material 向量直接渲染（D2-B）。 */
enum class Screen(val icon: ImageVector) {
    Home(Icons.Default.Home),
    Partition(Icons.Default.Layers),
    Flash(Icons.Default.Download),
    Manage(Icons.Default.Build),
    Settings(Icons.Default.Settings);

    @Composable
    fun label(): String = when (this) {
        Home -> stringResource(R.string.nav_home)
        Partition -> stringResource(R.string.nav_partition)
        Flash -> stringResource(R.string.nav_flash)
        Manage -> stringResource(R.string.nav_manage)
        Settings -> stringResource(R.string.nav_settings)
    }
}

/** entry key 根归属（占位期 key=route 名；分区详情 key=Partition#<分区号> 形态）。 */
private fun String.rootOf(): String = substringBefore('#')

@Composable
private fun entryTitle(entryKey: Any): String {
    val route = (entryKey as? String)?.rootOf() ?: return ""
    return Screen.entries.firstOrNull { it.name == route }?.label() ?: ""
}

/** 根 tab 切换=fade（iOS 根 tab 语言；detail 内部 push/pop 走 iOS slide 套件）。 */
private fun AnimatedContentTransitionScope<Scene<String>>.rootFade(): ContentTransform =
    fadeIn(tween(200)) togetherWith fadeOut(tween(200))

/** 过渡判定：from/to 根归属不同=根 tab 切换（同根栈内 push=detail 形态）。 */
private fun AnimatedContentTransitionScope<Scene<String>>.crossesRoot(): Boolean {
    val from = initialState.entries.last().contentKey as String
    val to = targetState.entries.last().contentKey as String
    return from.rootOf() != to.rootOf()
}
