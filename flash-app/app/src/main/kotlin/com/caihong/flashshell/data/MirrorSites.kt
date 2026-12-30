package com.caihong.flashshell.data

import com.caihong.flashshell.R

/**
 * 镜像站目录（批 7，纯 Kotlin JVM 可测）：id 持久化于 SharedPreferences
 * （"caihong_ui"/"mirror_site"），baseUrl 为延迟探测与未来下载的前缀基准。
 * 站点为白名单目录，不开放用户自定义 URL 输入（探针口径=连通测试非下载器）。
 */
object MirrorSites {
    data class Site(val id: String, val baseUrl: String)

    val all: List<Site> = listOf(
        Site("direct", "https://github.com"),
        Site("ghproxy", "https://mirror.ghproxy.com"),
        Site("ghproxy_net", "https://ghproxy.net"),
        Site("gh_proxy", "https://gh-proxy.com"),
        Site("ghfast", "https://ghfast.top"),
        Site("kkgithub", "https://kkgithub.com"),
        Site("gitclone", "https://gitclone.com"),
    )

    fun byId(id: String?): Site = all.firstOrNull { it.id == id } ?: all.first()

    fun labelResId(site: Site): Int = when (site.id) {
        "direct" -> R.string.mirror_site_direct
        "ghproxy" -> R.string.mirror_site_ghproxy
        "ghproxy_net" -> R.string.mirror_site_ghproxy_net
        "gh_proxy" -> R.string.mirror_site_gh_proxy
        "ghfast" -> R.string.mirror_site_ghfast
        "kkgithub" -> R.string.mirror_site_kkgithub
        "gitclone" -> R.string.mirror_site_gitclone
        else -> R.string.mirror_site_direct
    }
}
