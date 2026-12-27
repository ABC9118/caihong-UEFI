package com.caihong.flashshell.ui.designsystem

import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import io.github.suqi8.coui.kmp.blur.LayerBackdrop
import io.github.suqi8.coui.kmp.blur.MaterialBlendMode
import io.github.suqi8.coui.kmp.blur.MaterialBlurStyle
import io.github.suqi8.coui.kmp.blur.ViewBlurStyle
import io.github.suqi8.coui.kmp.blur.couiMaterialBlur
import io.github.suqi8.coui.kmp.blur.couiViewBlur
import io.github.suqi8.coui.kmp.effect.LocalCOUIMaterialEffectEnabled
import io.github.suqi8.coui.kmp.effect.LocalMaterialBackdrop
import io.github.suqi8.coui.kmp.effect.LocalPanelMaterialBlur
import io.github.suqi8.coui.kmp.effect.LocalPopupMaterialBlur
import io.github.suqi8.coui.kmp.effect.MaterialBackdropProvider
import io.github.suqi8.coui.kmp.effect.MaterialBlurBlendMode
import io.github.suqi8.coui.kmp.effect.MaterialBlurProvider
import io.github.suqi8.coui.kmp.effect.MaterialBlurSpec

/**
 * coui 材质模糊提供者（coui 官方管线口径，coui llms-full「Rules for writing COUI screens」）：
 * rememberLayerBackdrop + Modifier.layerBackdrop 记录页内容 → 三大消费点：
 * ① [LocalMaterialBackdrop]（按钮/底栏/顶栏按钮：Modifier.couiViewBlur 视图级模糊）
 * ② [LocalPopupMaterialBlur]（菜单）③ [LocalPanelMaterialBlur]（Overlay 对话框/底 sheet）——
 * ②③共用同一 [MaterialBlurProvider]（窗口背景模糊口径）。
 *
 * 提供者构造纪律（Button 文档实证）：提供者采样页记录，其消费者（按钮/底栏）必须在
 * 记录层外——顶栏 glow 与悬浮底栏满足；页内按钮自采样被 LayerBackdrop 守卫跳过，
 * 回落不透明填充（coui 原生语义），不崩不编造。
 */
@Composable
fun rememberMaterialBackdropProvider(backdrop: LayerBackdrop): MaterialBackdropProvider =
    remember(backdrop) {
        MaterialBackdropProvider { spec, shape ->
            Modifier.couiViewBlur(
                backdrop,
                ViewBlurStyle(spec.blurRadiusPx, spec.layer1, spec.mode1, spec.layer2, spec.mode2),
                shape,
            )
        }
    }

@Composable
fun rememberMaterialBlurProvider(backdrop: LayerBackdrop): MaterialBlurProvider =
    remember(backdrop) {
        MaterialBlurProvider { spec, shape ->
            Modifier.couiMaterialBlur(backdrop, spec.toBlurStyle(), shape)
        }
    }

/** coui-ui 材质模糊规格 → coui-blur 材质模糊样式（字段一一对应，混合模式同名映射）。 */
private fun MaterialBlurSpec.toBlurStyle(): MaterialBlurStyle = MaterialBlurStyle(
    blurRadiusPx = blurRadiusPx,
    mixColor = mixColor,
    blendColor = blendColor,
    blendMode = when (blendMode) {
        MaterialBlurBlendMode.Overlay -> MaterialBlendMode.Overlay
        MaterialBlurBlendMode.ColorDodge -> MaterialBlendMode.ColorDodge
        MaterialBlurBlendMode.GlowOverlay -> MaterialBlendMode.GlowOverlay
        MaterialBlurBlendMode.GlowColorDodge -> MaterialBlendMode.GlowColorDodge
    },
)

/**
 * 效果层注入点（ShellApp 调用）：页记录创建后，把三大提供者 + 全局材质开关注入组合。
 * enabled=false（效果层关/设备不支持）= 提供者全部 null + 材料效果关——coui 组件内置
 * 不透明回落语义（其源码：provider 缺失即保持不透明填充），零崩溃面。
 */
@Composable
fun ProvideEffectLayer(
    backdrop: LayerBackdrop,
    enabled: Boolean,
    content: @Composable () -> Unit,
) {
    val material = rememberMaterialBackdropProvider(backdrop)
    val panel = rememberMaterialBlurProvider(backdrop)
    CompositionLocalProvider(
        LocalMaterialBackdrop provides (if (enabled) material else null),
        LocalPopupMaterialBlur provides (if (enabled) panel else null),
        LocalPanelMaterialBlur provides (if (enabled) panel else null),
        LocalCOUIMaterialEffectEnabled provides enabled,
    ) {
        content()
    }
}
