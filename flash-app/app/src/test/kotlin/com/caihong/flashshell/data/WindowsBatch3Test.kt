package com.caihong.flashshell.data

import com.caihong.flashshell.engine.DriverPackageVerifier
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.nio.charset.StandardCharsets

/**
 * 批3 首片单元测试（PLAN-03 §1 空间检测 + §6 驱动注入产物）。
 */
class WindowsBatch3Test {

    private fun ref(partitionBytes: Long = 512L shl 30): GptResize.PartitionRef {
        val sectors = partitionBytes / 4096
        return GptResize.PartitionRef(
            disk = "sda",
            number = 58,
            name = "userdata",
            typeCode = "0700",
            firstLba = 16384,
            lastLba = 16384 + sectors - 1,
            sectorBytes = 4096,
            lastUsableLba = 16384L + sectors,
        )
    }

    @Test
    fun allocatableSpaceIsPartitionMinusFilesystem() {
        val plan = WindowsSpacePlan.plan(ref(), 400L shl 30)
        assertEquals(112L shl 30, plan.allocatableBytes)
        assertEquals(80L shl 30, plan.requiredBytes)
        assertTrue(plan.enough)
    }

    @Test
    fun allocatableSpaceBelowThresholdIsNotEnough() {
        val plan = WindowsSpacePlan.plan(ref(), 450L shl 30)
        assertEquals(62L shl 30, plan.allocatableBytes)
        assertFalse(plan.enough)
        // 卷比分区大（未缩容的脏数据）按 0 处理
        assertEquals(0L, WindowsSpacePlan.allocatableBytes(100L, 200L))
    }

    @Test
    fun planFromGptFindsUserdataEntry() {
        val summary = LivePartitionSource.parseSgdiskPrint(
            """
            Disk /dev/block/sda: 134217728 sectors, 512.0 GiB
            Sector size (logical/physical): 4096/4096 bytes
            First usable sector is 6, last usable sector is 134217722
            Total free space is 0 sectors (0 bytes)

            Number  Start (sector)    End (sector)  Size       Code  Name
              58           16384       134217727   512.0 GiB  0700  userdata
            """.trimIndent(),
            "sda",
        )!!
        val plan = WindowsSpacePlan.planFromGpt(summary, "sda", "userdata", 58, 400L shl 30)
        val expected = (134_217_727L - 16_384L + 1L) * 4096L - (400L shl 30)
        assertEquals(expected, plan!!.allocatableBytes)
        assertTrue(plan.enough)
    }

    @Test
    fun taskXmlCarriesSystemBootTriggerAndEncoding() {
        val xml = WindowsDriverInjection.buildTaskXml()
        assertTrue(xml.startsWith("<?xml version=\"1.0\" encoding=\"UTF-16\"?>"))
        assertTrue(xml.contains("<UserId>S-1-5-18</UserId>"))
        assertTrue(xml.contains("<BootTrigger>"))
        assertTrue(xml.contains("<RunLevel>HighestAvailable</RunLevel>"))
        assertTrue(xml.contains("<Command>C:\\Drivers\\caihong-driver-inject.cmd</Command>"))
        assertTrue(xml.contains("version=\"1.3\""))
    }

    @Test
    fun taskXmlBytesAreUtf16LeWithBom() {
        val xml = WindowsDriverInjection.buildTaskXml()
        val bytes = WindowsDriverInjection.utf16LeWithBom(xml)
        assertEquals(0xFF.toByte(), bytes[0])
        assertEquals(0xFE.toByte(), bytes[1])
        val decoded = String(bytes.copyOfRange(2, bytes.size), StandardCharsets.UTF_16LE)
        assertEquals(xml, decoded)
    }

    @Test
    fun injectScriptHasTestsigningDismAndSelfCleanup() {
        val script = WindowsDriverInjection.buildInjectScript()
        assertTrue(script.contains("bcdedit /set {current} testsigning on"))
        assertTrue(script.contains("dism.exe /online /add-driver /driver:%DRIVERS_DIR% /recurse /force"))
        assertTrue(script.contains("del /Q \"%SystemRoot%\\System32\\Tasks\\CaihongDriverInject.xml\""))
        assertTrue(script.contains("del /Q \"%~f0\""))
        assertTrue(script.contains("rd /S /Q \"%DRIVERS_DIR%\""))
        assertTrue(script.contains("timeout /t 30"))
        assertTrue(script.contains("if not exist \"%MANIFEST%\""))
    }

    @Test
    fun manifestListsSortedInfFilesAndCounts() {
        val json = WindowsDriverInjection.buildManifest(
            packageName = "drivers.zip",
            installedAtMillis = 1_700_000_000_000L,
            infPaths = listOf("b/b.inf", "a.inf"),
            fileCount = 5,
            totalBytes = 4096L,
        )
        val obj = JSONObject(json)
        assertEquals("drivers.zip", obj.getString("package"))
        assertEquals(5, obj.getInt("file_count"))
        assertEquals(4096L, obj.getLong("total_bytes"))
        val inf = obj.getJSONArray("inf")
        assertEquals("a.inf", inf.getString(0))
        assertEquals("b/b.inf", inf.getString(1))
    }

    @Test
    fun dropTargetPackagesManifestScriptAndTaskXml() {
        val verified = DriverPackageVerifier.Verified(
            infFiles = listOf(DriverPackageVerifier.InfInfo("display/a.inf", "V", "Display", null)),
            fileCount = 3,
            totalBytes = 8192L,
        )
        val files = DriverDropTarget.buildDropFiles(verified, "drivers.zip", 1_700_000_000_000L)
        assertEquals(
            listOf(
                "Drivers/drivers-manifest.json",
                "Drivers/caihong-driver-inject.cmd",
                "Windows/System32/Tasks/CaihongDriverInject.xml",
            ),
            files.map { it.relativePath },
        )
        val manifest = JSONObject(String(files[0].content, Charsets.UTF_8))
        assertEquals(3, manifest.getInt("file_count"))
        assertEquals("display/a.inf", manifest.getJSONArray("inf").getString(0))
        assertTrue(String(files[1].content, Charsets.US_ASCII).contains("dism.exe"))
        // 任务 XML = UTF-16LE + BOM
        assertEquals(0xFF.toByte(), files[2].content[0])
        assertEquals(0xFE.toByte(), files[2].content[1])
    }
}
