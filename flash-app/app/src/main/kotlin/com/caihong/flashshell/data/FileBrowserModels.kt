package com.caihong.flashshell.data

import java.util.Locale

enum class MountableVolumeKind { Esp, Windows, Linux }

enum class FileEntryKind { Directory, Image, Archive, Document, Other }

data class MountableVolume(
    val alias: String,
    val target: String,
    val sizeBytes: Long,
    val fsType: String,
    val kind: MountableVolumeKind,
) {
    val label: String
        get() = when (kind) {
            MountableVolumeKind.Esp -> "ESP"
            MountableVolumeKind.Windows -> "Windows"
            MountableVolumeKind.Linux -> alias
        }
}

sealed interface VolumeMountState {
    data object Unmounted : VolumeMountState
    data object Mounting : VolumeMountState
    data object Unmounting : VolumeMountState
    data class Mounted(val mountPath: String) : VolumeMountState
    data class Failed(val message: String) : VolumeMountState
}

/** 已挂载卷的真实已用/总量（字节），来自 df -B1；UI 绝不拿分区大小冒充。 */
data class VolumeUsage(val usedBytes: Long, val totalBytes: Long)

data class FileEntry(
    val name: String,
    val path: String,
    val isDirectory: Boolean,
    val sizeBytes: Long,
    val modifiedEpochSeconds: Long,
    val kind: FileEntryKind,
)

data class BrowserTarget(
    val id: String,
    val title: String,
    val rootPath: String,
    val readOnly: Boolean,
    val volumeAlias: String? = null,
)

data class FileClipboard(
    val paths: List<String>,
    val cut: Boolean,
)

object FileBrowserMath {
    const val InternalStorageRoot = "/storage/emulated/0"
    const val SystemRoot = "/"
    const val VolumeMountRoot = "/data/local/tmp/caihong-mounts"

    private val supportedFs = setOf("vfat", "ntfs", "ext4", "exfat")
    private val aliasPattern = Regex("^[A-Za-z0-9_.-]{1,128}$")
    private val deviceNamePattern = Regex("^[A-Za-z0-9_.-]{1,128}$")

    fun mountPointFor(alias: String): String = "$VolumeMountRoot/$alias"

    fun isSupportedMountFs(fsType: String): Boolean = fsType.lowercase() in supportedFs

    fun mountableVolumeKind(alias: String, fsType: String): MountableVolumeKind = when {
        alias.equals("esp", ignoreCase = true) || fsType.equals("vfat", ignoreCase = true) ->
            MountableVolumeKind.Esp
        alias.equals("windows", ignoreCase = true) || fsType.equals("ntfs", ignoreCase = true) ->
            MountableVolumeKind.Windows
        else -> MountableVolumeKind.Linux
    }

    fun candidateAliases(aliases: List<String>): List<String> =
        aliases.filter { alias ->
            alias.equals("esp", ignoreCase = true) ||
                alias.equals("windows", ignoreCase = true) ||
                alias.contains("linux", ignoreCase = true) ||
                alias.contains("ext4", ignoreCase = true) ||
                alias.contains("ubuntu", ignoreCase = true) ||
                alias.contains("debian", ignoreCase = true)
        }.distinct()

    fun parseVolumeDiscovery(text: String): List<MountableVolume> =
        text.lineSequence().mapNotNull { raw ->
            val parts = raw.trim().split('|')
            if (parts.size < 4) return@mapNotNull null
            val alias = parts[0].trim()
            if (!aliasPattern.matches(alias)) return@mapNotNull null
            val fsType = parts[3].trim().lowercase(Locale.ROOT)
            MountableVolume(
                alias = alias,
                // 批 9：设备名要进挂载脚本，先过字符白名单；异常值置空=禁用回退路径。
                target = parts[1].trim().takeIf { deviceNamePattern.matches(it) }.orEmpty(),
                sizeBytes = parts[2].toLongOrNull()?.coerceAtLeast(0L) ?: 0L,
                fsType = fsType,
                kind = mountableVolumeKind(alias, fsType),
            )
        }.distinctBy { it.alias }.toList()

    /**
     * df -P -k 输出解析（列为 KiB，产出换算字节）：取末列与挂载点一致的数据行
     * （列序 fs、size、used、avail、use%、mount）。行缺失、列不齐或数值不合理时
     * 返回 null，调用方按「暂不可读」如实回落，不伪造容量。
     */
    fun parseDfBytes(text: String, mountPath: String): VolumeUsage? {
        val line = text.lineSequence()
            .map { it.trim() }
            .firstOrNull { candidate ->
                val tokens = candidate.split(dfWhitespace)
                tokens.size >= 6 &&
                    tokens.last() == mountPath &&
                    tokens[1].isDigitString() &&
                    tokens[2].isDigitString()
            }
            ?: return null
        val tokens = line.split(dfWhitespace)
    val totalKib = tokens[1].toLongOrNull() ?: return null
    val usedKib = tokens[2].toLongOrNull() ?: return null
    if (totalKib <= 0L || usedKib < 0L || usedKib > totalKib) return null
    // -k 输出为 KiB；toybox 不支持 -B，字节口径在此换算。
    return VolumeUsage(usedBytes = usedKib * 1024L, totalBytes = totalKib * 1024L)
    }

    private val dfWhitespace = Regex("\\s+")

    private fun String.isDigitString(): Boolean = isNotEmpty() && all { it in '0'..'9' }

    fun parseDirectoryListing(text: String): List<FileEntry> =
        text.lineSequence().mapNotNull { raw ->
            val parts = raw.split('|', limit = 4)
            if (parts.size < 4) return@mapNotNull null
            val path = parts[3]
            if (path.isEmpty()) return@mapNotNull null
            val directory = parts[0].trim() == "d"
            val name = path.substringAfterLast('/').ifBlank { path }
            FileEntry(
                name = name,
                path = path,
                isDirectory = directory,
                sizeBytes = parts[1].toLongOrNull() ?: 0L,
                modifiedEpochSeconds = parts[2].toLongOrNull() ?: 0L,
                kind = if (directory) FileEntryKind.Directory else fileKind(name),
            )
        }.sortedWith(
            compareBy<FileEntry>({ !it.isDirectory }, { it.name.lowercase(Locale.ROOT) }, { it.name }),
        ).toList()

    fun fileKind(name: String): FileEntryKind {
        val lower = name.lowercase(Locale.ROOT)
        val extension = lower.substringAfterLast('.', "")
        return when {
            lower.endsWith(".") -> FileEntryKind.Other
            extension in setOf("jpg", "jpeg", "png", "gif", "webp", "bmp", "heic", "svg") ->
                FileEntryKind.Image
            extension in setOf("zip", "7z", "tar", "gz", "xz", "rar") -> FileEntryKind.Archive
            extension in setOf("txt", "md", "json", "xml", "log", "pdf", "doc", "docx", "xls", "xlsx") ->
                FileEntryKind.Document
            else -> FileEntryKind.Other
        }
    }

    fun normalizeAbsolutePath(raw: String): String {
        val segments = mutableListOf<String>()
        raw.split('/').forEach { segment ->
            when (segment) {
                "", "." -> Unit
                ".." -> if (segments.isNotEmpty()) segments.removeAt(segments.lastIndex)
                else -> segments.add(segment)
            }
        }
        return if (segments.isEmpty()) "/" else "/" + segments.joinToString("/")
    }

    fun parentPath(path: String): String? {
        val normalized = normalizeAbsolutePath(path)
        if (normalized == "/") return null
        val parent = normalized.substringBeforeLast('/', "")
        return if (parent.isEmpty()) "/" else parent
    }

    fun childPath(directory: String, name: String): String? {
        if (!isValidName(name)) return null
        val dir = normalizeAbsolutePath(directory).trimEnd('/')
        return if (dir.isEmpty()) "/$name" else "$dir/$name"
    }

    fun isValidName(name: String): Boolean =
        name.isNotBlank() &&
            name != "." &&
            name != ".." &&
            '/' !in name &&
            '\u0000' !in name

    fun formatFileSize(bytes: Long): String {
        if (bytes < 0L) return "—"
        if (bytes < 1024L) return "$bytes B"
        val kib = bytes / 1024.0
        if (kib < 1024.0) return String.format(Locale.ROOT, "%.1f KB", kib)
        val mib = kib / 1024.0
        if (mib < 1024.0) return String.format(Locale.ROOT, "%.1f MB", mib)
        return String.format(Locale.ROOT, "%.2f GB", mib / 1024.0)
    }
}
