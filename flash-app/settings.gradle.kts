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
        // 未引用资源。同坐标本地仓库优先于中央。glasmio-icons 不消费（D2-B 自有向量），
        // 其 listening png×4+adaptive_audio 暴露面随不消费消除。
        maven { url = uri(rootProject.file("repo")) }
        google()
        mavenCentral()
    }
}
rootProject.name = "caihong-flash-shell"
include(":app")
