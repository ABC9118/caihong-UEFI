package com.caihong.flashshell.data

import java.util.Locale

/**
 * 分区页分组/几何纯函数（BC 批：分区页主体迁移；JVM 可测，无 compose/android 依赖）。
 *
 * 口径（延续批 B 读数单源）：
 * · 分组=HomeMath.typeGroup 四组（ESP/Windows/Android/其他），组序固定，组内按名称
 *   首字母不区分大小写排序（用户 2026-12-28 裁定：保留分类，分类内按首字母）；
 * · detail entry key=Partition#<分区号>（ShellApp rootOf=substringBefore('#') 根归属判定）；
 * · 地理条线段：root sgdisk 通道成功=真实起止扇区（GptEntry，index 对齐行）；回落=行尺寸
 *   线性映射（fixture 无逐行扇区几何，如实近似，调用方标注）；首隙/尾闲段=独立灰段
 *   （group=null）。行序=GPT LBA 升序（sgdisk 输出序=fixture 索引序假设，如实标注）。
 */
object PartitionGroups {

    data class RowGroup(val group: HomeMath.PartitionTypeGroup, val rows: List<PartitionRow>)

    private val NAME_ORDER = compareBy<PartitionRow>(
        { it.name.lowercase(Locale.ROOT) },
        { it.name },
        { it.id },
    )

    /** 四组归类（组序 Esp/Windows/Android/Other；空组省略；组内按名称首字母排序）。 */
    fun groupRows(rows: List<PartitionRow>): List<RowGroup> =
        HomeMath.PartitionTypeGroup.entries.map { g ->
            RowGroup(
                g,
                rows.filter { HomeMath.typeGroup(it.byName, it.name, it.typeCode) == g }
                    .sortedWith(NAME_ORDER),
            )
        }.filter { it.rows.isNotEmpty() }

    /** detail entry key（Partition#<分区号>；根归属 Partition=ShellApp Screen.Partition.name）。 */
    fun detailKeyOf(partitionIndex: Int): String = "Partition#$partitionIndex"

    /** 跨磁盘唯一 key（如 Partition#sde13）；避免六张 GPT 表重复使用 1..N。 */
    fun detailKeyOf(partitionId: String): String = "Partition#$partitionId"

    fun partitionIdOf(detailKey: String): String? =
        detailKey.substringAfter('#', "").takeIf { it.isNotBlank() }

    /** detail key→分区号（非法/缺失=null，调用方回落空态）。 */
    fun partitionIndexOf(detailKey: String): Int? =
        detailKey.substringAfter('#', "").toIntOrNull()

    /**
     * 地理条线段（盘扇区区间→色带；endSector 含端）。
     * · gpt 非空：行 index 与 GptEntry.index 对齐取真实起止扇区（缺口行跳过），
     *   首 usable 隙与盘尾闲段补灰段；
     * · gpt null：行尺寸线性映射到 [firstUsable, diskTotal-tail) 连续铺满（近似口径）。
     */
    fun lineSegments(
        rows: List<PartitionRow>,
        gpt: LivePartitionSource.GptSummary?,
        diskTotalSectors: Long,
        tailFreeSectors: Long,
        firstUsable: Long = PartitionFixture.FIRST_USABLE_SECTOR.toLong(),
    ): List<LineSegment> {
        if (diskTotalSectors <= firstUsable || rows.isEmpty()) return emptyList()
        val tail = tailFreeSectors.coerceAtLeast(0L)
        val lastUsable = diskTotalSectors - tail
        if (lastUsable <= firstUsable) return emptyList()
        val byIndex = rows.associateBy { it.index }
        val segments = mutableListOf<LineSegment>()
        val gptEntries = gpt?.entries?.sortedBy { it.index }
        if (gptEntries != null) {
            if (gptEntries.isNotEmpty() && gptEntries.first().startSector > firstUsable) {
                segments += LineSegment(firstUsable, gptEntries.first().startSector - 1L, null)
            }
            gptEntries.forEach { entry ->
                val row = byIndex[entry.index] ?: return@forEach
                segments += LineSegment(
                    entry.startSector,
                    entry.endSector,
                    HomeMath.typeGroup(row.byName, row.name, row.typeCode),
                    partitionIndex = row.index,
                    role = HomeMath.partRole(row.byName, row.name, row.typeCode),
                )
            }
            val lastEnd = gptEntries.maxOfOrNull { it.endSector } ?: (firstUsable - 1L)
            if (lastEnd < lastUsable - 1L) segments += LineSegment(lastEnd + 1L, lastUsable - 1L, null)
        } else {
            val totalBytes = rows.sumOf { it.sizeBytes }
            if (totalBytes <= 0L) return emptyList()
            val span = lastUsable - firstUsable
            val scale = span.toDouble() / totalBytes
            rows.forEach { row ->
                val width = (row.sizeBytes * scale).toLong().coerceIn(1L, span)
                segments += LineSegment(
                    cursor(segments, firstUsable),
                    cursor(segments, firstUsable) + width - 1L,
                    HomeMath.typeGroup(row.byName, row.name, row.typeCode),
                    partitionIndex = row.index,
                    role = HomeMath.partRole(row.byName, row.name, row.typeCode),
                )
            }
            val lastEnd = segments.maxOfOrNull { it.endSector } ?: (firstUsable - 1L)
            if (lastEnd < lastUsable - 1L) segments += LineSegment(lastEnd + 1L, lastUsable - 1L, null)
        }
        return segments
    }

    /**
     * by-name 总览轨：调用方传入去重后的物理分区，起止单位直接使用真实字节数。
     * 大小未知的行只占一个内部单位，再由 UI 的最小区段宽度保底，不能伪造容量。
     */
    fun byNameSegments(rows: List<PartitionRow>): List<LineSegment> =
        buildList {
            var cursor = 0L
            rows.forEach { row ->
                val weight = row.sizeBytes.coerceAtLeast(0L).coerceAtLeast(1L)
                add(
                    LineSegment(
                        startSector = cursor,
                        endSector = cursor + weight - 1L,
                        group = HomeMath.typeGroup(row.byName, row.name, row.typeCode),
                        partitionIndex = row.index,
                        role = HomeMath.partRole(row.byName, row.name, row.typeCode),
                    ),
                )
                cursor += weight
            }
        }

    private fun cursor(segments: List<LineSegment>, firstUsable: Long): Long =
        (segments.maxOfOrNull { it.endSector } ?: (firstUsable - 1L)) + 1L

    data class LineSegment(
        val startSector: Long,
        val endSector: Long,
        /** null=空闲段（灰）；非 null=类型组色。 */
        val group: HomeMath.PartitionTypeGroup?,
        val partitionIndex: Int? = null,
        val role: PartRole? = null,
    )
}
