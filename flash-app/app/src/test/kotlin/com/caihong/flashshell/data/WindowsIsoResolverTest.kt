package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 批3 · ISO 直链解析单元测试（解析方法与 2027-01-01 微软官方接口实测样本一致）。
 */
class WindowsIsoResolverTest {

    private val html = """
        <select id="product-edition">
          <option value="">选择“下载”</option>
          <option value="3816">Windows 11（适用于 Arm64 的多版本 ISO）</option>
          <option value="3810">面向Arm64的Windows 11家庭版（仅限中国）</option>
          <option value="3812">Windows 11 适用于 Arm64 的专业中文版本</option>
        </select>
    """.trimIndent()

    private val mdtJs = "function SendBack(url,callback){callback(url)}window.dfp={url:\"https://ov-df.microsoft.com/" +
        "?session_id=49871a07-8970-4972-9161-f2f95151116e&CustomerId=560dc9f3-1aa5-4a2f-b63c-9e18f8d0e175" +
        "&PageId=si&w=8DF67C6A39D855A\",sessionId:\"49871a07-8970-4972-9161-f2f95151116e\"};" +
        "src+=\"&mdt=\";src+=\"&rticks=\"+1798780695609;"

    @Test
    fun parseEditionOptionsReadsNumericDropDownEntries() {
        val options = WindowsIsoResolver.parseEditionOptions(html)
        assertEquals(listOf("3816", "3810", "3812"), options.map { it.id })
        assertEquals("Windows 11（适用于 Arm64 的多版本 ISO）", options[0].label)
    }

    @Test
    fun pickMultiEditionSelectsArm64MultiEdition() {
        val picked = WindowsIsoResolver.pickMultiEdition(WindowsIsoResolver.parseEditionOptions(html))
        assertEquals("3816", picked?.id)
        assertNull(WindowsIsoResolver.pickMultiEdition(emptyList()))
    }

    @Test
    fun extractWAndRticksFromMdtJs() {
        val pair = WindowsIsoResolver.extractWAndRticks(mdtJs)
        assertEquals("8DF67C6A39D855A", pair?.first)
        assertEquals("1798780695609", pair?.second)
        assertNull(WindowsIsoResolver.extractWAndRticks("nothing here"))
    }

    @Test
    fun parseSkusPicksRequestedLanguage() {
        val json = """
            {"Skus":[
              {"Id":"27156","Language":"Ukrainian"},
              {"Id":"27198","Language":"Chinese (Simplified)"},
              {"Id":"27199","Language":"Chinese (Traditional)"}
            ],"Errors":null}
        """.trimIndent()
        assertEquals("27198", WindowsIsoResolver.parseSkus(json))
        assertNull(WindowsIsoResolver.parseSkus("""{"Skus":[{"Id":"1","Language":"English"}],"Errors":null}"""))
    }

    @Test
    fun parseDownloadLinksKeepsOnlyHttpsUris() {
        val json = """
            {"ProductDownloadOptions":[
              {"DownloadType":"ISO","Uri":"https://software.download.prss.microsoft.com/dbazure/Windows11_Client_arm64_zh-cn_26300_9457.iso?t=abc"}
            ],"Errors":null}
        """.trimIndent()
        val links = WindowsIsoResolver.parseDownloadLinks(json)
        assertEquals(1, links.size)
        assertTrue(links[0].startsWith("https://software.download.prss.microsoft.com/"))
        assertTrue(WindowsIsoResolver.parseDownloadLinks("""{"Errors":[{"Value":"x"}]}""").isEmpty())
    }

    @Test
    fun manualUrlGuardRequiresHttps() {
        assertTrue(WindowsIsoResolver.isValidManualUrl("https://software.download.prss.microsoft.com/dbazure/x.iso"))
        assertFalse(WindowsIsoResolver.isValidManualUrl("http://example.com/x.iso"))
        assertFalse(WindowsIsoResolver.isValidManualUrl("ftp://example.com/x.iso"))
        assertFalse(WindowsIsoResolver.isValidManualUrl(""))
    }
}
