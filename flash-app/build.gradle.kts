// 版本 pin 口径：coui 2.3.0（experimental 声明，升级走回归 fixture）；
// 工具链基线（2026-12-27 CI 首跑 checkDebugAarMetadata 抓 coui AAR metadata
// minCompileSdk=37 后升代，对齐 coui 2.3.0 实证基线 + 官方 AGP 9 迁移指南）：
// AGP 9.3.3（内建 Kotlin 2.2.10；org.jetbrains.kotlin.android 已移除——
// AGP 9 下与内建 Kotlin 冲突报错）/ Gradle 9.5.0（wrapper 入库钉）/
// compose 编译器插件 2.2.10（与内建 KGP 同线对齐）。
plugins {
    id("com.android.application") version "9.3.3" apply false
    id("org.jetbrains.kotlin.plugin.compose") version "2.2.10" apply false
}
