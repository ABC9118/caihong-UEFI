package com.caihong.flashshell.data

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.zip.CRC32

/**
 * CHSB2 请求页（合体 boot；与 tools/combined-boot/combine_caihong_boot.py 同协议）。
 *
 * 64 字节记录：[0..4) magic 'CHSB'、[4..8) version=2、[8..12) size=64、
 * [12..16) target（0=Android 1=UEFI）、[16..24) seq（u64，掩码 0x7FFF...）、
 * [24..40) generation（FD sha256 前 16 字节）、[40..44) crc32（计算时本字段置零）、
 * [44..64) reserved 全零。整页 4KiB，其余零。
 */
object BootRequestPage {

    const val PAGE_SIZE = 4096
    const val RECORD_SIZE = 64
    const val MAGIC = 0x43485342 // 'CHSB'
    const val VERSION = 2
    const val TARGET_ANDROID = 0
    const val TARGET_UEFI = 1
    const val SEQ_MASK = 0x7FFFFFFFFFFFFFFFL
    const val BOOT_PAGE_LBA_4K = 9201L // 0x23F1000 / 4096

    data class Record(
        val target: Int,
        val seq: Long,
        val generation: ByteArray,
    ) {
        override fun equals(other: Any?): Boolean =
            other is Record && target == other.target && seq == other.seq &&
                generation.contentEquals(other.generation)

        override fun hashCode(): Int = (target * 31 + seq.hashCode()) * 31 + generation.contentHashCode()
    }

    private fun crcOf(record: ByteArray): Long {
        val copy = record.copyOf()
        for (i in 40 until 44) copy[i] = 0
        val crc = CRC32()
        crc.update(copy, 0, RECORD_SIZE)
        return crc.value
    }

    /** 编码 64B 记录。 */
    fun encode(record: Record): ByteArray {
        require(record.generation.size == 16) { "generation must be 16 bytes" }
        require(record.target == TARGET_ANDROID || record.target == TARGET_UEFI) { "invalid target" }
        val buf = ByteBuffer.allocate(RECORD_SIZE).order(ByteOrder.LITTLE_ENDIAN)
        buf.putInt(MAGIC)
        buf.putInt(VERSION)
        buf.putInt(RECORD_SIZE)
        buf.putInt(record.target)
        buf.putLong(record.seq and SEQ_MASK)
        buf.put(record.generation)
        buf.putInt(0)
        buf.position(44)
        buf.put(ByteArray(20))
        val out = buf.array()
        val crc = crcOf(out)
        ByteBuffer.wrap(out, 40, 4).order(ByteOrder.LITTLE_ENDIAN).putInt(crc.toInt())
        return out
    }

    /** 解码并校验；magic/版本/大小/CRC 任一不符 = null（调用方回落 Android 默认）。 */
    fun decode(raw: ByteArray): Record? {
        if (raw.size < RECORD_SIZE) return null
        val rec = raw.copyOfRange(0, RECORD_SIZE)
        val buf = ByteBuffer.wrap(rec).order(ByteOrder.LITTLE_ENDIAN)
        if (buf.getInt(0) != MAGIC) return null
        if (buf.getInt(4) != VERSION) return null
        if (buf.getInt(8) != RECORD_SIZE) return null
        val stored = buf.getInt(40).toLong() and 0xFFFFFFFFL
        if (stored != crcOf(rec)) return null
        val target = buf.getInt(12)
        if (target != TARGET_ANDROID && target != TARGET_UEFI) return null
        val seq = buf.getLong(16) and SEQ_MASK
        val gen = rec.copyOfRange(24, 40)
        return Record(target, seq, gen)
    }

    /** 旧记录有效 → 保留 generation 且 seq+1；无效/空页 → generation 取 FD sha256 前 16B，seq=1。 */
    fun nextRecord(old: ByteArray?, fdSha256: ByteArray, target: Int): Record {
        val prev = old?.let { decode(it) }
        val gen = prev?.generation ?: fdSha256.copyOfRange(0, 16)
        val seq = prev?.seq?.plus(1)?.and(SEQ_MASK) ?: 1L
        return Record(target, seq, gen)
    }

    /** 4KiB 整页（记录 + 零填充）。 */
    fun page(record: Record): ByteArray =
        encode(record).let { it + ByteArray(PAGE_SIZE - it.size) }
}
