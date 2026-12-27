package com.caihong.flashshell.data

/**
 * build.prop 读数通道（v0.2 批 B2 口径修正——真机实证驱动）。
 *
 * 轮 34 首页实证：应用 uid 直接 cat /system|vendor/build.prop=Permission denied
 * （SELinux system_file 对 untrusted_app neverallow；批 1「世界可读文件通道」假设在
 * Android 17/ColorOS 设备不成立——run-as 应用命名空间读被拒）。
 *
 * 应用进程权威口径=系统属性区域读取（android.os.SystemProperties.get，@hide 反射）：
 * 属性区域对 app 域可读（__system_property_read bionic 接口），移植系统下原厂值
 * （ro.vendor.product.oem / ro.build.display.id）如实可读，无需 root。
 *
 * 只读零权限面不变；未读到/反射失败=null（如实回落「—」，不编造）。
 */
object BuildPropSource {
    const val KEY_SYSTEM_VERSION = "ro.build.display.id"
    const val KEY_OEM_MODEL = "ro.vendor.product.oem"

    /** 系统版本显示串（ro.build.display.id；未读到=null，调用方如实回落标注）。 */
    fun systemVersionId(): String? = systemProperty(KEY_SYSTEM_VERSION)

    /** 原厂型号值（ro.vendor.product.oem；未读到=null）。 */
    fun oemModel(): String? = systemProperty(KEY_OEM_MODEL)

    private fun systemProperty(key: String): String? = runCatching {
        Class.forName("android.os.SystemProperties")
            .getMethod("get", String::class.java)
            .invoke(null, key) as? String
    }.getOrNull()?.takeIf { it.isNotBlank() }
}
