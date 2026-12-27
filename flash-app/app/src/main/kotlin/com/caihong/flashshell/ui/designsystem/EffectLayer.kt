package com.caihong.flashshell.ui.designsystem

import androidx.compose.runtime.Composable
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Modifier
import io.github.suqi8.coui.kmp.blur.LayerBackdrop
import io.github.suqi8.coui.kmp.blur.layerBackdrop
import io.github.suqi8.coui.kmp.shader.isRuntimeShaderSupported

/**
 * 效果层（v0.2 设计基座；液态玻璃兼容接缝）。
 *
 * 口径（GUI-LIBS-SURVEY 2026-12-26 裁定 + 用户 2026-12-27「顶栏用 coui 的模糊」）：
 * · 全 App 表面（顶栏/底栏/弹窗）走 coui 材质模糊管线（coui-blur 2.3.0）；
 * · CouiBlur = AGSL RuntimeShader 路径（API 33+）；31–32 由库内 RenderEffectCompat 降级；
 *   29–30 与无 shader 设备 = coui 原生不透明回落（组件源码内置语义，零崩溃面）；
 * · None = 全不透明（省电档/手动回落，设置页可切）；
 * · minSdk 29 口径不变：coui-blur aar minSdk 33 经 manifest tools:overrideLibrary 放行，
 *   运行时全部路径以 [isRuntimeShaderSupported] 门控（API<33 设备模糊路径类不触发）。
 *
 * 液态玻璃升级路径（kyant0 backdrop / Glasmio 参照，v0.2 不引依赖）：
 * 表面背景经本层接缝替换实现即可，五屏组件不动。
 */
enum class EffectLayer { CouiBlur, None }

/** 当前页效果层（ShellApp 提供，ShellSettings.effectLayer 驱动）。 */
val LocalEffectLayer = staticCompositionLocalOf { EffectLayer.CouiBlur }

/**
 * 页记录（ShellApp 经 rememberLayerBackdrop 创建；各屏幕内容根 Box 挂 [pageRecorder]）。
 * 顶栏凝光 glow / 材质提供者采样它；topBar 与悬浮底栏在记录层外（自采样守卫要求）。
 */
val LocalPageBackdrop = staticCompositionLocalOf<LayerBackdrop?> { null }

/** 效果层是否实际生效：开关开 + 设备支持 runtime shader（API 33+/Skia 目标）。 */
@Composable
fun effectLayerActive(): Boolean =
    LocalEffectLayer.current == EffectLayer.CouiBlur && isRuntimeShaderSupported()

/**
 * 页内容记录器：每个屏幕的内容根 Box 挂此修饰符（顶栏在记录层外）。
 * 效果层关/设备不支持 = 原样透传（零录制开销）。
 */
@Composable
fun Modifier.pageRecorder(): Modifier {
    val backdrop = LocalPageBackdrop.current
    return if (backdrop != null && effectLayerActive()) {
        this then layerBackdrop(backdrop)
    } else {
        this
    }
}
