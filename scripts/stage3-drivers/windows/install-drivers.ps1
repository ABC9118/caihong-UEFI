# install-drivers.ps1 - unattended driver injection for caihong Windows 11 ARM64.
#
# Interactive (default):
#   powershell -NoProfile -ExecutionPolicy Bypass -File .\install-drivers.ps1 [-Only touch|wifi|gpu]
#
# Unattended (boot-time, no input, no UI, safe to repeat):
#   powershell -NoProfile -ExecutionPolicy Bypass -File .\install-drivers.ps1 -Auto
#   -Auto implies: no prompts, retries, machine-readable result JSON, done marker.
#
# -Auto is designed to be triggered by SetupComplete.cmd / RunOnce / a SYSTEM
# scheduled task that the Android flash app plants before first boot. It is
# idempotent: once the done marker exists AND verification passes it exits 0.
#
# Files this script writes (all under %SystemRoot%\caihong\):
#   install-drivers.log            text log
#   driver-inject-result.json      per-item status (readable from Android later)
#   drivers.done                   marker: everything verified OK
#
# Test-signed drivers need testsigning ON. The script checks it, tries to set
# it with bcdedit when missing (needs a reboot to take effect) and records the
# state in the result JSON so the caller can decide to reboot.

param(
    [string]$Root = $PSScriptRoot,
    [ValidateSet('all', 'touch', 'wifi', 'gpu')]
    [string]$Only = 'all',
    [switch]$Auto,
    [int]$WaitSeconds = 90
)

$ErrorActionPreference = 'Continue'

$StateDir = Join-Path $env:SystemRoot 'caihong'
if (-not (Test-Path -LiteralPath $StateDir)) { New-Item -ItemType Directory -Force -Path $StateDir | Out-Null }
$Log = if ($Auto) { Join-Path $StateDir 'install-drivers.log' } else { Join-Path $Root 'install-drivers.log' }
$ResultJson = Join-Path $StateDir 'driver-inject-result.json'
$DoneMarker = Join-Path $StateDir 'drivers.done'

$Result = [ordered]@{
    time       = (Get-Date).ToString('o')
    auto       = [bool]$Auto
    only       = $Only
    root       = $Root
    testsigning = $null
    steps      = @()
    ok         = $false
}

function L([string]$m) {
    Write-Host $m
    try { [System.IO.File]::AppendAllText($Log, (Get-Date).ToString('s') + ' ' + $m + "`r`n") } catch {}
}

function Step([string]$name, [bool]$ok, [string]$detail) {
    $script:Result.steps += [ordered]@{ step = $name; ok = $ok; detail = $detail }
    L ("STEP {0} ok={1} {2}" -f $name, $ok, $detail)
}

function Run([string]$exe, [string]$argline, [int]$timeoutMs = 120000) {
    L ("RUN  {0} {1}" -f $exe, $argline)
    try {
        $p = Start-Process -FilePath $exe -ArgumentList $argline -NoNewWindow -PassThru
        if (-not $p.WaitForExit($timeoutMs)) {
            try { $p.Kill() } catch {}
            L '     TIMEOUT'
            return 124
        }
        $code = $p.ExitCode
    } catch {
        L ("     spawn error: " + $_.Exception.Message)
        return 255
    }
    L ("     exit={0}" -f $code)
    return $code
}

function Get-Admin {
    try {
        return ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
    } catch { return $false }
}

if (-not (Get-Admin)) {
    L 'NOT ELEVATED'
    if ($Auto) { L 'auto mode requires SYSTEM/Administrator context - exiting 1'; exit 1 }
    try {
        Start-Process -FilePath 'powershell.exe' -Verb RunAs -ArgumentList @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $PSCommandPath, '-Root', $Root, '-Only', $Only) | Out-Null
    } catch { L ("elevation failed: " + $_.Exception.Message) }
    exit 1
}

L ("=== install-drivers {0} auto={1} only={2} root={3}" -f (Get-Date).ToString('o'), $Auto, $Only, $Root)

# ---------------------------------------------------------------- early exit
if ($Auto -and (Test-Path -LiteralPath $DoneMarker) -and (Test-Path -LiteralPath $ResultJson)) {
    try {
        $prev = Get-Content -LiteralPath $ResultJson -Raw | ConvertFrom-Json
        if ($prev.ok -eq $true) { L 'done marker + previous result ok -> nothing to do'; exit 0 }
    } catch {}
    L 'done marker present but result unreadable -> re-running'
}

# ------------------------------------------------------------ testsigning
try {
    $bcd = & bcdedit.exe /enum '{current}' 2>&1 | Out-String
    if ($bcd -match 'testsigning\s+Yes') { $Result.testsigning = 'on'; L 'testsigning = ON' }
    elseif ($bcd -match 'testsigning\s+No') {
        $Result.testsigning = 'set-pending-reboot'
        L 'testsigning = OFF -> setting bcdedit /set testsigning on (reboot required)'
        [void](Run 'bcdedit.exe' '/set testsigning on')
    } else {
        $Result.testsigning = 'set-pending-reboot'
        L 'testsigning = not set -> setting it (reboot required)'
        [void](Run 'bcdedit.exe' '/set testsigning on')
    }
} catch { L 'testsigning check failed' }

# ------------------------------------------------------------- wait for PnP
if ($Auto) {
    $ready = $false
    $deadline = (Get-Date).AddSeconds($WaitSeconds)
    while ((Get-Date) -lt $deadline) {
        try {
            $null = Get-PnpDevice -ErrorAction Stop | Select-Object -First 1
            if ($null -ne $null) { }
            $ready = $true
            break
        } catch { Start-Sleep -Seconds 3 }
    }
    Step 'pnp-ready' $ready ("waited up to {0}s" -f $WaitSeconds)
}

function Add-Cert([string]$cer) {
    if (-not (Test-Path -LiteralPath $cer)) { Step ('cert ' + (Split-Path $cer -Leaf)) $false 'missing file'; return }
    $c1 = Run 'certutil.exe' ('-addstore -f Root "{0}"' -f $cer)
    $c2 = Run 'certutil.exe' ('-addstore -f TrustedPublisher "{0}"' -f $cer)
    Step ('cert ' + (Split-Path $cer -Leaf)) (($c1 -eq 0) -and ($c2 -eq 0)) ("root={0} trusted={1}" -f $c1, $c2)
}

function Add-Inf([string]$inf, [int]$tries = 3) {
    if (-not (Test-Path -LiteralPath $inf)) { Step ('inf ' + (Split-Path $inf -Leaf)) $false 'missing file'; return $false }
    $ok = $false
    for ($i = 1; $i -le $tries; $i++) {
        $code = Run 'pnputil.exe' ('/add-driver "{0}" /install' -f $inf)
        if ($code -eq 0) { $ok = $true; break }
        L (" attempt {0}/{1} failed code={2}; sleeping 5s" -f $i, $tries, $code)
        Start-Sleep -Seconds 5
    }
    Step ('inf ' + (Split-Path $inf -Leaf)) $ok ("tries={0}" -f $tries)
    return $ok
}

$doTouch = ($Only -eq 'all' -or $Only -eq 'touch')
$doWifi  = ($Only -eq 'all' -or $Only -eq 'wifi')
$doGpu   = ($Only -eq 'all' -or $Only -eq 'gpu')

if ($doTouch) {
    L '--- TOUCH ---'
    Add-Cert (Join-Path $Root 'touch\caihongtouch-test.cer')
    [void](Add-Inf (Join-Path $Root 'touch\caihongtouch.inf'))
}

if ($doWifi) {
    L '--- WIFI ---'
    Add-Cert (Join-Path $Root 'wifi\caihong-woa-wifi-test.cer')
    [void](Add-Inf (Join-Path $Root 'wifi\bridge\tb710wcn.inf'))
    [void](Add-Inf (Join-Path $Root 'wifi\qcwlan\qcwlanhmt8380.inf'))
}

if ($doGpu) {
    L '--- GPU ---'
    Add-Cert (Join-Path $Root 'gpu\kmd\caihong-woa-gpu-test.cer')
    [void](Add-Inf (Join-Path $Root 'gpu\kmd\Adreno750.inf'))

    $sys32 = Join-Path $env:SystemRoot 'System32'
    $wow   = Join-Path $env:SystemRoot 'SysWOW64'
    $copied = 0
    foreach ($pair in @(
        @{ Src = 'gpu\umd\arm64'; Dst = $sys32 },
        @{ Src = 'gpu\umd\x86';   Dst = $wow }
    )) {
        $srcDir = Join-Path $Root $pair.Src
        if (-not (Test-Path -LiteralPath $srcDir)) { L ("no {0}" -f $srcDir); continue }
        foreach ($f in Get-ChildItem -LiteralPath $srcDir -File) {
            try { Copy-Item -LiteralPath $f.FullName -Destination (Join-Path $pair.Dst $f.Name) -Force; $copied++ }
            catch { L ("copy failed {0}: {1}" -f $f.Name, $_.Exception.Message) }
        }
    }
    Step 'gpu-umd-copy' ($copied -ge 8) ("copied={0}" -f $copied)

    $fwDir = Join-Path $env:SystemRoot 'System32\drivers\adreno750'
    New-Item -ItemType Directory -Force -Path $fwDir | Out-Null
    $fwSrc = Join-Path $Root 'gpu\firmware'
    $fwN = 0
    if (Test-Path -LiteralPath $fwSrc) {
        foreach ($f in Get-ChildItem -LiteralPath $fwSrc -File) {
            try { Copy-Item -LiteralPath $f.FullName -Destination (Join-Path $fwDir $f.Name) -Force; $fwN++ } catch {}
        }
    }
    Step 'gpu-firmware-copy' ($fwN -ge 3) ("copied={0}" -f $fwN)

    $icdArm = Join-Path $sys32 'freedreno_icd.aarch64.json'
    $icdX86 = Join-Path $wow   'freedreno_icd.x86.json'
    $r1 = Run 'reg.exe' ('add "HKLM\SOFTWARE\Khronos\Vulkan\Drivers" /v "{0}" /t REG_DWORD /d 0 /f' -f $icdArm)
    $r2 = Run 'reg.exe' ('add "HKLM\SOFTWARE\WOW6432Node\Khronos\Vulkan\Drivers" /v "{0}" /t REG_DWORD /d 0 /f' -f $icdX86)
    Step 'gpu-vulkan-icd' (($r1 -eq 0) -and ($r2 -eq 0)) ("arm={0} x86={1}" -f $r1, $r2)
}

L '--- rescan devices ---'
[void](Run 'pnputil.exe' '/scan-devices')

# ------------------------------------------------------------- verification
$allOk = $true
function Check-Present([string]$infName) {
    try {
        $out = & pnputil.exe /enum-drivers 2>&1 | Out-String
        return ($out -match [regex]::Escape($infName))
    } catch { return $false }
}

if ($doTouch) {
    $has = Check-Present 'caihongtouch.inf'
    Step 'verify-touch-package' $has 'pnputil enum-drivers contains caihongtouch.inf'
    if (-not $has) { $allOk = $false }
    try {
        $d = Get-PnpDevice -InstanceId 'ACPI\NVT36532\0' -ErrorAction Stop | Select-Object -First 1
        Step 'verify-touch-node' ($d.Status -eq 'OK') ("status={0} problem={1}" -f $d.Status, $d.Problem)
    } catch { Step 'verify-touch-node' $false 'node not present'; $allOk = $false }
}
if ($doWifi) {
    $has1 = Check-Present 'tb710wcn.inf'
    $has2 = Check-Present 'qcwlanhmt8380.inf'
    Step 'verify-wifi-packages' ($has1 -and $has2) ("bridge={0} qcwlan={1}" -f $has1, $has2)
    if (-not ($has1 -and $has2)) { $allOk = $false }
}
if ($doGpu) {
    $has = Check-Present 'Adreno750.inf'
    Step 'verify-gpu-package' $has 'pnputil enum-drivers contains Adreno750.inf'
    if (-not $has) { $allOk = $false }
    try {
        $d = Get-PnpDevice -InstanceId 'ACPI\QCOM0750\0' -ErrorAction Stop | Select-Object -First 1
        Step 'verify-gpu-node' ($d.Status -eq 'OK') ("status={0} problem={1}" -f $d.Status, $d.Problem)
    } catch { Step 'verify-gpu-node' $false 'node not present'; $allOk = $false }
}

$Result.ok = $allOk
try {
    $Result | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $ResultJson -Encoding UTF8
} catch { L ("result json write failed: " + $_.Exception.Message) }
L ("RESULT ok={0} -> {1}" -f $allOk, $ResultJson)

Write-Host ''
Write-Host '========== install-drivers summary =========='
foreach ($s in $Result.steps) {
    $mark = if ($s.ok) { 'OK  ' } else { 'FAIL' }
    Write-Host ("[{0}] {1}  {2}" -f $mark, $s.step, $s.detail)
}
Write-Host ("OVERALL: {0}" -f $(if ($allOk) { 'ALL OK' } else { 'SOME FAILED' }))
Write-Host ("LOG: {0}" -f $Log)
Write-Host ("JSON: {0}" -f $ResultJson)
Write-Host '============================================'
if (-not $Auto) { try { Read-Host 'Press Enter to close' | Out-Null } catch {} }

if ($allOk) {
    try { Set-Content -LiteralPath $DoneMarker -Value (Get-Date).ToString('o') -Encoding ASCII } catch {}
    L '=== install-drivers done (all ok) ==='
    exit 0
} else {
    L '=== install-drivers done (SOME FAILED - will retry next boot) ==='
    exit 1
}
