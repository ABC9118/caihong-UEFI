package com.caihong.flashshell.engine

import android.content.Context
import com.caihong.flashshell.data.SystemHive
import java.io.File

/**
 * Windows 首装到进桌面的流水线（2027-01-02 实测口径，详见
 * docs/windows-install-desktop-20270102.md「最终成功路径」）。
 *
 * 真机约束（已复现）：
 * · 内核无 iso9660 / ntfs / ntfs3 → 只能 wimlib apply 到 ntfs-3g(FUSE) 挂载点；
 * · 新建分区后 by-name 不刷新 → 一律走 /dev/block/sdaN 设备节点；
 * · Specialize.xml 要去掉 SpBcd，否则 specialize 弹「无法将 Windows 配置为在此计算机…」；
 * · ESP 现做（mkfs.fat + bootmgfw + BCD），BCD 用 assets/boot/bcd-windows11.bin（实测能过）；
 * · 状态机：原样首启 → OOBE 报 0x1f → ChildCompletion\setup.exe=3 → 再启 → OOBE「请稍等」卡 →
 *   Setup\CmdLine→`cmd /c C:\oc.cmd` → 再启 → 控制台跑 oc.cmd → 自动重启 → 桌面。
 */
class WindowsDesktop(private val context: Context) {

    private val toolbox = NativeToolbox.ensure(context)

    companion object {
        const val WIN_DEV = "/dev/block/sda17"
        const val ESP_DEV = "/dev/block/sda15"
        const val DISK = "/dev/block/sda"
        const val MNT = "/data/local/tmp/caihong-mounts/win"
        const val ESP_MNT = "/data/local/tmp/caihong-mounts/esp"
        const val OC_CMD = "cmd /c C:\\oc.cmd"
    }

    class Stage(val genState: Int?, val setupExe: Int?, val cmdLine: String?) {
        val ready2: Boolean get() = setupExe != 3
        val ready3: Boolean get() = cmdLine?.contains("oc.cmd") != true
    }

    private fun describe(r: RootResult): String = when (r) {
        is RootResult.Failed -> r.message
        is RootResult.Denied -> r.message
        is RootResult.Ok -> "exit ${r.exitCode}"
    }

    private fun mountWin(writable: Boolean = true): String? {
        RootExec.run(RootCommand.NtfsFix(WIN_DEV))
        val r = RootExec.run(RootCommand.Ntfs3gMount(WIN_DEV, MNT, writable))
        return if (r is RootResult.Ok) null else "ntfs-3g 挂载失败：${describe(r)}"
    }

    private fun umountWin() {
        RootExec.run(RootCommand.UmountPath(MNT))
    }

    /**
     * 全新装：mkntfs → wimlib apply → 剥 SpBcd → 写 oc.cmd / 证书。返回 null 成功，否则原因。
     */
    fun applyImage(wimFile: File): String? {
        val fmt = RootExec.run(RootCommand.FormatVolumeNtfs(toolbox.mkntfs, "windows", "sda17"))
        if (fmt !is RootResult.Ok) return "mkntfs 失败：${describe(fmt)}"
        mountWin(true)?.let { return it }
        try {
            val ap = RootExec.run(RootCommand.ApplyWimImage(toolbox.wimlib, wimFile.absolutePath, 1, MNT))
            if (ap !is RootResult.Ok) return "wimlib apply 失败：${describe(ap)}"
            stripSpBcd()?.let { return it }
            writeOcFiles()?.let { return it }
            return null
        } finally {
            RootExec.run(RootCommand.SgdiskBackupGpt(toolbox.sgdisk, DISK, "/data/local/tmp/gpt-last.bin"))
            umountWin()
        }
    }

    /** Specialize.xml 去掉两段 Microsoft-Windows-Sysprep-SpBcd 的 <imaging> 块。 */
    private fun stripSpBcd(): String? {
        val f = File(MNT, "Windows/System32/Sysprep/ActionFiles/Specialize.xml")
        if (!f.exists()) return null
        val s = f.readText(Charsets.UTF_8)
        if (!s.contains("SpBcd")) return null
        val out = Regex("<imaging[^>]*>.*?</imaging>", RegexOption.DOT_MATCHES_ALL)
            .findAll(s).map { it.value }.fold(s) { acc, block ->
                if (block.contains("SpBcd")) acc.replace(block, "") else acc
            }
        f.writeText(out, Charsets.UTF_8)
        return null
    }

    /** 卷根写 oc.cmd（SYSTEM 通道执行：测试模式 + 证书 + pnputil + 自动重启），certs 从 assets 拷。 */
    private fun writeOcFiles(): String? {
        val oc = File(MNT, "oc.cmd")
        oc.writeText(OC_SCRIPT, Charsets.US_ASCII)
        val certsDir = File(MNT, "caihong/certs").apply { mkdirs() }
        for (name in listOf("caihongtouch-test.cer", "caihong-woa-wifi-test.cer")) {
            runCatching {
                context.assets.open("boot/certs/$name").use { input ->
                    File(certsDir, name).outputStream().use { input.copyTo(it) }
                }
            }
        }
        return null
    }

    /** ESP 现做：mkfs.fat → 写 bootmgfw/bootaa64/Fonts/BCD（assets 里那份实测能过的 BCD）。 */
    fun buildEsp(): String? {
        val fat = RootExec.run(RootCommand.FormatVolumeFat32(toolbox.mkfsFat, "esp", "sda15"))
        if (fat !is RootResult.Ok) return "mkfs.fat 失败：${describe(fat)}"
        val m = RootExec.run(RootCommand.MountVolumeWritableFat("esp", "sda15"))
        if (m !is RootResult.Ok) return "ESP 挂载失败：${describe(m)}"
        try {
            val esp = File(ESP_MNT)
            val mb = File(esp, "EFI/Microsoft/Boot").apply { mkdirs() }
            File(esp, "EFI/Boot").mkdirs()
            File(esp, "EFI/Microsoft/Boot/Fonts").mkdirs()
            val src = File(MNT, "Windows/Boot/EFI/bootmgfw.efi")
            if (src.exists()) {
                src.copyTo(File(mb, "bootmgfw.efi"), overwrite = true)
                src.copyTo(File(esp, "EFI/Boot/bootaa64.efi"), overwrite = true)
            }
            val fonts = File(MNT, "Windows/Boot/Fonts")
            fonts.listFiles()?.forEach { it.copyTo(File(esp, "EFI/Microsoft/Boot/Fonts/${it.name}"), true) }
            context.assets.open("boot/bcd-windows11.bin").use { input ->
                File(mb, "BCD").outputStream().use { input.copyTo(it) }
            }
            return null
        } catch (e: Exception) {
            return "ESP 内容写入失败：${e.message}"
        } finally {
            RootExec.run(RootCommand.UnmountVolume("esp"))
        }
    }

    /** 读 hive 三样状态（需要临时挂卷）。 */
    fun readStage(): Stage? {
        mountWin(false)?.let { return null }
        try {
            val hive = SystemHive(File(MNT, "Windows/System32/config/SYSTEM"))
            return Stage(
                genState = hive.readDword("GeneralizationState"),
                setupExe = hive.readDwordAfter("setup.exe", "ChildCompletion"),
                cmdLine = hive.readString("CmdLine"),
            )
        } catch (e: Exception) {
            return null
        } finally {
            umountWin()
        }
    }

    /** 状态机第 2 步：ChildCompletion\setup.exe = 3。 */
    fun stageSetupExe3(): String? {
        mountWin(true)?.let { return it }
        try {
            val hive = SystemHive(File(MNT, "Windows/System32/config/SYSTEM"))
            if (!hive.isClean()) return "hive 不干净（seq 不一致），先让 Windows 正常关机再试"
            hive.setDwordAfter("setup.exe", "ChildCompletion", 3)
            return null
        } catch (e: Exception) {
            return "改 hive 失败：${e.message}"
        } finally {
            umountWin()
        }
    }

    /** 状态机第 3 步：Setup\CmdLine → `cmd /c C:\oc.cmd`（SYSTEM 通道）。 */
    fun stageCmdLine(): String? {
        mountWin(true)?.let { return it }
        try {
            val hive = SystemHive(File(MNT, "Windows/System32/config/SYSTEM"))
            if (!hive.isClean()) return "hive 不干净（seq 不一致），先让 Windows 正常关机再试"
            hive.setStringInPlace("CmdLine", OC_CMD)
            return null
        } catch (e: Exception) {
            return "改 hive 失败：${e.message}"
        } finally {
            umountWin()
        }
    }
}

private val OC_SCRIPT: String = buildString {
        append("@echo off\r\n")
        append("set LOG=C:\\oc.log\r\n")
        append("echo == oc.cmd %date% %time% >> %LOG%\r\n")
        append("echo [1/7] activate Administrator ...\r\n")
        append("net user Administrator /active:yes\r\n")
        append("echo net_rc=%ERRORLEVEL% >> %LOG%\r\n")
        append("echo [2/7] winlogon autologon ...\r\n")
        for ((k, v) in listOf("AutoAdminLogon" to "1", "DefaultUserName" to "Administrator", "DefaultPassword" to "", "DefaultDomainName" to "%COMPUTERNAME%")) {
            append("reg add \"HKLM\\SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Winlogon\" /v $k /t REG_SZ /d \"$v\" /f >nul\r\n")
        }
        append("echo [3/7] clear Setup keys ...\r\n")
        for (k in listOf("OOBEInProgress", "SystemSetupInProgress", "SetupType")) {
            append("reg add \"HKLM\\SYSTEM\\Setup\" /v $k /t REG_DWORD /d 0 /f >nul\r\n")
        }
        append("reg add \"HKLM\\SYSTEM\\Setup\" /v CmdLine /t REG_SZ /d \"\" /f >nul\r\n")
        append("echo [4/7] enable testsigning ...\r\n")
        append("bcdedit /set {default} testsigning on\r\n")
        append("bcdedit /set {default} nointegritychecks on\r\n")
        append("echo [5/7] add test certs ...\r\n")
        for (c in listOf("caihongtouch-test.cer", "caihong-woa-wifi-test.cer")) {
            append("certutil -addstore -f Root C:\\caihong\\certs\\$c\r\n")
            append("certutil -addstore -f TrustedPublisher C:\\caihong\\certs\\$c\r\n")
        }
        append("echo [6/7] pnputil scan-devices ...\r\n")
        append("pnputil /scan-devices\r\n")
        append("echo [7/7] oc_done\r\n")
        append("echo oc_done >> %LOG%\r\n")
        append("echo [8/8] reboot in 3s ...\r\n")
        append("shutdown /r /t 3 /f\r\n")
        append("echo shutdown_rc=%ERRORLEVEL% >> %LOG%\r\n")
        append("if not %ERRORLEVEL%==0 powershell -Command \"Restart-Computer -Force\" >> %LOG% 2>&1\r\n")
}
