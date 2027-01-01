package com.caihong.flashshell.data

/**
 * 缩容前置护栏（批2；PLAN-02 §2「任一不符 = 中止，保持原盘不动」）。
 *
 * 纯函数，JVM 可测；设备取值由 engine/GuardrailProbe 采集后传入。
 * 六项护栏，全部通过才允许进入缩容事务：
 * 1. 电量：充电中 ≥15%，放电 ≥30%；
 * 2. 活动槽：ro.boot.slot_suffix 必须解析为 a/b；
 * 3. 解锁态：bootloader 未锁（属性证据明确为 unlocked）；
 * 4. OTA 快照：无未合并完成的动态分区快照（且状态可确认）；
 * 5. holders：userdata 块设备最多挂一个 dm 映射（dm-N），无其它 holder；
 * 6. 引导分区摘要：活动槽的 boot/vendor_boot/init_boot 都能拿到 64 位 sha256。
 */
object ShrinkGuardrails {

    const val CHARGE_MIN_PERCENT = 15
    const val DISCHARGE_MIN_PERCENT = 30

    /** 活动槽引导分区基础名（追加 `_a`/`_b`）。 */
    val BOOT_DIGEST_BASES = listOf("boot", "vendor_boot", "init_boot")

    enum class OtaSnapshotState { Clean, Pending, Unknown }

    /** 设备侧采集结果（null = 读不到，按不通过处理）。 */
    data class Inputs(
        val batteryPercent: Int? = null,
        val charging: Boolean? = null,
        val slotSuffix: String? = null,
        val flashLocked: String? = null,
        val vbmetaDeviceState: String? = null,
        val verifiedBootState: String? = null,
        val otaSnapshot: OtaSnapshotState = OtaSnapshotState.Unknown,
        val holders: List<String>? = null,
        val bootDigests: Map<String, String> = emptyMap(),
    )

    data class Violation(val code: String, val message: String)

    private val HOLDER_RE = Regex("^dm-\\d+$")
    private val SHA256_RE = Regex("^[0-9a-f]{64}$")

    /** `_a`/`a` → `a`；其它 = null。 */
    fun normalizeSlot(raw: String?): String? {
        val slot = raw?.trim()?.lowercase()?.removePrefix("_") ?: return null
        return slot.takeIf { it == "a" || it == "b" }
    }

    /** 解锁态：有明确 unlocked 证据且无 locked 矛盾才算解锁；全部缺失 = null。 */
    fun isUnlocked(flashLocked: String?, vbmetaDeviceState: String?, verifiedBootState: String?): Boolean? {
        val locked = flashLocked?.trim()?.lowercase()
        val vbmeta = vbmetaDeviceState?.trim()?.lowercase()
        val vbState = verifiedBootState?.trim()?.lowercase()
        if (locked == null && vbmeta == null && vbState == null) return null
        if (locked == "1" || vbmeta == "locked") return false
        val unlocked = locked == "0" || vbmeta == "unlocked" || vbState == "orange"
        return unlocked
    }

    /** 六项护栏全量评估；返回空列表 = 可放行。 */
    fun evaluate(inputs: Inputs): List<Violation> {
        val violations = mutableListOf<Violation>()

        val percent = inputs.batteryPercent
        val charging = inputs.charging
        if (percent == null || percent < 0 || charging == null) {
            violations += Violation("battery", "无法读取电量/充电状态，拒绝缩容")
        } else {
            val required = if (charging) CHARGE_MIN_PERCENT else DISCHARGE_MIN_PERCENT
            if (percent < required) {
                violations += Violation(
                    "battery",
                    "电量 $percent% 低于要求（${if (charging) "充电" else "放电"}需 ≥$required%），请先充电",
                )
            }
        }

        val slot = normalizeSlot(inputs.slotSuffix)
        if (slot == null) {
            violations += Violation("slot", "无法识别活动槽（ro.boot.slot_suffix=${inputs.slotSuffix ?: "空"}）")
        }

        when (isUnlocked(inputs.flashLocked, inputs.vbmetaDeviceState, inputs.verifiedBootState)) {
            true -> Unit
            false -> violations += Violation("unlock", "bootloader 仍为锁定态，拒绝缩容")
            null -> violations += Violation("unlock", "无法确认 bootloader 解锁态，拒绝缩容")
        }

        when (inputs.otaSnapshot) {
            OtaSnapshotState.Clean -> Unit
            OtaSnapshotState.Pending -> violations +=
                Violation("ota_snapshot", "存在未合并完成的 OTA 动态分区快照，请先正常开机等待合并完成")
            OtaSnapshotState.Unknown -> violations +=
                Violation("ota_snapshot", "无法确认 OTA 快照状态（/metadata/ota 读不到），保持原盘不动")
        }

        val holders = inputs.holders
        if (holders == null) {
            violations += Violation("holders", "无法读取 userdata 的 holders 映射")
        } else {
            if (holders.size > 1) {
                violations += Violation("holders", "userdata 存在多个 holder（${holders.joinToString(",")}）")
            }
            val unexpected = holders.filterNot { HOLDER_RE.matches(it) }
            if (unexpected.isNotEmpty()) {
                violations += Violation("holders", "userdata 存在非 dm 映射的 holder：${unexpected.joinToString(",")}")
            }
        }

        if (slot != null) {
            val missing = BOOT_DIGEST_BASES
                .map { "${it}_$slot" }
                .filterNot { SHA256_RE.matches(inputs.bootDigests[it]?.lowercase().orEmpty()) }
            if (missing.isNotEmpty()) {
                violations += Violation("boot_digest", "引导分区摘要缺失：${missing.joinToString(",")}")
            }
        }

        return violations
    }
}
