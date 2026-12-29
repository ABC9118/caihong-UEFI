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

    fun listDirectory(path: String): RootResult = RootExec.run(RootCommand.ListDirectory(path))

    fun copy(sources: List<String>, destinationDir: String): RootResult =
        RootExec.run(RootCommand.CopyPaths(sources, destinationDir))

    fun move(sources: List<String>, destinationDir: String): RootResult =
        RootExec.run(RootCommand.MovePaths(sources, destinationDir))

    fun delete(paths: List<String>): RootResult =
        RootExec.run(RootCommand.DeletePaths(paths))

    fun rename(from: String, to: String): RootResult =
        RootExec.run(RootCommand.RenamePath(from, to))

    fun createDirectory(path: String): RootResult =
        RootExec.run(RootCommand.CreateDirectory(path))
}
