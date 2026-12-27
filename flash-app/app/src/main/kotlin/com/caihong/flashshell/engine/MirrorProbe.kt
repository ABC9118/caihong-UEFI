package com.caihong.flashshell.engine

import java.net.HttpURLConnection
import java.net.URL
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/**
 * 镜像站连接测试（0.1，用户 2026-12-27 指示「GitHub 镜像站的连接测试」）。
 *
 * 口径：
 * · 仅 **https**（http 输入直接拒=InvalidUrl）；
 * · GET 只取响应码即 disconnect（不落体——连接测试非下载器）；
 * · connect/read 超时各 5s；异常全捕获→Fail 结果上屏，绝不崩；
 * · 无重定向跟随策略定制（HttpURLConnection 默认跟随 30x，测速口径如实）。
 */
object MirrorProbe {

    const val TIMEOUT_MILLIS = 5000

    sealed class Result {
        data class Ok(val code: Int, val millis: Long) : Result()
        data class Fail(val message: String) : Result()
        data object InvalidUrl : Result()
    }

    suspend fun test(url: String): Result = withContext(Dispatchers.IO) {
        val trimmed = url.trim()
        if (!trimmed.startsWith("https://")) return@withContext Result.InvalidUrl
        val start = System.currentTimeMillis()
        try {
            val conn = URL(trimmed).openConnection() as HttpURLConnection
            conn.connectTimeout = TIMEOUT_MILLIS
            conn.readTimeout = TIMEOUT_MILLIS
            conn.requestMethod = "GET"
            val code = conn.responseCode
            val millis = System.currentTimeMillis() - start
            conn.disconnect()
            Result.Ok(code, millis)
        } catch (e: Exception) {
            Result.Fail(e.message?.take(120) ?: "connection error")
        }
    }
}
