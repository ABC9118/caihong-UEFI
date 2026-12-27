// 版本 pin 口径（2026-12-27 v0.2 批 A：coui→Glasmio 迁移基线升代）：
// 批 1 coui 壳真机翻车（滑动失效/错位/控件显示错误）后用户裁定弃 coui 全家桶，
// 改拆 Glasmio 0.1.7（iOS 27 Liquid Glass 独立复刻，Apache-2.0，Maven Central
// suffix-less 坐标）。消费方工具链必须 >= 库编译基线（coui 时代 metadata hard
// fail 教训，CI run 52054257105 实证）——Glasmio 0.1.7 基线=KGP 2.4.21 /
// AGP 9.4.1 / Gradle 9.6.0 / compileSdk 37.1 / compose-bom 2026.09.00（其
// .module endorseStrictVersions，我方 compose 1.11.1 钉解除随 BOM 仲裁）/
// minSdk 31 / JDK 21（其 class 文件 65）。
buildscript {
    // AGP 9 官方 override 路径：更新 KGP 须经顶层 buildscript classpath 显式声明。
    dependencies {
        classpath("org.jetbrains.kotlin:kotlin-gradle-plugin:2.4.21")
    }
}

plugins {
    id("com.android.application") version "9.4.1" apply false
    id("org.jetbrains.kotlin.plugin.compose") version "2.4.21" apply false
}
