// 版本 pin 口径：coui 2.3.0（experimental 声明，升级走回归 fixture）；
// Kotlin/AGP/Compose 基线需与 coui 2.3.0 的 Maven Central POM 传递依赖实读对齐（GUI-LIBS-SURVEY 验证清单①）。
plugins {
    id("com.android.application") version "8.7.3" apply false
    id("org.jetbrains.kotlin.android") version "2.0.21" apply false
    id("org.jetbrains.kotlin.plugin.compose") version "2.0.21" apply false
}
