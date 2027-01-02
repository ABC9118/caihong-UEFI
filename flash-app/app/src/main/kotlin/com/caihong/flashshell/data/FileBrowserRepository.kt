package com.caihong.flashshell.data

import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootResult

/**
 * App-side file operations. Everything goes through the existing root gate and
 * RootExec whitelist; mounted volumes are read-only in the current product phase.
 */
object FileBrowserRepository {
    fun scanVolumes(): Result<List<MountableVolume>> {
        val aliases = FileBrowserMath.candidateAliases(LivePartitionSource.readByNameAliases())
        if (aliases.isEmpty()) return Result.success(emptyList())
        return when (val result = RootExec.run(RootCommand.DiscoverMountableVolumes(aliases))) {
            is RootResult.Ok -> Result.success(FileBrowserMath.parseVolumeDiscovery(result.stdout))
            is RootResult.Denied -> Result.failure(IllegalStateException(result.message))
            is RootResult.Failed -> Result.failure(
                IllegalStateException(
                    result.message.lineSequence().firstOrNull { it.isNotBlank() } ?: "volume scan failed",
                ),
            )
        }
    }

    /**
     * 卷列表改为磁盘拓扑驱动（不依赖 by-name 与别名白名单）：新分区/改名分区立刻可见。
     * alias 优先用 GPT 分区名（合法且不重复），否则 p<序号>；target 用 sda<序号> 直连节点。
     */
    fun volumesFromTopology(topology: DiskTopology): List<MountableVolume> {
        val used = mutableSetOf<String>()
        return topology.partitions.mapNotNull { p ->
            val fsType = p.fs.mountType ?: return@mapNotNull null
            val named = p.name.takeIf { it.matches(Regex("^[A-Za-z0-9_.-]{1,128}$")) }
            var alias = named ?: "p${p.index}"
            if (!used.add(alias)) {
                alias = "p${p.index}"
                used.add(alias)
            }
            val kind = when {
                p.typeCode.equals("EF00", ignoreCase = true) || fsType == "vfat" -> MountableVolumeKind.Esp
                fsType == "ntfs" -> MountableVolumeKind.Windows
                else -> MountableVolumeKind.Linux
            }
            MountableVolume(
                alias = alias,
                target = "sda${p.index}",
                sizeBytes = topology.bytesOf(p),
                fsType = fsType,
                kind = kind,
            )
        }
    }

    fun listDirectory(path: String): RootResult = RootExec.run(RootCommand.ListDirectory(path))

    /** ownerUid 非空=来源在只读卷/系统分区：复制后修属主保证应用可读（批 9）。 */
    fun copy(
        sources: List<String>,
        destinationDir: String,
        ownerUid: Int? = null,
    ): RootResult = if (ownerUid == null) {
        RootExec.run(RootCommand.CopyPaths(sources, destinationDir))
    } else {
        RootExec.run(RootCommand.CopyPathsFromVolume(sources, destinationDir, ownerUid))
    }

    fun move(sources: List<String>, destinationDir: String): RootResult =
        RootExec.run(RootCommand.MovePaths(sources, destinationDir))

    fun delete(paths: List<String>): RootResult =
        RootExec.run(RootCommand.DeletePaths(paths))

    fun rename(from: String, to: String): RootResult =
        RootExec.run(RootCommand.RenamePath(from, to))

    fun createDirectory(path: String): RootResult =
        RootExec.run(RootCommand.CreateDirectory(path))
}
