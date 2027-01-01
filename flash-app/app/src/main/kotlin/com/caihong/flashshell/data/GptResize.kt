package com.caihong.flashshell.data

/**
 * GPT 缩容计算（批2 补全；PLAN-02 §3）。
 *
 * 纯函数，JVM 可测：由 by-name 解析出的块节点（sda58 / mmcblk0p58）与
 * `sgdisk --print` 输出定位 userdata 分区条目，并算出缩容后的新尾扇区。
 *
 * 安全模型：
 * - 只缩不扩：新尾扇区必须严格小于旧尾扇区；分区首扇区不动。
 * - 名称与分区号双核对：GPT 中按 GPT 名称匹配到的条目号必须等于设备节点号，
 *   不符 = 拒绝改写（宁可不缩，不在错误的盘/分区上动 GPT）。
 * - 新尾扇区不越过 GPT 可用区上界；扇区尺寸取 GPT 头报告值（本机 4096）。
 */
object GptResize {

    /** userdata GPT 条目引用（分区号、起止扇区、类型码、扇区字节）。 */
    data class PartitionRef(
        val disk: String,
        val number: Int,
        val name: String,
        val typeCode: String,
        val firstLba: Long,
        val lastLba: Long,
        val sectorBytes: Long,
        val lastUsableLba: Long,
    )

    sealed class GptError(message: String) : Exception(message) {
        class UnparsableDeviceNode(val node: String) :
            GptError("无法解析 userdata 设备节点：$node")

        class PartitionMissing(val alias: String, val number: Int?) :
            GptError("GPT 中未找到名为 $alias 的分区条目（设备节点分区号 $number）")

        class PartitionMismatch(val alias: String, val expectedNumber: Int, val actualNumber: Int) :
            GptError("GPT 名称 $alias 位于分区 $actualNumber，与设备节点分区号 $expectedNumber 不符")

        class InvalidVolumeSize(val bytes: Long) :
            GptError("缩容后卷容量非法：$bytes 字节")

        class NotAShrink(val oldLastLba: Long, val newLastLba: Long) :
            GptError("新尾扇区 $newLastLba 未小于旧尾扇区 $oldLastLba，拒绝改写")

        class BeyondUsable(val newLastLba: Long, val usable: Long) :
            GptError("新尾扇区 $newLastLba 越过 GPT 可用区上界 $usable")
    }

    private val DEVICE_NODE_RE = Regex("^/dev/block/((?:sd[a-z]+|mmcblk\\d+|nvme\\d+n\\d+))p?(\\d+)$")
    private val GUID_RE = Regex("^[0-9A-Fa-f]{8}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{12}$")
    private val TYPE_CODE_RE = Regex("^[0-9A-Fa-f]{4}$")

    /** `/dev/block/sda58` → (sda, 58)；`/dev/block/mmcblk0p58` → (mmcblk0, 58)。 */
    fun parseDeviceNode(nodePath: String): Pair<String, Int>? {
        val m = DEVICE_NODE_RE.matchEntire(nodePath.trim()) ?: return null
        val number = m.groupValues[2].toIntOrNull() ?: return null
        if (number <= 0) return null
        return m.groupValues[1] to number
    }

    /**
     * 在 GPT 摘要中定位 userdata 条目。
     *
     * @param deviceNumber by-name 解析出的设备节点分区号（可空：解析失败时退化为按名称定位）。
     */
    fun resolveTarget(
        gpt: LivePartitionSource.GptSummary,
        disk: String,
        alias: String,
        deviceNumber: Int?,
    ): PartitionRef {
        val byName = gpt.entries.firstOrNull { it.name.trim().equals(alias, ignoreCase = true) }
            ?: throw GptError.PartitionMissing(alias, deviceNumber)
        if (deviceNumber != null && byName.index != deviceNumber) {
            throw GptError.PartitionMismatch(alias, deviceNumber, byName.index)
        }
        return PartitionRef(
            disk = disk,
            number = byName.index,
            name = byName.name.trim(),
            typeCode = byName.code.uppercase(),
            firstLba = byName.startSector,
            lastLba = byName.endSector,
            sectorBytes = gpt.sectorBytes,
            lastUsableLba = gpt.lastUsableSector,
        )
    }

    /**
     * 新尾扇区 = 首扇区 + ceil(卷字节 / GPT 扇区字节) - 1。
     * 必须严格小于旧尾扇区、且不越过 GPT 可用区上界。
     */
    fun newLastLba(ref: PartitionRef, finalVolumeBytes: Long): Long {
        if (finalVolumeBytes <= 0 || finalVolumeBytes % F2fsShrink.BLOCK_SIZE != 0L) {
            throw GptError.InvalidVolumeSize(finalVolumeBytes)
        }
        if (ref.sectorBytes <= 0) throw GptError.InvalidVolumeSize(finalVolumeBytes)
        val sectors = (finalVolumeBytes + ref.sectorBytes - 1) / ref.sectorBytes
        val newLast = ref.firstLba + sectors - 1
        if (newLast < ref.firstLba || newLast >= ref.lastLba) {
            throw GptError.NotAShrink(ref.lastLba, newLast)
        }
        if (ref.lastUsableLba > 0 && newLast > ref.lastUsableLba) {
            throw GptError.BeyondUsable(newLast, ref.lastUsableLba)
        }
        return newLast
    }

    /** `sgdisk --info=N` 输出里的唯一 GUID（保留原值，改写时回写，避免引用 GUID 的配置失配）。 */
    fun parsePartitionGuid(infoOutput: String): String? {
        val line = infoOutput.lineSequence()
            .map { it.trim() }
            .firstOrNull { it.startsWith("Partition unique GUID:", ignoreCase = true) }
            ?: return null
        val token = line.substringAfter(":").trim().substringBefore(' ')
        return token.takeIf { GUID_RE.matches(it) }
    }

    /** sgdisk 类型码形态守卫（`0700` 这类 4 位十六进制）。 */
    fun isValidTypeCode(code: String): Boolean = TYPE_CODE_RE.matches(code)

    /** GPT 分区名白名单（1..36 字符，无空白/引号/元字符）。 */
    fun isValidPartitionName(name: String): Boolean =
        name.length in 1..36 && name.all { it.isLetterOrDigit() || it == '_' || it == '-' || it == '.' }
}
