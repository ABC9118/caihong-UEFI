package com.caihong.flashshell.data

import com.caihong.flashshell.engine.GuardrailProbe
import com.caihong.flashshell.engine.RootResult
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

/**
 * 缩容前置护栏单元测试（批2；PLAN-02 §2）：六项护栏逐项放行/拒绝与边界值。
 */
class ShrinkGuardrailsTest {

    private val digest = "a".repeat(64)

    private fun cleanInputs() = ShrinkGuardrails.Inputs(
        batteryPercent = 50,
        charging = false,
        slotSuffix = "_a",
        flashLocked = "0",
        vbmetaDeviceState = "unlocked",
        verifiedBootState = "orange",
        otaSnapshot = ShrinkGuardrails.OtaSnapshotState.Clean,
        holders = listOf("dm-7"),
        bootDigests = mapOf(
            "boot_a" to digest,
            "vendor_boot_a" to digest,
            "init_boot_a" to digest,
        ),
    )

    private fun codes(inputs: ShrinkGuardrails.Inputs) =
        ShrinkGuardrails.evaluate(inputs).map { it.code }.toSet()

    @Test
    fun allGuardrailsPassOnCleanInputs() {
        assertEquals(emptyList<ShrinkGuardrails.Violation>(), ShrinkGuardrails.evaluate(cleanInputs()))
    }

    @Test
    fun batteryThresholdsDependOnChargingState() {
        // 放电 29% 拒绝、30% 放行
        assertEquals(setOf("battery"), codes(cleanInputs().copy(batteryPercent = 29, charging = false)))
        assertEquals(emptySet<String>(), codes(cleanInputs().copy(batteryPercent = 30, charging = false)))
        // 充电 14% 拒绝、15% 放行
        assertEquals(setOf("battery"), codes(cleanInputs().copy(batteryPercent = 14, charging = true)))
        assertEquals(emptySet<String>(), codes(cleanInputs().copy(batteryPercent = 15, charging = true)))
        // 读不到电量/充电状态 = 拒绝
        assertEquals(setOf("battery"), codes(cleanInputs().copy(batteryPercent = null)))
        assertEquals(setOf("battery"), codes(cleanInputs().copy(charging = null)))
    }

    @Test
    fun slotMustResolveToAOrB() {
        assertEquals("a", ShrinkGuardrails.normalizeSlot("_a"))
        assertEquals("b", ShrinkGuardrails.normalizeSlot("B"))
        assertNull(ShrinkGuardrails.normalizeSlot(null))
        assertNull(ShrinkGuardrails.normalizeSlot(""))
        assertNull(ShrinkGuardrails.normalizeSlot("_c"))
        assertEquals(setOf("slot"), codes(cleanInputs().copy(slotSuffix = null)))
    }

    @Test
    fun unlockRequiresExplicitEvidence() {
        assertEquals(true, ShrinkGuardrails.isUnlocked("0", null, null))
        assertEquals(true, ShrinkGuardrails.isUnlocked(null, "unlocked", null))
        assertEquals(true, ShrinkGuardrails.isUnlocked(null, null, "orange"))
        assertEquals(false, ShrinkGuardrails.isUnlocked("1", "unlocked", "orange"))
        assertEquals(false, ShrinkGuardrails.isUnlocked("0", "locked", "green"))
        assertNull(ShrinkGuardrails.isUnlocked(null, null, null))
        assertEquals(setOf("unlock"), codes(cleanInputs().copy(flashLocked = "1")))
        assertEquals(setOf("unlock"), codes(cleanInputs().copy(
            flashLocked = null, vbmetaDeviceState = null, verifiedBootState = null,
        )))
    }

    @Test
    fun otaSnapshotPendingOrUnknownBlocksShrink() {
        assertEquals(setOf("ota_snapshot"), codes(cleanInputs().copy(otaSnapshot = ShrinkGuardrails.OtaSnapshotState.Pending)))
        assertEquals(setOf("ota_snapshot"), codes(cleanInputs().copy(otaSnapshot = ShrinkGuardrails.OtaSnapshotState.Unknown)))
    }

    @Test
    fun holdersAllowAtMostOneDmMapping() {
        assertEquals(emptySet<String>(), codes(cleanInputs().copy(holders = emptyList())))
        assertEquals(emptySet<String>(), codes(cleanInputs().copy(holders = listOf("dm-0"))))
        assertEquals(setOf("holders"), codes(cleanInputs().copy(holders = listOf("dm-0", "dm-1"))))
        assertEquals(setOf("holders"), codes(cleanInputs().copy(holders = listOf("loop0"))))
        assertEquals(setOf("holders"), codes(cleanInputs().copy(holders = null)))
    }

    @Test
    fun bootDigestsMustCoverActiveSlotPartitions() {
        val partial = cleanInputs().copy(bootDigests = mapOf("boot_a" to digest))
        assertEquals(setOf("boot_digest"), codes(partial))
        val uppercase = cleanInputs().copy(bootDigests = cleanInputs().bootDigests.mapValues { it.value.uppercase() })
        assertEquals(emptySet<String>(), codes(uppercase))
        val malformed = cleanInputs().copy(bootDigests = cleanInputs().bootDigests + ("boot_a" to "xyz"))
        assertEquals(setOf("boot_digest"), codes(malformed))
        // 槽位 b 时找 boot_b 等，不找 _a
        val slotB = cleanInputs().copy(slotSuffix = "_b")
        assertEquals(setOf("boot_digest"), codes(slotB))
    }

    @Test
    fun multipleViolationsAreAllReported() {
        val bad = cleanInputs().copy(
            batteryPercent = 5,
            charging = false,
            otaSnapshot = ShrinkGuardrails.OtaSnapshotState.Pending,
            holders = listOf("dm-0", "loop3"),
        )
        assertEquals(setOf("battery", "ota_snapshot", "holders"), codes(bad))
        assertEquals(4, ShrinkGuardrails.evaluate(bad).size)
    }

    @Test
    fun probeParsersHandleSnapshotsAndHolders() {
        assertEquals(
            ShrinkGuardrails.OtaSnapshotState.Clean,
            GuardrailProbe.parseOtaSnapshotState("__OK__\nstate_size=0\n__END__\n"),
        )
        assertEquals(
            ShrinkGuardrails.OtaSnapshotState.Pending,
            GuardrailProbe.parseOtaSnapshotState("__OK__\nstate_size=32\n__END__\n"),
        )
        assertEquals(
            ShrinkGuardrails.OtaSnapshotState.Pending,
            GuardrailProbe.parseOtaSnapshotState("__OK__\nstate_size=0\nsnap1\n__END__\n"),
        )
        assertEquals(
            ShrinkGuardrails.OtaSnapshotState.Unknown,
            GuardrailProbe.parseOtaSnapshotState("__NO_DIR__\n"),
        )
        assertEquals(
            ShrinkGuardrails.OtaSnapshotState.Unknown,
            GuardrailProbe.parseOtaSnapshotState("__OK__\nstate_size=0\n"),
        )
        assertEquals(listOf("dm-7"), GuardrailProbe.parseHolders(RootResult.Ok("dm-7\n", 0)))
        assertEquals(emptyList<String>(), GuardrailProbe.parseHolders(RootResult.Ok("", 0)))
        assertNull(GuardrailProbe.parseHolders(RootResult.Failed("su denied")))
        assertEquals(digest, GuardrailProbe.parseSha256("$digest  /dev/block/by-name/boot_a"))
        assertNull(GuardrailProbe.parseSha256("sha256sum: not found"))
    }
}
