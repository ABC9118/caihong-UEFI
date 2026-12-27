package com.caihong.flashshell.engine

import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.flow

/** 刷写事件流（v1.1+ 真实实现 = su 执行静态件 + 日志流回传；BOOT-REPAIR §5.6 接口先行）。 */
sealed interface FlashEvent {
    data class Log(val line: String) : FlashEvent
    data class Progress(val fraction: Float, val phase: String, val rateMiBs: Float?) : FlashEvent
    data object Complete : FlashEvent
}

interface DeviceEngine {
    fun flashEvents(): Flow<FlashEvent>
}

/**
 * v1 桩：mock 时间线，零设备访问（无 root/无 dd/无写节点）。
 * 阶段口径按可行性 §2.8：数据写入段 fraction 有意义；零填段 fraction 失真，UI 标注速率+剩余。
 */
class NoopDeviceEngine : DeviceEngine {
    override fun flashEvents(): Flow<FlashEvent> = flow {
        emit(FlashEvent.Log("演示引擎 NoopDeviceEngine：不触碰任何分区/by-name 节点"))
        emit(FlashEvent.Log("[门] 型号锁几何匹配 ✓（fixture）"))
        emit(FlashEvent.Log("[门] 预算公式通过 ✓"))
        emit(FlashEvent.Progress(0.02f, "准备", null))
        emit(FlashEvent.Log("[备份] GPT 全量备份 → staging（mock）"))
        emit(FlashEvent.Progress(0.06f, "备份", null))
        emit(FlashEvent.Log("[雕刻] rename 消歧 → gptwrite apply（mock）"))
        emit(FlashEvent.Progress(0.10f, "雕刻", null))
        emit(FlashEvent.Log("[格式化] esp mkfs.fat / windows mkntfs 4Kn / userdata mkfs.f2fs（mock）"))
        emit(FlashEvent.Progress(0.14f, "格式化", null))
        emit(FlashEvent.Log("[下载] 9 分卷 × sha256 pin（mock）"))
        emit(FlashEvent.Progress(0.16f, "下载", 58f))
        var f = 0.16f
        while (f < 0.28f) {
            f += 0.01f
            emit(FlashEvent.Progress(f, "数据写入", 631f))
            delay(120)
        }
        emit(FlashEvent.Log("[校验] 数据段写入完成，抽样 sha256 ✓（mock）"))
        while (f < 1.0f) {
            f = minOf(1f, f + 0.06f)
            emit(FlashEvent.Progress(f, "零填（百分比失真，仅看速率）", 620f))
            delay(120)
        }
        emit(FlashEvent.Log("[收尾] ntfsfix + 回读对账（mock）"))
        emit(FlashEvent.Complete)
    }
}
