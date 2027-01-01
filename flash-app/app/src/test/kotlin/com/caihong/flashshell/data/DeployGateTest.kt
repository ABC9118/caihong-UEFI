package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** 部署页门控纯函数（批1；PLAN-01 §2 双信号判据）。 */
class DeployGateTest {

    @Test
    fun `windows opens when esp and ntfs present`() {
        val gates = DeployGate.evaluate(
            DeployGate.Signals(
                espDetected = true,
                windowsNtfsDetected = true,
                linuxPartitionDetected = false,
                shrinkJournalComplete = false,
            ),
        )
        val w = gates[DeployGate.System.Windows]!!
        assertTrue(w.open)
        assertEquals(DeployGate.Basis.Partition, w.basis)
        assertNull(w.blockedReason)
    }

    @Test
    fun `windows opens on journal alone when partition missing`() {
        val gates = DeployGate.evaluate(
            DeployGate.Signals(
                espDetected = false,
                windowsNtfsDetected = false,
                linuxPartitionDetected = false,
                shrinkJournalComplete = true,
            ),
        )
        assertTrue(gates[DeployGate.System.Windows]!!.open)
        assertEquals(DeployGate.Basis.Journal, gates[DeployGate.System.Windows]!!.basis)
    }

    @Test
    fun `windows blocked when neither signal`() {
        val gates = DeployGate.evaluate(
            DeployGate.Signals(
                espDetected = false,
                windowsNtfsDetected = false,
                linuxPartitionDetected = false,
                shrinkJournalComplete = false,
            ),
        )
        val w = gates[DeployGate.System.Windows]!!
        assertFalse(w.open)
        assertEquals(DeployGate.BlockedReason.NeedsShrink, w.blockedReason)
    }

    @Test
    fun `linux opens on linux partition alone`() {
        val gates = DeployGate.evaluate(
            DeployGate.Signals(
                espDetected = false,
                windowsNtfsDetected = false,
                linuxPartitionDetected = true,
                shrinkJournalComplete = false,
            ),
        )
        assertTrue(gates[DeployGate.System.Linux]!!.open)
        assertEquals(DeployGate.Basis.Partition, gates[DeployGate.System.Linux]!!.basis)
    }

    @Test
    fun `esp alone does not open windows`() {
        val gates = DeployGate.evaluate(
            DeployGate.Signals(
                espDetected = true,
                windowsNtfsDetected = false,
                linuxPartitionDetected = false,
                shrinkJournalComplete = false,
            ),
        )
        assertFalse(gates[DeployGate.System.Windows]!!.open)
    }
}
