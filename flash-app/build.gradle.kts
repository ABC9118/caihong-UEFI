// 版本 pin 口径：coui 2.3.0（experimental 声明，升级走回归 fixture）；
// 工具链基线（2026-12-27 CI 首跑 checkDebugAarMetadata 抓 coui AAR metadata
// minCompileSdk=37 后升代，对齐 coui 2.3.0 实证基线 + 官方 AGP 9 迁移指南）：
// AGP 9.3.3（内建 Kotlin 机制保留；org.jetbrains.kotlin.android 已移除——
// AGP 9 下与内建 Kotlin 冲突报错）/ Gradle 9.5.0（wrapper 入库钉）/
// KGP+compose 编译器插件 2.4.10（buildscript classpath pin 对齐 coui 2.3.0
// aar 的 Kotlin 2.4.10 编译基线——内建下限 2.2.10 读 coui/kotlin-stdlib
// 2.4.10 metadata hard fail，CI run 52054257105 实证）。
buildscript {
    // AGP 9 官方 override 路径（AGP 9 文档：内建 Kotlin 下限 2.2.10，自动
    // 只升级不低于下限的更低版本；更新 KGP 须经顶层 buildscript classpath
    // 显式声明）。消费方编译器 >= coui 编译基线 2.4.10 即可读其 metadata。
    dependencies {
        classpath("org.jetbrains.kotlin:kotlin-gradle-plugin:2.4.10")
    }
}

plugins {
    id("com.android.application") version "9.3.3" apply false
    id("org.jetbrains.kotlin.plugin.compose") version "2.4.10" apply false
}
