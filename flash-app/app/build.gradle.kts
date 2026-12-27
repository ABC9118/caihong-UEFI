plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.plugin.compose")
}

android {
    namespace = "com.caihong.flashshell"
    // Glasmio 0.1.7 编译基线=compileSdk 37.1（其 sample 同款 DSL）。
    compileSdk { version = release(37) { minorApiLevel = 1 } }

    defaultConfig {
        applicationId = "com.caihong.flashshell"
        // D1 裁定：minSdk 29→31（Glasmio 硬下限；root 生态主流 API 31+）。
        minSdk = 31
        targetSdk = 35
        versionCode = 2
        versionName = "0.2"
    }

    buildTypes {
        release {
            isMinifyEnabled = false
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    // AGP 9 内建 Kotlin：kotlinOptions{} DSL 已移除；jvmTarget 由
    // compileOptions.targetCompatibility（=17）自动派生（官方迁移指南口径）。
    buildFeatures {
        compose = true
    }
}

dependencies {
    // Glasmio 0.1.7（iOS 27 Liquid Glass 的 Android 独立复刻；suffix-less 坐标，
    // 官方 README 范式）。scaffold=自适应导航壳（侧栏/TopTabs/BottomBar+折叠大
    // 标题+PageBody+BackdropHost 纪律）；preference=设置行。官方口径「Add the
    // highest-level modules you use」——ui/core/glass 随传递暴露。
    // compose-bom 2026.09.00 endorseStrictVersions：compose 全线随 BOM 仲裁，
    // 不再钉 1.11.1（批 1 钉是为对齐 coui 编译基线，coui 已撤）。
    implementation("io.github.neoruaa.glasmio:glasmio-scaffold:0.1.7")
    implementation("io.github.neoruaa.glasmio:glasmio-preference:0.1.7")
    implementation(platform("androidx.compose:compose-bom:2026.09.00"))

    implementation("androidx.activity:activity-compose:1.13.1")
    // material3 1.4.0：Glasmio 以 material3 为宿主文本件基线（其 .module api
    // 导出 1.4.0），宿主同线保留。window-size-class 不再显式钉（coui 时代为补
    // JB 排除剪刀差；Glasmio 纯 androidx 系无此问题，随 material3 传递解析）。
    implementation("androidx.compose.material3:material3:1.4.0")

    testImplementation("junit:junit:4.13.2")
}

// coui 时代的 configurations.all JB compose 组排除面已随 coui 全撤拆除：
// Glasmio 依赖链为纯 androidx 坐标（miuix 传递面为 android 工件，CI 仲裁实证）。
