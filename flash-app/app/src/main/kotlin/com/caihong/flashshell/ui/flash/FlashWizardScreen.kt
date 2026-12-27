package com.caihong.flashshell.ui.flash

import androidx.compose.runtime.Composable
import androidx.compose.ui.res.stringResource
import com.caihong.flashshell.R
import com.caihong.flashshell.ui.shell.PlaceholderBody

/**
 * 刷写向导占位（批 A）。
 *
 * 批 D 迁移：七步事务流（风险介绍→全屏→延迟排序来源+空间预算前置→release 清单→
 * 下载 ForegroundService 长事务→刷写安全点中断+方向锁定→验证子步）；全屏模态任务流；
 * GPT 方案编辑器（环形预览+长按确认+自动备份）；自由拖动条自绘。
 */
@Composable
fun FlashWizardScreen() {
    PlaceholderBody(title = stringResource(R.string.nav_flash))
}
