package com.caihong.flashshell.data

/**
 * 分区备份的 MediaStore 命名口径（纯 Kotlin，JVM 可测）。
 *
 * 用户裁定（2026-12-28）：备份文件必须是 raw disk image，后缀固定 `.img`，
 * 不是 `.image`、`.bin` 或 `.img.bin`。备份经 SAF 路径选择器由用户自选位置，
 * 建议名 `<别名>.img`；供应商改名时 dd 前先 renameDocument 改回，修不了即失败。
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

    /**
     * 备份完成后的体积校验。actual < 0 表示供应商不上报 SIZE 列（信任 dd 退出码）；
     * actual == 0 一律拒绝；expected <= 0 表示分区大小未知，只要求非零。
     */
    fun backupSizeAccepted(actualBytes: Long, expectedBytes: Long): Boolean {
        if (actualBytes < 0L) return true
        if (actualBytes == 0L) return false
        return expectedBytes <= 0L || actualBytes == expectedBytes
    }
}
