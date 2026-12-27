package com.caihong.flashshell.ui.settings

import androidx.compose.runtime.Composable
import androidx.compose.ui.res.stringResource
import com.caihong.flashshell.R
import com.caihong.flashshell.ui.shell.PlaceholderBody

/**
 * 设置页占位（批 A）。
 *
 * 批 E 迁移：glasmio-preference 直映（Switch/EditText/List/EnumList）；玻璃偏好面
 * reduceTransparency/diffusion（HDR 不迁——D7）；侧栏默认展开偏好；GitHub/关于/
 * 检查更新；部署术语化。批 1 的导航形态/效果层偏好随 coui 撤除（Glasmio 原生
 * 自适应+玻璃取代）。
 */
@Composable
fun SettingsScreen() {
    PlaceholderBody(title = stringResource(R.string.nav_settings))
}
