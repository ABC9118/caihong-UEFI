package com.caihong.flashshell.engine

import android.content.Context
import java.io.File

/**
 * 应用内文件浏览器选中的文件（/storage/emulated/0/... 或只读卷路径）→ 应用私有目录的
 * 真实文件。引擎只吃文件系统路径，且应用进程未必有存储读权限，所以统一走 root
 * 复制并移交属主（[RootCommand.ImportToAppDir]）。
 */
object PickedFile {

    fun fileNameOf(path: String): String =
        path.substringAfterLast('/').ifBlank { "picked.bin" }

    /** 复制到 [destDir] 并返回落盘文件；失败抛异常，调用方转成界面文案。 */
    fun importToPrivate(context: Context, srcPath: String, destDir: File): File {
        destDir.mkdirs()
        val dest = File(destDir, fileNameOf(srcPath))
        val result = RootExec.run(
            RootCommand.ImportToAppDir(srcPath, dest.absolutePath, context.applicationInfo.uid),
        )
        if (result !is RootResult.Ok) {
            val why = when (result) {
                is RootResult.Failed -> result.message
                is RootResult.Denied -> result.message
                is RootResult.Ok -> result.stdout
            }
            if (!dest.exists()) error("复制失败：${why.take(120)}")
        }
        if (!dest.exists() || dest.length() == 0L) error("复制后没有找到文件：${dest.name}")
        return dest
    }
}
