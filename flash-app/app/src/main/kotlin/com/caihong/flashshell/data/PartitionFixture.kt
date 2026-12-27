package com.caihong.flashshell.data

/**
 * 分区 fixture（脱敏口径：只含尺寸/名称/类型码，无 GUID/序列号）。
 *
 * 数据源 [实测]：
 * · 尺寸 = 设备 /proc/partitions 实测（1024B 块 × 1024，见 USER-out.txt L111-128）；
 * · 名称/类型码 13–17 = sgdisk --print 实测（ANDROID-APP-DEVICE-PROBE §3）；
 * · sda1–12 名称/类型码未核 —— 如实标注，不编造。
 */
data class PartitionRow(
    val index: Int,
    val name: String,
    val sizeBytes: Long,
    val typeCode: String,
    val byName: String?,
    val note: String?,
)

object PartitionFixture {
    const val SECTOR_BYTES = 4096
    const val DISK_TOTAL_SECTORS = 123786240 // 472.2 GiB
    const val DISK_FREE_TAIL_SECTORS = 82655 // 322.9 MiB 盘尾空闲
    const val FIRST_USABLE_SECTOR = 6
    const val LAST_USABLE_SECTOR = 123786234

    private fun blk(blocks: Long): Long = blocks * 1024L

    val PARTITIONS: List<PartitionRow> = listOf(
        PartitionRow(1, "oem01（名称未核）", blk(8), "—", null, "尺寸实测；名称/类型码未核"),
        PartitionRow(2, "oem02（名称未核）", blk(32768), "—", null, "32 MiB；名称/类型码未核"),
        PartitionRow(3, "oem03（名称未核）", blk(1024), "—", null, "1 MiB；名称/类型码未核"),
        PartitionRow(4, "oem04（名称未核）", blk(512), "—", null, "名称/类型码未核"),
        PartitionRow(5, "oem05（名称未核）", blk(512), "—", null, "名称/类型码未核"),
        PartitionRow(6, "oem06（名称未核）", blk(64), "—", null, "名称/类型码未核"),
        PartitionRow(7, "oem07（名称未核）", blk(64), "—", null, "名称/类型码未核"),
        PartitionRow(8, "oem08（名称未核）", blk(64), "—", null, "名称/类型码未核"),
        PartitionRow(9, "oem09（名称未核）", blk(64), "—", null, "名称/类型码未核"),
        PartitionRow(10, "oem10（名称未核）", blk(65536), "—", null, "64 MiB；名称/类型码未核"),
        PartitionRow(11, "oem11（名称未核）", blk(262144), "—", null, "256 MiB；名称/类型码未核"),
        PartitionRow(12, "oem12（名称未核）", blk(33424), "—", null, "名称/类型码未核"),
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
        const val PART_COUNT_SUMMARY = "17（sgdisk --print 权威）"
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
