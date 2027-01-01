package com.caihong.flashshell.data

import org.json.JSONObject
import java.io.IOException
import java.net.CookieHandler
import java.net.CookieManager
import java.net.HttpURLConnection
import java.net.URL
import java.util.UUID

/**
 * 批3 · Windows 11 Arm64 ISO 直链解析（PLAN-03 §4）。
 *
 * 微软官方页面 <https://www.microsoft.com/zh-cn/software-download/windows11arm64> 的
 * 「立即下载」流程是纯 HTTP 接口，可在 App 内自动完成（2027-01-01 实测打通）：
 *  1. 拉页面 HTML，读下拉框 `<option value="ID">`（当前 Arm64 多版本 ISO = 3816）；
 *  2. 新会话 UUID → vlscppe `tags` → ov-df `mdt.js`（取 w / rticks）→ ov-df 回执；
 *  3. `getskuinformationbyproductedition` 取该 edition 在 zh-CN 的 SKU；
 *  4. `GetProductDownloadLinksBySku`（带 Referer）取最终直链。
 * 接口偶尔会被微软的 Sentinel 风控拒绝或改版，此时 [IsoResolve.Failed] 由 UI
 * 回落为「用户手动粘贴直链」。
 */
object WindowsIsoResolver {

    const val PAGE_URL = "https://www.microsoft.com/zh-cn/software-download/windows11arm64"
    const val ORG_ID = "y6jn8c31"
    const val PROFILE_ID = "606624d44113"
    const val INSTANCE_ID = "560dc9f3-1aa5-4a2f-b63c-9e18f8d0e175"
    const val LOCALE = "zh-CN"
    const val REFERER = PAGE_URL
    const val SKU_LANGUAGE = "Chinese (Simplified)"

    data class EditionOption(val id: String, val label: String)

    sealed class IsoResolve {
        data class Link(val url: String, val editionId: String, val skuId: String) : IsoResolve()
        data class Failed(val reason: String) : IsoResolve()
    }

    /** 页面下拉框的 productEditionId 选项（只认纯数字 value，占位项自然排除）。 */
    fun parseEditionOptions(html: String): List<EditionOption> =
        Regex("<option[^>]*value=\"(\\d{3,6})\"[^>]*>([^<]+)</option>")
            .findAll(html)
            .map { EditionOption(it.groupValues[1], it.groupValues[2].trim()) }
            .toList()

    /** 选「多版本 ISO」那一项（Arm64）；找不到时退回第一个可用项。 */
    fun pickMultiEdition(options: List<EditionOption>): EditionOption? =
        options.firstOrNull {
            it.label.contains("多版本") ||
                it.label.contains("multi-edition", ignoreCase = true) ||
                it.label.contains("multi edition", ignoreCase = true)
        } ?: options.firstOrNull()

    /** mdt.js 里的 w 与 rticks（两者必须同时取到才可用于 ov-df 回执）。 */
    fun extractWAndRticks(mdtJs: String): Pair<String, String>? {
        val w = Regex("[?&]w=([A-F0-9]+)").find(mdtJs)?.groupValues?.get(1) ?: return null
        val rt = Regex("rticks=\"\\+?(\\d+)").find(mdtJs)?.groupValues?.get(1) ?: return null
        return w to rt
    }

    /** SKU 列表里取指定语言的 SKU Id。 */
    fun parseSkus(json: String, language: String = SKU_LANGUAGE): String? {
        val skus = JSONObject(json).optJSONArray("Skus") ?: return null
        for (i in 0 until skus.length()) {
            val sku = skus.optJSONObject(i) ?: continue
            if (sku.optString("Language").equals(language, ignoreCase = true)) {
                return sku.optString("Id").ifEmpty { null }
            }
        }
        return null
    }

    /** GetProductDownloadLinksBySku 响应里的 ISO 直链列表。 */
    fun parseDownloadLinks(json: String): List<String> {
        val options = JSONObject(json).optJSONArray("ProductDownloadOptions") ?: return emptyList()
        val links = mutableListOf<String>()
        for (i in 0 until options.length()) {
            val uri = options.optJSONObject(i)?.optString("Uri").orEmpty()
            if (uri.startsWith("https://")) links += uri
        }
        return links
    }

    /** 用户手动粘贴的直链守卫：只接受 https。 */
    fun isValidManualUrl(url: String): Boolean = url.trim().startsWith("https://") && url.trim().length > 20

    /** 走完整官方流程解析直链；任何一步失败返回 [IsoResolve.Failed]（UI 回落手填）。 */
    fun resolve(): IsoResolve {
        return try {
            ensureCookieHandler()
            val html = getText(PAGE_URL)
            val edition = pickMultiEdition(parseEditionOptions(html))
                ?: return IsoResolve.Failed("官方页面未解析到 Arm64 ISO 选项")
            val session = UUID.randomUUID().toString()
            getText("https://vlscppe.microsoft.com/tags?org_id=$ORG_ID&session_id=$session")
            val mdt = getText(
                "https://ov-df.microsoft.com/mdt.js?instanceId=$INSTANCE_ID&PageId=si&session_id=$session",
            )
            val (w, rticks) = extractWAndRticks(mdt)
                ?: return IsoResolve.Failed("ov-df 校验参数解析失败")
            getText(
                "https://ov-df.microsoft.com/?session_id=$session&CustomerId=$INSTANCE_ID" +
                    "&PageId=si&w=$w&mdt=${System.currentTimeMillis()}&rticks=$rticks",
            )
            val skuJson = getText(
                "https://www.microsoft.com/software-download-connector/api/getskuinformationbyproductedition" +
                    "?profile=$PROFILE_ID&productEditionId=${edition.id}&SKU=undefined" +
                    "&friendlyFileName=undefined&Locale=$LOCALE&sessionID=$session",
            )
            val skuId = parseSkus(skuJson)
                ?: return IsoResolve.Failed("未找到 $SKU_LANGUAGE 的 SKU：${errorSummary(skuJson)}")
            val linkJson = getText(
                "https://www.microsoft.com/software-download-connector/api/GetProductDownloadLinksBySku" +
                    "?profile=$PROFILE_ID&productEditionId=undefined&SKU=$skuId" +
                    "&friendlyFileName=undefined&Locale=$LOCALE&sessionID=$session",
                referer = REFERER,
            )
            val url = parseDownloadLinks(linkJson).firstOrNull()
                ?: return IsoResolve.Failed("未取到下载直链：${errorSummary(linkJson)}")
            IsoResolve.Link(url, edition.id, skuId)
        } catch (e: Exception) {
            IsoResolve.Failed("请求失败：${e.message ?: e.javaClass.simpleName}")
        }
    }

    private fun errorSummary(json: String): String = runCatching {
        val errors = JSONObject(json).optJSONArray("Errors") ?: return@runCatching "无错误字段"
        if (errors.length() == 0) return@runCatching "无错误字段"
        errors.optJSONObject(0)?.optString("Value").orEmpty()
    }.getOrDefault("响应无法解析")

    private fun ensureCookieHandler() {
        if (CookieHandler.getDefault() == null) CookieHandler.setDefault(CookieManager())
    }

    private fun getText(url: String, referer: String? = null): String {
        val conn = (URL(url).openConnection() as HttpURLConnection).apply {
            connectTimeout = 15_000
            readTimeout = 20_000
            instanceFollowRedirects = true
            setRequestProperty("User-Agent", USER_AGENT)
            setRequestProperty("Accept", "*/*")
            if (referer != null) setRequestProperty("Referer", referer)
        }
        try {
            val code = conn.responseCode
            val body = (if (code in 200..299) conn.inputStream else conn.errorStream)
                ?.bufferedReader(Charsets.UTF_8)?.use { it.readText() }
                ?: ""
            if (code !in 200..299) throw IOException("HTTP $code")
            return body
        } finally {
            conn.disconnect()
        }
    }

    private const val USER_AGENT =
        "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0 Safari/537.36"
}
