plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.plugin.compose")
}

android {
    namespace = "com.caihong.flashshell"
    // Glasmio 0.1.7 编译基线=compileSdk 37.1（其 sample 同款 DSL）。
    compileSdk { version = release(37) { minorApiLevel = 1 } }

    signingConfigs {
        // 持久 debug 签名（入库 app/debug.keystore，标准 debug 口径）：CI runner
        // 每 run 临时 keystore=签名跨 run 不稳，SukiSU 按签名授权随卸装重装失效
        // （用户每重装需重新授权 root 的根因）。固定入库后签名稳定，授权一次长期
        // 有效。debug 密钥无发布意义，公开仓入库属开源惯例。
        getByName("debug") {
            storeFile = file("debug.keystore")
            storePassword = "android"
            keyAlias = "androiddebugkey"
            keyPassword = "android"
        }
    }

    defaultConfig {
        applicationId = "com.caihong.flashshell"
        // D1 裁定：minSdk 29→31（Glasmio 硬下限；root 生态主流 API 31+）。
        minSdk = 31
        targetSdk = 35
        // 体积口径（用户裁定 30MB）：平板 arm64 单 ABI——glass 原生 .so 四 ABI→一 ABI
        // （1.36MB→0.39MB）；debug 诊断件同口径。
        ndk { abiFilters.add("arm64-v8a") }
        versionCode = 2
        versionName = "0.2"
    }

    buildTypes {
        release {
            // 30MB 口径（用户裁定）：R8 全树剪枝 + 资源收缩。debug 诊断件为未优化
            // 形态不承诺体积；release 体积实证随 CI assembleRelease 步（size 审计）。
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"))
            // CI 审计件复用 debug 签名（Glasmio sample demo 件同范式）：轮 21 实证
            // AGP 9 无 signingConfig 时 assembleRelease 不产出 APK（ls release/ 目录
            // 不存在，BUILD SUCCESSFUL 49 tasks=R8 全过）；签名后件可直接装机作
            // 体积/功能口径。
            signingConfig = signingConfigs.getByName("debug")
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
    // navigation3-ui（批 C-1：iOS 过渡套件 iosTransitionSpec/iosPopTransitionSpec/
    // iosPredictivePopTransitionSpec 显式声明——scaffold .module 仅 api navigation3-runtime；
    // google() maven 1.2.0 坐标实证）。scene/runtime 类随 scaffold 传递。
    implementation("androidx.navigation3:navigation3-ui:1.2.0")
    // D2-B 修正（批 A 真机闪退根因）：上游 0.1.7 打包缺陷——scaffold 7 类+ui 21 类
    // 字节码引用 SfIcon/GlasmioIconResolver（icons 模块类），但两 .module 依赖面漏列
    // glasmio-icons、AAR 也未重定位该类 → 消费者运行期首帧 NoClassDefFoundError
    // （壳首帧 AdaptiveNavigationScaffold→GlassBottomBar/Sidebar→SfIcon 命中）。
    // 处置=消费本地 stripped glasmio-icons（repo/ 首位同坐标本地件）：仅 23 个类
    // （0.24MB），SF Symbols 几何 assets（70MB 级 sfc）与 Apple 美术品 res 全剔；
    // 默认 MaterialGlasmioIconResolver 以 material-icons-extended 向量兜底渲染符号名
    // （上游注释：无需捆绑字体即可解析符号名）——正合 D2-B 精神，批 B 换我方自有向量 resolver。
    implementation("io.github.neoruaa.glasmio:glasmio-icons:0.1.7")
    implementation(platform("androidx.compose:compose-bom:2026.09.00"))

    implementation("androidx.activity:activity-compose:1.13.1")
    // material3 1.4.0：Glasmio 以 material3 为宿主文本件基线（其 .module api
    // 导出 1.4.0），宿主同线保留。window-size-class 不再显式钉（coui 时代为补
    // JB 排除剪刀差；Glasmio 纯 androidx 系无此问题，随 material3 传递解析）。
    implementation("androidx.compose.material3:material3:1.4.0")
    // 批 B1 实证：上游 stripped glasmio-icons 的 .module 把 material-icons-extended 声明为
    // runtime-only（api 面未列）——consumer 编译 classpath 不可见，其 MaterialGlasmioIconResolver
    // 字节码引用的 Icons.Default.* 对我方源码不可解析。显式声明补编译面（版本随 compose-bom
    // 2026.09.00 仲裁）。
    implementation("androidx.compose.material:material-icons-extended")

    testImplementation("junit:junit:4.13.2")
}

// coui 时代的 configurations.all JB compose 组排除面已随 coui 全撤拆除：
// Glasmio 依赖链为纯 androidx 坐标（miuix 传递面为 android 工件，CI 仲裁实证）。
