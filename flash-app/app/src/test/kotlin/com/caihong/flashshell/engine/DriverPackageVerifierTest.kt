package com.caihong.flashshell.engine

import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

/**
 * 批3 · 驱动包校验单元测试（PLAN-03 §6.4：INF 扫描、zip-slip、无 INF 拒绝）。
 */
class DriverPackageVerifierTest {

    private fun zipOf(vararg entries: Pair<String, String>): File {
        val file = File.createTempFile("drivers", ".zip")
        file.deleteOnExit()
        ZipOutputStream(file.outputStream()).use { out ->
            entries.forEach { (name, content) ->
                out.putNextEntry(ZipEntry(name))
                out.write(content.toByteArray())
                out.closeEntry()
            }
        }
        return file
    }

    private val sampleInf = """
        ; sample driver
        [Version]
        Signature="${'$'}Windows NT${'$'}"
        Provider=%Vendor%
        Class=Display
        ClassGuid={4d36e968-e325-11ce-bfc1-08002be10318}

        [Manufacturer]
        %Vendor%=Models,NTarm64
    """.trimIndent()

    @Test
    fun parseInfReadsProviderClassAndGuid() {
        val info = DriverPackageVerifier.parseInf("display/foo.inf", sampleInf)
        assertEquals("display/foo.inf", info.path)
        assertEquals("%Vendor%", info.provider)
        assertEquals("Display", info.className)
        assertEquals("{4d36e968-e325-11ce-bfc1-08002be10318}", info.classGuid)
    }

    @Test
    fun verifyAcceptsZipWithInfAndCountsFiles() {
        val zip = zipOf(
            "display/sample.inf" to sampleInf,
            "display/sample.sys" to "binary",
        )
        val result = DriverPackageVerifier.verify(zip)
        assertEquals(1, result.infFiles.size)
        assertEquals("display/sample.inf", result.infFiles[0].path)
        assertEquals(2, result.fileCount)
        assertTrue(result.totalBytes > 0)
    }

    @Test
    fun verifyRejectsZipWithoutInf() {
        val zip = zipOf("readme.txt" to "no drivers here")
        assertThrows(DriverPackageVerifier.VerifyError.NoInfFiles::class.java) {
            DriverPackageVerifier.verify(zip)
        }
    }

    @Test
    fun verifyRejectsZipSlipEntries() {
        val traversal = zipOf("../evil.inf" to sampleInf)
        assertThrows(DriverPackageVerifier.VerifyError.UnsafeEntry::class.java) {
            DriverPackageVerifier.verify(traversal)
        }
        val absolute = zipOf("/evil.inf" to sampleInf)
        assertThrows(DriverPackageVerifier.VerifyError.UnsafeEntry::class.java) {
            DriverPackageVerifier.verify(absolute)
        }
        val backslash = zipOf("a\\..\\..\\evil.inf" to sampleInf)
        assertThrows(DriverPackageVerifier.VerifyError.UnsafeEntry::class.java) {
            DriverPackageVerifier.verify(backslash)
        }
    }

    @Test
    fun extractToWritesFilesInsideTargetDirectory() {
        val zip = zipOf(
            "display/sample.inf" to sampleInf,
            "display/sample.sys" to "binary",
        )
        val target = File.createTempFile("drivers-out", "").let { it.delete(); it.mkdirs(); it }
        DriverPackageVerifier.extractTo(zip, target)
        assertEquals(sampleInf, File(target, "display/sample.inf").readText())
        assertEquals("binary", File(target, "display/sample.sys").readText())
    }

    @Test
    fun extractToRejectsTraversal() {
        val zip = zipOf("../evil.inf" to sampleInf)
        val target = File.createTempFile("drivers-out", "").let { it.delete(); it.mkdirs(); it }
        assertThrows(DriverPackageVerifier.VerifyError.UnsafeEntry::class.java) {
            DriverPackageVerifier.extractTo(zip, target)
        }
    }
}
