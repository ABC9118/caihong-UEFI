package com.caihong.flashshell.engine

import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.BatteryManager
import com.caihong.flashshell.data.ShrinkGuardrails

/**
 * 缩容前置护栏的设备侧采集（批2；PLAN-02 §2）。
 *
 * 全部只读：电量走 Android BatteryManager/粘性电池广播；槽位、解锁态走 root getprop；
 * OTA 快照看 /metadata/ota 是否为空；holders 读 /sys/class/block/<dev>/holders；
 * 引导分区摘要对活动槽 boot/vendor_boot/init_boot 求 sha256。读不到的项一律返回
 * null（由 ShrinkGuardrails.evaluate 判为不通过），不编造。
 */
object GuardrailProbe {

    fun collect(context: Context, userdataAlias: String = "userdata"): ShrinkGuardrails.Inputs {
        val (percent, charging) = readBattery(context)
        val slotSuffix = getprop("ro.boot.slot_suffix")
        val slot = ShrinkGuardrails.normalizeSlot(slotSuffix)
        val digests = if (slot != null) {
            ShrinkGuardrails.BOOT_DIGEST_BASES.mapNotNull { base ->
                val alias = "${base}_$slot"
                readSha256(alias)?.let { alias to it }
            }.toMap()
        } else {
            emptyMap()
        }
        return ShrinkGuardrails.Inputs(
            batteryPercent = percent,
            charging = charging,
            slotSuffix = slotSuffix,
            flashLocked = getprop("ro.boot.flash.locked"),
            vbmetaDeviceState = getprop("ro.boot.vbmeta.device_state"),
            verifiedBootState = getprop("ro.boot.verifiedbootstate"),
            otaSnapshot = readOtaSnapshotState(),
            holders = readHolders(userdataAlias),
            bootDigests = digests,
        )
    }

    /** 输出行解析：首 token 为 64 位十六进制才算摘要。 */
    fun parseSha256(output: String): String? {
        val token = output.trim().lineSequence().firstOrNull()?.trim()?.substringBefore(' ').orEmpty()
        return token.lowercase().takeIf { it.matches(Regex("^[0-9a-f]{64}$")) }
    }

    /**
     * OTA 快照输出 → 状态。真机实测 /metadata/ota 恒有 `snapshots` 与空 `state`，
     * 所以以 `state` 文件字节数 + `snapshots` 目录条目为判据；缺 `__OK__`/`__END__`
     * 或 `__NO_DIR__` = Unknown（不可确认即拒绝）。
     */
    fun parseOtaSnapshotState(output: String): ShrinkGuardrails.OtaSnapshotState {
        val lines = output.lineSequence().map { it.trim() }.filter { it.isNotEmpty() }.toList()
        if (lines.contains("__NO_DIR__") || !lines.contains("__OK__") || !lines.contains("__END__")) {
            return ShrinkGuardrails.OtaSnapshotState.Unknown
        }
        val entries = lines.filterNot { it == "__END__" || it == "__OK__" }
        val sizeLine = entries.firstOrNull { it.startsWith("state_size=") }
            ?: return ShrinkGuardrails.OtaSnapshotState.Unknown
        val stateSize = sizeLine.substringAfter("=").trim().toLongOrNull()
            ?: return ShrinkGuardrails.OtaSnapshotState.Unknown
        val snapshots = entries.filter { it != sizeLine }
        return if (stateSize > 0L || snapshots.isNotEmpty()) {
            ShrinkGuardrails.OtaSnapshotState.Pending
        } else {
            ShrinkGuardrails.OtaSnapshotState.Clean
        }
    }

    /** holders 输出 → holder 名列表（空输出 = 空列表；执行失败 = null）。 */
    fun parseHolders(result: RootResult): List<String>? = when (result) {
        is RootResult.Ok -> result.stdout.lineSequence().map { it.trim() }.filter { it.isNotEmpty() }.toList()
        else -> null
    }

    private fun getprop(name: String): String? = when (val r = RootExec.run(RootCommand.Getprop(name))) {
        is RootResult.Ok -> r.stdout.trim().ifEmpty { null }
        else -> null
    }

    private fun readSha256(alias: String): String? = when (val r = RootExec.run(RootCommand.Sha256ByName(alias))) {
        is RootResult.Ok -> parseSha256(r.stdout)
        else -> null
    }

    private fun readHolders(alias: String): List<String>? =
        parseHolders(RootExec.run(RootCommand.ReadBlockHolders(alias)))

    private fun readOtaSnapshotState(): ShrinkGuardrails.OtaSnapshotState =
        when (val r = RootExec.run(RootCommand.ReadOtaSnapshotDir)) {
            is RootResult.Ok -> parseOtaSnapshotState(r.stdout)
            else -> ShrinkGuardrails.OtaSnapshotState.Unknown
        }

    private fun readBattery(context: Context): Pair<Int?, Boolean?> {
        val manager = context.getSystemService(Context.BATTERY_SERVICE) as? BatteryManager
        val percent = manager?.getIntProperty(BatteryManager.BATTERY_PROPERTY_CAPACITY)
            ?.takeIf { it in 0..100 }
        val sticky = runCatching {
            context.registerReceiver(null, IntentFilter(Intent.ACTION_BATTERY_CHANGED))
        }.getOrNull()
        val charging = when {
            sticky == null -> null
            else -> {
                val status = sticky.getIntExtra(BatteryManager.EXTRA_STATUS, -1)
                sticky.getIntExtra(BatteryManager.EXTRA_PLUGGED, 0) != 0 ||
                    status == BatteryManager.BATTERY_STATUS_CHARGING ||
                    status == BatteryManager.BATTERY_STATUS_FULL
            }
        }
        return percent to charging
    }
}
