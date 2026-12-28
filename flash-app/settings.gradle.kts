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
        // 未引用资源。同坐标本地仓库优先于中央。glasmio-icons fixup13 起回消费本地
        // stripped 件（中央完整件 sfc 几何 assets~76MB 随包致 143MB——stripped 剔
        // assets 保类，同坐标本地首位解析）；本地 repo 共两件（stripped glasmio-ui
        // D4+stripped glasmio-icons）。
        maven { url = uri(rootDir.resolve("repo")) }
        google()
        mavenCentral()
    }
}
rootProject.name = "caihong-flash-shell"
include(":app")
