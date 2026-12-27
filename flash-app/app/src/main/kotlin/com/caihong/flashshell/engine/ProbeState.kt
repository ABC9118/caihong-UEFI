package com.caihong.flashshell.engine

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue

/**
 * 探针共享状态（0.1）：root 授权测试结果驱动 GPT 探针门控；
 * 首页设备卡显示 root 状态徽标。
 *
 * v1 壳=单例 mutableStateOf（正式工程迁 ViewModel/SavedStateHandle——
 * 旋转重建后期望保留，rememberSaveable 口径同壳导航状态）。
 */
object ProbeState {
    var rootOk by mutableStateOf(false)
    var rootEvidence by mutableStateOf("")
    var gptSummaryText by mutableStateOf<String?>(null)
}
