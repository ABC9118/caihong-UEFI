package com.caihong.flashshell.engine

import android.content.Context
import java.io.File

/**
 * 内置静态分区/安装工具链（sgdisk / mkfs.fat / pad-f2fs-online-shrink / mkntfs /
 * wimlib-imagex）的解包与授权。
 *
 * 工具以 assets 只读形态随 APK 分发；运行时解包到应用私有目录并授可执行位，
 * 由 root（su）按绝对路径调用。工具作为独立进程被调用、不链接进 app——app 本体
 * 维持纯 Kotlin / BSD-2-Clause-Patent 边界（见 flash-app/LICENSE 与 NOTICE 的
 * GPL 引擎捆绑条款）。
 *
 * 解包幂等：目标已存在且非空即复用，避免每次调用重拷；工具更新靠覆盖 assets
 * 源文件后重装生效（versionCode 递增触发）。
 *
 * 批3 起 mkntfs / wimlib-imagex 为可选工具：assets 尚未入库时只返回路径不抛异常，
 * 调用方按文件存在性给出明确失败原因（CI 产物下载后再入库）。
 */
object NativeToolbox {
    private const val ASSET_DIR = "tools"
    private const val REQUIRED_TOOL_COUNT = 3
    private val TOOL_NAMES = listOf(
        "sgdisk", "mkfs.fat", "pad-f2fs-online-shrink", "mkntfs", "wimlib-imagex", "7zz",
    )

    /** 内置工具绝对路径（供 RootCommand 构造；root 域可执行）。 */
    data class Tools(
        val sgdisk: String,
        val mkfsFat: String,
        val f2fsShrink: String,
        val mkntfs: String,
        val wimlib: String,
        val sevenZip: String,
    )

    @Volatile
    private var cached: Tools? = null

    /** 解包 + 授可执行位，返回五工具绝对路径。幂等；命中缓存后零 IO。 */
    fun ensure(context: Context): Tools {
        cached?.let { return it }
        synchronized(this) {
            cached?.let { return it }
            val dir = File(context.filesDir, ASSET_DIR)
            dir.mkdirs()
            val paths = TOOL_NAMES.mapIndexed { index, name ->
                val out = File(dir, name)
                // 每次都从 assets 重新解包覆盖：旧版 APK 留在 filesDir 的同名旧二进制
                // （例如不可用的旧 sgdisk）不会因升级被替换，必须覆盖才能随 APK 更新。
                val assetExists = runCatching {
                    context.assets.open("$ASSET_DIR/$name").use { input ->
                        out.outputStream().use { output -> input.copyTo(output) }
                    }
                }.isSuccess
                if (!assetExists && index < REQUIRED_TOOL_COUNT) {
                    throw IllegalStateException("required tool asset missing: $name")
                }
                if (out.exists() && out.length() > 0L) out.setExecutable(true, false)
                out.absolutePath
            }
            return Tools(paths[0], paths[1], paths[2], paths[3], paths[4], paths[5]).also { cached = it }
        }
    }
}
