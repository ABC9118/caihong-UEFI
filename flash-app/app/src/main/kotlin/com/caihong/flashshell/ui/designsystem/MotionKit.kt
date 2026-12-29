package com.caihong.flashshell.ui.designsystem

import android.provider.Settings
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.AnimatedVisibilityScope
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.slideInVertically
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext

/**
 * 动效基座（skill motion 口径：全 App 仅 5 个编排时刻，此为①首屏入场级联）。
 * 60ms 级联淡入 + 三分之一微滑；其余全部静态。
 * 系统「减弱动效」（ANIMATOR_DURATION_SCALE=0）时级联退化为纯淡入。
 */
@Composable
fun StaggerItem(index: Int, modifier: Modifier = Modifier, content: @Composable AnimatedVisibilityScope.() -> Unit) {
    val reducedMotion = rememberReducedMotion()
    val delayMillis = index.coerceAtLeast(0) * 60
    AnimatedVisibility(
        visible = true,
        enter = if (reducedMotion) {
            fadeIn(animationSpec = tween(160, delayMillis = delayMillis))
        } else {
            fadeIn(animationSpec = tween(220, delayMillis = delayMillis)) +
                slideInVertically(animationSpec = tween(220, delayMillis = delayMillis)) { it / 3 }
        },
        modifier = modifier,
        content = content,
    )
}

/** 系统「减弱动效」读数：动画时长缩放为 0 即用户要求削弱动效（读取失败按关闭处理）。 */
@Composable
fun rememberReducedMotion(): Boolean {
    val context = LocalContext.current
    return remember(context) {
        runCatching {
            Settings.Global.getFloat(
                context.contentResolver,
                Settings.Global.ANIMATOR_DURATION_SCALE,
                1f,
            )
        }.getOrDefault(1f) == 0f
    }
}
