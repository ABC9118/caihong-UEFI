package com.caihong.flashshell.ui.shell

import androidx.compose.foundation.layout.RowScope
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.foundation.layout.BoxScope
import com.caihong.flashshell.ui.designsystem.EffectLayer
import com.caihong.flashshell.ui.designsystem.LocalEffectLayer
import com.caihong.flashshell.ui.designsystem.LocalPageBackdrop
import io.github.suqi8.coui.kmp.basic.ScrollBehavior
import io.github.suqi8.coui.kmp.basic.SmallTopAppBar
import io.github.suqi8.coui.kmp.basic.TopAppBar
import io.github.suqi8.coui.kmp.basic.TopAppBarSearchState
import io.github.suqi8.coui.kmp.blur.TopAppBarGlow
import io.github.suqi8.coui.kmp.shader.isRuntimeShaderSupported
import io.github.suqi8.coui.kmp.theme.COUITheme

/**
 * 壳级顶栏（v0.2：coui 凝光模糊，无分界）。
 *
 * 模糊路径（coui 官方管线）：页内容经 rememberLayerBackdrop 记录 → 顶栏 glow 槽挂
 * [TopAppBarGlow]（采样记录层，滚动驱动 alpha，非空 glow 自动抑制 divider）——
 * 栏色透明，无实底分界。效果层关/设备不支持 runtime shader（API<33）= 原色实栏
 * （coui 原生回落，divider 恢复）。
 *
 * 宽窗=SmallTopAppBar 固定栏；窄窗=可折叠大标题栏；largeTitle=true 强制大标题形态
 * （分区表页搜索核心能力，宽窄统一）。
 */
@Composable
fun ShellTopBar(
    title: String,
    wide: Boolean,
    modifier: Modifier = Modifier,
    largeTitle: Boolean = false,
    scrollBehavior: ScrollBehavior? = null,
    searchState: TopAppBarSearchState? = null,
    bottomContent: @Composable () -> Unit = {},
    navigationIcon: @Composable () -> Unit = {},
    actions: @Composable (RowScope.() -> Unit) = {},
) {
    val backdrop = LocalPageBackdrop.current
    val blurOn = backdrop != null &&
        LocalEffectLayer.current == EffectLayer.CouiBlur &&
        isRuntimeShaderSupported()
    val barColor = if (blurOn) Color.Transparent else COUITheme.colorScheme.backgroundWithCard
    val glow: (@Composable BoxScope.() -> Unit)? = if (blurOn && backdrop != null) {
        {
            TopAppBarGlow(
                backdrop = backdrop,
                scrollOffsetPx = { scrollBehavior?.state?.glowScrollOffsetPx ?: 0f },
                isDark = COUITheme.colorScheme.isDark,
                baseColor = COUITheme.colorScheme.backgroundWithCard,
                enabled = true,
            )
        }
    } else null

    if (wide && !largeTitle) {
        SmallTopAppBar(
            title = title,
            modifier = modifier,
            color = barColor,
            glow = glow,
            navigationIcon = navigationIcon,
            actions = actions,
            bottomContent = bottomContent,
        )
    } else {
        TopAppBar(
            title = title,
            largeTitle = title,
            modifier = modifier,
            color = barColor,
            glow = glow,
            scrollBehavior = scrollBehavior,
            searchState = searchState,
            bottomContent = bottomContent,
            navigationIcon = navigationIcon,
            actions = actions,
        )
    }
}
