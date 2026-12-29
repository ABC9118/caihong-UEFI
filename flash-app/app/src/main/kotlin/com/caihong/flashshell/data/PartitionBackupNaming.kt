package com.caihong.flashshell.data

/**
 * 分区备份的 MediaStore 命名口径（纯 Kotlin，JVM 可测）。
 *
 * 用户裁定（2026-12-28）：备份文件必须是 raw disk image，后缀固定 `.img`，
 * 不是 `.image`、`.bin` 或 `.img.bin`。`MediaStore.DOWNLOADS` 创建条目时直接
 * 指定完整的 `<别名>.img` 文件名，不依赖 MIME 或供应商自动补扩展名。
 */
object PartitionBackupNaming {
    const val MIME = "application/octet-stream"
    const val RELATIVE_PATH = "Download/CaihongBackup/"

    fun suggestedName(alias: String): String = "$alias.img"

    fun desiredName(alias: String): String = "$alias.img"

    fun uniqueDisplayName(alias: String, existing: Set<String>): String {
        val used = existing.map { it.lowercase() }.toSet()
        val base = desiredName(alias)
        if (base.lowercase() !in used) return base
        var index = 1
        while (true) {
            val candidate = "$alias ($index).img"
            if (candidate.lowercase() !in used) return candidate
            index += 1
        }
    }

    fun hasImgSuffix(displayName: String): Boolean =
        displayName.trim().endsWith(".img", ignoreCase = true)

    /** 实际显示名不是 `<别名>.img`（大小写不敏感）时需要重命名。 */
    fun needsRename(displayName: String?, alias: String): Boolean {
        val actual = displayName?.trim().orEmpty()
        return !actual.equals(desiredName(alias), ignoreCase = true)
    }
}
