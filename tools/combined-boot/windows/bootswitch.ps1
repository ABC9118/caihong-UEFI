# bootswitch.ps1 — caihong Windows 侧系统切换器 (M2；CHSB2 升级，GUI 批 2026-12-26)
#
# 原理: 合体 boot 镜像里有一页 4KiB 请求页 (分区偏移 0x23F1000)，
#   CHSB2 v2 记录 64B：magic 'CHSB' / ver=2 / size=64 / target /
#   seq u64 / generation[16]（FD sha256 前 16 字节）/ crc32 / reserved 零。
#   target=0 -> 选择器跳原厂内核进 Android; target=1 -> BootShim -> UEFI。
# 本脚本从 Windows 内直接裸写该页 (UFS LUN 在 Windows 下是 SCSI PhysicalDrive，
#   rm9 时代已证实可写)，写完整分区其余字节一个不动。
#
# generation 策略（防 FD/合体图更新后旧默认残留）：
#   - 当前页已是 CHSB2 -> 保留原 generation（on-device 写者不重算）；
#   - 当前页是 v1/未绑定 -> 按分区合体布局内 FD 区（0x2411070 起 4MiB）
#     现算 sha256 前 16 字节绑定。刷机（fastboot flash boot）整页随镜像
#     重置 = 天然再绑定。
#
# 安全设计:
#   - 自己解析 GPT 找 boot_a/boot_b，不依赖 Windows 卷枚举;
#   - 必须同时满足: 分区名命中 + 分区起点是 "ANDROID!" + 请求页 CHSB
#     自洽（v2 全检/v1 兼容）+ 分区尺寸足够，否则拒绝写 (原厂 boot
#     全零页 => 自动跳过，不会误伤);
#   - 写完立即回读校验（协议/目标/seq/generation 全匹配），失败即报错
#     不重试;
#   - 只写请求页那 4 KiB，绝不碰 GPT/其他区域。
#
# 用法 (管理员 PowerShell):
#   .\bootswitch.ps1 status                    # 只读，看当前默认项
#   .\bootswitch.ps1 to-android                # 写 target=0 (下次开机进安卓)
#   .\bootswitch.ps1 to-uefi                   # 写 target=1 (下次开机进 UEFI)
#   .\bootswitch.ps1 to-android -Reboot        # 写完立即重启
#
# 注意: target=1 时 recovery 也会被选择器接管进 UEFI (reboot recovery 同样走
#   boot 分区)，想进 recovery 必须先 to-android。
#   过渡语义（GUI 批 A/B 批之间）：本脚本写出 CHSB2 后，仓库现态 v6 选择器
#   读 v2 页 = 安全回落 Android（不变砖）；v7 读者（批 B）闭合后正常消费。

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
$ReqVer2       = 2
$ReqRecSize    = 64
$ReqCrcOff     = 40
$GenBytes      = 16
$SeqMask       = [uint64]0x7FFFFFFFFFFFFFFF
$FdKrel        = 0x2411070     # 合体布局内 FD 偏移（generation 现算用）
$FdBytes       = 0x400000

# ---- CRC32（reflected IEEE，与 C 侧 ChvCrc32/ChCrc32 同式） ----
$script:CrcTable = $null
function Get-Crc32Table {
    if ($script:CrcTable -ne $null) { return $script:CrcTable }
    $t = New-Object 'uint32[]' 256
    for ($i = 0; $i -lt 256; $i++) {
        $c = [uint32]$i
        for ($k = 0; $k -lt 8; $k++) {
            if ($c -band 1) { $c = ($c -shr 1) -bxor [uint32]0xEDB88320 }
            else { $c = $c -shr 1 }
        }
        $t[$i] = $c
    }
    $script:CrcTable = $t
    return $t
}
function Get-ReqCrc32([byte[]]$buf) {
    $tbl = Get-Crc32Table
    $crc = [uint32]0xFFFFFFFF
    foreach ($b in $buf) {
        $crc = ($crc -bxor [uint32]$b) -band [uint32]0xFFFFFFFF
        $crc = ($tbl[($crc -band 0xFF)] -bxor ($crc -shr 8)) -band [uint32]0xFFFFFFFF
    }
    return ($crc -bxor [uint32]0xFFFFFFFF) -band [uint32]0xFFFFFFFF
}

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

# ---- 请求页解码（CHSB2 仲裁 + v1 兼容；失败/垃圾 = 无效） ----
function Parse-ReqPage([byte[]]$p) {
    $invalid = [pscustomobject]@{ Valid = $false; Protocol = 'NONE'; Target = $null
                                  Seq = [uint64]0; Generation = $null }
    $magic  = [BitConverter]::ToUInt32($p, 0)
    if ($magic -ne $ReqMagic) { return $invalid }
    $ver    = [BitConverter]::ToUInt32($p, 4)
    if ($ver -eq $ReqVer2) {
        $size = [BitConverter]::ToUInt32($p, 8)
        $tgt  = [BitConverter]::ToUInt32($p, 12)
        $seq  = [BitConverter]::ToUInt64($p, 16)
        $crc  = [BitConverter]::ToUInt32($p, $ReqCrcOff)
        if ($size -ne $ReqRecSize) { return $invalid }
        if ($tgt -ne $Android -and $tgt -ne $Uefi) { return $invalid }
        $resvZero = $true
        for ($i = 44; $i -lt 64; $i++) { if ($p[$i] -ne 0) { $resvZero = $false; break } }
        if (-not $resvZero) { return $invalid }
        $rec = [byte[]]$p[0..63]
        $rec[40..43] = @(0, 0, 0, 0)   # CRC 域按零计算
        if ((Get-ReqCrc32 $rec) -ne $crc) { return $invalid }
        if ($seq -eq 0 -and $tgt -ne $Android) { return $invalid }   # 防回退
        return [pscustomobject]@{ Valid = $true; Protocol = 'CHSB2'; Target = $tgt
                                  Seq = $seq; Generation = [byte[]]$p[24..39] }
    }
    # v1 兼容（magic/target/~target/seq u32）
    $tgt = [BitConverter]::ToUInt32($p, 4)
    $inv = [BitConverter]::ToUInt32($p, 8)
    if (($tgt -eq $Android -or $tgt -eq $Uefi) -and $inv -eq ($tgt -bxor 0xFFFFFFFF)) {
        return [pscustomobject]@{ Valid = $true; Protocol = 'CHSB1'; Target = $tgt
                                  Seq = [uint64][BitConverter]::ToUInt32($p, 12)
                                  Generation = $null }
    }
    return $invalid
}

# ---- CHSB2 页构造（generation 由调用方给；crc 域归零计算） ----
function New-ReqPageV2([int]$target, [uint64]$seq, [byte[]]$gen) {
    $p = New-Object byte[] $ReqSize
    [Array]::Copy([BitConverter]::GetBytes([uint32]$ReqMagic), 0, $p, 0, 4)
    [Array]::Copy([BitConverter]::GetBytes([uint32]$ReqVer2), 0, $p, 4, 4)
    [Array]::Copy([BitConverter]::GetBytes([uint32]$ReqRecSize), 0, $p, 8, 4)
    [Array]::Copy([BitConverter]::GetBytes([uint32]$target), 0, $p, 12, 4)
    [Array]::Copy([BitConverter]::GetBytes([uint64]$seq), 0, $p, 16, 8)
    [Array]::Copy($gen, 0, $p, 24, $GenBytes)
    $crc = Get-ReqCrc32 $p[0..63]
    [Array]::Copy([BitConverter]::GetBytes([uint32]$crc), 0, $p, $ReqCrcOff, 4)
    return $p
}

# ---- 合体布局内 FD 区 sha256 前 16 字节（v1/未绑定页升级时现算绑定） ----
function Get-FdGeneration([System.IO.Stream]$s, [long]$base) {
    $fd = Read-Raw $s ($base + $FdKrel) $FdBytes
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try { $h = $sha.ComputeHash($fd) } finally { $sha.Dispose() }
    return [byte[]]$h[0..($GenBytes - 1)]
}

function Gen-ToHex([byte[]]$b) {
    if ($null -eq $b) { return '-' }
    return (($b | ForEach-Object { $_.ToString('x2') }) -join '')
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
        $proto = $r.Page.Protocol
        $tgtName = if ($r.Page.Target -eq $Uefi) { 'UEFI/Windows' } else { 'Android' }
        "$tgtName ($proto)"
    } else { '无效/原厂(全零)' }
    $genHex = Gen-ToHex $r.Page.Generation
    Write-Host ("盘 #{0}  分区 {1}  基址 0x{2:X}  ANDROID!={3}  当前默认={4}  seq={5}  generation={6}" -f
        $r.Disk, $r.Name, $r.Base, $r.IsBoot, $cur, $r.Page.Seq, $genHex)

    if ($null -eq $want) { continue }
    if (-not $r.IsBoot -or -not $r.Page.Valid) {
        Write-Host '  -> 跳过: 不是合体镜像有效请求页 (原厂 boot 或页损坏)'
        continue
    }
    if ($r.Page.Target -eq $want -and $r.Page.Protocol -eq 'CHSB2') {
        Write-Host '  -> 已是目标值且为 CHSB2, 仍递增 seq 重写一次 (幂等 + 防半写)'
    }
    # generation：v2 保留；v1/旧形态按分区内 FD 区现算绑定
    if ($null -ne $r.Page.Generation) {
        $gen = [byte[]]$r.Page.Generation
    } else {
        $gen = Get-FdGeneration $r.Stream $r.Base
        Write-Host ('  -> v1/未绑定页升级: generation 按分区内 FD 现算 = {0}' -f (Gen-ToHex $gen))
    }
    $newSeq = ($r.Page.Seq + 1) -band $SeqMask
    $p = New-ReqPageV2 $want $newSeq $gen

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

    $genOk = ($null -eq $chk.Generation) -or
             ((Gen-ToHex $chk.Generation) -eq (Gen-ToHex $gen))
    if ($chk.Valid -and $chk.Protocol -eq 'CHSB2' -and $chk.Target -eq $want -and
        $chk.Seq -eq $newSeq -and $genOk) {
        $touched++
        Write-Host ('  -> 已写入 CHSB2 target={0} seq={1} generation={2} ✓' -f
            $want, $chk.Seq, (Gen-ToHex $chk.Generation))
    } else {
        Write-Error "回读校验失败 (protocol=$($chk.Protocol) target=$($chk.Target) seq=$($chk.Seq)), 未确认写入 (盘#$($r.Disk) $($r.Name))"
    }
}

foreach ($r in $results) { $r.Stream.Dispose(); $r.Handle.Close() }

if ($Action -ne 'status') {
    if ($touched -eq 0) { Write-Error '没有任何分区被写入 (都是原厂 boot 或请求页无效)'; exit 3 }
    $dest = if ($want -eq $Uefi) { 'UEFI/Windows' } else { 'Android' }
    Write-Host "下次开机默认: $dest (两个槽都已处理, CHSB2)"
    if ($Reboot) { Write-Host '正在重启...'; shutdown /r /t 3 }
    else { Write-Host '手动重启后生效。提醒: 想进 recovery 必须先 to-android。' }
}
