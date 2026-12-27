package com.caihong.flashshell.ui.designsystem

import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.AnimatedVisibilityScope
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.slideInVertically
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier

/**
 * 动效基座（skill motion 口径：全 App 仅 5 个编排时刻，此为①首屏入场级联）。
 * 60ms 级联淡入 + 三分之一微滑；其余全部静态。
 * 尊重系统「减弱动效」由框架层处理。
 */
@Composable
fun StaggerItem(index: Int, modifier: Modifier = Modifier, content: @Composable AnimatedVisibilityScope.() -> Unit) {
    val delayMillis = index.coerceAtLeast(0) * 60
    AnimatedVisibility(
        visible = true,
        enter = fadeIn(animationSpec = tween(220, delayMillis = delayMillis)) +
            slideInVertically(animationSpec = tween(220, delayMillis = delayMillis)) { it / 3 },
        modifier = modifier,
        content = content,
    )
}
