package com.caihong.flashshell.engine

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import java.io.File

/**
 * 系统文件管理器选中的 document（SAF Uri）→ 应用私有目录的真实文件。
 * 引擎只吃文件系统路径，所以选中后必须先落盘；文件名取自 [OpenableColumns.DISPLAY_NAME]。
 */
object PickedFile {

    fun displayName(context: Context, uri: Uri): String {
        var name: String? = null
        runCatching {
            context.contentResolver
                .query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)
                ?.use { c -> if (c.moveToFirst()) name = c.getString(0) }
        }
        return name?.takeIf { it.isNotBlank() }
            ?: uri.lastPathSegment?.substringAfterLast('/')?.takeIf { it.isNotBlank() }
            ?: "picked.bin"
    }

    /** 流式复制（1 MiB 缓冲，不把大文件读进内存）；失败抛异常由调用方转成界面文案。 */
    fun copyTo(context: Context, uri: Uri, destDir: File): File {
        destDir.mkdirs()
        val safeName = displayName(context, uri).replace(Regex("[\\\\/:*?\"<>|\\p{Cntrl}]"), "_")
        val dest = File(destDir, safeName)
        val input = context.contentResolver.openInputStream(uri) ?: error("无法打开所选文件")
        input.use { src ->
            dest.outputStream().use { dst -> src.copyTo(dst, 1 shl 20) }
        }
        return dest
    }
}
