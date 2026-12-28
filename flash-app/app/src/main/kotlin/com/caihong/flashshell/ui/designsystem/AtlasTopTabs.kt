package com.caihong.flashshell.ui.designsystem

import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.spring
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Menu
import androidx.compose.runtime.Composable
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.clipRect
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.rememberGraphicsLayer
import androidx.compose.ui.layout.boundsInWindow
import androidx.compose.ui.layout.layout
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.toIntSize
import io.github.neoruaa.glasmio.core.LocalGlassAppearance
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.icons.SfIcon
import io.github.neoruaa.glasmio.ui.GlasmioCard
import io.github.neoruaa.glasmio.ui.GlasmioTabItem
import io.github.neoruaa.glasmio.ui.LocalGlasmioTabBarPresentation

/**
 * Product top bar with the same adaptive-host capture protocol as GlasmioTabBar,
 * but without upstream's forced trailing search destination.
 */
@Composable
fun <T> AtlasTopTabs(
    items: List<GlasmioTabItem<T>>,
    selectedKey: T,
    onSelected: (T) -> Unit,
    onSidebarToggle: () -> Unit,
    sidebarToggleLabel: String,
    modifier: Modifier = Modifier,
) {
    val colors = LocalGlassColors.current
    val appearance = LocalGlassAppearance.current
    val presentation = LocalGlasmioTabBarPresentation.current
    val previewLayer = rememberGraphicsLayer()
    SideEffect { presentation.onMaterialEndpoint(colors, appearance) }

    BoxWithConstraints(
        modifier
            .height(44.dp)
            .graphicsLayer {
                alpha = if (presentation.capturesPreview) 1f else presentation.contentAlpha().coerceIn(0f, 1f)
            }
            .drawWithContent {
                if (presentation.capturesPreview) {
                    clipRect(0f, 0f, 0f, 0f) { this@drawWithContent.drawContent() }
                    presentation.onPreviewLayer(previewLayer, size.toIntSize())
                } else if (presentation.drawsContentInPlace) {
                    drawContent()
                }
            }
            .then(
                if (presentation.interactive) {
                    Modifier.selectableGroup()
                } else {
                    Modifier.clearAndSetSemantics { }
                },
            )
            .layout { measurable, constraints ->
                val child = measurable.measure(constraints)
                layout(child.width, child.height) {
                    child.placeWithLayer(0, 0, previewLayer)
                }
            }
            .onGloballyPositioned { presentation.onSurfaceBounds(it.boundsInWindow()) },
    ) {
        val showLabels = maxWidth >= 560.dp
        val surfaceAlpha = if (presentation.capturesPreview) {
            1f
        } else {
            presentation.contentAlpha().coerceIn(0f, 1f) *
                if (presentation.backgroundVisible()) 1f else 0f
        }
        GlasmioCard(
            modifier = Modifier.fillMaxSize().graphicsLayer { alpha = surfaceAlpha },
        ) {
            Row(
                modifier = Modifier.fillMaxSize().padding(4.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                val sidebarInteraction = remember { MutableInteractionSource() }
                val sidebarPressed by sidebarInteraction.collectIsPressedAsState()
                val sidebarScale by animateFloatAsState(
                    targetValue = if (sidebarPressed) 0.92f else 1f,
                    animationSpec = spring(dampingRatio = 0.76f, stiffness = 520f),
                    label = "topSidebarPress",
                )
                androidx.compose.foundation.layout.Box(
                    modifier = Modifier
                        .width(44.dp)
                        .fillMaxHeight()
                        .graphicsLayer {
                            scaleX = sidebarScale
                            scaleY = sidebarScale
                        }
                        .clip(RoundedCornerShape(percent = 50))
                        .clickable(
                            interactionSource = sidebarInteraction,
                            indication = null,
                            role = Role.Button,
                            onClick = onSidebarToggle,
                        )
                        .semantics { contentDescription = sidebarToggleLabel },
                    contentAlignment = Alignment.Center,
                ) {
                    Icon(
                        imageVector = Icons.Default.Menu,
                        contentDescription = null,
                        tint = colors.content,
                        modifier = Modifier.size(19.dp),
                    )
                }

                items.forEach { item ->
                    val selected = item.key == selectedKey
                    val interactionSource = remember(item.key) { MutableInteractionSource() }
                    val pressed by interactionSource.collectIsPressedAsState()
                    val itemScale by animateFloatAsState(
                        targetValue = if (pressed) 0.94f else 1f,
                        animationSpec = spring(dampingRatio = 0.76f, stiffness = 540f),
                        label = "topTabPress",
                    )
                    val itemBackground by animateColorAsState(
                        targetValue = when {
                            selected -> colors.accent.copy(alpha = 0.15f)
                            pressed -> colors.content.copy(alpha = 0.08f)
                            else -> Color.Transparent
                        },
                        label = "topTabBackground",
                    )
                    val tint = if (selected) colors.accent else colors.content

                    Row(
                        modifier = Modifier
                            .weight(1f)
                            .fillMaxHeight()
                            .graphicsLayer {
                                scaleX = itemScale
                                scaleY = itemScale
                            }
                            .clip(RoundedCornerShape(percent = 50))
                            .background(itemBackground)
                            .then(
                                if (presentation.interactive) {
                                    Modifier.selectable(
                                        selected = selected,
                                        interactionSource = interactionSource,
                                        indication = null,
                                        role = Role.Tab,
                                        onClick = { onSelected(item.key) },
                                    )
                                } else {
                                    Modifier
                                },
                            )
                            .padding(horizontal = if (showLabels) 8.dp else 2.dp),
                        horizontalArrangement = androidx.compose.foundation.layout.Arrangement.Center,
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        SfIcon(
                            symbol = item.symbol,
                            contentDescription = if (showLabels) null else item.contentDescription,
                            size = if (showLabels) 14.dp else 17.dp,
                            tint = tint,
                        )
                        if (showLabels) {
                            Spacer(Modifier.width(5.dp))
                            Text(
                                text = item.label,
                                color = tint,
                                style = GlasmioTheme.typography.labelLarge,
                                fontWeight = if (selected) FontWeight.SemiBold else FontWeight.Medium,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                        }
                    }
                }
            }
        }
    }
}
