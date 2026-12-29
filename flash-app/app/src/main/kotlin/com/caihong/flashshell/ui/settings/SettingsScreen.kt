package com.caihong.flashshell.ui.settings

import androidx.compose.animation.animateColorAsState
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.spring
import androidx.compose.foundation.background
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Code
import androidx.compose.material.icons.filled.Description
import androidx.compose.material.icons.filled.Info
import androidx.compose.material.icons.filled.Person
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Storage
import androidx.compose.material.icons.filled.SystemUpdate
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.engine.MirrorProbe
import com.caihong.flashshell.ui.designsystem.AppThemeMode
import com.caihong.flashshell.ui.designsystem.AtlasActionRow
import com.caihong.flashshell.ui.designsystem.AtlasColors
import com.caihong.flashshell.ui.designsystem.AtlasPage
import com.caihong.flashshell.ui.designsystem.AtlasSectionLabel
import com.caihong.flashshell.ui.designsystem.AtlasSegmentedControl
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.preference.GlasmioPreferenceEntry
import io.github.neoruaa.glasmio.preference.GlasmioSwitchPreference
import io.github.neoruaa.glasmio.ui.GlasmioGroupedList
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

@Composable
fun SettingsScreen(
    themeMode: AppThemeMode,
    onThemeModeChange: (AppThemeMode) -> Unit,
    keepScreenOn: Boolean,
    onKeepScreenOnChange: (Boolean) -> Unit,
) {
    var mirrorSummary by remember { mutableStateOf<String?>(null) }
    val coroutineScope = rememberCoroutineScope()
    val mirrorIdle = stringResource(R.string.probe_mirror_idle)
    val mirrorOkFmt = stringResource(R.string.probe_mirror_ok)
    val mirrorFailFmt = stringResource(R.string.probe_mirror_fail)
    val mirrorHttpsOnly = stringResource(R.string.probe_mirror_https_only)

    fun mirrorTest() {
        coroutineScope.launch {
            val result = withContext(Dispatchers.IO) {
                MirrorProbe.test("https://github.com")
            }
            mirrorSummary = when (result) {
                is MirrorProbe.Result.Ok -> mirrorOkFmt.format(result.millis, result.code)
                is MirrorProbe.Result.Fail -> mirrorFailFmt.format(result.message)
                MirrorProbe.Result.InvalidUrl -> mirrorHttpsOnly
            }
        }
    }

    AtlasPage(
        title = stringResource(R.string.settings_title),
        subtitle = stringResource(R.string.settings_subtitle),
    ) {
        item(key = "settings-groups") {
            BoxWithConstraints(Modifier.fillMaxWidth()) {
                val wide = maxWidth >= 700.dp
                if (wide) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        horizontalArrangement = Arrangement.spacedBy(18.dp),
                    ) {
                        Column(Modifier.weight(1f)) {
                            DownloadGroup(
                                mirrorSummary = mirrorSummary ?: mirrorIdle,
                                onMirrorTest = ::mirrorTest,
                            )
                            Spacer(Modifier.height(18.dp))
                            InterfaceGroup(
                                themeMode = themeMode,
                                onThemeModeChange = onThemeModeChange,
                                keepScreenOn = keepScreenOn,
                                onKeepScreenOnChange = onKeepScreenOnChange,
                            )
                        }
                        Column(Modifier.weight(1f)) {
                            AboutGroup()
                        }
                    }
                } else {
                    Column(verticalArrangement = Arrangement.spacedBy(18.dp)) {
                        DownloadGroup(
                            mirrorSummary = mirrorSummary ?: mirrorIdle,
                            onMirrorTest = ::mirrorTest,
                        )
                        InterfaceGroup(
                            themeMode = themeMode,
                            onThemeModeChange = onThemeModeChange,
                            keepScreenOn = keepScreenOn,
                            onKeepScreenOnChange = onKeepScreenOnChange,
                        )
                        AboutGroup()
                    }
                }
            }
        }
    }
}

@Composable
private fun DownloadGroup(
    mirrorSummary: String,
    onMirrorTest: () -> Unit,
) {
    Column(Modifier.fillMaxWidth()) {
        AtlasSectionLabel(stringResource(R.string.group_download))
        GlasmioGroupedList {
            GlasmioPreferenceEntry(
                title = { Text(stringResource(R.string.pref_mirror_mode)) },
                description = stringResource(R.string.mirror_default),
                showTopSeparator = false,
            )
            GlasmioPreferenceEntry(
                title = { Text(stringResource(R.string.pref_mirrors)) },
                description = stringResource(R.string.mirror_direct),
            )
            AtlasActionRow(
                title = stringResource(R.string.pref_mirror_test_title),
                summary = mirrorSummary,
                icon = Icons.Default.Storage,
                tone = AtlasColors.Android,
                status = stringResource(R.string.pref_mirror_test_action),
                showTopSeparator = true,
                onClick = onMirrorTest,
            )
        }
    }
}

@Composable
private fun InterfaceGroup(
    themeMode: AppThemeMode,
    onThemeModeChange: (AppThemeMode) -> Unit,
    keepScreenOn: Boolean,
    onKeepScreenOnChange: (Boolean) -> Unit,
) {
    val themeItems = listOf(
        stringResource(R.string.theme_system),
        stringResource(R.string.theme_light),
        stringResource(R.string.theme_dark),
    )
    Column(Modifier.fillMaxWidth()) {
        AtlasSectionLabel(stringResource(R.string.group_interface))
        GlasmioGroupedList {
            ThemeModeRow(
                title = stringResource(R.string.pref_theme_mode),
                items = themeItems,
                selected = themeMode.ordinal,
                onSelected = { onThemeModeChange(AppThemeMode.entries[it]) },
                showTopSeparator = false,
            )
            GlasmioSwitchPreference(
                title = { Text(stringResource(R.string.pref_screen_on)) },
                description = stringResource(R.string.pref_screen_on_summary),
                checked = keepScreenOn,
                onCheckedChange = onKeepScreenOnChange,
            )
        }
    }
}

@Composable
private fun ThemeModeRow(
    title: String,
    items: List<String>,
    selected: Int,
    onSelected: (Int) -> Unit,
    showTopSeparator: Boolean = true,
) {
    val colors = LocalGlassColors.current
    Column(Modifier.fillMaxWidth().padding(horizontal = 16.dp)) {
        if (showTopSeparator) {
            Box(Modifier.fillMaxWidth().height(1.dp).background(colors.separator))
        }
        Column(Modifier.padding(vertical = 12.dp)) {
            Text(
                text = title,
                style = GlasmioTheme.typography.bodyLarge,
                color = colors.content,
            )
            Spacer(Modifier.height(10.dp))
            AtlasSegmentedControl(
                items = items,
                selected = selected,
                onSelected = onSelected,
                modifier = Modifier.fillMaxWidth(),
            )
        }
    }
}

@Composable
private fun AboutGroup() {
    val uriHandler = LocalUriHandler.current
    var showLicense by remember { mutableStateOf(false) }
    Column(Modifier.fillMaxWidth()) {
        AtlasSectionLabel(stringResource(R.string.group_about))
        GlasmioGroupedList {
            AtlasActionRow(
                title = stringResource(R.string.about_repository),
                summary = stringResource(R.string.about_repository_summary),
                icon = Icons.Default.Code,
                tone = AtlasColors.Windows,
                showChevron = true,
                showTopSeparator = false,
                onClick = { uriHandler.openUri("https://github.com/ABC9118/caihong-UEFI") },
            )
            AtlasActionRow(
                title = stringResource(R.string.about_author),
                summary = stringResource(R.string.about_author_name),
                icon = Icons.Default.Person,
                tone = AtlasColors.Other,
                trailing = stringResource(R.string.about_author_name),
                onClick = null,
            )
            AtlasActionRow(
                title = stringResource(R.string.about_version),
                summary = stringResource(R.string.about_version_summary),
                icon = Icons.Default.Info,
                tone = AtlasColors.Super,
                trailing = stringResource(R.string.version_text),
                onClick = null,
            )
            AtlasActionRow(
                title = stringResource(R.string.about_check_update),
                summary = stringResource(R.string.about_check_update_summary),
                icon = Icons.Default.SystemUpdate,
                tone = AtlasColors.Android,
                showChevron = true,
                onClick = {
                    uriHandler.openUri("https://github.com/ABC9118/caihong-UEFI/releases")
                },
            )
            AtlasActionRow(
                title = stringResource(R.string.about_license),
                summary = stringResource(R.string.about_license_summary),
                icon = Icons.Default.Description,
                tone = AtlasColors.Other,
                showChevron = true,
                onClick = { showLicense = true },
            )
        }
    }
    if (showLicense) {
        AlertDialog(
            onDismissRequest = { showLicense = false },
            title = { Text(stringResource(R.string.about_license)) },
            text = { Text(stringResource(R.string.license_text)) },
            confirmButton = {
                TextButton(onClick = { showLicense = false }) {
                    Text(stringResource(R.string.done))
                }
            },
        )
    }
}
