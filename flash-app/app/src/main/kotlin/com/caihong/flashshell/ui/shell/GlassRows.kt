package com.caihong.flashshell.ui.shell

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.interaction.MutableInteractionSource
import androidx.compose.runtime.interaction.collectIsPressedAsState
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.GlassColors
import io.github.neoruaa.glasmio.core.LocalGlassColors

/**
 * 自绘玻璃分组行（BC 框架批：五屏复用基建）。
 *
 * 路线裁定（真机驱动）：GlasmioListRow 0.1.7 行 clickable semantics 正常导出但 onClick
 * 通路无响应（轮 47-48 二分诊断；上游行点击黑盒）——自绘 Box.clickable 路线同 ShellSidebar
 * 已验证范式；形态对齐 iOS grouped list 行（leading 槽+双文本列+等宽 detail+20dp inset
 * 顶分隔线），按压变暗反馈（iOS 高亮范式），组背景由 GlasmioGroupedList 容器承载。
 */
@Composable
fun GlassListRow(
    title: String,
    subtitle: String? = null,
    detail: String? = null,
    leading: (@Composable () -> Unit)? = null,
    trailing: (@Composable () -> Unit)? = null,
    showTopSeparator: Boolean = true,
    enabled: Boolean = true,
    selected: Boolean = false,
    onClick: (() -> Unit)? = null,
) {
    val colors = LocalGlassColors.current
    val interactionSource = remember { MutableInteractionSource() }
    val pressed by interactionSource.collectIsPressedAsState()
    Column(
        Modifier.fillMaxWidth()
            .then(if (selected) Modifier.background(colors.accent.copy(alpha = 0.10f)) else Modifier)
            .then(
                if (onClick != null) {
                    Modifier.clickable(
                        interactionSource = interactionSource,
                        indication = null,
                        enabled = enabled,
                        onClick = onClick,
                    )
                } else {
                    Modifier
                },
            )
            .alpha(if (!enabled) 0.45f else if (pressed) 0.6f else 1f)
            .padding(horizontal = 20.dp),
    ) {
        if (showTopSeparator) {
            Box(Modifier.fillMaxWidth().height(1.dp).background(colors.separator))
        }
        Row(
            Modifier.padding(vertical = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            leading?.let {
                it()
                Spacer(Modifier.width(12.dp))
            }
            Column(Modifier.weight(1f)) {
                Text(
                    text = title,
                    style = GlasmioTheme.typography.bodyLarge,
                    color = colors.content,
                )
                subtitle?.let { sub ->
                    Text(
                        text = sub,
                        style = GlasmioTheme.typography.bodySmall,
                        color = colors.secondaryContent,
                    )
                }
            }
            detail?.let { d ->
                Text(
                    text = d,
                    style = GlasmioTheme.typography.bodyLarge.copy(fontFamily = FontFamily.Monospace),
                    color = colors.secondaryContent,
                    textAlign = TextAlign.End,
                )
            }
            trailing?.let { t ->
                Spacer(Modifier.width(8.dp))
                t()
            }
        }
    }
}

/** 类型色块（行 leading 槽；分区类型色板同首页 donut 源）。 */
@Composable
fun GlassTypeSwatch(color: Color, size: Dp = 10.dp) {
    Box(Modifier.size(size).clipToCapsule().background(color))
}

/** 读数行（标题+等宽值；首页/分区/详情/向导预算同口径复用）。 */
@Composable
fun GlassReadoutRow(
    title: String,
    value: String,
    colors: GlassColors = LocalGlassColors.current,
) {
    Row(
        Modifier.fillMaxWidth().padding(vertical = 5.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(title, style = GlasmioTheme.typography.bodyLarge, color = colors.secondaryContent)
        Spacer(Modifier.weight(1f))
        Text(
            text = value,
            style = GlasmioTheme.typography.bodyLarge,
            color = colors.content,
            fontFamily = FontFamily.Monospace,
            textAlign = TextAlign.End,
        )
    }
}

/** 连续圆角小色块剪形（3dp）。 */
private fun Modifier.clipToCapsule(): Modifier =
    this.then(Modifier.clip(RoundedCornerShape(3.dp)))
