package com.caihong.flashshell.ui.settings

import android.content.Context
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.Code
import androidx.compose.material.icons.filled.Description
import androidx.compose.material.icons.filled.Info
import androidx.compose.material.icons.filled.Language
import androidx.compose.material.icons.filled.List
import androidx.compose.material.icons.filled.Person
import androidx.compose.material.icons.filled.Refresh
import androidx.compose.material.icons.filled.Storage
import androidx.compose.material.icons.filled.SystemUpdate
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Icon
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
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import com.caihong.flashshell.data.MirrorSites
import com.caihong.flashshell.engine.MirrorProbe
import com.caihong.flashshell.ui.designsystem.AtlasActionRow
import com.caihong.flashshell.ui.designsystem.AtlasColors
import com.caihong.flashshell.ui.designsystem.AtlasPage
import com.caihong.flashshell.ui.designsystem.AtlasSectionLabel
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.preference.GlasmioSwitchPreference
import io.github.neoruaa.glasmio.ui.GlasmioAlertDialog
import io.github.neoruaa.glasmio.ui.GlasmioAlertButtonSpec
import io.github.neoruaa.glasmio.ui.GlasmioGroupedList
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

@Composable
fun SettingsScreen(
    darkTheme: Boolean,
    onDarkThemeChange: (Boolean) -> Unit,
    keepScreenOn: Boolean,
    onKeepScreenOnChange: (Boolean) -> Unit,
) {
    val context = LocalContext.current
    val prefs = remember(context) {
        context.getSharedPreferences("caihong_ui", Context.MODE_PRIVATE)
    }
    // 镜像站选择（批 7）：持久化在壳 SharedPreferences（与主题/常亮同库）。
    var mirrorSiteId by remember { mutableStateOf(prefs.getString("mirror_site", null)) }
    var mirrorPickerOpen by remember { mutableStateOf(false) }
    val mirrorSite = MirrorSites.byId(mirrorSiteId)
    var mirrorSummary by remember { mutableStateOf<String?>(null) }
    val coroutineScope = rememberCoroutineScope()
    val mirrorIdle = stringResource(R.string.probe_mirror_idle)
    val mirrorOkFmt = stringResource(R.string.probe_mirror_ok)
    val mirrorFailFmt = stringResource(R.string.probe_mirror_fail)
    val mirrorHttpsOnly = stringResource(R.string.probe_mirror_https_only)

    fun mirrorTest() {
        coroutineScope.launch {
            val result = withContext(Dispatchers.IO) {
                MirrorProbe.test(mirrorSite.baseUrl)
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
                                mirrorSiteLabel = stringResource(
                                    MirrorSites.labelResId(mirrorSite),
                                ),
                                onChangeMirror = { mirrorPickerOpen = true },
                            )
                            Spacer(Modifier.height(18.dp))
                            InterfaceGroup(
                                darkTheme = darkTheme,
                                onDarkThemeChange = onDarkThemeChange,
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
                            mirrorSiteLabel = stringResource(
                                MirrorSites.labelResId(mirrorSite),
                            ),
                            onChangeMirror = { mirrorPickerOpen = true },
                        )
                        InterfaceGroup(
                            darkTheme = darkTheme,
                            onDarkThemeChange = onDarkThemeChange,
                            keepScreenOn = keepScreenOn,
                            onKeepScreenOnChange = onKeepScreenOnChange,
                        )
                        AboutGroup()
                    }
                }
            }
        }
    }
    if (mirrorPickerOpen) {
        MirrorSiteDialog(
            selectedId = mirrorSiteId,
            onPick = { id ->
                mirrorSiteId = id
                prefs.edit().putString("mirror_site", id).apply()
                mirrorPickerOpen = false
            },
            onDismiss = { mirrorPickerOpen = false },
        )
    }
}

@Composable
private fun DownloadGroup(
    mirrorSummary: String,
    onMirrorTest: () -> Unit,
    mirrorSiteLabel: String,
    onChangeMirror: () -> Unit,
) {
    Column(Modifier.fillMaxWidth()) {
        AtlasSectionLabel(stringResource(R.string.group_download))
        GlasmioGroupedList {
            // 批 5 对齐：前两行与延迟行统一为带图标的 AtlasActionRow，三行文字
            // 起始位置一致；镜像站行批 7 起可点（选择对话框）。
            AtlasActionRow(
                title = stringResource(R.string.pref_mirror_mode),
                summary = stringResource(R.string.mirror_default),
                icon = Icons.Default.Language,
                tone = AtlasColors.Info,
                showTopSeparator = false,
            )
            AtlasActionRow(
                title = stringResource(R.string.pref_mirrors),
                summary = mirrorSiteLabel,
                icon = Icons.Default.List,
                tone = AtlasColors.Other,
                status = stringResource(R.string.mirror_site_change),
                onClick = onChangeMirror,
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

/** 镜像站选择（批 7）：白名单目录单选，点击即应用并持久化。 */
@Composable
private fun MirrorSiteDialog(
    selectedId: String?,
    onPick: (String) -> Unit,
    onDismiss: () -> Unit,
) {
    val colors = LocalGlassColors.current
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(stringResource(R.string.pref_mirrors)) },
        text = {
            Column {
                for (site in MirrorSites.all) {
                    Row(
                        modifier = Modifier.fillMaxWidth()
                            .clip(RoundedCornerShape(10.dp))
                            .clickable { onPick(site.id) }
                            .padding(horizontal = 4.dp, vertical = 10.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Text(
                            text = stringResource(MirrorSites.labelResId(site)),
                            style = GlasmioTheme.typography.bodyMedium,
                            color = colors.content,
                            modifier = Modifier.weight(1f),
                        )
                        Text(
                            text = site.baseUrl,
                            style = GlasmioTheme.typography.bodySmall,
                            color = colors.secondaryContent,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis,
                        )
                        if (site.id == selectedId) {
                            Spacer(Modifier.width(8.dp))
                            Icon(
                                imageVector = Icons.Default.Check,
                                contentDescription = null,
                                tint = AtlasColors.Info,
                                modifier = Modifier.size(18.dp),
                            )
                        }
                    }
                }
            }
        },
        confirmButton = {
            TextButton(onClick = onDismiss) {
                Text(stringResource(R.string.confirm))
            }
        },
        dismissButton = {
            TextButton(onClick = onDismiss) {
                Text(stringResource(R.string.cancel))
            }
        },
    )
}

@Composable
private fun InterfaceGroup(
    darkTheme: Boolean,
    onDarkThemeChange: (Boolean) -> Unit,
    keepScreenOn: Boolean,
    onKeepScreenOnChange: (Boolean) -> Unit,
) {
    Column(Modifier.fillMaxWidth()) {
        AtlasSectionLabel(stringResource(R.string.group_interface))
        GlasmioGroupedList {
            GlasmioSwitchPreference(
                title = { Text(stringResource(R.string.pref_dark_mode)) },
                description = stringResource(R.string.pref_dark_mode_summary),
                checked = darkTheme,
                onCheckedChange = onDarkThemeChange,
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
        // 许可对话框换上游 GlasmioAlertDialog（批 4，去 Material 残留）。
        GlasmioAlertDialog(
            onDismissRequest = { showLicense = false },
            title = stringResource(R.string.about_license),
            message = stringResource(R.string.license_text),
            buttons = listOf(
                GlasmioAlertButtonSpec(
                    label = stringResource(R.string.done),
                    onClick = { showLicense = false },
                ),
            ),
        )
    }
}
