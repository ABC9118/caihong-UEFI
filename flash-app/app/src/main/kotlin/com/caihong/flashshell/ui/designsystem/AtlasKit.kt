package com.caihong.flashshell.ui.designsystem

import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.animateDpAsState
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.spring
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.consumeWindowInsets
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListScope
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.ChevronRight
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.HomeMath
import com.caihong.flashshell.data.PartRole
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.scaffold.GlasmioPageBody
import io.github.neoruaa.glasmio.scaffold.glasmioHorizontalContentPadding
import io.github.neoruaa.glasmio.scaffold.glasmioHorizontalEdgeToEdge
import io.github.neoruaa.glasmio.scaffold.rememberGlasmioFlingBehavior
import io.github.neoruaa.glasmio.scaffold.rememberGlasmioHeaderScrollEdgeState

enum class AppThemeMode { System, Light, Dark }

/** 壳级顶栏让位高度：页面视口延伸到顶栏下方，仅首个内容项从栏底开始。 */
val LocalShellTopContentPadding = staticCompositionLocalOf { 0.dp }

/**
 * Fixed product palette. Neutral surfaces still come from Glasmio; these colors are
 * reserved for platform identity, partition roles and semantic state.
 */
object AtlasColors {
    val Android = Color(0xFF2F9D91)
    val AndroidSmall = Color(0xFF5E9D84)
    val Super = Color(0xFF7476C8)
    val Userdata = Color(0xFF278E91)
    val Esp = Color(0xFF4C9ABC)
    val Windows = Color(0xFF2D67B2)
    val WindowsDeep = Color(0xFF0E2743)
    val WindowsPanelStart = Color(0xFF183C63)
    val WindowsPanelEnd = Color(0xFF0F2944)
    val WindowsInk = Color(0xFFF2F7FF)
    val WindowsBar = Color(0xFF8DB8F2)
    val Linux = Color(0xFF9C8B56)
    val Macos = Color(0xFFB47C91)
    val Other = Color(0xFF6F7B87)

    val StatusReadyStart = Color(0xFF284A63)
    val StatusReadyEnd = Color(0xFF1C384F)
    val StatusIdleStart = Color(0xFF46515E)
    val StatusIdleEnd = Color(0xFF343E49)
    val StatusInk = Color(0xFFF3F7FB)

    val Success = Color(0xFF45A47A)
    val Warning = Color(0xFFC18F4F)
    val Danger = Color(0xFFC86262)
    val Info = Color(0xFF4F91C2)

    val BootPanel = Color(0xFF30363E)
    val BootPanelEnd = Color(0xFF232930)
    val BootAccent = Color(0xFFB29A63)
    val LinuxPanel = Color(0xFF4C5244)
    val MacosPanel = Color(0xFF56444E)
    val FutureInk = Color(0xFFF5F3EF)
}

fun atlasRoleColor(role: PartRole?): Color = when (role) {
    PartRole.AndroidSmall -> AtlasColors.AndroidSmall
    PartRole.Super -> AtlasColors.Super
    PartRole.Userdata -> AtlasColors.Userdata
    PartRole.Esp -> AtlasColors.Esp
    PartRole.Windows -> AtlasColors.Windows
    PartRole.Linux -> AtlasColors.Linux
    PartRole.Macos -> AtlasColors.Macos
    null, PartRole.Other -> AtlasColors.Other
}

fun atlasGroupColor(group: HomeMath.PartitionTypeGroup): Color = when (group) {
    HomeMath.PartitionTypeGroup.Esp -> AtlasColors.Esp
    HomeMath.PartitionTypeGroup.Windows -> AtlasColors.Windows
    HomeMath.PartitionTypeGroup.Android -> AtlasColors.Android
    HomeMath.PartitionTypeGroup.Other -> AtlasColors.Other
}

@Composable
fun atlasRoleLabel(role: PartRole?): String = when (role) {
    PartRole.AndroidSmall -> stringResource(R.string.home_role_android_small)
    PartRole.Super -> "super"
    PartRole.Userdata -> "userdata"
    PartRole.Esp -> "ESP"
    PartRole.Windows -> "Windows"
    PartRole.Linux -> "Linux"
    PartRole.Macos -> "macOS"
    null, PartRole.Other -> stringResource(R.string.home_role_other)
}

@Composable
fun AtlasPage(
    title: String,
    subtitle: String? = null,
    actions: (@Composable RowScope.() -> Unit)? = null,
    content: LazyListScope.() -> Unit,
) {
    val listState = rememberLazyListState()
    val scrollEdge = rememberGlasmioHeaderScrollEdgeState(listState)
    val topContentPadding = LocalShellTopContentPadding.current
    GlasmioPageBody(
        contentPadding = PaddingValues(start = 24.dp, top = topContentPadding, end = 24.dp),
        scrollBarState = listState,
        topBarBlurProgress = { (scrollEdge.value * 0.42f).coerceIn(0f, 0.42f) },
        backgroundColor = Color.Transparent,
    ) { padding ->
        LazyColumn(
            state = listState,
            flingBehavior = rememberGlasmioFlingBehavior(),
            modifier = Modifier.fillMaxSize()
                .glasmioHorizontalEdgeToEdge()
                .consumeWindowInsets(padding),
            contentPadding = glasmioHorizontalContentPadding(padding),
        ) {
            item(key = "atlas-page-header") {
                AtlasPageHeader(
                    title = title,
                    subtitle = subtitle,
                    actions = actions,
                )
            }
            content()
            item(key = "atlas-page-tail") {
                Spacer(Modifier.height(28.dp))
            }
        }
    }
}

@Composable
fun AtlasPageHeader(
    title: String,
    subtitle: String? = null,
    modifier: Modifier = Modifier,
    actions: (@Composable RowScope.() -> Unit)? = null,
) {
    val colors = LocalGlassColors.current
    val wide = LocalConfiguration.current.screenWidthDp >= 720
    if (wide) {
        Row(
            modifier = modifier.fillMaxWidth().padding(top = 8.dp, bottom = 18.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            AtlasTitleBlock(title, subtitle, colors, Modifier.weight(1f))
            val headerActions = actions
            if (headerActions != null) {
                Spacer(Modifier.width(16.dp))
                headerActions.invoke(this)
            }
        }
    } else {
        Column(modifier.fillMaxWidth().padding(top = 8.dp, bottom = 16.dp)) {
            AtlasTitleBlock(title, subtitle, colors, Modifier.fillMaxWidth())
            val headerActions = actions
            if (headerActions != null) {
                Spacer(Modifier.height(12.dp))
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.End,
                ) {
                    headerActions.invoke(this)
                }
            }
        }
    }
}

@Composable
private fun AtlasTitleBlock(
    title: String,
    subtitle: String?,
    colors: io.github.neoruaa.glasmio.core.GlassColors,
    modifier: Modifier = Modifier,
) {
    Column(modifier) {
        Text(
            text = title,
            style = GlasmioTheme.typography.headlineLarge,
            color = colors.content,
            fontWeight = FontWeight.SemiBold,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
        if (subtitle != null) {
            Text(
                text = subtitle,
                style = GlasmioTheme.typography.bodyMedium,
                color = colors.secondaryContent,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
            )
        }
    }
}

@Composable
fun AtlasSectionLabel(
    text: String,
    modifier: Modifier = Modifier,
) {
    Text(
        text = text,
        style = GlasmioTheme.typography.labelLarge,
        color = LocalGlassColors.current.secondaryContent,
        fontWeight = FontWeight.SemiBold,
        modifier = modifier.padding(horizontal = 4.dp, vertical = 8.dp),
    )
}

@Composable
fun AtlasStatusPill(
    text: String,
    color: Color,
    modifier: Modifier = Modifier,
) {
    Row(
        modifier = modifier
            .clip(RoundedCornerShape(percent = 50))
            .background(color.copy(alpha = 0.14f))
            .padding(horizontal = 9.dp, vertical = 5.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.size(6.dp).clip(CircleShape).background(color))
        Spacer(Modifier.width(6.dp))
        Text(
            text = text,
            style = GlasmioTheme.typography.labelMedium,
            color = color,
            fontWeight = FontWeight.SemiBold,
            maxLines = 1,
        )
    }
}

@Composable
fun AtlasActionRow(
    title: String,
    summary: String,
    icon: ImageVector,
    tone: Color,
    status: String? = null,
    trailing: String? = null,
    showChevron: Boolean = false,
    showTopSeparator: Boolean = true,
    onClick: (() -> Unit)? = null,
) {
    val colors = LocalGlassColors.current
    val interactionSource = remember { MutableInteractionSource() }
    val pressed by interactionSource.collectIsPressedAsState()
    val pressScale by animateFloatAsState(
        targetValue = if (pressed) 0.975f else 1f,
        animationSpec = spring(dampingRatio = 0.78f, stiffness = 520f),
        label = "actionRowPressScale",
    )
    val pressBackground by animateColorAsState(
        targetValue = if (pressed) colors.content.copy(alpha = 0.065f) else Color.Transparent,
        label = "actionRowPressBackground",
    )
    Column(
        Modifier.fillMaxWidth()
            .graphicsLayer {
                scaleX = pressScale
                scaleY = pressScale
            }
            .clip(RoundedCornerShape(12.dp))
            .background(pressBackground)
            .then(
                if (onClick != null) {
                    Modifier.clickable(
                        interactionSource = interactionSource,
                        indication = null,
                        onClick = onClick,
                    )
                } else {
                    Modifier
                },
            )
            .padding(horizontal = 16.dp),
    ) {
        if (showTopSeparator) {
            Box(Modifier.fillMaxWidth().height(1.dp).background(colors.separator))
        }
        Row(
            modifier = Modifier.padding(vertical = 11.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Box(
                modifier = Modifier
                    .size(34.dp)
                    .clip(RoundedCornerShape(11.dp))
                    .background(tone.copy(alpha = 0.14f)),
                contentAlignment = Alignment.Center,
            ) {
                Icon(
                    imageVector = icon,
                    contentDescription = null,
                    tint = tone,
                    modifier = Modifier.size(18.dp),
                )
            }
            Spacer(Modifier.width(12.dp))
            Column(Modifier.weight(1f)) {
                Text(
                    text = title,
                    style = GlasmioTheme.typography.bodyLarge,
                    color = colors.content,
                    fontWeight = FontWeight.Medium,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                Text(
                    text = summary,
                    style = GlasmioTheme.typography.bodySmall,
                    color = colors.secondaryContent,
                    maxLines = 2,
                    overflow = TextOverflow.Ellipsis,
                )
            }
            if (status != null) {
                Spacer(Modifier.width(10.dp))
                AtlasStatusPill(status, tone)
            } else if (trailing != null) {
                Spacer(Modifier.width(10.dp))
                Text(
                    text = trailing,
                    style = GlasmioTheme.typography.bodySmall,
                    color = colors.secondaryContent,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }
            if (showChevron) {
                Spacer(Modifier.width(4.dp))
                Icon(
                    imageVector = Icons.Default.ChevronRight,
                    contentDescription = null,
                    tint = colors.secondaryContent,
                    modifier = Modifier.size(18.dp),
                )
            }
        }
    }
}

/**
 * 实体分段控件（用户 2026-12-28 定稿）：设置页主题模式与管理页 Android/Windows
 * 共用。中性灰轨道 + 实心选中块，不使用 blur/玻璃叠玻璃；指示块临界阻尼弹簧移动，
 * 选中块与文字在按下时立即缩放反馈。
 */
@Composable
fun AtlasSegmentedControl(
    items: List<String>,
    selected: Int,
    onSelected: (Int) -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
) {
    if (items.isEmpty()) return
    val colors = LocalGlassColors.current
    val isDark = colors.groupedBackground.luminance() < 0.5f
    val trackColor = if (isDark) Color(0xFF2C2C2E) else Color(0xFFE8E8ED)
    val selectedSurface = if (isDark) Color(0xFF48484A) else Color.White
    val edgeColor = if (isDark) {
        Color.White.copy(alpha = 0.10f)
    } else {
        Color.Black.copy(alpha = 0.07f)
    }
    val blockShape = RoundedCornerShape(13.dp)
    val clampedSelected = selected.coerceIn(0, items.lastIndex)

    BoxWithConstraints(
        modifier
            .height(44.dp)
            .clip(RoundedCornerShape(16.dp))
            .background(trackColor)
            .selectableGroup(),
        contentAlignment = Alignment.CenterStart,
    ) {
        val inset = 3.dp
        val innerWidth = (maxWidth - inset * 2).coerceAtLeast(0.dp)
        val itemWidth = innerWidth / items.size.toFloat()
        val indicatorOffset by animateDpAsState(
            targetValue = itemWidth * clampedSelected.toFloat(),
            animationSpec = spring(dampingRatio = 1f, stiffness = 520f),
            label = "atlasSegmentIndicator",
        )
        if (innerWidth > 0.dp) {
            Box(
                Modifier
                    .padding(start = inset)
                    .offset(x = indicatorOffset)
                    .width(itemWidth)
                    .height(38.dp)
                    .shadow(1.dp, blockShape, clip = false)
                    .clip(blockShape)
                    .background(selectedSurface)
                    .border(1.dp, edgeColor, blockShape),
            )
        }
        Row(
            modifier = Modifier.fillMaxSize().padding(inset),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            items.forEachIndexed { index, label ->
                val isSelected = index == clampedSelected
                val interaction = remember(index) { MutableInteractionSource() }
                val pressed by interaction.collectIsPressedAsState()
                val scale by animateFloatAsState(
                    targetValue = if (pressed) 0.97f else 1f,
                    animationSpec = spring(dampingRatio = 0.9f, stiffness = 620f),
                    label = "atlasSegmentPress",
                )
                Box(
                    modifier = Modifier
                        .weight(1f)
                        .fillMaxSize()
                        .graphicsLayer {
                            scaleX = scale
                            scaleY = scale
                        }
                        .clip(blockShape)
                        .background(
                            if (pressed && !isSelected) {
                                colors.content.copy(alpha = 0.06f)
                            } else {
                                Color.Transparent
                            },
                        )
                        .selectable(
                            selected = isSelected,
                            enabled = enabled,
                            interactionSource = interaction,
                            indication = null,
                            role = Role.Tab,
                            onClick = { onSelected(index) },
                        )
                        .padding(horizontal = 6.dp),
                    contentAlignment = Alignment.Center,
                ) {
                    Text(
                        text = label,
                        style = GlasmioTheme.typography.labelLarge,
                        color = if (isSelected) colors.content else colors.secondaryContent,
                        fontWeight = if (isSelected) FontWeight.SemiBold else FontWeight.Medium,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
            }
        }
    }
}
