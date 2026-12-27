package com.caihong.flashshell.ui.settings

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.R
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.preference.GlasmioPreferenceEntry
import io.github.neoruaa.glasmio.preference.GlasmioSwitchPreference
import io.github.neoruaa.glasmio.scaffold.GlasmioPinnedListPage
import io.github.neoruaa.glasmio.ui.GlasmioCardTitle
import io.github.neoruaa.glasmio.ui.GlasmioGroupedList

/**
 * 设置页（BC 框架：glasmio-preference 行组框架；偏好两性口径延续批 1 裁定——
 * 玻璃偏好/D7 HDR 不迁，效果层=Glasmio 原生管线说明）。
 *
 * 安全面裁定（0.1.7 发布面实证）：GlasmioPreferenceEntry/GlasmioSwitchPreference
 * 标题/图标/trailing 全 @Composable 自控（无 SfIcon 强制）——直接用；
 * GlasmioListPreference/EditTextPreference 的 dialog 内 checkmark 走 SfIcon 链
 * （stripped icons 件下未命中符号崩，R12 同源）——框架期不用，通道/主题/导航形态
 * 以只读行呈现。屏幕常亮=本地开关状态（框架期口径，持久化随向导设置面 CD 批接）。
 */
@Composable
fun SettingsScreen() {
    var keepScreenOn by rememberSaveable { mutableStateOf(false) }
    GlasmioPinnedListPage(
        title = stringResource(R.string.settings_title),
        collapseEnterBreakpoint = 32.dp,
    ) {
        item {
            Column(Modifier.padding(top = 8.dp)) {
                GlasmioCardTitle(stringResource(R.string.group_download))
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
                }
            }
        }
        item {
            Column(Modifier.padding(top = 20.dp)) {
                GlasmioCardTitle(stringResource(R.string.group_interface))
                GlasmioGroupedList {
                    GlasmioPreferenceEntry(
                        title = { Text(stringResource(R.string.pref_theme_mode)) },
                        description = stringResource(R.string.theme_system),
                        showTopSeparator = false,
                    )
                    GlasmioSwitchPreference(
                        title = { Text(stringResource(R.string.pref_screen_on)) },
                        description = stringResource(R.string.pref_screen_on_summary),
                        checked = keepScreenOn,
                        onCheckedChange = { keepScreenOn = it },
                    )
                    GlasmioPreferenceEntry(
                        title = { Text(stringResource(R.string.pref_nav_mode)) },
                        description = stringResource(R.string.nav_mode_rail),
                    )
                    GlasmioPreferenceEntry(
                        title = { Text(stringResource(R.string.pref_effect_layer)) },
                        description = stringResource(R.string.settings_effect_note),
                    )
                }
            }
        }
        item {
            Column(Modifier.padding(top = 20.dp)) {
                GlasmioCardTitle(stringResource(R.string.group_about))
                GlasmioGroupedList {
                    GlasmioPreferenceEntry(
                        title = { Text(stringResource(R.string.about_version)) },
                        description = stringResource(R.string.version_text),
                        showTopSeparator = false,
                    )
                    GlasmioPreferenceEntry(
                        title = { Text(stringResource(R.string.about_license)) },
                        description = stringResource(R.string.license_text),
                    )
                    GlasmioPreferenceEntry(
                        title = { Text(stringResource(R.string.about_demo)) },
                        description = stringResource(R.string.about_demo_text),
                    )
                }
            }
        }
    }
}
