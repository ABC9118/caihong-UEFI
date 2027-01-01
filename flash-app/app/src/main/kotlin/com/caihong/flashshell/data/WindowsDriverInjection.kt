package com.caihong.flashshell.data

import org.json.JSONArray
import org.json.JSONObject
import java.nio.charset.StandardCharsets

/**
 * 批3 · 驱动注入离线投放产物（PLAN-03 §6）。
 *
 * 纯函数，JVM 可测：生成任务计划 XML、一次性注入脚本、drivers-manifest.json。
 * 路线1 = 安卓侧离线写入任务 XML + 驱动 + 脚本，Windows 首次启动由 SYSTEM 的
 * BootTrigger 任务自动执行 DISM 注入，全程无需 Windows 内输入或 UAC 弹窗。
 */
object WindowsDriverInjection {

    /** 相对 Windows 分区根的任务 XML 路径（Tasks 只扫顶层）。 */
    const val TASK_RELATIVE_PATH = "Windows/System32/Tasks/CaihongDriverInject.xml"
    const val DRIVERS_RELATIVE_DIR = "Drivers"
    const val INJECT_SCRIPT_NAME = "caihong-driver-inject.cmd"
    const val MANIFEST_NAME = "drivers-manifest.json"
    const val LOG_PATH = "C:\\caihong-driver-inject.log"

    /**
     * 计划任务 XML（schema 1.3；SYSTEM SID=S-1-5-18，BootTrigger，HighestAvailable）。
     * 写成文件时必须 [utf16LeWithBom]（XML 声明为 UTF-16）。
     */
    fun buildTaskXml(): String = """<?xml version="1.0" encoding="UTF-16"?>
<Task version="1.3" xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task">
  <RegistrationInfo>
    <Author>caihong-flash-app</Author>
    <Description>Caihong driver injection (one-shot, self-removing)</Description>
  </RegistrationInfo>
  <Triggers>
    <BootTrigger>
      <Enabled>true</Enabled>
    </BootTrigger>
  </Triggers>
  <Principals>
    <Principal id="Author">
      <UserId>S-1-5-18</UserId>
      <RunLevel>HighestAvailable</RunLevel>
    </Principal>
  </Principals>
  <Settings>
    <MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>
    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>
    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>
    <AllowHardTerminate>true</AllowHardTerminate>
    <StartWhenAvailable>true</StartWhenAvailable>
    <RunOnlyIfNetworkAvailable>false</RunOnlyIfNetworkAvailable>
    <IdleSettings>
      <StopOnIdleEnd>false</StopOnIdleEnd>
      <RestartOnIdle>false</RestartOnIdle>
    </IdleSettings>
    <AllowStartOnDemand>true</AllowStartOnDemand>
    <Enabled>true</Enabled>
    <Hidden>false</Hidden>
    <RunOnlyIfIdle>false</RunOnlyIfIdle>
    <WakeToRun>false</WakeToRun>
    <ExecutionTimeLimit>PT30M</ExecutionTimeLimit>
    <Priority>7</Priority>
  </Settings>
  <Actions Context="Author">
    <Exec>
      <Command>C:\Drivers\caihong-driver-inject.cmd</Command>
      <WorkingDirectory>C:\Drivers</WorkingDirectory>
    </Exec>
  </Actions>
</Task>
"""

    /**
     * 一次性注入脚本：等系统稳定 → 开启 testsigning → DISM 递归注入 → 记录日志 →
     * 自删任务 XML、脚本自身与驱动目录。日志固定写到 C:\caihong-driver-inject.log。
     */
    fun buildInjectScript(): String = """@echo off
setlocal enabledelayedexpansion

set LOG=C:\caihong-driver-inject.log
set MANIFEST=C:\Drivers\drivers-manifest.json
set DRIVERS_DIR=C:\Drivers

echo [%date% %time%] Starting driver injection >> %LOG%

rem 等系统服务就绪（BootTrigger 早于登录，DISM/Task Scheduler 可能尚未可用）
timeout /t 30 /nobreak >nul

rem 检查 manifest 存在（app 投放凭证）
if not exist "%MANIFEST%" (
    echo [%date% %time%] No manifest found, aborting >> %LOG%
    goto :cleanup
)

rem 启用测试模式（允许未签名驱动）
echo [%date% %time%] Enabling testsigning... >> %LOG%
bcdedit /set {current} testsigning on >> %LOG% 2>&1

rem DISM 注入驱动（递归扫描 *.inf）
echo [%date% %time%] Injecting drivers from %DRIVERS_DIR%... >> %LOG%
%SystemRoot%\System32\dism.exe /online /add-driver /driver:%DRIVERS_DIR% /recurse /force >> %LOG% 2>&1
set DISM_EXIT=!errorlevel!

if !DISM_EXIT! EQU 0 (
    echo [%date% %time%] Driver injection succeeded >> %LOG%
) else (
    echo [%date% %time%] Driver injection failed (exit code !DISM_EXIT!) >> %LOG%
)

:cleanup
rem 自删：任务 XML、脚本、驱动目录
echo [%date% %time%] Cleaning up... >> %LOG%
del /Q "%SystemRoot%\System32\Tasks\CaihongDriverInject.xml" >> %LOG% 2>&1
del /Q "%~f0" >> %LOG% 2>&1
rd /S /Q "%DRIVERS_DIR%" >> %LOG% 2>&1

echo [%date% %time%] Done. Reboot required for testsigning to take effect. >> %LOG%
endlocal
"""

    /** drivers-manifest.json：投放凭证（来源包名、时间戳、INF 清单、文件数、总字节）。 */
    fun buildManifest(
        packageName: String,
        installedAtMillis: Long,
        infPaths: List<String>,
        fileCount: Int,
        totalBytes: Long,
    ): String = JSONObject().apply {
        put("package", packageName)
        put("installed_at_ms", installedAtMillis)
        put("file_count", fileCount)
        put("total_bytes", totalBytes)
        put("inf", JSONArray(infPaths.sorted()))
    }.toString(2)

    /** UTF-16LE + BOM（任务计划 XML 的落盘形态；`UTF-16` 声明的实际文件编码）。 */
    fun utf16LeWithBom(text: String): ByteArray {
        val body = text.toByteArray(StandardCharsets.UTF_16LE)
        return byteArrayOf(0xFF.toByte(), 0xFE.toByte()) + body
    }
}
