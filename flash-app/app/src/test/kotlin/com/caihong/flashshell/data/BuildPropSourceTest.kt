package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Test

/**
 * build.prop 读数通道测试（批 B2 口径修正后）。
 *
 * JVM 单元测试环境无 android.os.SystemProperties（@hide 不在 mockable android.jar
 * stub）→反射 Class.forName 抛 ClassNotFoundException→runCatching 如实兜 null。
 * 真机属性读取面=真机验证（首页截图型号/系统版本 live 实证）。
 */
class BuildPropSourceTest {
    @Test
    fun systemVersionId_falls_back_null_when_property_unreadable() {
        assertEquals(null, BuildPropSource.systemVersionId())
    }

    @Test
    fun oemModel_falls_back_null_when_property_unreadable() {
        assertEquals(null, BuildPropSource.oemModel())
    }

    @Test
    fun key_constants_are_platform_names() {
        assertEquals("ro.build.display.id", BuildPropSource.KEY_SYSTEM_VERSION)
        assertEquals("ro.vendor.product.oem", BuildPropSource.KEY_OEM_MODEL)
    }
}
