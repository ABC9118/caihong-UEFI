package com.caihong.flashshell.data

import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * F2FS 在线缩容算法（批2；PLAN-02 §2，移植自 xin1104/oneplus-pad-pro-macos
 * installer/f2fs_shrink.py，BSD-2-Clause-Patent）。
 *
 * 纯函数 + 只读解析，无 Android/Compose 依赖，JVM 可测。真机执行侧（ioctl、
 * fsync、GPT 改写）在 engine/ShrinkTransaction。
 *
 * 安全模型：
 * - 超级块只认 magic 0xF2F52010 且 log_blocksize==12（4096）；读不出 = 元数据
 *   加密锁定（MetadataLocked），拒绝一切缩容。
 * - 安全下界 = max(24GiB, used + max(4GiB, used/10))，再按 8MiB 向上取整。
 * - 区段对齐：内核按整区段（log_blocks_per_seg x segs_per_sec）回收空间，
 *   旧卷不足一个区段的尾数保留；ioctl 块数 = (limit - rem) / blksPerSec * blksPerSec。
 * - 无可信检查点计数时按全满处理，绝不把未知空间算作可释放空间。
 */
object F2fsShrink {

    const val BLOCK_SIZE = 4096
    const val ALIGN_8M = 8L shl 20
    const val MIN_ANDROID_BYTES = 24L shl 30
    const val MIN_HEADROOM_BYTES = 4L shl 30
    const val F2FS_MAGIC = 0xF2F52010L
    const val RAW_SUPER_HEAD_BYTES = 8192

    private const val SUPER_OFFSET = 1024
    private const val SUPER_BACKUP_OFFSET = 4096 + 1024

    /** 缩容失败原因（UI 层翻译；sealed 保证穷尽）。 */
    sealed class ShrinkError(message: String) : Exception(message) {
        class MetadataLocked : ShrinkError(
            "userdata 元数据加密锁定，无法读取明文超级块；需在已解锁 Recovery 操作",
        )

        class InvalidSuperblock : ShrinkError("F2FS 超级块截断或块大小不是 4096 字节")

        class InvalidTarget(targetBytes: Long) :
            ShrinkError("目标容量 $targetBytes 非法：须按 4096 对齐且 >= ${MIN_ANDROID_BYTES shr 30}GiB")

        class InsufficientSpace(detail: String) : ShrinkError("空间不足：$detail")

        class InvalidSegmentGeometry : ShrinkError("F2FS 区段几何无效，无法对齐")

        class NoShrinkNeeded : ShrinkError("当前卷容量已 <= 目标容量，无需缩容")
    }

    /** F2FS 超级块字段（只取缩容计算需要的子集；偏移按内核 f2fs.h on-disk 布局）。 */
    data class Superblock(
        val majorVer: Int,
        val minorVer: Int,
        val logBlocksize: Int,
        val logBlocksPerSeg: Int,
        val segsPerSec: Int,
        val blockCount: Long,
        val segmentCountMain: Long,
        val cpBlkaddr: Long,
    )

    /** 检查点计数：user_block_count / valid_block_count（4096 块单位）。 */
    data class CheckpointCounts(val userBlockCount: Long, val validBlockCount: Long)

    /** 检查点头部：version（可回绕 u64）+ 计数。 */
    data class Checkpoint(
        val version: Long,
        val userBlockCount: Long,
        val validBlockCount: Long,
    )

    /** 卷信息：探测结论（device 为块设备路径或 dm 映射路径）。 */
    data class VolumeInfo(
        val device: String,
        val blockCount: Long,
        val totalBytes: Long,
        val usedBytes: Long,
        val userBlockCount: Long,
        val validBlockCount: Long,
        val segmentCountMain: Long,
        val mappedDevice: String? = null,
    )

    /** 安全边界（部署页/缩容页共用）。 */
    data class SafeBounds(val minimum: Long, val maximum: Long, val target: Long)

    /** 解析超级块：主/备两处都试；magic 不符或截断 = ShrinkError。 */
    fun parseSuperblock(raw: ByteArray): Superblock {
        var sawMagic = false
        for (offset in intArrayOf(SUPER_OFFSET, SUPER_BACKUP_OFFSET)) {
            if (offset + SUPERBLOCK_HEADER_SIZE > raw.size) continue
            val magic = readU32(raw, offset)
            if (magic != F2FS_MAGIC) continue
            sawMagic = true
            val logBlocksize = readU32(raw, offset + OFF_LOG_BLOCKSIZE)
            if (logBlocksize != 12L) throw ShrinkError.InvalidSuperblock()
            return Superblock(
                majorVer = readU16(raw, offset + OFF_MAJOR_VER),
                minorVer = readU16(raw, offset + OFF_MINOR_VER),
                logBlocksize = logBlocksize.toInt(),
                logBlocksPerSeg = readU32(raw, offset + OFF_LOG_BLOCKS_PER_SEG).toInt(),
                segsPerSec = readU32(raw, offset + OFF_SEGS_PER_SEC).toInt(),
                blockCount = readU64(raw, offset + OFF_BLOCK_COUNT),
                segmentCountMain = readU32(raw, offset + OFF_SEGMENT_COUNT_MAIN),
                cpBlkaddr = readU64(raw, offset + OFF_CP_BLKADDR),
            )
        }
        if (sawMagic) throw ShrinkError.InvalidSuperblock()
        throw ShrinkError.MetadataLocked()
    }

    /**
     * 解析检查点头部前 24 字节：version / user_block_count / valid_block_count
     * （u64 LE x3，xin1104 checkpoint_counts 同款）。字段自相矛盾 = null。
     */
    fun parseCheckpoint(raw: ByteArray): Checkpoint? {
        if (raw.size < 24) return null
        val version = readU64(raw, 0)
        val user = readU64(raw, 8)
        val valid = readU64(raw, 16)
        if (user <= 0L || valid > user) return null
        return Checkpoint(version, user, valid)
    }

    /** 检查点版本号回绕比较：candidate 比 current 新 = 有符号差 > 0（等价于无符号差落在 (0, 2^63)）。 */
    fun isNewerCheckpoint(candidateVersion: Long, currentVersion: Long): Boolean =
        candidateVersion - currentVersion > 0L

    /** 由检查点计数推已用字节（valid_block_count × 4096）。 */
    fun usedBytesOf(counts: CheckpointCounts): Long = counts.validBlockCount * BLOCK_SIZE

    /** 安全下界（字节，8MiB 向上取整）：max(24GiB, used + max(4GiB, used/10))。 */
    fun minimumAndroidBytes(usedBytes: Long): Long {
        val floor = maxOf(MIN_ANDROID_BYTES, usedBytes + maxOf(MIN_HEADROOM_BYTES, usedBytes / 10))
        return (floor + ALIGN_8M - 1) / ALIGN_8M * ALIGN_8M
    }

    /**
     * 在线缩容 ioctl 目标块数（区段对齐）。
     *
     * @return ioctl 应写入的 4096 块数；当前卷已 <= 目标 = NoShrinkNeeded。
     * 返回值 = (limitBlocks - rem) / blksPerSec * blksPerSec，其中 rem 为旧卷不足一个
     * 区段的尾数（内核保留），最终卷容量 = 返回值*4096 + rem*4096 <= targetBytes。
     */
    fun computeOnlineResizeBlocks(
        sb: Superblock,
        targetBytes: Long,
        minBytes: Long? = null,
    ): Long {
        if (targetBytes < MIN_ANDROID_BYTES || targetBytes % BLOCK_SIZE != 0L) {
            throw ShrinkError.InvalidTarget(targetBytes)
        }
        val limitBlocks = targetBytes / BLOCK_SIZE
        val oldBlocks = sb.blockCount
        if (oldBlocks <= limitBlocks) throw ShrinkError.NoShrinkNeeded()
        val shift = sb.logBlocksPerSeg
        val segments = sb.segsPerSec
        if (shift < 0 || shift >= 32 || segments <= 0) throw ShrinkError.InvalidSegmentGeometry()
        val blksPerSec = (1L shl shift) * segments
        val rem = oldBlocks % blksPerSec
        val ioctlBlocks = (limitBlocks - rem) / blksPerSec * blksPerSec
        val finalBlocks = ioctlBlocks + rem
        if (ioctlBlocks <= 0 || ioctlBlocks >= oldBlocks || finalBlocks > limitBlocks) {
            throw ShrinkError.InvalidSegmentGeometry()
        }
        if (minBytes != null && finalBlocks * BLOCK_SIZE < minBytes) {
            throw ShrinkError.InsufficientSpace("区段对齐后卷容量低于安全下界 $minBytes 字节")
        }
        return ioctlBlocks
    }

    /**
     * 由超级块与已用字节推算最小可用 Android 容量（字节，8MiB 对齐）。
     * required = oldBlocks - userBlockCount + validBlockCount（保留已分配+有效数据）。
     */
    fun computeOnlineMinAndroidBytes(
        sb: Superblock,
        usedBytes: Long,
        userBlockCount: Long,
        reservedBlocks: Long = 0,
    ): Long {
        val oldBlocks = sb.blockCount
        val validBlocks = (usedBytes + BLOCK_SIZE - 1) / BLOCK_SIZE
        if (usedBytes < 0 || reservedBlocks < 0 || userBlockCount <= 0 ||
            userBlockCount > oldBlocks || validBlocks > userBlockCount
        ) {
            throw ShrinkError.InsufficientSpace("F2FS 检查点容量无效")
        }
        val required = oldBlocks - userBlockCount + validBlocks + reservedBlocks
        val minimum = maxOf(minimumAndroidBytes(usedBytes), required * BLOCK_SIZE + MIN_HEADROOM_BYTES)
        return (minimum + ALIGN_8M - 1) / ALIGN_8M * ALIGN_8M
    }

    /** 从卷信息 + 目标字节求安全边界。 */
    fun safeBounds(info: VolumeInfo, targetBytes: Long): SafeBounds {
        val minimum = minimumAndroidBytes(info.usedBytes)
        if (targetBytes < minimum) {
            throw ShrinkError.InsufficientSpace("目标 $targetBytes 字节低于安全下界 $minimum 字节")
        }
        if (targetBytes > info.totalBytes) {
            throw ShrinkError.InvalidTarget(targetBytes)
        }
        return SafeBounds(minimum = minimum, maximum = info.totalBytes, target = targetBytes)
    }

    /** 预缩容凭证（/proc/cmdline 跨引导阶段校验；xin1104 同款格式）。 */
    fun formatPreShrunkToken(shrunkBytes: Long, usedBytes: Long, rawHeadSha256: String): String {
        require(shrunkBytes >= 0 && usedBytes in 0..shrunkBytes)
        require(rawHeadSha256.length == 64 && rawHeadSha256.all { it.isDigit() || it.lowercaseChar() in 'a'..'f' })
        return "$shrunkBytes:$usedBytes:${rawHeadSha256.lowercase()}"
    }

    // ---- 字节读取（小端；raw 为块设备/文件读出缓冲区）----

    private const val SUPERBLOCK_HEADER_SIZE = 80
    private const val OFF_MAJOR_VER = 4
    private const val OFF_MINOR_VER = 6
    private const val OFF_LOG_BLOCKSIZE = 16
    private const val OFF_LOG_BLOCKS_PER_SEG = 20
    private const val OFF_SEGS_PER_SEC = 24
    private const val OFF_BLOCK_COUNT = 36
    private const val OFF_SEGMENT_COUNT_MAIN = 68
    private const val OFF_CP_BLKADDR = 76

    private fun readU16(raw: ByteArray, offset: Int): Int =
        ByteBuffer.wrap(raw, offset, 2).order(ByteOrder.LITTLE_ENDIAN).short.toInt() and 0xFFFF

    private fun readU32(raw: ByteArray, offset: Int): Long =
        ByteBuffer.wrap(raw, offset, 4).order(ByteOrder.LITTLE_ENDIAN).int.toLong() and 0xFFFFFFFFL

    private fun readU64(raw: ByteArray, offset: Int): Long =
        ByteBuffer.wrap(raw, offset, 8).order(ByteOrder.LITTLE_ENDIAN).long
}
