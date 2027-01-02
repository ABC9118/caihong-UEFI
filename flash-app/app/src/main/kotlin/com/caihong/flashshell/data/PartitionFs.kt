package com.caihong.flashshell.data

/**
 * 分区文件系统魔数探测。输入是 `dd ... | od -A n -t x1 -v | tr -d ' \n'` 的十六进制串
 * （每分区首 8 KiB，足够覆盖 NTFS/FAT/ext 的签名位置）。
 */
object PartitionFs {
    private const val NTFS_OEM = "4e54534653202020" // "NTFS    " @ 0x03
    private const val FAT32_TYPE = "4641543332"     // "FAT32"   @ 0x52
    private const val EXT_MAGIC = "53ef"            // @ 0x438

    fun fromHex(hex: String): FsKind {
        val h = hex.trim().lowercase()
        if (h.isEmpty() || h.any { it !in '0'..'9' && it !in 'a'..'f' }) return FsKind.Unknown
        fun at(offsetBytes: Int, len: Int): String? {
            val start = offsetBytes * 2
            val end = start + len * 2
            return if (h.length >= end) h.substring(start, end) else null
        }
        if (at(3, 8) == NTFS_OEM) return FsKind.Ntfs
        if (at(82, 5) == FAT32_TYPE) return FsKind.Fat32
        if (at(0x438, 2) == EXT_MAGIC) return FsKind.Ext4
        return FsKind.Raw
    }
}
