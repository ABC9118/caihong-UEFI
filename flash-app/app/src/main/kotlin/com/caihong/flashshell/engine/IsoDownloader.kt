package com.caihong.flashshell.engine

import java.io.File
import java.io.RandomAccessFile
import java.net.HttpURLConnection
import java.net.URL

/**
 * 官方 ISO 直链下载（Windows 四步向导步骤 2 的「app 内下载」路径）。
 *
 * 流式落盘到应用私有目录，支持断点续传（Range）；进度回调按调用方线程直接触发，
 * UI 侧自行切回主线程或做节流。
 */
class IsoDownloader(private val destDir: File) {

    @Volatile
    private var cancelled = false

    fun cancel() {
        cancelled = true
    }

    sealed class Outcome {
        data class Done(val file: File) : Outcome()
        data class Failed(val message: String) : Outcome()
        data object Cancelled : Outcome()
    }

    fun download(url: String, fileName: String, onProgress: (Long, Long) -> Unit): Outcome {
        destDir.mkdirs()
        val target = File(destDir, fileName.replace(Regex("[\\\\/:*?\"<>|\\p{Cntrl}]"), "_"))
        val part = File(target.parentFile, "${target.name}.part")
        var offset = if (part.exists()) part.length() else 0L
        try {
            val conn = (URL(url).openConnection() as HttpURLConnection).apply {
                connectTimeout = 20_000
                readTimeout = 30_000
                instanceFollowRedirects = true
                setRequestProperty("User-Agent", USER_AGENT)
                if (offset > 0) setRequestProperty("Range", "bytes=$offset-")
            }
            val code = conn.responseCode
            if (code == HttpURLConnection.HTTP_OK) {
                offset = 0L
                part.delete()
            } else if (code != HttpURLConnection.HTTP_PARTIAL && code != HttpURLConnection.HTTP_NOT_FOUND) {
                return Outcome.Failed("HTTP $code")
            } else if (code == HttpURLConnection.HTTP_NOT_FOUND) {
                return Outcome.Failed("HTTP 404：直链已失效")
            }
            val total = conn.contentLengthLong.takeIf { it > 0 }?.plus(offset) ?: -1L
            conn.inputStream.use { input ->
                RandomAccessFile(part, "rw").use { raf ->
                    raf.seek(offset)
                    val buf = ByteArray(1 shl 20)
                    var lastReport = -1L
                    var written = offset
                    while (true) {
                        if (cancelled) return Outcome.Cancelled
                        val n = input.read(buf)
                        if (n <= 0) break
                        raf.write(buf, 0, n)
                        written += n
                        if (written - lastReport >= 32L shl 20) {
                            lastReport = written
                            onProgress(written, total)
                        }
                    }
                    onProgress(written, total)
                }
            }
            if (cancelled) return Outcome.Cancelled
            if (!part.renameTo(target)) return Outcome.Failed("重命名下载文件失败")
            return Outcome.Done(target)
        } catch (e: Exception) {
            return Outcome.Failed(e.message ?: e.javaClass.simpleName)
        }
    }

    private companion object {
        const val USER_AGENT =
            "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0 Safari/537.36"
    }
}
