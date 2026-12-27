package com.caihong.flashshell.ui

import android.content.res.Configuration
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.statusBarsPadding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Construct
import androidx.compose.material.icons.filled.Download
import androidx.compose.material.icons.filled.Home
import androidx.compose.material.icons.filled.Layers
import androidx.compose.material.icons.filled.Settings
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.graphics.vector.rememberVectorPainter
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.ui.flash.FlashWizardScreen
import com.caihong.flashshell.ui.home.HomeScreen
import com.caihong.flashshell.ui.manage.ManageScreen
import com.caihong.flashshell.ui.partition.PartitionScreen
import com.caihong.flashshell.ui.settings.SettingsScreen
import com.caihong.flashshell.ui.shell.RootGate
import io.github.neoruaa.glasmio.core.DefaultGlassDiffusion
import io.github.neoruaa.glasmio.core.GlassAppearance
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.core.glasmioTypography
import io.github.neoruaa.glasmio.glass.GlasmioBackdropHost
import io.github.neoruaa.glasmio.glass.render.backdrops.rememberLayerBackdrop
import io.github.neoruaa.glasmio.scaffold.GlasmioAdaptiveNavigationScaffold
import io.github.neoruaa.glasmio.scaffold.GlasmioAdaptiveNavigationState
import io.github.neoruaa.glasmio.scaffold.glasmioNavigationLayout
import io.github.neoruaa.glasmio.scaffold.rememberGlasmioAdaptiveNavigationState

/**
 * 平板壳（v0.2 批 A：Glasmio 自适应导航）。
 *
 * 迁移口径（蓝图 §5.1/§7 批 A）：
 * · 导航=GlasmioAdaptiveNavigationScaffold 全自适应——宽屏 TopTabs+可折叠侧栏
 *   （280–400dp 弹簧，UIKit 口径）、窄屏 BottomBar、短横屏（高<600dp）Horizontal
 *   bottom bar+状态栏隐藏（Glasmio 原生处理设备场景）；侧栏展开状态持久化。
 * · 主题=GlasmioTheme 系统深色跟随+系统排版（D3）+默认玻璃外观（reduceTransparency/
 *   diffusion 偏好面批 E 迁移；HDR 不迁——D7）。
 * · 玻璃宿主纪律：壳级 rememberLayerBackdrop 作 contentBackdrop；每页内容经
 *   GlasmioBackdropHost(sampledColor) 显式宿主（蓝图 §5.8⑬）。
 * · RootGate 逻辑前置保留（冷启动 su 探针；未过=引导+重试，主界面不可达）。
 * · 五屏=占位页（批 B–E 逐屏迁移内容；数据/引擎层零动）。nav3 场景模型与
 *   GlasmioNavigationScaffold 完整 header 形态随批 C 分区详情 push 接入（批 B 首页
 *   用 PageBody 自实现折叠大标题——过渡态如实记录于 PROJECT-STATE #149）。
 * · 图标（D2-B 落地形态）：material-icons-extended 向量直接渲染（foundation.Image+
 *   rememberVectorPainter+ColorFilter.tint）——stripped icons 剔除 SFCompose 字形
 *   资产后 SfIcon 链对未命中符号首帧崩（蓝图 R12），壳面与组件内部 SfIcon 面整体
 *   规避；GlasmioIconProvider/resolver 路线在上游修复前不可用（resolver 未命中符号
 *   仍落字形链）。批 E 评估定制向量规范。
 */
@Composable
fun ShellApp() {
    val configuration = LocalConfiguration.current
    val systemDark =
        (configuration.uiMode and Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES
    var route by rememberSaveable { mutableStateOf(Screen.Home) }
    val navigationBackdrop = rememberLayerBackdrop()
    val adaptiveNavigation = rememberGlasmioAdaptiveNavigationState()

    GlasmioTheme(
        isDark = systemDark,
        typography = glasmioTypography(),
        appearance = GlassAppearance(
            reduceTransparency = false,
            glassDiffusion = DefaultGlassDiffusion,
        ),
    ) {
        // 玻璃宿主纪律（蓝图 §5.8⑬）必须覆盖 RootGate 全部门面——GateOnboarding 的
        // GlasmioButton=玻璃控件，渲染时读 LocalGlassBackdrop；无宿主抛 IllegalStateException
        // （真机闪退根因，logcat 实证：GlassBackdrop.kt:70 → GlasmioButton:229 →
        // GateOnboarding:163 → RootGate:85 → ShellApp:80）。外层 sampledColor 宿主包裹
        // Gate 三态（引导/检测/内容）；内容区每页 BackdropHost 纪律保留——内层 provider
        // 覆盖外层 CompositionLocal，无冲突。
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
                    sidebar = { ShellSidebar(adaptiveNavigation, route) { route = it } },
                ) {
                    GlasmioBackdropHost(
                        sampledColor = LocalGlassColors.current.groupedBackground,
                        modifier = Modifier.fillMaxSize(),
                    ) {
                        when (route) {
                            Screen.Home -> HomeScreen()
                            Screen.Partition -> PartitionScreen()
                            Screen.Flash -> FlashWizardScreen()
                            Screen.Manage -> ManageScreen()
                            Screen.Settings -> SettingsScreen()
                        }
                    }
                }
            }
        }
        }
    }
}

/**
 * 五目的地（批 A 占位；批 B–E 逐屏迁移内容）。
 * 图标=material-icons-extended 向量直接渲染（D2-B 落地形态）：stripped icons 剔除
 * SFCompose 字形资产后，SfIcon 链对未命中符号走 rememberSfComposeGlyph→assets 缺失
 * 首帧崩（蓝图 R12），壳面与组件内部 SfIcon 面整体规避；批 E 评估定制向量规范。
 */
enum class Screen(val icon: ImageVector) {
    Home(Icons.Default.Home),
    Partition(Icons.Default.Layers),
    Flash(Icons.Default.Download),
    Manage(Icons.Default.Construct),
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

/**
 * 侧栏（批 B1：文字行+material 向量图标）。
 *
 * D2-B 落地形态=Icons.Default 向量直接渲染（foundation.Image+rememberVectorPainter，
 * 线性单色族近似 SF Symbols 视觉语法）；GlasmioSidebarRow 内部走 SfIcon 链（stripped
 * assets 下未命中符号首帧崩）故不用。选中态=内容色 12% 透明底+半粗体（连续圆角精修
 * 随批 B 视觉迁移统一）。
 */
@Composable
private fun ShellSidebar(
    state: GlasmioAdaptiveNavigationState,
    selected: Screen,
    onSelect: (Screen) -> Unit,
) {
    val contentColor = LocalGlassColors.current.content
    Column(
        Modifier.fillMaxSize()
            .statusBarsPadding()
            .navigationBarsPadding()
            .padding(horizontal = 10.dp),
    ) {
        Text(
            text = stringResource(R.string.app_name),
            style = GlasmioTheme.typography.headlineLarge,
            color = contentColor,
            modifier = Modifier.padding(start = 12.dp, top = 8.dp, bottom = 8.dp),
        )
        Screen.entries.forEach { screen ->
            val isSelected = screen == selected
            Box(
                Modifier.fillMaxWidth()
                    .padding(vertical = 2.dp)
                    .clip(RoundedCornerShape(10.dp))
                    .background(
                        if (isSelected) contentColor.copy(alpha = 0.12f) else Color.Transparent,
                    )
                    .clickable { onSelect(screen) }
                    .padding(horizontal = 12.dp, vertical = 10.dp),
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    // 位置参数形态（轮 27 实证）：material.Image（miuix 传递带入 material
                    // 主件）与 foundation.Image 重载共存时，命名 painter/imageVector 形态解析
                    // 落坑；位置首参（Painter 类型）精确匹配 foundation.Image。
                    Image(
                        rememberVectorPainter(screen.icon),
                        contentDescription = null,
                        colorFilter = ColorFilter.tint(contentColor),
                        modifier = Modifier.size(20.dp),
                    )
                    Spacer(Modifier.width(10.dp))
                    Text(
                        text = screen.label(),
                        style = GlasmioTheme.typography.bodyLarge,
                        color = contentColor,
                        fontWeight = if (isSelected) FontWeight.SemiBold else FontWeight.Normal,
                    )
                }
            }
        }
    }
}
