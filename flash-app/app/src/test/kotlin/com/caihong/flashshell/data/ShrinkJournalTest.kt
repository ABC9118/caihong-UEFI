package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import kotlin.io.path.createTempDirectory

/** 缩容事务 journal 读写（批1 建档；PLAN-01 §2 门控第二信号）。 */
class ShrinkJournalTest {

    @Test
    fun loadMissingReturnsNull() {
        val dir = createTempDirectory().toFile()
        try {
            assertNull(ShrinkJournal.load(File(dir, "nope.json")))
        } finally {
            dir.deleteRecursively()
        }
    }

    @Test
    fun recordStageCreatesAndCompletes() {
        val dir = createTempDirectory().toFile()
        val file = File(dir, "shrink-journal.json")
        try {
            val j1 = ShrinkJournal.recordStage(file, "probe_ok", 80L * 1024 * 1024 * 1024)
            assertFalse(j1.complete)
            assertEquals(1, j1.stages.size)

            ShrinkJournal.recordStage(file, "shrink_start", 80L * 1024 * 1024 * 1024)
            ShrinkJournal.recordStage(file, "done", 80L * 1024 * 1024 * 1024)

            val back = ShrinkJournal.load(file)
            assertNotNull(back)
            assertTrue(back!!.complete)
            assertEquals(80L * 1024 * 1024 * 1024, back.targetBytes)
            assertTrue(back.stages.any { it.name == "done" })
        } finally {
            dir.deleteRecursively()
        }
    }

    @Test
    fun duplicateStageUpdatesTimestamp() {
        val dir = createTempDirectory().toFile()
        val file = File(dir, "shrink-journal.json")
        try {
            ShrinkJournal.recordStage(file, "probe_ok", 1L)
            ShrinkJournal.recordStage(file, "probe_ok", 1L)
            val back = ShrinkJournal.load(file)
            assertEquals(1, back!!.stages.size)
        } finally {
            dir.deleteRecursively()
        }
    }

    @Test
    fun corruptFileReturnsNull() {
        val dir = createTempDirectory().toFile()
        val file = File(dir, "shrink-journal.json")
        try {
            file.writeText("garbage")
            assertNull(ShrinkJournal.load(file))
        } finally {
            dir.deleteRecursively()
        }
    }
}
