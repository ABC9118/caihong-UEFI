package com.caihong.flashshell.ui.flash

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * FlashWizardSteps 事务门控纯函数测试（BC 框架批：七步事务流门控口径）。
 */
class FlashWizardStepsTest {

    @Test
    fun canAdvance_introGatesOnCountdownAndNtfs() {
        assertFalse(FlashWizardSteps.canAdvance(WizardStep.Intro, 15, false, true))
        assertFalse(FlashWizardSteps.canAdvance(WizardStep.Intro, 0, false, true))
        assertFalse(FlashWizardSteps.canAdvance(WizardStep.Intro, 15, true, true))
        assertTrue(FlashWizardSteps.canAdvance(WizardStep.Intro, 0, true, true))
    }

    @Test
    fun canAdvance_targetGatesOnBudget() {
        assertFalse(FlashWizardSteps.canAdvance(WizardStep.Target, 0, true, false))
        assertTrue(FlashWizardSteps.canAdvance(WizardStep.Target, 0, true, true))
    }

    @Test
    fun canAdvance_frameworkStepsPassThrough() {
        for (s in listOf(WizardStep.Source, WizardStep.Manifest, WizardStep.Download, WizardStep.Execute)) {
            assertTrue(FlashWizardSteps.canAdvance(s, 0, false, false))
        }
    }

    @Test
    fun canAdvance_verifyIsTerminal() {
        assertFalse(FlashWizardSteps.canAdvance(WizardStep.Verify, 0, true, true))
    }

    @Test
    fun navigationBoundaries() {
        assertNull(FlashWizardSteps.previous(WizardStep.Intro))
        assertNull(FlashWizardSteps.next(WizardStep.Verify))
        assertEquals(WizardStep.Target, FlashWizardSteps.next(WizardStep.Intro))
        assertEquals(WizardStep.Manifest, FlashWizardSteps.previous(WizardStep.Download))
        assertEquals(0, FlashWizardSteps.order(WizardStep.Intro))
        assertEquals(6, FlashWizardSteps.order(WizardStep.Verify))
    }

    @Test
    fun canGoBack_executeLockedAndIntroRoot() {
        assertFalse(FlashWizardSteps.canGoBack(WizardStep.Intro))
        assertFalse(FlashWizardSteps.canGoBack(WizardStep.Execute))
        assertTrue(FlashWizardSteps.canGoBack(WizardStep.Manifest))
        assertTrue(FlashWizardSteps.canGoBack(WizardStep.Verify))
    }
}
