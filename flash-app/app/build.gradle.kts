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
    // coui 2.3.0（pin；Android 单平台产物带 -android 后缀）。
    // exclude org.jetbrains.compose 全组（一刀切）：coui 传递 JB 系 foundation
    // （coui-ui compile 层 + coui-core runtime 层）与 material3-window-size-class
    // 1.9.0（二级传递 JB runtime/ui 1.9.1）——JB 系与宿主 androidx 系同包名同类
    // duplicate（D8 必挂）；排除后由宿主 androidx 系同版本线补位（coui 编译基线
    // foundation 1.11.1，运行时 androidx 1.11.1 同版本号向后兼容；编译期 CI 背书，
    // 运行时行为=真机窗口验证点）。window-size-class 随排——源码不消费其 API
    // （HomeScreen 图标用 coui 自带 Icon/ImageVector，无 material-icons import，
    // icons-extended 坐标不需要）。
    implementation("io.github.suqi8.coui.kmp:coui-ui-android:2.3.0") { exclude(group = "org.jetbrains.compose") }
    implementation("io.github.suqi8.coui.kmp:coui-preference-android:2.3.0") { exclude(group = "org.jetbrains.compose") }
    implementation("io.github.suqi8.coui.kmp:coui-icons-android:2.3.0") { exclude(group = "org.jetbrains.compose") }

    implementation("androidx.activity:activity-compose:1.13.1")
    // material3 1.4.0：源码 import androidx.compose.material3（SnackbarHostState/
    // Card 等，coui 文档「宿主自备 Material3」）。选 1.4.0 不选 1.5.0=其 compose
    // 依赖线 1.8/1.9 低于工程钉 1.11.1，仲裁向上无漂移（1.5.0 会拉 compose
    // 全线到 1.12.0，不取）。
    implementation("androidx.compose.material3:material3:1.4.0")
    // Compose 全线 1.11.1：对齐 coui 2.3.0 POM 传递 foundation 1.11.1；
    // runtime/runtime-saveable 显式钉=仲裁透明（activity-compose 传递 1.7.0
    // 由高版本仲裁覆盖）。
    implementation("androidx.compose.ui:ui:1.11.1")
    implementation("androidx.compose.foundation:foundation:1.11.1")
    implementation("androidx.compose.runtime:runtime:1.11.1")
    implementation("androidx.compose.runtime:runtime-saveable:1.11.1")
    debugImplementation("androidx.compose.ui:ui-tooling:1.11.1")

    testImplementation("junit:junit:4.13.2")
}
