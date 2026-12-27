package com.caihong.flashshell.data

import java.io.File

/**
 * build.prop 只读通道（v0.2 读数口径修正，用户 2026-12-27 裁定）：
 * · 系统版本 = ro.build.display.id（ColorOS 口径显示串；此前误读 Build.VERSION.RELEASE）
 * · 型号 = ro.vendor.product.oem（原厂值；此前误读 Build.MODEL=移植系统属性）
 * /system/build.prop 与 /vendor/build.prop 世界可读（零权限零 root）；多文件后读覆盖先读，
 * vendor 优先。全部只读，无执行语义。
 */
object BuildPropSource {
    const val KEY_SYSTEM_VERSION = "ro.build.display.id"
    const val KEY_OEM_MODEL = "ro.vendor.product.oem"

    private val PROP_FILES = listOf(
        "/system/build.prop",
        "/vendor/build.prop",
        "/odm/build.prop",
        "/product/build.prop",
    )

    /** 单文件解析（纯函数）：去注释/空行，key=value，首尾空白裁剪。 */
    fun parse(text: String): Map<String, String> {
        val out = linkedMapOf<String, String>()
        text.lineSequence().forEach { raw ->
            val line = raw.trim()
            if (line.isEmpty() || line.startsWith("#")) return@forEach
            val eq = line.indexOf('=')
            if (eq <= 0) return@forEach
            val key = line.substring(0, eq).trim()
            val value = line.substring(eq + 1).trim()
            if (key.isNotEmpty()) out[key] = value
        }
        return out
    }

    /** 多文件合并（后读覆盖先读，vendor 优先）；文件缺失/读失败优雅跳过。 */
    fun read(): Map<String, String> {
        val out = linkedMapOf<String, String>()
        PROP_FILES.forEach { path ->
            runCatching { File(path).readText() }.getOrNull()?.let { out += parse(it) }
        }
        return out
    }

    /** 系统版本显示串（ro.build.display.id；未读到 = null，调用方如实回落标注）。 */
    fun systemVersionId(): String? = read()[KEY_SYSTEM_VERSION]?.takeIf { it.isNotBlank() }

    /** 原厂型号值（ro.vendor.product.oem；未读到 = null）。 */
    fun oemModel(): String? = read()[KEY_OEM_MODEL]?.takeIf { it.isNotBlank() }
}
