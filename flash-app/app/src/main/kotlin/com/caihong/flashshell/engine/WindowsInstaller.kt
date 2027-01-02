package com.caihong.flashshell.engine

import android.content.Context
import com.caihong.flashshell.data.DriverDropTarget

/**
 * 驱动投放：校验 ZIP → 解压到应用私有目录 → 写 manifest/cmd/任务 XML →
 * 挂载 Windows 分区可写 → 复制驱动文件与生成文件 → 卸载。
 *
 * Windows 安装主流程已迁到 [WindowsDesktop]，这里只保留驱动投放。
 */
class WindowsInstaller(
    private val context: Context,
) {
    private val toolbox = NativeToolbox.ensure(context)

    sealed class Result {
        data class Done(val windowsAlias: String) : Result()
        data class Failed(val stage: String, val message: String) : Result()
    }

    /**
     * 驱动投放：校验 ZIP → 解压到应用私有目录 → 写 manifest/cmd/任务 XML →
     * 挂载 Windows 分区可写 → 复制驱动文件与生成文件 → 卸载。
     */
    suspend fun dropDrivers(zipPath: String, windowsAlias: String = "Windows"): Result {
        val zip = java.io.File(zipPath)
        if (!zip.exists()) return Result.Failed("verify", "驱动包不存在：$zipPath")
        val verified = try {
            DriverPackageVerifier.verify(zip)
        } catch (e: DriverPackageVerifier.VerifyError) {
            return Result.Failed("verify", e.message ?: "驱动包校验失败")
        }
        val stageDir = java.io.File(context.filesDir, "driver-stage").apply { deleteRecursively(); mkdirs() }
        try {
            DriverPackageVerifier.extractTo(zip, stageDir)
        } catch (e: DriverPackageVerifier.VerifyError) {
            return Result.Failed("extract", e.message ?: "驱动包解压失败")
        }
        val generatedDir = java.io.File(context.filesDir, "driver-drop").apply { mkdirs() }
        val generated = DriverDropTarget.buildDropFiles(verified, zip.name, System.currentTimeMillis())
        val mount = "/data/local/tmp/caihong-mounts/$windowsAlias"

        val mounted = RootExec.run(RootCommand.MountVolumeWritable(windowsAlias))
        if (mounted !is RootResult.Ok) return Result.Failed("windows_mount", "Windows 分区挂载失败：${describe(mounted)}")
        try {
            stageDir.walkTopDown().filter { it.isFile }.forEach { f ->
                val rel = f.relativeTo(stageDir).path.replace('\\', '/')
                val r = RootExec.run(RootCommand.CopyToVolume(f.absolutePath, "$mount/Drivers/$rel"))
                if (r !is RootResult.Ok) return Result.Failed("driver_copy", "复制驱动失败 $rel：${describe(r)}")
            }
            for (df in generated) {
                val tmp = java.io.File(generatedDir, df.relativePath.replace('/', '_'))
                tmp.writeBytes(df.content)
                val r = RootExec.run(RootCommand.CopyToVolume(tmp.absolutePath, "$mount/${df.relativePath}"))
                if (r !is RootResult.Ok) return Result.Failed("drop", "投放 ${df.relativePath} 失败：${describe(r)}")
            }
            return Result.Done(windowsAlias)
        } finally {
            RootExec.run(RootCommand.UnmountVolume(windowsAlias))
        }
    }

    private fun describe(result: RootResult): String = when (result) {
        is RootResult.Failed -> result.message
        is RootResult.Denied -> result.message
        is RootResult.Ok -> "exit ${result.exitCode}"
    }
}
