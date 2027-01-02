package com.caihong.flashshell.ui.files

import androidx.compose.runtime.mutableStateMapOf
import com.caihong.flashshell.data.FileBrowserMath
import com.caihong.flashshell.data.MountableVolume
import com.caihong.flashshell.data.VolumeMountState
import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootResult
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/**
 * Process-wide mount sessions. Mounts are app-owned read-only views into a block
 * device; this store is intentionally separate from Android's mount namespace UI.
 */
object VolumeSessionStore {
    private val states = mutableStateMapOf<String, VolumeMountState>()
    private var staleCleanupDone = false

    fun stateOf(alias: String): VolumeMountState =
        states[alias] ?: VolumeMountState.Unmounted

    suspend fun cleanupStaleOnce() {
        if (staleCleanupDone) return
        staleCleanupDone = true
        withContext(Dispatchers.IO) {
            RootExec.run(RootCommand.CleanupStaleVolumeMounts)
        }
    }

    suspend fun mount(volume: MountableVolume): VolumeMountState {
        if (!FileBrowserMath.isSupportedMountFs(volume.fsType)) {
            val failed = VolumeMountState.Failed("不支持的文件系统：${volume.fsType.ifBlank { "未知" }}")
            states[volume.alias] = failed
            return failed
        }
        val current = states[volume.alias]
        if (current is VolumeMountState.Mounted) return current

        states[volume.alias] = VolumeMountState.Mounting
        val result = withContext(Dispatchers.IO) {
            // 批 9：发现期解析的设备名传入，by-name 符号链接失效时脚本可回退直连路径。
            RootExec.run(
                RootCommand.MountVolume(volume.alias, volume.fsType, volume.target.ifBlank { null }),
            )
        }
        val next = when (result) {
            is RootResult.Ok -> VolumeMountState.Mounted(
                FileBrowserMath.mountPointFor(volume.alias),
            )
            else -> VolumeMountState.Failed(errorText(result))
        }
        states[volume.alias] = next
        return next
    }

    suspend fun unmount(alias: String): VolumeMountState {
        val current = states[alias]
        if (current is VolumeMountState.Unmounted) return current
        states[alias] = VolumeMountState.Unmounting
        val result = withContext(Dispatchers.IO) {
            RootExec.run(RootCommand.UnmountVolume(alias))
        }
        val next = when (result) {
            is RootResult.Ok -> VolumeMountState.Unmounted
            else -> VolumeMountState.Failed(errorText(result))
        }
        states[alias] = next
        return next
    }

    /** 磁盘管理应用队列前：把所有已挂载的卷卸干净（块设备要被独占）。 */
    suspend fun unmountAll() {
        states.keys.toList().forEach { alias ->
            if (states[alias] is VolumeMountState.Mounted) unmount(alias)
        }
    }

    private fun errorText(result: RootResult): String = when (result) {
        is RootResult.Ok -> ""
        is RootResult.Denied -> "未获得 Root 权限"
        is RootResult.Failed -> result.message.lineSequence()
            .firstOrNull { it.isNotBlank() }
            ?.take(160)
            ?: "挂载会话失败"
    }
}
