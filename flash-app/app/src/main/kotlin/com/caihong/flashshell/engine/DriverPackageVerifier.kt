package com.caihong.flashshell.engine

import java.io.File
import java.util.zip.ZipEntry
import java.util.zip.ZipFile

/**
 * 批3 · 驱动包校验与解压（PLAN-03 §6.4）。
 *
 * 纯 Kotlin、JVM 可测：递归扫描压缩包内的 *.inf；每个 INF 解析
 * Provider / Class / ClassGuid 字段；无 INF 或路径越界（zip-slip）= 拒绝投放。
 */
object DriverPackageVerifier {

    data class InfInfo(
        val path: String,
        val provider: String?,
        val className: String?,
        val classGuid: String?,
    )

    data class Verified(
        val infFiles: List<InfInfo>,
        val fileCount: Int,
        val totalBytes: Long,
    )

    sealed class VerifyError(message: String) : Exception(message) {
        class UnsafeEntry(val name: String) : VerifyError("压缩包含不安全路径条目：$name")
        class NoInfFiles : VerifyError("压缩包内没有 INF 驱动文件，拒绝投放")
        class BadArchive(val reason: String) : VerifyError("压缩包无法读取：$reason")
    }

    /** 校验驱动 ZIP；无 INF / zip-slip / 读不了都抛 [VerifyError]。 */
    fun verify(zipFile: File): Verified {
        val infs = mutableListOf<InfInfo>()
        var fileCount = 0
        var totalBytes = 0L
        try {
            ZipFile(zipFile).use { zip ->
                val entries = zip.entries()
                while (entries.hasMoreElements()) {
                    val entry = entries.nextElement()
                    requireSafeEntry(entry.name)
                    if (entry.isDirectory) continue
                    fileCount++
                    if (entry.size > 0) totalBytes += entry.size
                    if (entry.name.lowercase().endsWith(".inf")) {
                        infs += parseInf(entry.name, zip.getInputStream(entry).bufferedReader().readText())
                    }
                }
            }
        } catch (e: VerifyError) {
            throw e
        } catch (e: Exception) {
            throw VerifyError.BadArchive(e.message ?: e.javaClass.simpleName)
        }
        if (infs.isEmpty()) throw VerifyError.NoInfFiles()
        return Verified(infs.sortedBy { it.path }, fileCount, totalBytes)
    }

    /** 解压到目标目录；逐条目核对规范化路径仍在目标目录内（防 zip-slip）。 */
    fun extractTo(zipFile: File, targetDir: File) {
        val root = targetDir.canonicalFile
        root.mkdirs()
        try {
            ZipFile(zipFile).use { zip ->
                val entries = zip.entries()
                while (entries.hasMoreElements()) {
                    val entry = entries.nextElement()
                    requireSafeEntry(entry.name)
                    val out = File(root, entry.name).canonicalFile
                    if (out.path != root.path && !out.path.startsWith(root.path + File.separator)) {
                        throw VerifyError.UnsafeEntry(entry.name)
                    }
                    if (entry.isDirectory) {
                        out.mkdirs()
                        continue
                    }
                    out.parentFile?.mkdirs()
                    zip.getInputStream(entry).use { input ->
                        out.outputStream().use { output -> input.copyTo(output) }
                    }
                }
            }
        } catch (e: VerifyError) {
            throw e
        } catch (e: Exception) {
            throw VerifyError.BadArchive(e.message ?: e.javaClass.simpleName)
        }
    }

    /** INF 第一步解析：取 [Version] 段的 Provider / Class / ClassGuid（大小写不敏感）。 */
    fun parseInf(path: String, content: String): InfInfo {
        var section = ""
        var provider: String? = null
        var className: String? = null
        var classGuid: String? = null
        content.lineSequence().forEach { raw ->
            val line = raw.substringBefore(';').trim()
            if (line.isEmpty()) return@forEach
            if (line.startsWith("[") && line.endsWith("]")) {
                section = line.substring(1, line.length - 1).trim().lowercase()
                return@forEach
            }
            if (section != "version") return@forEach
            val key = line.substringBefore('=').trim().lowercase()
            val value = line.substringAfter('=', "").trim().trim('"').ifEmpty { null }
            when (key) {
                "provider" -> provider = value
                "class" -> className = value
                "classguid" -> classGuid = value
            }
        }
        return InfInfo(path, provider, className, classGuid)
    }

    private fun requireSafeEntry(name: String) {
        val normalized = name.replace('\\', '/')
        if (normalized.startsWith("/") || Regex("^[A-Za-z]:").containsMatchIn(normalized)) {
            throw VerifyError.UnsafeEntry(name)
        }
        if (normalized.split('/').any { it == ".." }) throw VerifyError.UnsafeEntry(name)
    }
}
