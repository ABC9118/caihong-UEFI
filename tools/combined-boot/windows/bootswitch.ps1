# bootswitch.ps1 — caihong Windows 侧系统切换器 (M2)
#
# 原理: 合体 boot 镜像里有一页 4KiB 请求页 (分区偏移 0x23F1000)，
#   u32 magic='CHSB'(0x43485342), u32 target, u32 ~target, u32 seq。
#   target=0 -> 选择器跳原厂内核进 Android; target=1 -> BootShim -> UEFI。
# 本脚本从 Windows 内直接裸写该页 (UFS LUN 在 Windows 下是 SCSI PhysicalDrive，
#   rm9 时代已证实可写)，写完整分区其余字节一个不动。
#
# 安全设计:
#   - 自己解析 GPT 找 boot_a/boot_b，不依赖 Windows 卷枚举;
#   - 必须同时满足: 分区名命中 + 分区起点是 "ANDROID!" + 请求页 magic/target/~target
#     自洽 + 分区尺寸足够，否则拒绝写 (原厂 boot 全零页 => 自动跳过，不会误伤);
#   - 写完立即回读校验，失败即报错不重试;
#   - 只写请求页那 4KiB，绝不碰 GPT/其他区域。
#
# 用法 (管理员 PowerShell):
#   .\bootswitch.ps1 status                    # 只读，看当前默认项
#   .\bootswitch.ps1 to-android                # 写 target=0 (下次开机进安卓)
#   .\bootswitch.ps1 to-uefi                   # 写 target=1 (下次开机进 UEFI)
#   .\bootswitch.ps1 to-android -Reboot        # 写完立即重启
#
# 注意: target=1 时 recovery 也会被选择器送进 UEFI (reboot recovery 同样走
#   boot 分区)，想进 recovery 必须先 to-android。

[CmdletBinding()]
param(
    [ValidateSet('status', 'to-android', 'to-uefi')]
    [string]$Action = 'status',
    [switch]$Reboot
)

$ErrorActionPreference = 'Stop'

# ---- 常量 (与 CI 产物/选择器逐字节一致) ----
$KernelDataOff = 0x1000        # v4 boot 镜像: kernel 数据起点 (分区相对)
$ReqOff        = 0x23F1000     # 请求页绝对分区偏移 = KernelDataOff + 0x23F0000
$ReqSize       = 0x1000
$ReqMagic      = 0x43485342    # 'CHSB'
$Android       = 0
$Uefi          = 1

if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
    ).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Error '需要管理员权限 (裸写 \\.\PhysicalDriveN)'
}

# ---- 裸盘读写 ----
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;
public static class RawDisk {
    [DllImport("kernel32", SetLastError=true, CharSet=CharSet.Unicode)]
    static extern SafeFileHandle CreateFileW(string name, uint access, uint share,
        IntPtr sa, uint disp, uint flags, IntPtr templ);
    public static SafeFileHandle Open(string path, bool write) {
        uint access = write ? 0xC0000000u : 0x80000000u; // GENERIC_READ|WRITE : READ
        // FILE_SHARE_READ|WRITE, OPEN_EXISTING, WRITE_THROUGH
        uint flags = write ? 0x80000000u : 0u;
        var h = CreateFileW(path, access, 3, IntPtr.Zero, 3, flags, IntPtr.Zero);
        if (h.IsInvalid) Marshal.ThrowExceptionForHR(Marshal.GetHRForLastWin32Error());
        return h;
    }
}
'@

function Read-Raw([System.IO.Stream]$s, [long]$off, [int]$len) {
    $s.Seek($off, 'Begin') | Out-Null
    $buf = New-Object byte[] $len
    $got = 0
    while ($got -lt $len) {
        $n = $s.Read($buf, $got, $len - $got)
        if ($n -le 0) { throw "读取中断: off=$off 需要=$len 实得=$got" }
        $got += $n
    }
    return ,$buf
}

function Write-Raw([System.IO.Stream]$s, [long]$off, [byte[]]$data) {
    $s.Seek($off, 'Begin') | Out-Null
    $done = 0
    while ($done -lt $data.Length) {
        $n = $s.Write($data, $done, $data.Length - $done)
        $s.Flush()
        $done += $n
    }
}

# ---- GPT 解析: 返回 \\?\pv 条目 (名称, 起始LBA, 扇区数) ----
function Get-GptPartitions([long]$DiskSize, [System.IO.Stream]$s) {
    $hdr = Read-Raw $s 512 512
    if ([System.Text.Encoding]::ASCII.GetString($hdr[0..7]) -ne 'EFI PART') { return @() }
    $entLba   = [BitConverter]::ToInt64($hdr, 72)
    $entCount = [BitConverter]::ToInt32($hdr, 80)
    $entSize  = [BitConverter]::ToInt32($hdr, 84)
    if ($entCount -le 0 -or $entCount -gt 512 -or $entSize -lt 128) { return @() }
    $bytes = $entCount * $entSize
    if ($bytes -gt 1MB) { return @() }
    $tbl = Read-Raw $s ($entLba * 512) $bytes
    $out = @()
    for ($i = 0; $i -lt $entCount; $i++) {
        $e = $i * $entSize
        # 全零条目 = 无分区
        $empty = $true
        for ($k = 0; $k -lt 16; $k++) { if ($tbl[$e + $k] -ne 0) { $empty = $false; break } }
        if ($empty) { continue }
        $start = [BitConverter]::ToInt64($tbl, $e + 32)
        $end   = [BitConverter]::ToInt64($tbl, $e + 40)
        $name  = [System.Text.Encoding]::Unicode.GetString($tbl, $e + 56, 72).TrimEnd([char]0)
        $out += [pscustomobject]@{ Name = $name; StartLba = $start; SectorCount = $end - $start + 1 }
    }
    return $out
}

# ---- 请求页检查/解码 ----
function Parse-ReqPage([byte[]]$p) {
    $magic  = [BitConverter]::ToUInt32($p, 0)
    $target = [BitConverter]::ToUInt32($p, 4)
    $inv    = [BitConverter]::ToUInt32($p, 8)
    $seq    = [BitConverter]::ToUInt32($p, 12)
    $valid  = ($magic -eq $ReqMagic) -and
              (($target -eq $Android) -or ($target -eq $Uefi)) -and
              ($inv -eq ($target -bxor 0xFFFFFFFF))
    return [pscustomobject]@{ Valid = $valid; Target = $target; Seq = $seq; Raw = $p }
}

# ---- 主循环: 遍历所有物理盘 ----
$results = @()
$diskIdx = -1
while ($true) {
    $path = "\\.\PhysicalDrive$diskIdx"
    try { $h = [RawDisk]::Open($path, $false) } catch { break }
    $diskIdx++
    try {
        $fs = New-Object IO.FileStream($h, [IO.FileAccess]::Read)
        try {
            $len = $fs.Length
            $parts = Get-GptPartitions $len $fs
            foreach ($pt in $parts) {
                if ($pt.Name -notin @('boot_a', 'boot_b')) { continue }
                $base = $pt.StartLba * 512
                if (($pt.SectorCount * 512) -lt ($ReqOff + $ReqSize)) { continue }
                $sig = Read-Raw $fs $base 8
                $isBoot = ([System.Text.Encoding]::ASCII.GetString($sig) -eq 'ANDROID!')
                $rp = Parse-ReqPage (Read-Raw $fs ($base + $ReqOff) $ReqSize)
                $results += [pscustomobject]@{
                    Disk = $diskIdx; Name = $pt.Name; Base = $base
                    Stream = $fs; Handle = $h; IsBoot = $isBoot; Page = $rp
                }
            }
        } catch {
            Write-Warning "盘 #$diskIdx 解析失败: $_"
            $fs.Dispose()
        }
    } catch { $h.Close() }
    # 找到候选就提前收尾 (boot_a/b 在同一 LUN 的可能性极高, 但继续扫完更稳)
}

if ($results.Count -eq 0) {
    Write-Host '没找到带 boot_a/boot_b GPT 分区名 的磁盘。UFS 存储驱动可能没起来，或 GPT 已被改写。'
    exit 2
}

$want = switch ($Action) { 'to-android' { $Android } 'to-uefi' { $Uefi } default { $null } }
$touched = 0
foreach ($r in $results) {
    $cur = if ($r.Page.Valid) {
        if ($r.Page.Target -eq $Uefi) { 'UEFI/Windows' } else { 'Android' }
    } else { '无效/原厂(全零)' }
    Write-Host ("盘 #{0}  分区 {1}  基址 0x{2:X}  ANDROID!={3}  当前默认={4}  seq={5}" -f
        $r.Disk, $r.Name, $r.Base, $r.IsBoot, $cur, $r.Page.Seq)

    if ($null -eq $want) { continue }
    if (-not $r.IsBoot -or -not $r.Page.Valid) {
        Write-Host '  -> 跳过: 不是合体镜像请求页 (原厂 boot 或分区异常)'
        continue
    }
    if ($r.Page.Target -eq $want) {
        Write-Host '  -> 已是目标值, 仍递增 seq 重写一次 (幂等 + 防半写)'
    }
    $p = $r.Page.Raw
    [BitConverter]::GetBytes([uint32]$want).CopyTo($p, 4)
    [BitConverter]::GetBytes([uint32]($want -bxor 0xFFFFFFFF)).CopyTo($p, 8)
    [BitConverter]::GetBytes([uint32](($r.Page.Seq + 1) -band 0x7FFFFFFF)).CopyTo($p, 12)

    # 写需要写权限, 重新开一个 RW 句柄
    $hw = [RawDisk]::Open("\\.\PhysicalDrive$($r.Disk)", $true)
    try {
        $fw = New-Object IO.FileStream($hw, [IO.FileAccess]::Write)
        try {
            Write-Raw $fw ($r.Base + $ReqOff) $p
        } finally { $fw.Dispose() }
    } finally { $hw.Close() }

    # 回读校验
    $hr = [RawDisk]::Open("\\.\PhysicalDrive$($r.Disk)", $false)
    try {
        $fr = New-Object IO.FileStream($hr, [IO.FileAccess]::Read)
        try { $chk = Parse-ReqPage (Read-Raw $fr ($r.Base + $ReqOff) $ReqSize) }
        finally { $fr.Dispose() }
    } finally { $hr.Close() }

    if ($chk.Valid -and $chk.Target -eq $want) {
        $touched++
        Write-Host ('  -> 已写入 target={0} seq={1} ✓' -f $want, $chk.Seq)
    } else {
        Write-Error "回读校验失败, 未确认写入 (盘#$($r.Disk) $($r.Name))"
    }
}

foreach ($r in $results) { $r.Stream.Dispose(); $r.Handle.Close() }

if ($Action -ne 'status') {
    if ($touched -eq 0) { Write-Error '没有任何分区被写入 (都是原厂 boot 或请求页无效)'; exit 3 }
    $dest = if ($want -eq $Uefi) { 'UEFI/Windows' } else { 'Android' }
    Write-Host "下次开机默认: $dest (两个槽都已处理)"
    if ($Reboot) { Write-Host '正在重启...'; shutdown /r /t 3 }
    else { Write-Host '手动重启后生效。提醒: 想进 recovery 必须先 to-android。' }
}
