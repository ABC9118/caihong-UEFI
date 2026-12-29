package com.caihong.flashshell.data

/**
 * 首页分区带的显示权重。真实占比仍用于数据解释；极小分区在视觉上保底，
 * 归一化后约 0.26%-0.4%，宽屏下约 2-5dp；不再像旧 3.5% 保底那样扭曲大分区比例。
 */
object HomeBandMath {
    fun displayFractions(
        bytes: List<Long>,
        minimumShare: Float = 0.004f,
    ): List<Float> {
        if (bytes.isEmpty()) return emptyList()
        val safe = bytes.map { it.coerceAtLeast(0L).toFloat() }
        val total = safe.sum()
        if (total <= 0f) return List(bytes.size) { 1f / bytes.size }

        val raw = safe.map { it / total }
        val effectiveMinimum = minimumShare.coerceIn(0f, 0.92f / bytes.size)
        val widened = raw.map { it.coerceAtLeast(effectiveMinimum) }
        val widenedTotal = widened.sum()
        return widened.map { it / widenedTotal }
    }
}
