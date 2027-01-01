package com.caihong.flashshell.data

/**
 * Windows 四步向导 · 分区分配（步骤 3–4）。
 *
 * 可分配空间 = 缩容后 userdata 尾扇区到 GPT last-usable 之间的未分配区。
 * 用户在这块空间里自选 ESP（260 MiB–1 GiB）与 Windows 分区（≥80 GiB），
 * 余量保持未分配（不建分区、不格式化），留给后续数据盘或回滚。
 */
object WindowsPartitionPlan {

    const val SECTOR_BYTES = 512L
    const val ALIGN_SECTORS = 2048L
    const val MIN_ESP_BYTES = 260L * 1024 * 1024
    const val MAX_ESP_BYTES = 1024L shl 20
    const val ESP_STEP_BYTES = 16L shl 20
    const val DEFAULT_ESP_BYTES = 512L shl 20
    const val MIN_WINDOWS_BYTES = WindowsSpacePlan.MIN_WINDOWS_BYTES
    const val WINDOWS_STEP_BYTES = 4L shl 30
    const val ESP_TYPE_CODE = "EF00"
    const val WINDOWS_TYPE_CODE = "0700"

    data class Layout(
        val allocatableBytes: Long,
        val espBytes: Long,
        val windowsBytes: Long,
    ) {
        val unallocatedBytes: Long get() = (allocatableBytes - espBytes - windowsBytes).coerceAtLeast(0L)
    }

    sealed class Verdict {
        data class Ok(val layout: Layout) : Verdict()
        data class Rejected(val reason: String) : Verdict()
    }

    fun verify(allocatableBytes: Long, espBytes: Long, windowsBytes: Long): Verdict {
        if (allocatableBytes < MIN_ESP_BYTES + MIN_WINDOWS_BYTES) {
            return Verdict.Rejected("可分配空间不足 80 GiB + ESP，请先回缩容页扩量")
        }
        if (espBytes < MIN_ESP_BYTES) return Verdict.Rejected("ESP 至少 260 MiB")
        if (espBytes > MAX_ESP_BYTES) return Verdict.Rejected("ESP 最多 1 GiB")
        if (windowsBytes < MIN_WINDOWS_BYTES) return Verdict.Rejected("Windows 分区至少 80 GiB")
        if (espBytes + windowsBytes > allocatableBytes) {
            return Verdict.Rejected("ESP + Windows 超出可分配空间")
        }
        return Verdict.Ok(Layout(allocatableBytes, espBytes, windowsBytes))
    }

    /** 起始可分配 LBA（userdata 尾扇区 + 1）与 GPT last-usable 扇区，算出两段 1 MiB 对齐的分区。 */
    data class Spans(
        val espFirstLba: Long,
        val espLastLba: Long,
        val windowsFirstLba: Long,
        val windowsLastLba: Long,
        val unallocatedFirstLba: Long,
        val unallocatedLastLba: Long,
        val unallocatedBytes: Long,
    )

    fun spans(firstFreeLba: Long, lastUsableLba: Long, layout: Layout): Spans? {
        if (layout.espBytes <= 0L || layout.windowsBytes <= 0L) return null
        val espFirst = alignUp(firstFreeLba)
        val espLast = espFirst + layout.espBytes / SECTOR_BYTES - 1
        val winFirst = alignUp(espLast + 1)
        val winLast = winFirst + layout.windowsBytes / SECTOR_BYTES - 1
        if (winLast > lastUsableLba) return null
        val unFirst = winLast + 1
        val unLast = lastUsableLba
        val unSectors = (unLast - unFirst + 1).coerceAtLeast(0L)
        return Spans(espFirst, espLast, winFirst, winLast, unFirst, unLast, unSectors * SECTOR_BYTES)
    }

    private fun alignUp(lba: Long): Long = ((lba + ALIGN_SECTORS - 1) / ALIGN_SECTORS) * ALIGN_SECTORS
}
