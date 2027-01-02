package com.caihong.flashshell.ui

import android.content.Context
import android.view.HapticFeedbackConstants
import androidx.compose.animation.AnimatedContentTransitionScope
import androidx.compose.animation.ContentTransform
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Android
import androidx.compose.material.icons.filled.ArrowBack
import androidx.compose.material.icons.filled.Computer
import androidx.compose.material.icons.filled.Download
import androidx.compose.material.icons.filled.Menu
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.saveable.listSaver
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshots.SnapshotStateList
import androidx.compose.runtime.toMutableStateList
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.graphics.vector.rememberVectorPainter
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalLayoutDirection
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.navigation3.runtime.NavEntry
import androidx.navigation3.runtime.rememberDecoratedNavEntries
import androidx.navigation3.runtime.rememberSaveableStateHolderNavEntryDecorator
import androidx.navigation3.scene.Scene
import com.caihong.flashshell.R
import com.caihong.flashshell.ui.designsystem.LocalShellRefreshTick
import com.caihong.flashshell.ui.designsystem.LocalShellTopContentPadding
import com.caihong.flashshell.ui.designsystem.rememberReducedMotion
import com.caihong.flashshell.ui.files.FilesScreen
import com.caihong.flashshell.ui.flash.CombinedBootScreen
import com.caihong.flashshell.ui.flash.PartitionManagerScreen
import com.caihong.flashshell.ui.flash.WindowsDesktopScreen
import com.caihong.flashshell.ui.flash.DeployScreen
import com.caihong.flashshell.ui.flash.FlashWizardScreen
import com.caihong.flashshell.ui.flash.DriverInjectScreen
import com.caihong.flashshell.ui.flash.ShrinkScreen
import com.caihong.flashshell.ui.flash.WindowsInstallScreen
import com.caihong.flashshell.ui.home.HomeScreen
import com.caihong.flashshell.ui.manage.ManageScreen
import com.caihong.flashshell.ui.manage.ManageUefiScreen
import com.caihong.flashshell.ui.partition.PartitionScreen
import com.caihong.flashshell.ui.settings.SettingsScreen
import com.caihong.flashshell.ui.shell.RootGate
import com.caihong.flashshell.ui.shell.ShellSidebar
import com.caihong.flashshell.ui.shell.UnifiedSearchDialog
import com.caihong.flashshell.ui.shell.UnifiedSearchResult
import io.github.neoruaa.glasmio.core.DefaultGlassDiffusion
import io.github.neoruaa.glasmio.core.GlassAppearance
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.core.glasmioTypography
import io.github.neoruaa.glasmio.glass.GlasmioBackdropHost
import io.github.neoruaa.glasmio.glass.rememberGlasmioMenuAnchorState
import io.github.neoruaa.glasmio.glass.render.backdrops.rememberLayerBackdrop
import io.github.neoruaa.glasmio.scaffold.GlasmioAdaptiveNavigationScaffold
import io.github.neoruaa.glasmio.scaffold.GlasmioAdaptiveNavigationState
import io.github.neoruaa.glasmio.scaffold.GlasmioHeaderAction
import io.github.neoruaa.glasmio.scaffold.GlasmioHeaderGroup
import io.github.neoruaa.glasmio.scaffold.GlasmioHeaderSpec
import io.github.neoruaa.glasmio.scaffold.GlasmioNavigationLayout
import io.github.neoruaa.glasmio.scaffold.GlasmioNavigationOperation
import io.github.neoruaa.glasmio.scaffold.GlasmioNavigationScaffold
import io.github.neoruaa.glasmio.scaffold.glasmioNavigationBarStyle
import io.github.neoruaa.glasmio.scaffold.glasmioNavigationLayout
import io.github.neoruaa.glasmio.scaffold.navigation.GlasmioDecoratedNavDisplay
import io.github.neoruaa.glasmio.scaffold.navigation.GlasmioNavHeaderMotion
import io.github.neoruaa.glasmio.scaffold.navigation.iosPredictivePopTransitionSpec
import io.github.neoruaa.glasmio.scaffold.navigation.iosPopTransitionSpec
import io.github.neoruaa.glasmio.scaffold.navigation.iosTransitionSpec
import io.github.neoruaa.glasmio.scaffold.rememberGlasmioAdaptiveNavigationState
import io.github.neoruaa.glasmio.icons.GlasmioIconProvider
import io.github.neoruaa.glasmio.icons.GlasmioIconResolver
import io.github.neoruaa.glasmio.icons.MaterialGlasmioIconResolver
import io.github.neoruaa.glasmio.icons.SfIcon
import io.github.neoruaa.glasmio.icons.SfSymbol
import io.github.neoruaa.glasmio.ui.GlasmioNavigationBar
import io.github.neoruaa.glasmio.ui.GlasmioNavigationBarStyle
import io.github.neoruaa.glasmio.ui.GlasmioMenu
import io.github.neoruaa.glasmio.ui.GlasmioMenuItem
import io.github.neoruaa.glasmio.ui.GlasmioTabBar
import io.github.neoruaa.glasmio.ui.GlasmioTabItem
import io.github.neoruaa.glasmio.ui.GlasmioTooltip

/**
 * 平板壳（v0.2 批 BC 形态：nav3 场景模型+上游 GlasmioNavigationBar 顶/底两落位+侧栏切换贯通）。
 *
 * 导航=GlasmioAdaptiveNavigationScaffold 全自适应（D6）+nav3 场景模型（sample 范式裁剪）：
 * 每根 tab 独立 SnapshotStateList 栈+entry key 持久化；根 tab 切换=Tab fade；detail push
 * （分区详情 key=Partition#<分区号>）=iOS slide（glasmio scaffold.navigation iosTransitionSpec
 * 套件）+swipe back+predictive pop；GlasmioNavHeaderMotion 驱动 GlasmioNavigationScaffold
 * header（detail 形态 leading=自绘返回动作；根 tab 形态标题空——页内 PinnedListPage 大标题
 * 承担，去双标题；scrollState 联动注册表化随批 CD 精修）。
 *
 * tab bar=两落位：顶=GlasmioTabBar 上游原生液态玻璃（五目的地+汉堡槽接
 * toggleSidebar+尾随搜索接统一搜索面板）+底=GlasmioNavigationBar
 * （Portrait；onExpand=bar compact 展开语义）；按住液态玻璃切换/indicator 滑动=上游
 * 原生）；内容视口不做外层顶 padding，页面把首个 item 放在栏底、滚动内容可从
 * 顶栏玻璃下穿过；向导走整屏分支，不挂顶栏/侧栏。
 *
 * 2026-12-28 设计落地：部署页=Windows 主行动面板+其他方式分组列表（Flash#wizard
 * 仍走壳外整屏向导）；首页保留彩色状态卡、Windows 卡改中性实体表面；分区页保留
 * 已验收的独立性滑动列表与分栏；设置开关/管理分段与顶栏外观切换均走上游控件。
 *
 * 玻璃宿主纪律：外层 GlasmioBackdropHost 包 RootGate 全部门面；壳级 rememberLayerBackdrop。
 * 图标=SfSymbol 上游原生（BC 上游化：完整 glasmio-icons 中央原版件恢复，SfIcon 链原生工作；
 * 仅 detail header leading 返回键保留自绘 material 向量——GlasmioHeaderAction content lambda 自控）。
 */
@Composable
fun ShellApp() {
    val context = LocalContext.current
    val view = LocalView.current
    val preferences = remember(context) {
        context.getSharedPreferences("caihong_ui", Context.MODE_PRIVATE)
    }
    var darkTheme by rememberSaveable {
        mutableStateOf(
            if (preferences.contains("dark_theme")) {
                preferences.getBoolean("dark_theme", false)
            } else {
                preferences.getString("theme_mode", null).equals("Dark", ignoreCase = true)
            },
        )
    }
    var keepScreenOn by rememberSaveable {
        mutableStateOf(preferences.getBoolean("keep_screen_on", false))
    }

    fun updateDarkTheme(enabled: Boolean) {
        darkTheme = enabled
        preferences.edit()
            .putBoolean("dark_theme", enabled)
            .remove("theme_mode")
            .apply()
    }
    val layoutDirection = LocalLayoutDirection.current
    val navigationDensity = LocalDensity.current.density
    val navigationBackdrop = rememberLayerBackdrop()
    // initiallyExpanded=false（用户 2026-12-28 裁定侧栏/顶栏互斥后）：Automatic 态
    // 启动=顶栏常态五 tab，汉堡/compact 拖动触发 onExpand→toggleSidebar→morph 展开
    // 侧栏覆盖层；SplitView 时代的 initiallyExpanded=true 常显口径随 fixup8 一并撤。
    val adaptiveNavigation = rememberGlasmioAdaptiveNavigationState(initiallyExpanded = false)
    val navigationLayout = glasmioNavigationLayout()
    val barStyle = glasmioNavigationBarStyle()
    val compactProgress = remember { mutableFloatStateOf(0f) }
    DisposableEffect(view, keepScreenOn) {
        view.keepScreenOn = keepScreenOn
        onDispose { view.keepScreenOn = false }
    }
    // tabItems 组装用 for 语句（ShellApp @Composable 体内）——screen.label() 是
    // @Composable(stringResource)，map/buildList 等 inline 高阶 lambda 不继承
    // Composable 上下文，其内直接调 @Composable 函数会挂编译门。
    val tabItems = mutableListOf<GlasmioTabItem<String>>()
    for (screen in Screen.entries) {
        tabItems.add(GlasmioTabItem(screen.name, screen.label(), screen.sfSymbol))
    }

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
    var searchOpen by rememberSaveable { mutableStateOf(false) }
    // 管理页操作范围（安卓/Windows）：2026-12-29 用户裁定并入顶栏子菜单——页内分段
    // 控件与悬浮顶栏重叠，撤掉；切换=GlasmioHeaderAction menuAnchor + 上游 GlasmioMenu
    // （不自绘）。状态提升壳级，header 动作与 ManageScreen 共用。
    var manageScope by rememberSaveable { mutableIntStateOf(0) }
    val manageScopeMenuAnchor = rememberGlasmioMenuAnchorState()
    var manageScopeMenuExpanded by remember { mutableStateOf(false) }
    // 顶栏页面刷新计数（批 6）：仅首页/文件/分区表根页 header 显示刷新动作，
    // 各页经 LocalShellRefreshTick 消费触发全新读取（页内刷新按钮撤下）。
    var refreshTick by rememberSaveable { mutableIntStateOf(0) }
    val reducedMotion = rememberReducedMotion()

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
    // 部署落地页导航（fixup15）：Flash 根 tab=DeployScreen 双栏大色块卡；Windows 部署
    // 卡深推 Flash#wizard（sample selectComponent 同范式——目标 tab 栈先 push 再切
    // tab，避 navigate() 的 activeStack 时序坑：跨 tab 深推不经当前栈）；向导完成=
    // Flash 栈回落落地页根+转分区表 tab（原 onFinish 口径保留）。
    fun openFlashWizard() {
        val stack = tabStacks.getValue(Screen.Flash.name)
        if (stack.last() != "Flash#wizard") stack.add("Flash#wizard")
        if (selectedRoot != Screen.Flash.name) selectedRoot = Screen.Flash.name
    }
    fun openShrinkScreen() {
        val stack = tabStacks.getValue(Screen.Flash.name)
        if (stack.last() != "Flash#shrink") stack.add("Flash#shrink")
        if (selectedRoot != Screen.Flash.name) selectedRoot = Screen.Flash.name
    }
    fun openDriverInject() {
        val stack = tabStacks.getValue(Screen.Flash.name)
        if (stack.last() != "Flash#driver") stack.add("Flash#driver")
        if (selectedRoot != Screen.Flash.name) selectedRoot = Screen.Flash.name
    }
    fun openPartitionManager() {
        val stack = tabStacks.getValue(Screen.Flash.name)
        if (stack.last() != "Flash#partmgr") stack.add("Flash#partmgr")
        if (selectedRoot != Screen.Flash.name) selectedRoot = Screen.Flash.name
    }
    fun openWindowsDesktop() {
        val stack = tabStacks.getValue(Screen.Flash.name)
        if (stack.last() != "Flash#windesk") stack.add("Flash#windesk")
        if (selectedRoot != Screen.Flash.name) selectedRoot = Screen.Flash.name
    }
    fun openCombinedBoot() {
        val stack = tabStacks.getValue(Screen.Flash.name)
        if (stack.last() != "Flash#combined") stack.add("Flash#combined")
        if (selectedRoot != Screen.Flash.name) selectedRoot = Screen.Flash.name
    }
    fun openWindowsInstall() {
        val stack = tabStacks.getValue(Screen.Flash.name)
        if (stack.last() != "Flash#windows") stack.add("Flash#windows")
        if (selectedRoot != Screen.Flash.name) selectedRoot = Screen.Flash.name
    }
    fun finishFlashWizard() {
        val stack = tabStacks.getValue(Screen.Flash.name)
        if (stack.size > 1) stack.subList(1, stack.size).clear()
        selectTab(Screen.Partition.name)
    }
    fun openSearchResult(result: UnifiedSearchResult) {
        searchOpen = false
        val stack = tabStacks.getValue(result.screen.name)
        result.detailKey?.let { key ->
            if (stack.last() != key) stack.add(key)
        }
        if (selectedRoot != result.screen.name) selectedRoot = result.screen.name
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
    // 页面刷新动作（批 6）：backAction 同范式自绘向量（HeaderAction content lambda
    // 自控渲染）；挂首页/文件/分区表根页 header 尾随组，主题切换左侧。
    val refreshAction = GlasmioHeaderAction(
        key = "page.refresh",
        visualKey = "arrow.clockwise",
        contentDescription = stringResource(R.string.page_refresh),
        onClick = { refreshTick++ },
    ) {
        Image(
            rememberVectorPainter(Icons.Default.Refresh),
            contentDescription = null,
            colorFilter = ColorFilter.tint(LocalGlassColors.current.content),
            modifier = Modifier.size(18.dp),
        )
    }
    // 主题切换加悬停/长按提示（批 4）：GlasmioTooltip 走独立 Popup 窗口，不被玻璃栏裁剪。
    val themeToggleLabel = stringResource(
        if (darkTheme) R.string.theme_switch_to_light else R.string.theme_switch_to_dark,
    )
    val themeToggleAction = GlasmioHeaderAction(
        key = "appearance.toggle",
        visualKey = if (darkTheme) "sun.max" else "moon",
        contentDescription = themeToggleLabel,
        onClick = { updateDarkTheme(!darkTheme) },
    ) {
        GlasmioTooltip(text = themeToggleLabel) {
            SfIcon(if (darkTheme) "sun.max" else "moon", null)
        }
    }
    // 管理范围动作（批 7 全布局统一）：管理页激活时顶栏出现滑块图标，点击弹出
    // 上游 GlasmioMenu（GlasmioHeaderAction menuAnchor 锚定，原 TopTabs 胶囊旁
    // GlasmioSegmentedControl hack 撤下——用户裁定改弹出式）。
    val manageScopeAction = GlasmioHeaderAction(
        key = "manage.scope",
        visualKey = "slider.horizontal.3",
        contentDescription = if (manageScope == 0) {
            stringResource(R.string.manage_group_android)
        } else {
            stringResource(R.string.manage_group_windows)
        },
        onClick = { manageScopeMenuExpanded = true },
        menuAnchor = manageScopeMenuAnchor,
        overflowSystemName = "slider.horizontal.3",
    ) {
        // 批 8（用户裁定）：直接显示当前范围——图标+文字，不用点开菜单才看到；
        // GlasmioHeaderAction.content 按自然宽度测量（NavScaffold measuredWidths），
        // 文字不会裁切。
        Row(verticalAlignment = Alignment.CenterVertically) {
            Icon(
                imageVector = if (manageScope == 0) {
                    Icons.Default.Android
                } else {
                    Icons.Default.Computer
                },
                contentDescription = null,
                tint = LocalGlassColors.current.content,
                modifier = Modifier.size(16.dp),
            )
            Spacer(Modifier.width(5.dp))
            Text(
                text = if (manageScope == 0) {
                    stringResource(R.string.manage_scope_android)
                } else {
                    stringResource(R.string.manage_scope_windows)
                },
                style = GlasmioTheme.typography.labelMedium,
                color = LocalGlassColors.current.content,
                fontWeight = FontWeight.SemiBold,
                maxLines = 1,
            )
        }
    }
    val entryProvider: (String) -> NavEntry<String> = { entryKey ->
        NavEntry(key = entryKey, contentKey = entryKey) {
            when (entryKey.rootOf()) {
                Screen.Home.name -> HomeScreen()
                Screen.Files.name -> FilesScreen()
                Screen.Partition.name -> PartitionScreen(
                    entryKey,
                    onNavigate = ::navigate,
                )
                Screen.Flash.name -> if (entryKey.contains('#')) {
                    when (entryKey.substringAfter('#')) {
                        "wizard" -> FlashWizardScreen(
                            onFinish = { finishFlashWizard() },
                            onCancel = navigateBack,
                        )
                        "shrink" -> ShrinkScreen(onBack = navigateBack)
                        "windows" -> WindowsInstallScreen(onBack = navigateBack)
                        "driver" -> DriverInjectScreen(onBack = navigateBack)
                        "combined" -> CombinedBootScreen(onBack = navigateBack)
                        "partmgr" -> PartitionManagerScreen(onBack = navigateBack)
                        "windesk" -> WindowsDesktopScreen(onBack = navigateBack)
                        else -> DeployScreen(
                            onStartWindows = { openWindowsInstall() },
                            onStartShrink = { openShrinkScreen() },
                            onStartDriver = { openDriverInject() },
                            onStartBootPatch = { openCombinedBoot() },
                            onStartPartMgr = { openPartitionManager() },
                            onStartWinDesk = { openWindowsDesktop() },
                        )
                    }
                } else {
                    // 部署落地页（fixup15）：双栏大色块卡——合体 boot 修补 disabled 占位/
                    // Windows 部署深推向导/Linux·macOS 入口预留
                    DeployScreen(
                        onStartWindows = { openWindowsInstall() },
                        onStartShrink = { openShrinkScreen() },
                        onStartDriver = { openDriverInject() },
                        onStartBootPatch = { openCombinedBoot() },
                        onStartPartMgr = { openPartitionManager() },
                        onStartWinDesk = { openWindowsDesktop() },
                    )
                }
                Screen.Manage.name -> if (entryKey.contains('#')) {
                    // Manage#uefi=UEFI 启动项只读详情（批 5）；返回键自动继承
                    // detail 形态（header leading backAction）。
                    ManageUefiScreen()
                } else {
                    ManageScreen(manageScope, ::navigate)
                }
                Screen.Settings.name -> SettingsScreen(
                    darkTheme = darkTheme,
                    onDarkThemeChange = ::updateDarkTheme,
                    keepScreenOn = keepScreenOn,
                    onKeepScreenOnChange = { enabled ->
                        keepScreenOn = enabled
                        preferences.edit().putBoolean("keep_screen_on", enabled).apply()
                    },
                )
            }
        }
    }

    GlasmioTheme(
        isDark = darkTheme,
        typography = glasmioTypography(),
        appearance = GlassAppearance(reduceTransparency = false, glassDiffusion = DefaultGlassDiffusion),
    ) {
        GlasmioBackdropHost(
            sampledColor = LocalGlassColors.current.groupedBackground,
            modifier = Modifier.fillMaxSize(),
        ) {
            GlasmioIconProvider(resolver = ShellIconResolver) {
                RootGate {
                    Box(
                        Modifier.fillMaxSize()
                            .background(LocalGlassColors.current.groupedBackground),
                    ) {
                        val wizardOpen = currentKey == "Flash#wizard"
                        // 详情/子页（key 含 #）隐藏顶栏胶囊与底部导航，防误触并避免顶栏遮挡标题。
                        val currentIsDetail = currentKey.contains('#')
                        // 部署过渡（批 7）：向导整屏自右侧滑入/右缘滑出（减弱动效退化为
                        // 纯淡入淡出）；壳脚手架原地淡出，导航状态仍住壳级不丢。
                        AnimatedVisibility(
                            visible = !wizardOpen,
                            enter = if (reducedMotion) fadeIn(tween(160)) else fadeIn(tween(220)),
                            exit = if (reducedMotion) fadeOut(tween(120)) else fadeOut(tween(160)),
                            modifier = Modifier.fillMaxSize(),
                        ) {
                            GlasmioAdaptiveNavigationScaffold(
                        state = adaptiveNavigation,
                        contentBackdrop = navigationBackdrop,
                        layout = navigationLayout,
                        sidebarWidth = 200.dp,
                        // sidebarTransition 不显式传=默认 Automatic（用户 2026-12-28 裁定：
                        // 侧栏与顶栏互斥同时只存一个——Automatic 态 usesTabMorph=true，顶栏
                        // morph 成侧栏（源码 GlasmioAdaptiveNavigation.kt:458-461：
                        // expanded||morphing 时 primary 铺满覆盖+scrim+BackHandler 关闭）；
                        // SplitView 态 progress 被 LaunchedEffect snapTo(0f) 恒 0 致侧栏
                        // 全宽覆盖内容被遮挡（实机反馈坐实），撤 fixup8 的 SplitView 传法）
                        sidebar = { ShellSidebar(adaptiveNavigation, selectedRoot) { selectTab(it) } },
                    ) {
                        GlasmioNavigationScaffold(
                            motion = headerMotion,
                            contentBackdrop = navigationBackdrop,
                            header = { entryKey ->
                                val isDetail = (entryKey as? String)?.contains('#') == true
                                val isManageRoot = !isDetail && entryKey == Screen.Manage.name
                                val hasPageRefresh = !isDetail &&
                                    (entryKey == Screen.Home.name ||
                                        entryKey == Screen.Files.name ||
                                        entryKey == Screen.Partition.name)
                                GlasmioHeaderSpec(
                                    title = if (isDetail) entryTitle(entryKey) else "",
                                    leading = if (isDetail) {
                                        listOf(GlasmioHeaderGroup("navigation", listOf(backAction)))
                                    } else {
                                        emptyList()
                                    },
                                    trailing = listOf(
                                        GlasmioHeaderGroup(
                                            "primary",
                                            buildList {
                                                // 批 7：范围切换图标全布局统一挂顶栏（管理页
                                                // 激活时出现），点击弹上游 GlasmioMenu。
                                                if (isManageRoot) add(manageScopeAction)
                                                if (hasPageRefresh) add(refreshAction)
                                                add(themeToggleAction)
                                            },
                                        ),
                                    ),
                                )
                            },
                            // 顶栏=GlasmioTabBar 上游原生液态玻璃（sample 同款）；尾随搜索
                            // 接统一搜索面板（页面/设置项/by-name 分区），不保留无动作按钮。
                            topBar = if (navigationLayout == GlasmioNavigationLayout.TopTabs && !currentIsDetail) {
                                { availableWidth ->
                                    val capped = availableWidth.coerceAtMost(760.dp)
                                    BoxWithConstraints(
                                        Modifier.fillMaxWidth(),
                                        contentAlignment = Alignment.TopCenter,
                                    ) {
                                        GlasmioTabBar(
                                            items = tabItems,
                                            selectedKey = selectedRoot,
                                            onSelected = ::selectTab,
                                            onReselect = ::selectTab,
                                            onSearchClick = { searchOpen = true },
                                            searchKey = "search",
                                            searchLabel = stringResource(R.string.nav_search),
                                            onSidebarToggle = { adaptiveNavigation.toggleSidebar() },
                                            sidebarToggleLabel = stringResource(R.string.nav_sidebar_toggle),
                                            modifier = Modifier.widthIn(max = capped),
                                        )
                                    }
                                }
                            } else null,
                            bottomBar = {
                                if (navigationLayout == GlasmioNavigationLayout.BottomBar && !currentIsDetail) {
                                    GlasmioNavigationBar(
                                        items = tabItems,
                                        selectedKey = selectedRoot,
                                        onSelected = ::selectTab,
                                        onReselect = ::selectTab,
                                        onExpand = { adaptiveNavigation.toggleSidebar() },
                                        compactProgress = compactProgress,
                                        compactSize = 44.dp,
                                        style = GlasmioNavigationBarStyle.Portrait,
                                        modifier = Modifier.fillMaxWidth().padding(horizontal = 20.dp),
                                    )
                                }
                            },
                        ) { padding ->
                            val fullTop = padding.calculateTopPadding()
                            val pageTop = if (navigationLayout == GlasmioNavigationLayout.TopTabs && !currentIsDetail) {
                                (fullTop - 44.dp).coerceAtLeast(10.dp)
                            } else {
                                fullTop
                            }
                            CompositionLocalProvider(
                                LocalShellTopContentPadding provides pageTop,
                                LocalShellRefreshTick provides refreshTick,
                            ) {
                                Box(Modifier.fillMaxSize()) {
                                    val tabEntries = Screen.entries.associate { screen ->
                                        screen.name to key(screen.name) {
                                            rememberDecoratedNavEntries(
                                                backStack = tabStacks.getValue(screen.name),
                                                entryDecorators = listOf(rememberSaveableStateHolderNavEntryDecorator()),
                                                entryProvider = entryProvider,
                                            )
                                        }
                                    }
                                    // 五根 tab 单层栈占位期不垫底（批 CD detail push 深化起评估共享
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
                        AnimatedVisibility(
                            visible = wizardOpen,
                            enter = if (reducedMotion) {
                                fadeIn(tween(180))
                            } else {
                                fadeIn(tween(160)) + slideInHorizontally(tween(280)) { it }
                            },
                            exit = if (reducedMotion) {
                                fadeOut(tween(120))
                            } else {
                                fadeOut(tween(150)) + slideOutHorizontally(tween(220)) { it }
                            },
                            modifier = Modifier.fillMaxSize(),
                        ) {
                            FlashWizardScreen(
                                onFinish = { finishFlashWizard() },
                                onCancel = navigateBack,
                            )
                        }
                        if (searchOpen) {
                            UnifiedSearchDialog(
                                onDismiss = { searchOpen = false },
                                onResult = ::openSearchResult,
                            )
                        }
                        // 管理范围菜单（批 7 全布局统一）：锚在头部 manage.scope 动作上
                        // （menuAnchorState 用触发器布局定位）；管理页激活时顶栏出现滑块
                        // 图标，点击弹出安卓/Windows 切换。
                        GlasmioMenu(
                            expanded = manageScopeMenuExpanded &&
                                selectedRoot == Screen.Manage.name,
                            onExpandedChange = { manageScopeMenuExpanded = it },
                            itemCount = 2,
                            menuAnchorState = manageScopeMenuAnchor,
                            onClosed = { manageScopeMenuExpanded = false },
                            anchor = {},
                        ) { menuBackdrop, close ->
                            GlasmioMenuItem(
                                title = stringResource(R.string.manage_group_android),
                                onClick = {
                                    if (manageScope != 0) {
                                        view.performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY)
                                    }
                                    manageScope = 0
                                    close()
                                },
                                checked = manageScope == 0,
                                backdrop = menuBackdrop,
                            )
                            GlasmioMenuItem(
                                title = stringResource(R.string.manage_group_windows),
                                onClick = {
                                    if (manageScope != 1) {
                                        view.performHapticFeedback(HapticFeedbackConstants.VIRTUAL_KEY)
                                    }
                                    manageScope = 1
                                    close()
                                },
                                checked = manageScope == 1,
                                backdrop = menuBackdrop,
                            )
                        }
                    }
                }
            }
        }
    }
}

/**
 * 壳级图标 resolver（fixup13 体积专项配套）：上游 MaterialGlasmioIconResolver 映射表
 * 未覆盖 sidebar.*（GlasmioTabBar 首位汉堡槽）与 download（部署 tab）——落 else=
 * Widgets 四格块观感不符；补两映射（sidebar.*→Menu、download→Download），其余符号
 * 委托上游 Material 兜底。stripped icons 件无 sfc 几何，全链走向量兜底口径不变。
 */
private object ShellIconResolver : GlasmioIconResolver {
    override fun resolve(systemName: String): ImageVector = when {
        systemName == "sidebar.left" || systemName.startsWith("sidebar.") -> Icons.Default.Menu
        systemName.startsWith("download") -> Icons.Default.Download
        else -> MaterialGlasmioIconResolver.resolve(systemName)
    }
}

/** 五目的地（批 B 起逐屏迁移内容；数据/引擎层零动）。导航符号=SfSymbol 上游原生（BC 上游化）。 */
enum class Screen(val sfSymbol: SfSymbol) {
    Home(SfSymbol.House),
    Files(SfSymbol.SquareStack),
    Partition(SfSymbol.Layers),
    Flash(SfSymbol.Download),
    Manage(SfSymbol.Ellipsis),
    Settings(SfSymbol.Gearshape);

    @Composable
    fun label(): String = when (this) {
        Home -> stringResource(R.string.nav_home)
        Files -> stringResource(R.string.nav_files)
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
