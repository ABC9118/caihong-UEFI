package com.caihong.flashshell.data

/**
 * 首页分区带的显示权重。真实占比仍用于数据解释；极小分区在视觉上保底，
 * 避免 1 GiB 的 ESP 在 472 GiB 盘上缩成不可见的一像素。
 */
object HomeBandMath {
    fun displayFractions(
        bytes: List<Long>,
        minimumShare: Float = 0.035f,
    ): List<Float> {
        if (bytes.isEmpty()) return emptyList()
        val safe = bytes.map { it.coerceAtLeast(0L).toFloat() }
        val total = safe.sum()
        if (total <= 0f) return List(bytes.size) { 1f / bytes.size }

        val raw = safe.map { it / total }
        val effectiveMinimum = minimumShare.coerceIn(0f, 0.8f / bytes.size)
        val widened = raw.map { it.coerceAtLeast(effectiveMinimum) }
        val widenedTotal = widened.sum()
        return widened.map { it / widenedTotal }
    }
}
