package com.caihong.flashshell.engine

import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/**
 * Root 探针组件（v0.2：冷启动入口闸 [com.caihong.flashshell.ui.shell.RootGate] 与
 * 管理模式探针页共用）。通道=RootExec 白名单 SuId（su -c id，只读）；
 * 阻塞执行移出主线程（IO 调度）。结果语义同 [RootExec]：
 * Ok=授权且 uid=0；Denied/Failed=无 su/拒绝/超时（降级上屏，不抛异常）。
 */
object RootProbe {
    suspend fun verify(): RootResult = withContext(Dispatchers.IO) {
        RootExec.run(RootCommand.SuId)
    }
}
