package com.caihong.flashshell.data

/**
 * 分区 fixture（脱敏口径：只含尺寸/名称/类型码，无 GUID/序列号）。
 *
 * 数据源 [实测]：
 * · 尺寸 = 设备 /proc/partitions 实测（1024B 块 × 1024，见 USER-out.txt L111-128）；
 * · sda1–17 名称/类型码 = 2026-12-28 真机 sgdisk --print 校准；
 * · 本对象仅是 sda 的离线回落，分区页 live 路径会逐盘读取全部六张 GPT。
 */
data class PartitionRow(
    val index: Int,
    val name: String,
    val sizeBytes: Long,
    val typeCode: String,
    val byName: String?,
    val note: String?,
    val disk: String = "sda",
    val partitionNumber: Int = index,
    val aliases: List<String> = listOfNotNull(byName),
    val idOverride: String? = null,
    val physicalTarget: String = "$disk$partitionNumber",
    val filesystem: String? = null,
) {
    /** 跨磁盘唯一标识；不同 GPT 表的同名序号不再冲突。 */
    val id: String get() = idOverride ?: "$disk$partitionNumber"
}

object PartitionFixture {
    const val SECTOR_BYTES = 4096
    const val DISK_TOTAL_SECTORS = 123786240 // 472.2 GiB
    const val DISK_FREE_TAIL_SECTORS = 82655 // 322.9 MiB 盘尾空闲
    const val FIRST_USABLE_SECTOR = 6
    const val LAST_USABLE_SECTOR = 123786234

    private fun blk(blocks: Long): Long = blocks * 1024L

    val PARTITIONS: List<PartitionRow> = listOf(
        PartitionRow(1, "ssd", blk(8), "A02C", "ssd", "设备标识与 SSD 信息分区"),
        PartitionRow(2, "persist", blk(32768), "A026", "persist", "持久化校准与设备参数保护区"),
        PartitionRow(3, "misc", blk(1024), "A01F", "misc", "启动控制与恢复指令小分区"),
        PartitionRow(4, "keystore", blk(512), "A02D", "keystore", "旧式密钥存储分区"),
        PartitionRow(5, "frp", blk(512), "FFFF", "frp", "恢复出厂保护状态分区"),
        PartitionRow(6, "vbmeta_system_a", blk(64), "FFFF", "vbmeta_system_a", "system 验证启动元数据（A 槽）"),
        PartitionRow(7, "vbmeta_system_b", blk(64), "FFFF", "vbmeta_system_b", "system 验证启动元数据（B 槽）"),
        PartitionRow(8, "vbmeta_vendor_a", blk(64), "FFFF", "vbmeta_vendor_a", "vendor 验证启动元数据（A 槽）"),
        PartitionRow(9, "vbmeta_vendor_b", blk(64), "FFFF", "vbmeta_vendor_b", "vendor 验证启动元数据（B 槽）"),
        PartitionRow(10, "metadata", blk(65536), "FFFF", "metadata", "Android 元数据、加密与恢复状态分区"),
        PartitionRow(11, "rawdump", blk(262144), "A01C", "rawdump", "调试与原始转储分区"),
        PartitionRow(12, "splash_odm", blk(33424), "FFFF", "splash_odm", "ODM 开机画面与品牌资源"),
        PartitionRow(13, "super", blk(14680064), "FFFF", "super", "14.0 GiB"),
        PartitionRow(14, "userdata", blk(321745088), "A03A", "userdata", "306.8 GiB（已雕刻；dm 加密层）"),
        PartitionRow(15, "esp", blk(1048576), "EF00", "esp", "1 GiB FAT32（空 ESP）"),
        PartitionRow(16, "msr", blk(16384), "FFFF", "msr", "16 MiB"),
        PartitionRow(17, "windows", blk(156928000), "0700", "windows", "149.7 GiB NTFS（4Kn BPB）"),
    )

    val TOTAL_BYTES: Long = DISK_TOTAL_SECTORS.toLong() * SECTOR_BYTES

    /** windows 卷 BPB 三证（sda17 直读实测，探测报告 §3）。 */
    object WindowsVolume {
        const val BYTES_PER_SECTOR = 4096 // 4Kn BPB 实锤
        const val SECTORS_PER_CLUSTER = 4096 / 4096 // 4KiB 簇
        const val TOTAL_SECTORS = 39059455 // = 159.99 GB 卷虚拟尺寸
        const val TAIL_MARGIN_BYTES = 674L * 1024 * 1024 // 卷内尾余量
        const val READ_CHANNEL = "ntfs-3g 工具集直读（ntfs3 内核驱动本设备不可用，闸门实锤）"
        const val TOTAL_SUMMARY = "149.7 GiB（NTFS 4Kn BPB）"
        const val TAIL_MARGIN_SUMMARY = "674 MB"
        const val STATUS_SUMMARY = "fixture（真实 App 走 ntfs-3g 直读免挂载）"
    }

    /** 盘级摘要（sgdisk 实测口径）。 */
    object Disk {
        const val TOTAL_SUMMARY = "472.2 GiB（123,786,240 × 4KiB 扇区）"
        const val PART_COUNT_SUMMARY = "sda 17；整机 6 张表共 142 个物理分区"
        const val TAIL_FREE_SUMMARY = "322.9 MiB"
        const val GPT_SUMMARY = "主表 LBA2；first usable 6；读取通道 sgdisk --print/--verify"
    }

    /** 设备身份（口径页=型号锁描述串，非 OPD 编号；探测报告 §1.1 终裁）。 */
    object Device {
        const val MODEL = "OnePlus Pad Pro 512GB (SM8650, caihong)"
        const val ANDROID = "Android 17 (API 36)"
        const val ROOT = "KernelSU 3.0.0"
        const val DATA_AVAIL = "208G"
        const val CPU = "8 核"
        const val MEM = "16GB"
        const val BY_NAME_NODES = 144
    }
}
