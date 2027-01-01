package com.caihong.flashshell.data

import com.caihong.flashshell.engine.DriverPackageVerifier
import java.nio.charset.StandardCharsets

/**
 * 批3 · 驱动投放目录布局（PLAN-03 §6.4 第 6 步）。
 *
 * 纯函数：把校验后的驱动包信息编排成待写入 Windows 分区的文件清单——
 * 路径相对 Windows 分区根（`Drivers/...`、`Windows/System32/Tasks/...`），由调用方
 * 拼到挂载点之后经 RootCommand.CopyToVolume 投放。
 */
object DriverDropTarget {

    data class DropFile(val relativePath: String, val content: ByteArray)

    const val DRIVERS_DIR = WindowsDriverInjection.DRIVERS_RELATIVE_DIR
    const val MANIFEST_PATH = "$DRIVERS_DIR/${WindowsDriverInjection.MANIFEST_NAME}"
    const val INJECT_SCRIPT_PATH = "$DRIVERS_DIR/${WindowsDriverInjection.INJECT_SCRIPT_NAME}"
    const val TASK_XML_PATH = WindowsDriverInjection.TASK_RELATIVE_PATH

    /** 由校验结果生成三个投放文件（manifest / cmd / task xml）。 */
    fun buildDropFiles(
        verified: DriverPackageVerifier.Verified,
        packageName: String,
        installedAtMillis: Long,
    ): List<DropFile> {
        val manifest = WindowsDriverInjection.buildManifest(
            packageName = packageName,
            installedAtMillis = installedAtMillis,
            infPaths = verified.infFiles.map { it.path },
            fileCount = verified.fileCount,
            totalBytes = verified.totalBytes,
        )
        return listOf(
            DropFile(MANIFEST_PATH, manifest.toByteArray(StandardCharsets.UTF_8)),
            DropFile(INJECT_SCRIPT_PATH, WindowsDriverInjection.buildInjectScript().toByteArray(StandardCharsets.US_ASCII)),
            DropFile(TASK_XML_PATH, WindowsDriverInjection.utf16LeWithBom(WindowsDriverInjection.buildTaskXml())),
        )
    }
}
