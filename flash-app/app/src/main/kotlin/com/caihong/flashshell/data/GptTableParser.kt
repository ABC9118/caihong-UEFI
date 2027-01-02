package com.caihong.flashshell.data

/**
 * `sgdisk --print` 输出的解析与 Windows 推荐布局计算（纯函数，JVM 可测）。
 *
 * 真机事实：新分区不会出现在 /dev/block/by-name（要重启才有），所以 App 一律用
 * `/dev/block/sda<N>` 设备节点；N 从分区名（esp / windows / msr）反查。
 */
object GptTableParser {

    const val SECTOR_BYTES = 4096L
    const val ESP_SECTORS = 435200L      // 1.66 GiB
    const val MSR_SECTORS = 4096L        // 16 MiB
    const val LINUX_RESERVE_SECTORS = 15728640L // 60 GiB 留给 Linux
    const val ALIGN_SECTORS = 256L       // 1 MiB @ 4Kn

    data class Line(val index: Int, val start: Long, val end: Long, val code: String, val name: String) {
        val bytes: Long get() = (end - start + 1) * SECTOR_BYTES
    }

    private val rowRe = Regex("^\\s*(\\d+)\\s+(\\d+)\\s+(\\d+)\\s+[\\d.]+\\s*\\S+\\s+([0-9A-Fa-f]{4})\\s*(.*)$")
    private val diskRe = Regex("^Disk (/dev/block/\\S+):")
    private val lastUsableRe = Regex("last usable sector is (\\d+)")

    fun diskPath(text: String): String? = diskRe.find(text.trim())?.groupValues?.get(1)

    fun lastUsable(text: String): Long = lastUsableRe.find(text)?.groupValues?.get(1)?.toLong() ?: 0L

    fun lines(text: String): List<Line> = text.lineSequence().mapNotNull { raw ->
        val m = rowRe.find(raw) ?: return@mapNotNull null
        Line(m.groupValues[1].toInt(), m.groupValues[2].toLong(), m.groupValues[3].toLong(),
            m.groupValues[4], m.groupValues[5].trim())
    }.toList()

    fun findByName(text: String, name: String): Line? =
        lines(text).firstOrNull { it.name.equals(name, ignoreCase = true) }

    /** sda → /dev/block/sda17；mmcblk0 → /dev/block/mmcblk0p17。 */
    fun deviceNode(disk: String, index: Int): String =
        if (disk.contains("mmcblk") || disk.contains("nvme")) "$disk" + "p" + index else "$disk$index"

    /** userdata 之后到 last-usable 的未分配窗口（闭区间）。 */
    fun freeGapAfter(text: String, userdataName: String = "userdata"): LongRange? {
        val last = lastUsable(text)
        if (last <= 0L) return null
        val all = lines(text)
        val ud = all.firstOrNull { it.name.equals(userdataName, ignoreCase = true) } ?: return null
        var cur = ud.end + 1
        val after = all.filter { it.start >= cur }.sortedBy { it.start }
            .filter { it.end <= last }
        for (p in after) {
            if (p.start > cur) return cur..(p.start - 1)
            cur = maxOf(cur, p.end + 1)
        }
        return if (cur <= last) cur..last else null
    }

    /** 推荐布局：esp 1.66 GiB / msr 16 MiB / windows 占满（尾部留 60 GiB 给 Linux）。 */
    data class Span(val esp: LongRange, val msr: LongRange, val windows: LongRange, val free: LongRange?) {
        val windowsGiB: Double get() = (windows.last - windows.first + 1) * SECTOR_BYTES / 1073741824.0
    }

    fun recommended(firstFree: Long, lastUsable: Long): Span? {
        val espStart = alignUp(firstFree)
        val espEnd = espStart + ESP_SECTORS - 1
        val msrStart = alignUp(espEnd + 1)
        val msrEnd = msrStart + MSR_SECTORS - 1
        val winStart = alignUp(msrEnd + 1)
        val winEnd = lastUsable - LINUX_RESERVE_SECTORS
        if (winEnd <= winStart) return null
        return Span(
            esp = espStart..espEnd,
            msr = msrStart..msrEnd,
            windows = winStart..winEnd,
            free = (winEnd + 1)..lastUsable,
        )
    }

    fun alignUp(v: Long): Long = ((v + ALIGN_SECTORS - 1) / ALIGN_SECTORS) * ALIGN_SECTORS
}
