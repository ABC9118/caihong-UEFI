package com.caihong.flashshell.data

import java.io.File
import java.io.RandomAccessFile
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * 离线 SYSTEM 注册表 hive 的最小读写器（只为 Windows 引导状态机服务）。
 *
 * regf 事实（详见 docs/windows-install-desktop-20270102.md）：
 * · DWORD 值内联在 vk 记录 +8（vk 签名 +0，namelen +2，data_size +4，data/off +8，type +12）；
 * · REG_SZ 的 data 在独立 data 格：vk+8 是相对首个 hbin(0x1000) 的偏移，字符串在+4；
 * · 只有干净 hive（seq1==seq2）才能改；改完必须删 SYSTEM.LOG1/2，否则回放吃补丁；
 *   脏 hive 删 LOG → winload 拒载 0xc000014c。
 */
class SystemHive(private val file: File) {

    class HiveError(message: String) : Exception(message)

    private fun fail(message: String): Nothing = throw HiveError(message)

    private fun readAll(): ByteArray = file.readBytes()

    fun seq(): Pair<Int, Int> {
        val b = readAll()
        return ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).let { it.getInt(4) to it.getInt(8) }
    }

    fun isClean(): Boolean = seq().let { it.first == it.second }

    private fun vkOffsetOf(bytes: ByteArray, name: String, fromAt: Int = 0): Int {
        val needle = name.toByteArray(Charsets.US_ASCII)
        var from = fromAt
        while (true) {
            val i = indexOf(bytes, needle, from)
            if (i < 20) return -1
            val vk = i - 20
            if (bytes[vk] == 'v'.code.toByte() && bytes[vk + 1] == 'k'.code.toByte()) return vk
            from = i + 1
        }
    }

    private fun indexOf(bytes: ByteArray, needle: ByteArray, from: Int): Int {
        outer@ for (i in from..bytes.size - needle.size) {
            for (j in needle.indices) if (bytes[i + j] != needle[j]) continue@outer
            return i
        }
        return -1
    }

    fun readDwordAfter(name: String, after: String): Int? {
        val b = readAll()
        val anchor = indexOf(b, after.toByteArray(Charsets.US_ASCII), 0)
        if (anchor < 0) return null
        val vk = vkOffsetOf(b, name, anchor)
        if (vk < 0) return null
        return ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).getInt(vk + 8)
    }

    fun setDwordAfter(name: String, after: String, value: Int) {
        val b = readAll()
        val anchor = indexOf(b, after.toByteArray(Charsets.US_ASCII), 0)
        if (anchor < 0) fail("hive anchor not found: $after")
        val vk = vkOffsetOf(b, name, anchor)
        if (vk < 0) fail("hive value not found after $after: $name")
        ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).putInt(vk + 8, value)
        writeAll(b)
    }

    fun readDword(name: String): Int? {
        val b = readAll()
        val vk = vkOffsetOf(b, name)
        if (vk < 0) return null
        return ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).getInt(vk + 8)
    }

    fun readString(name: String): String? {
        val b = readAll()
        val vk = vkOffsetOf(b, name)
        if (vk < 0) return null
        val len = ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).getInt(vk + 4) and 0x7FFFFFFF
        val off = ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).getInt(vk + 8)
        val start = 0x1000 + off + 4
        if (start + len > b.size) return null
        return String(b, start, len, Charsets.UTF_16LE).substringBefore('\u0000')
    }

    /** 改 DWORD（内联）。 */
    fun setDword(name: String, value: Int) {
        val b = readAll()
        val vk = vkOffsetOf(b, name) ?: fail("hive value not found: $name")
        ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).putInt(vk + 8, value)
        writeAll(b)
    }

    /** 原位改写 REG_SZ（同长度或更短，零填充）。 */
    fun setStringInPlace(name: String, value: String) {
        val b = readAll()
        val vk = vkOffsetOf(b, name) ?: fail("hive value not found: $name")
        val len = ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).getInt(vk + 4) and 0x7FFFFFFF
        val off = ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).getInt(vk + 8)
        val start = 0x1000 + off + 4
        val raw = (value + "\u0000").toByteArray(Charsets.UTF_16LE)
        if (raw.size > len) fail("value too long for in-place edit: $name (${raw.size} > $len)")
        for (i in 0 until len) b[start + i] = if (i < raw.size) raw[i] else 0
        writeAll(b)
    }

    /** 改完写回并删事务日志（必须在干净 hive 上做）。 */
    private fun writeAll(b: ByteArray) {
        file.writeBytes(b)
        deleteLogs()
    }

    fun deleteLogs() {
        File(file.parentFile, "${file.name}.LOG1").delete()
        File(file.parentFile, "${file.name}.LOG2").delete()
    }

    /** 把「已知好」的 hive 快照整个写回（用于 0xc0000001 / 0xc000014c 救援）。 */
    fun restoreFrom(snapshot: File) {
        snapshot.copyTo(file, overwrite = true)
        deleteLogs()
    }
}
