package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * F2fsShrink 单元测试（PLAN-02 §5）：超级块解析、安全下界、区段对齐。
 * 合成超级块布局与 xin1104 test_f2fs_lossless_shrink.py 对齐。
 */
class F2fsShrinkTest {

    private fun buildSuperblock(
        logBlocksPerSeg: Int = 9,
        segsPerSec: Int = 1,
        blockCount: Long = 120_000_000,
    ): ByteArray {
        val buf = ByteArray(8192) // 8KiB 足够覆盖主/备超级块
        for (start in intArrayOf(1024, 5120)) {
            // magic (offset 0)
            ByteBuffer.wrap(buf, start, 4).order(ByteOrder.LITTLE_ENDIAN).putInt(0xF2F52010.toInt())
            // major_ver (offset 4)
            ByteBuffer.wrap(buf, start + 4, 2).order(ByteOrder.LITTLE_ENDIAN).putShort(1)
            // minor_ver (offset 6)
            ByteBuffer.wrap(buf, start + 6, 2).order(ByteOrder.LITTLE_ENDIAN).putShort(15)
            // log_sectorsize (offset 8)
            ByteBuffer.wrap(buf, start + 8, 4).order(ByteOrder.LITTLE_ENDIAN).putInt(9)
            // log_sectors_per_block (offset 12)
            ByteBuffer.wrap(buf, start + 12, 4).order(ByteOrder.LITTLE_ENDIAN).putInt(3)
            // log_blocksize (offset 16)
            ByteBuffer.wrap(buf, start + 16, 4).order(ByteOrder.LITTLE_ENDIAN).putInt(12)
            // log_blocks_per_seg (offset 20)
            ByteBuffer.wrap(buf, start + 20, 4).order(ByteOrder.LITTLE_ENDIAN).putInt(logBlocksPerSeg)
            // segs_per_sec (offset 24)
            ByteBuffer.wrap(buf, start + 24, 4).order(ByteOrder.LITTLE_ENDIAN).putInt(segsPerSec)
            // secs_per_zone (offset 28)
            ByteBuffer.wrap(buf, start + 28, 4).order(ByteOrder.LITTLE_ENDIAN).putInt(1)
            // block_count (offset 40, 8 bytes)
            ByteBuffer.wrap(buf, start + 40, 8).order(ByteOrder.LITTLE_ENDIAN).putLong(blockCount)
            // segment_count_main (offset 72)
            ByteBuffer.wrap(buf, start + 72, 4).order(ByteOrder.LITTLE_ENDIAN).putInt((blockCount / 512 - 1024).toInt())
            // cp_blkaddr (offset 76)
            ByteBuffer.wrap(buf, start + 76, 4).order(ByteOrder.LITTLE_ENDIAN).putInt(512)
        }
        return buf
    }

    @Test
    fun parseSuperblockValid() {
        val raw = buildSuperblock()
        val sb = F2fsShrink.parseSuperblock(raw)
        assertEquals(1, sb.majorVer)
        assertEquals(15, sb.minorVer)
        assertEquals(12, sb.logBlocksize)
        assertEquals(9, sb.logBlocksPerSeg)
        assertEquals(1, sb.segsPerSec)
        assertEquals(120_000_000L, sb.blockCount)
        assertEquals(512L, sb.cpBlkaddr)
    }

    @Test
    fun parseSuperblockInvalidBlocksize() {
        val raw = buildSuperblock()
        // 破坏 log_blocksize (offset 16)
        ByteBuffer.wrap(raw, 1024 + 16, 4).order(ByteOrder.LITTLE_ENDIAN).putInt(13)
        assertThrows(F2fsShrink.ShrinkError.InvalidSuperblock::class.java) {
            F2fsShrink.parseSuperblock(raw)
        }
    }

    @Test
    fun parseSuperblockMetadataLocked() {
        val raw = ByteArray(8192) // 全零 = magic 不符
        assertThrows(F2fsShrink.ShrinkError.MetadataLocked::class.java) {
            F2fsShrink.parseSuperblock(raw)
        }
    }

    @Test
    fun minimumAndroidBytes() {
        // used = 0 -> max(24GiB, 0 + max(4GiB, 0)) = 24GiB
        assertEquals(24L shl 30, F2fsShrink.minimumAndroidBytes(0))
        // used = 30GiB -> max(24GiB, 30GiB + max(4GiB, 3GiB)) = 34GiB
        val used30 = 30L shl 30
        val expected = 34L shl 30
        assertEquals(expected, F2fsShrink.minimumAndroidBytes(used30))
        // used = 50GiB -> max(24GiB, 50GiB + max(4GiB, 5GiB)) = 55GiB
        val used50 = 50L shl 30
        val expected50 = 55L shl 30
        assertEquals(expected50, F2fsShrink.minimumAndroidBytes(used50))
    }

    @Test
    fun computeOnlineResizeBlocksSectionAligned() {
        val sb = F2fsShrink.parseSuperblock(buildSuperblock(blockCount = 120_000_000))
        val target = 64L shl 30 // 64GiB
        val blocks = F2fsShrink.computeOnlineResizeBlocks(sb, target)
        // blksPerSec = (1 << 9) * 1 = 512
        val blksPerSec = 512
        val rem = 120_000_000L % blksPerSec
        val expected = (target / 4096 - rem) / blksPerSec * blksPerSec
        assertEquals(expected, blocks)
        // 最终容量 = blocks + rem <= target / 4096
        val finalBlocks = blocks + rem
        assert(finalBlocks <= target / 4096)
        assert(finalBlocks + blksPerSec > target / 4096)
    }

    @Test
    fun computeOnlineResizeBlocksNoShrinkNeeded() {
        val sb = F2fsShrink.parseSuperblock(buildSuperblock(blockCount = 10_000_000)) // ~38GiB
        val target = 50L shl 30 // 50GiB > 当前卷 ~38GiB
        assertThrows(F2fsShrink.ShrinkError.NoShrinkNeeded::class.java) {
            F2fsShrink.computeOnlineResizeBlocks(sb, target)
        }
    }

    @Test
    fun computeOnlineResizeBlocksInvalidTarget() {
        val sb = F2fsShrink.parseSuperblock(buildSuperblock())
        // target < 24GiB
        assertThrows(F2fsShrink.ShrinkError.InvalidTarget::class.java) {
            F2fsShrink.computeOnlineResizeBlocks(sb, 10L shl 30)
        }
        // target 不对齐
        assertThrows(F2fsShrink.ShrinkError.InvalidTarget::class.java) {
            F2fsShrink.computeOnlineResizeBlocks(sb, (24L shl 30) + 1)
        }
    }

    @Test
    fun computeOnlineMinAndroidBytes() {
        val sb = F2fsShrink.parseSuperblock(buildSuperblock(blockCount = 120_000_000))
        val used = 48L shl 30 // 48GiB
        val userBlocks = 120_000_000L - (2L shl 30) / 4096 // 留出 2GiB
        val reserved = 32769L
        val min = F2fsShrink.computeOnlineMinAndroidBytes(sb, used, userBlocks, reserved)
        // 期望值来自 xin1104 测试：54GiB + 17 * 8MiB
        val expected = (54L shl 30) + 17 * (8L shl 20)
        assertEquals(expected, min)
    }

    @Test
    fun safeBoundsValid() {
        val info = F2fsShrink.VolumeInfo(
            device = "/dev/block/by-name/userdata",
            blockCount = 120_000_000,
            totalBytes = 120_000_000L * 4096,
            usedBytes = 48L shl 30,
            userBlockCount = 120_000_000,
            validBlockCount = 12_000_000,
            segmentCountMain = 233351,
        )
        val target = 64L shl 30
        val bounds = F2fsShrink.safeBounds(info, target)
        // 48GiB used -> min = max(24GiB, 48GiB + max(4GiB, 4.8GiB)) = 52.8GiB, 8MiB aligned
        val expectedMin = F2fsShrink.minimumAndroidBytes(48L shl 30)
        assertEquals(expectedMin, bounds.minimum)
        assertEquals(info.totalBytes, bounds.maximum)
        assertEquals(target, bounds.target)
    }

    @Test
    fun safeBoundsInvalidTarget() {
        val info = F2fsShrink.VolumeInfo(
            device = "/dev/block/by-name/userdata",
            blockCount = 120_000_000,
            totalBytes = 120_000_000L * 4096, // ~444 GiB
            usedBytes = 48L shl 30,
            userBlockCount = 120_000_000,
            validBlockCount = 12_000_000,
            segmentCountMain = 233351,
        )
        // target < minimum
        assertThrows(F2fsShrink.ShrinkError.InsufficientSpace::class.java) {
            F2fsShrink.safeBounds(info, 20L shl 30)
        }
        // target > total
        assertThrows(F2fsShrink.ShrinkError.InvalidTarget::class.java) {
            F2fsShrink.safeBounds(info, 500L shl 30) // 500GiB > ~444GiB total
        }
    }

    @Test
    fun formatPreShrunkToken() {
        val sha = "a".repeat(64)
        val token = F2fsShrink.formatPreShrunkToken(100L shl 30, 50L shl 30, sha)
        assertEquals("107374182400:53687091200:$sha", token)
    }
}
