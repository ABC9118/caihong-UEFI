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
    // coui 2.3.0（pin；Android 单平台产物带 -android 后缀）。JB 系排除面见
    // 文件底部 configurations.all（口径 2′，三坐标免挂 exclude）。
    implementation("io.github.suqi8.coui.kmp:coui-ui-android:2.3.0")
    implementation("io.github.suqi8.coui.kmp:coui-preference-android:2.3.0")
    implementation("io.github.suqi8.coui.kmp:coui-icons-android:2.3.0")
    // coui-blur 2.3.0（凝光模糊管线：rememberLayerBackdrop/layerBackdrop/TopAppBarGlow/
    // couiViewBlur/couiMaterialBlur；v0.2 顶栏模糊+材质效果层）。aar minSdk 33（AGSL
    // RuntimeShader 硬下限）——工程 minSdk 29 口径不变：manifest tools:overrideLibrary
    // 放行合并，运行时全部路径经 isRuntimeShaderSupported() 门控（API<33/无 shader
    // 设备走 coui 原生不透明回落）。传递面：coui-shader 2.3.0（能力探测所在）+
    // kotlin-stdlib 2.4.10 + JB foundation 1.11.1 runtime（随 configurations.all
    // 口径 2′ 组级排除剪枝，宿主 androidx foundation 1.11.1 同线补位，同 coui-ui 先例）。
    implementation("io.github.suqi8.coui.kmp:coui-blur-android:2.3.0")

    implementation("androidx.activity:activity-compose:1.13.1")
    // material3 1.4.0：源码 import androidx.compose.material3（SnackbarHostState/
    // Card 等，coui 文档「宿主自备 Material3」）。POM 实证 coui 编译期签名线
    // =1.4.0（JB window-size-class 1.9.0 → 内核 androidx window-size-class
    // 1.4.0 → material3 1.4.0 [compile] 传递链），宿主同线钉即签名对齐。
    // 选 1.4.0 不选 1.5.0=其 compose 依赖线 1.8/1.9 低于工程钉 1.11.1，
    // 仲裁向上无漂移（1.5.0 会拉 compose 全线到 1.12.0，不取）。
    implementation("androidx.compose.material3:material3:1.4.0")
    // window-size-class 1.4.0 内核显式钉单份：JB 1.9.0 包装件随基础线排除后
    // 其内核随父剪枝丢失；coui 组件类引用 androidx.compose.material3.
    // windowsizeclass API，宿主 androidx 1.4.0 同坐标同线补位。
    implementation("androidx.compose.material3:material3-window-size-class:1.4.0")
    // Compose 全线 1.11.1：对齐 coui 2.3.0 编译基线（JB Multiplatform 1.11.1
    // 全家；androidx 镜像线同版本号同包名同 API）。ui/runtime 运行时仲裁
    // 实际取 1.11.2（navigationevent 1.1.2 传递）——与 coui 编译期 classpath
    // 形态一致，同系小版本不齐无害。
    implementation("androidx.compose.ui:ui:1.11.1")
    implementation("androidx.compose.foundation:foundation:1.11.1")
    implementation("androidx.compose.runtime:runtime:1.11.1")
    implementation("androidx.compose.runtime:runtime-saveable:1.11.1")
    debugImplementation("androidx.compose.ui:ui-tooling:1.11.1")

    testImplementation("junit:junit:4.13.2")
}

// 口径 2′（CI run 52057167630 后 POM 全链实证）：JB↔androidx 跨系同包名同类
// duplicate 只发生在基础线（foundation/runtime/ui 及其子件）——configuration
// 级组排除递归覆盖全传递图（含 coui-core/coui-icons 的二级 JB foundation
// 传递，不漏）；animation/material/material3 三组随排作保险（JB material3
// 1.9.0 的 runtime 内核=androidx material3 1.4.0，宿主已直接钉 androidx 线，
// JB 包装件全家族均不需要）。功能传递（navigationevent/materialKolor/
// kotlin-stdlib 2.4.10 等）保留不排。
configurations.matching { it.isCanBeResolved }.all {
    exclude(group = "org.jetbrains.compose.foundation")
    exclude(group = "org.jetbrains.compose.runtime")
    exclude(group = "org.jetbrains.compose.ui")
    exclude(group = "org.jetbrains.compose.animation")
    exclude(group = "org.jetbrains.compose.material")
    exclude(group = "org.jetbrains.compose.material3")
}
