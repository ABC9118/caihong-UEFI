package com.caihong.flashshell.ui.files

import com.caihong.flashshell.data.FileBrowserMath
import com.caihong.flashshell.data.FileBrowserRepository
import com.caihong.flashshell.data.MountableVolumeKind
import com.caihong.flashshell.data.VolumeMountState
import com.caihong.flashshell.data.VolumeUsage
import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootResult
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/**
 * ESP/Windows 真实已用/总量：复用文件页的只读挂载会话（[VolumeSessionStore]），
 * 挂载后在挂载点跑 df -B1。本仓库自行打开的挂载读完即卸；用户已在文件页挂载的
 * 会话保持不动。任何一步失败该卷就不产出，首页按「暂不可读」如实显示，绝不拿
 * 分区大小冒充已用。
 */
object FilesystemUsageRepository {
    /**
     * 最近一次读取产出的卷用量（批 3：首页重进即时显示「已用」，后台刷新替换）。
     * 读取失败如实落空表，不保留可能误导的旧值；绝不拿分区大小冒充已用。
     */
    @Volatile
    var latestUsage: Map<MountableVolumeKind, VolumeUsage> = emptyMap()
        private set

    suspend fun readEspAndWindowsUsage(): Map<MountableVolumeKind, VolumeUsage> {
        val volumes = FileBrowserRepository.scanVolumes().getOrNull().orEmpty()
        val usages = mutableMapOf<MountableVolumeKind, VolumeUsage>()
        for (volume in volumes) {
            if (volume.kind != MountableVolumeKind.Esp &&
                volume.kind != MountableVolumeKind.Windows
            ) {
                continue
            }
            val before = VolumeSessionStore.stateOf(volume.alias)
            val state = VolumeSessionStore.mount(volume)
            if (state is VolumeMountState.Mounted) {
                val usage = withContext(Dispatchers.IO) {
                    val result = RootExec.run(RootCommand.ReadVolumeUsage(volume.alias))
                    (result as? RootResult.Ok)?.let {
                        FileBrowserMath.parseDfBytes(it.stdout, state.mountPath)
                    }
                }
                if (usage != null) usages[volume.kind] = usage
            }
            if (before !is VolumeMountState.Mounted) {
                VolumeSessionStore.unmount(volume.alias)
            }
        }
        latestUsage = usages
        return usages
    }
}
