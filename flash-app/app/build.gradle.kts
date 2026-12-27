plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.plugin.compose")
}

android {
    namespace = "com.caihong.flashshell"
    compileSdk = 37

    defaultConfig {
        applicationId = "com.caihong.flashshell"
        minSdk = 29
        targetSdk = 35
        versionCode = 1
        versionName = "0.1"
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
    // coui 2.3.0（pin；Android 单平台产物带 -android 后缀）
    implementation("io.github.suqi8.coui.kmp:coui-ui-android:2.3.0")
    implementation("io.github.suqi8.coui.kmp:coui-preference-android:2.3.0")
    implementation("io.github.suqi8.coui.kmp:coui-icons-android:2.3.0")

    implementation("androidx.activity:activity-compose:1.13.1")
    // Compose 全线 1.11.1：对齐 coui 2.3.0 POM 传递 foundation 1.11.1；
    // runtime/runtime-saveable 显式钉以覆盖 activity-compose 的 1.7.0 传递钉，
    // 仲裁取高后全线同线。
    implementation("androidx.compose.ui:ui:1.11.1")
    implementation("androidx.compose.foundation:foundation:1.11.1")
    implementation("androidx.compose.runtime:runtime:1.11.1")
    implementation("androidx.compose.runtime:runtime-saveable:1.11.1")
    debugImplementation("androidx.compose.ui:ui-tooling:1.11.1")

    testImplementation("junit:junit:4.13.2")
}
