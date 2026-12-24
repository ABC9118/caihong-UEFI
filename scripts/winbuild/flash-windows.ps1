<#
.SYNOPSIS
  flash-windows.ps1 — caihong Windows v2 刻录模型刷入（Windows PC 编排，fastboot 写入）。

.DESCRIPTION
  从 winflash.zip 解压目录运行。流程（分区动作全部在 recovery 进行）：
    1. PC 合并分段（merge.ps1，zstd.exe 流式 + 逐段 sha256 + 总量终验）
    2. 预检：adb 在线 + gptwrite --info 型号锁（512GB 基线）+ 预算核算
    3. GPT 备份（设备端执行，adb pull 回 PC 存证 = 回滚钥匙）
    4. recovery：旧分区 rename 消歧（windows->windows-legacy, esp->esp-legacy）
       + gptwrite apply（dry-run 预览 → 确认 → force）
    5. userdata 重格式（捆绑 mkfs.f2fs 自动；失败则指引 recovery 菜单手动清数据）
       + 新 ESP 格式化 + 旧 ESP 播种（vfat 挂载失败则 plan B 开机后补）
    6. 重启 fastboot：fastboot flash windows merged.sparse.img
    7. 复核（gptwrite --info 尺寸 + sparseflash --info）+ 过渡启动/BCD 重定向指引

  尺寸不自定义：esp/windows 字节数 = 构建时 partition-layout.json 规定（构建输入
  windows_total_gb 决定）；唯一自由量 = userdata 保留量（默认 300 GB，1 GB = 2^30 B）。

.EXAMPLE
  .\flash-windows.ps1
  .\flash-windows.ps1 -KeepGb 256 -SkipGpt          # 设备已按布局分好区（幂等路径）
  .\flash-windows.ps1 -Adb C:\bin\adb.exe -Fastboot C:\bin\fastboot.exe
#>
param(
    [string]$Dir = $PSScriptRoot,
    [string]$SegmentsDir = "",
    [string]$Manifest = "",
    [string]$Layout = "",
    [string]$OutFile = "",
    [string]$ZstdExe = "",
    [string]$Adb = "",
    [string]$Fastboot = "",
    [int]$KeepGb = 300,
    [switch]$SkipGpt,
    [switch]$Force
)

$ErrorActionPreference = "Stop"
$GB = 1073741824L
$UD_BASE = 491590311936   # userdata sda14 基线（120,017,166 x 4096；±1GB 容差）
$TOL = 1073741824L
$DISK_MIN = 480000000000
$DISK_MAX = 560000000000
$DISK = "/dev/block/sda"

if (-not $SegmentsDir) { $SegmentsDir = Join-Path $Dir "segments" }
if (-not $Manifest)    { $Manifest = Join-Path $SegmentsDir "..\manifest.json" }
if (-not $Layout)      { $Layout = Join-Path $Dir "partition-layout.json" }
if (-not $OutFile)     { $OutFile = Join-Path $Dir "merged.sparse.img" }
if (-not $ZstdExe)     { $ZstdExe = Join-Path $Dir "zstd.exe" }
if (-not $Adb)         { $Adb = Join-Path $Dir "pc-tools\adb.exe" }
if (-not $Fastboot)    { $Fastboot = Join-Path $Dir "pc-tools\fastboot.exe" }
if (-not (Test-Path $Adb))      { $Adb = "adb" }
if (-not (Test-Path $Fastboot)) { $Fastboot = "fastboot" }

$Tools = Join-Path $Dir "device-tools"
$DevDir = "/data/local/tmp/wf"

function Banner($t) { Write-Host ""; Write-Host ("=" * 62); Write-Host " $t"; Write-Host ("=" * 62) }
function Die($m) { Write-Host "FATAL: $m" -ForegroundColor Red; exit 1 }

function AdbShellSu([string]$cmd) {
    # 单引号内嵌；命令不得含单引号（本脚本保证）
    & $Adb shell "su -c '$cmd'"
}
function AdbWait() {
    for ($i = 0; $i -lt 60; $i++) {
        $st = & $Adb get-state 2>$null
        if ($LASTEXITCODE -eq 0 -and ($st -match "device|recovery")) { return $true }
        Start-Sleep -Seconds 2
    }
    return $false
}

function Parse-GptInfo([string]$text) {
    $h = @{ Sector = 0; DiskBytes = 0; Entries = @{}; Order = @() }
    if ($text -match 'sector_bytes=(\d+)') { $h.Sector = [int64]$Matches[1] }
    if ($text -match 'disk_bytes=(\d+)')   { $h.DiskBytes = [int64]$Matches[1] }
    foreach ($line in ($text -split "`n")) {
        if ($line -match '^entry:.*\bname=(\S+) .*size_bytes=(\d+).*node=(\S+)') {
            $h.Entries[$Matches[1]] = @{ size = [int64]$Matches[2]; node = $Matches[3] }
            $h.Order += $Matches[1]
        }
    }
    return $h
}

# ---------------- 0. 读布局与 manifest ----------------
Banner "flash-windows v2（刻录模型：userdata 收缩刻录 esp/windows）"
if (-not (Test-Path $Layout))  { Die "缺 partition-layout.json（winflash.zip 解压目录运行本脚本）" }
if (-not (Test-Path $Manifest)) { Die "缺 manifest.json" }
$lay = Get-Content -Raw -Encoding UTF8 $Layout | ConvertFrom-Json
$man = Get-Content -Raw -Encoding UTF8 $Manifest | ConvertFrom-Json
$espBytes = [int64]$lay.esp_bytes
$winBytes = [int64]$lay.windows_bytes
$totalGb = [int]$lay.total_gb
Write-Host ("布局（构建时规定，不可自定义）：total={0} GB = esp {1} GB + windows {2} GB" -f $totalGb, $lay.esp_gb, $lay.windows_gb)
Write-Host ("windows=$winBytes B, esp=$espBytes B；userdata 保留=$KeepGb GB（可 -KeepGb 覆盖）")

if (-not $Force) {
    Write-Host ""
    Write-Host "!! 授权门（evidence/65 口径）：显式授权 + GPT 备份 + 回滚方案 + EDL/9008 预备 !!" -ForegroundColor Yellow
    Write-Host "!! 本流程会收缩 userdata 并重格式：/data 原有数据全部销毁（f2fs 不可缩，必须重格式）" -ForegroundColor Yellow
    Write-Host "!! 旧 sda17 windows / sda15 esp 保留（rename 为 *-legacy），验证门过后可手动回收" -ForegroundColor Yellow
    $a = Read-Host "确认已备份 /data 重要数据、EDL/9008 救砖手段就绪、电量>50%，输入 YES 继续"
    if ($a -ne "YES") { Die "已中止" }
}

# ---------------- 1. PC 合并分段 ----------------
Banner "步骤 1/7：PC 合并分段（merge.ps1 + zstd.exe）"
& (Join-Path $Dir "merge.ps1") -SegmentsDir $SegmentsDir -Manifest $Manifest -OutFile $OutFile -ZstdExe $ZstdExe
if ($LASTEXITCODE -ne 0) { Die "合并失败" }

# ---------------- 2. 预检 + 型号锁 + 预算 ----------------
Banner "步骤 2/7：预检（adb 在线 / 型号锁 / 预算）"
& $Adb devices
$devs = (& $Adb devices) | Select-String -Pattern "device$|recovery$"
if (-not $devs) { Die "无在线设备（adb devices 为空）" }
AdbShellSu "mkdir -p $DevDir" | Out-Null
& $Adb push $Tools $DevDir | Out-Null
$info = AdbShellSu "$DevDir/device-tools/gptwrite --info $DISK"
$g = Parse-GptInfo ($info -join "`n")
if ($g.DiskBytes -lt $DISK_MIN -or $g.DiskBytes -gt $DISK_MAX) { Die "型号锁失败：disk=$($g.DiskBytes) 非 512GB 型号区间" }
if (-not $g.Entries.ContainsKey("userdata")) { Die "型号锁失败：无 userdata 项" }
$ud = $g.Entries["userdata"].size
if ([math]::Abs($ud - $UD_BASE) -gt $TOL) { Die "型号锁失败：userdata=$ud ≠ 基线 $UD_BASE ±1GB" }
$nWin = @($info | Select-String '^entry:.*\bname=windows ').Count
if ($nWin -gt 1) { Die "检测到 $nWin 个同名 windows 分区（by-name 歧义）。先 rename 旧分区或确认设备状态" }
Write-Host "型号锁 OK：disk=$($g.DiskBytes) sector=$($g.Sector) userdata=$ud"
$need = $KeepGb * $GB + $espBytes + $winBytes + 2 * $GB
if ($need -gt $ud) { Die "预算不足：需要 $need B，userdata 仅 $ud B（缺口 $([math]::Ceiling(($need-$ud)/$GB)) GB）" }
Write-Host "预算 OK：需 $([math]::Ceiling($need/$GB)) GB ≤ userdata $([math]::Ceiling($ud/$GB)) GB"

# ---------------- 3. GPT 备份 ----------------
Banner "步骤 3/7：GPT 备份（回滚钥匙）"
$bkDev = "$DevDir/gpt-head.bin"
AdbShellSu "$DevDir/device-tools/gptwrite --backup $DISK $DevDir/gpt-head.bin $DevDir/gpt-tail.bin" | Out-Null
$bkDir = Join-Path $Dir "gpt-backup"
New-Item -ItemType Directory -Force -Path $bkDir | Out-Null
& $Adb pull "$DevDir/gpt-head.bin" (Join-Path $bkDir "gpt-head.bin") | Out-Null
& $Adb pull "$DevDir/gpt-tail.bin" (Join-Path $bkDir "gpt-tail.bin") | Out-Null
Write-Host "备份已存证：$bkDir（回滚 = gptwrite --restore $DISK head tail --force）"

# ---------------- 4. recovery：rename + GPT 修补 ----------------
if (-not $SkipGpt) {
    Banner "步骤 4/7：recovery GPT 修补（rename 消歧 + apply）"
    AdbShellSu "$DevDir/device-tools/gptwrite --rename $DISK windows windows-legacy --force" | Out-Null
    AdbShellSu "$DevDir/device-tools/gptwrite --rename $DISK esp esp-legacy --force" | Out-Null
    $newEnd = [int64]([math]::Floor($KeepGb * $GB / $g.Sector)) - 1
    $dry = AdbShellSu "$DevDir/device-tools/gptwrite --apply $DISK --shrink userdata $newEnd --add esp esp $espBytes --add windows msdata $winBytes --dry-run"
    $dry -join "`n" | Write-Host
    if (-not $Force) {
        $a = Read-Host "确认按上表修补 GPT（YES）"
        if ($a -ne "YES") { Die "已中止（GPT 未动；备份已存证）" }
    }
    & $Adb reboot recovery
    if (-not (AdbWait)) { Die "recovery adb 等待超时" }
    $idOut = AdbShellSu "id"
    if ("$idOut" -notmatch "uid=0") {
        Write-Host "警告：recovery adb 非 root（plan B）：本脚本的修补/格式化/播种步骤需要 root。" -ForegroundColor Yellow
        Write-Host "plan B：在 root 安卓上运行 flash-android.sh 阶段一完成修补+清数据，再回本脚本继续（或全程用安卓脚本）。" -ForegroundColor Yellow
        Die "recovery 无 root，中止（GPT 未动）"
    }
    AdbShellSu "$DevDir/device-tools/gptwrite --apply $DISK --shrink userdata $newEnd --add esp esp $espBytes --add windows msdata $winBytes --force"
    # 刷新表：节点解析必须用 apply 后的新表（新 esp/windows 节点）
    $info = AdbShellSu "$DevDir/device-tools/gptwrite --info $DISK"
    $g = Parse-GptInfo ($info -join "`n")
} else {
    Write-Host "SkipGpt：跳过 GPT 修补（设备已按布局分好区；复核尺寸）"
    $info2 = AdbShellSu "$DevDir/device-tools/gptwrite --info $DISK"
    $g = Parse-GptInfo ($info2 -join "`n")
    if ($g.Entries["windows"].size -ne $winBytes) { Die "SkipGpt 复核失败：windows=$($g.Entries['windows'].size) ≠ $winBytes" }
}

# ---------------- 6. userdata 重格式 + ESP 播种 ----------------
Banner "步骤 5/7：userdata 重格式（必须）+ 新 ESP 格式化/播种"
$udNode = $g.Entries["userdata"].node
$fmtOk = $false
    $r = AdbShellSu "$DevDir/device-tools/mkfs.f2fs -f $udNode" 2>&1  # -q 标志 f2fs 版本差异大，不传
if ($LASTEXITCODE -eq 0) { $fmtOk = $true; Write-Host "mkfs.f2fs OK（捆绑静态件）" }
if (-not $fmtOk) {
    Write-Host "自动格式化不可用。必须手动：recovery 菜单【格式化数据 / 清除数据】" -ForegroundColor Yellow
    if (-not $Force) { Read-Host "手动清数据完成后按回车继续" }
}
$espNode = $g.Entries["esp"].node
$legacyEsp = $g.Entries["esp-legacy"]
if ($legacyEsp) {
    # 优先捆绑静态 mkfs.fat；缺失则回退设备自带
    $mkfat = "$DevDir/device-tools/mkfs.fat"
    $probe = AdbShellSu "ls $DevDir/device-tools/mkfs.fat" 2>&1
    if ($LASTEXITCODE -ne 0) { $mkfat = "mkfs.fat" }
    AdbShellSu "$mkfat -F 32 -n ESP $espNode" | Out-Null
    if ($LASTEXITCODE -ne 0) { Die "mkfs.fat 失败（捆绑件与设备自带均不可用）" }
    AdbShellSu "mkdir -p /mnt/oldesp /mnt/newesp" | Out-Null
    AdbShellSu "mount -t vfat $($legacyEsp.node) /mnt/oldesp" | Out-Null
    AdbShellSu "mount -t vfat $espNode /mnt/newesp" | Out-Null
    if ($LASTEXITCODE -eq 0) {
        AdbShellSu "cp -r /mnt/oldesp/. /mnt/newesp/" | Out-Null
        AdbShellSu "umount /mnt/newesp" | Out-Null
        AdbShellSu "umount /mnt/oldesp" | Out-Null
        Write-Host "ESP 播种 OK（旧 ESP sda15 引导文件/BCD 已复制到新 ESP）"
    } else {
        Write-Host "警告：recovery 内 vfat 挂载失败（plan B：开机进 root 安卓后补做 ESP 播种）" -ForegroundColor Yellow
        $script:EspPending = $true
    }
} else {
    Write-Host "注意：未发现 esp-legacy（SkipGpt/已播种设备），跳过播种"
}

# ---------------- 7. fastboot 写入 + 复核 ----------------
Banner "步骤 6/7：fastboot 写入 windows（$winBytes B 精确匹配）"
& $Adb reboot fastboot
Start-Sleep -Seconds 5
$fb = $false
for ($i = 0; $i -lt 30; $i++) {
    $fl = (& $Fastboot devices 2>$null) | Select-String "fastboot"
    if ($fl) { $fb = $true; break }
    Start-Sleep -Seconds 2
}
if (-not $fb) { Die "未进入 fastboot（fastboot devices 为空）" }
& $Fastboot flash windows $OutFile
if ($LASTEXITCODE -ne 0) { Die "fastboot flash 失败" }
Write-Host "写入完成。重启并复核..."
& $Fastboot reboot
if (-not (AdbWait)) { Die "重启后 adb 等待超时" }

Banner "步骤 7/7：复核 + 后续指引"
$info3 = AdbShellSu "$DevDir/device-tools/gptwrite --info $DISK"
$g3 = Parse-GptInfo ($info3 -join "`n")
if ($g3.Entries["windows"].size -ne $winBytes) { Die "复核失败：windows 尺寸不符" }
$wNode = $g3.Entries["windows"].node
AdbShellSu "$DevDir/device-tools/sparseflash --info $wNode" | Write-Host
if ($script:EspPending) {
    Write-Host "待办（plan B）：root 安卓下补做 ESP 播种（见指南 §方案 F plan B）" -ForegroundColor Yellow
}
Write-Host ""
Write-Host "后续（过渡启动）："
Write-Host "  1. 旧 Windows 仍在 sda17（windows-legacy）：先正常启动一次旧 Windows"
Write-Host "  2. 旧 Windows 内跑 esp-bootstrap 的 BCD 重定向（指向新 windows 分区偏移）"
Write-Host "  3. 重启 → 新 Windows 首启（CaiHongLoop + 证书 + 驱动 + compact + NetFx3）"
Write-Host "  4. 验证门全过后可选清理：gptwrite --remove $DISK windows-legacy --force"
Write-Host "回滚：gptwrite --restore $DISK gpt-backup\gpt-head.bin gpt-backup\gpt-tail.bin --force"
Write-Host ""
Write-Host "DONE"
