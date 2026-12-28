pluginManagement {
    repositories {
        google()
        mavenCentral()
        gradlePluginPortal()
    }
}
dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        // D4 裁定（Apple 美术品剥离）：本地 maven 托管 stripped glasmio-ui 0.1.7——
        // 删除 res/drawable-nodpi-v4/glasmio_tapback_*.webp×6（Apple 条款美术品，
        // 组件未引用）；pom/module 逐字复制 Maven Central 原件，仅 aar 二进制少 6 个
        // 未引用资源。同坐标本地仓库优先于中央。glasmio-icons 批 BC 上游化起消费
        // Maven Central 原版完整件（stripped 本地件已 git rm——SfSymbol 原生面工作，
        // 体积口径放宽用户已裁定）；本地 repo 仅余 stripped glasmio-ui 一件。
        maven { url = uri(rootDir.resolve("repo")) }
        google()
        mavenCentral()
    }
}
rootProject.name = "caihong-flash-shell"
include(":app")
