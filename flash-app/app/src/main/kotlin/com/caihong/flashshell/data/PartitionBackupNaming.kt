package com.caihong.flashshell.data

/**
 * 分区备份的 SAF 命名口径（纯 Kotlin，JVM 可测）。
 *
 * 用户裁定（2026-12-28）：备份文件必须是 raw disk image，后缀固定 `.img`，
 * 不是 `.image`、`.bin` 或 `.img.bin`。`application/x-raw-disk-image` 在
 * Android MIME 映射里补 `.img`；同时把 `<别名>.img` 作为建议文件名传入，
 * 部分内容提供器仍会改写扩展名，因此保存后还需用实际显示名核对并回写重命名。
 */
object PartitionBackupNaming {
    const val MIME = "application/x-raw-disk-image"

    fun suggestedName(alias: String): String = "$alias.img"

    fun desiredName(alias: String): String = "$alias.img"

    fun hasImgSuffix(displayName: String): Boolean =
        displayName.trim().endsWith(".img", ignoreCase = true)

    /** 实际显示名不是 `<别名>.img`（大小写不敏感）时需要重命名。 */
    fun needsRename(displayName: String?, alias: String): Boolean {
        val actual = displayName?.trim().orEmpty()
        return !actual.equals(desiredName(alias), ignoreCase = true)
    }
}
