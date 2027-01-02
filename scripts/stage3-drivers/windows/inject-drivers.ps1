# inject-drivers.ps1 - manifest-driven, unattended driver injection (caihong).
#
# Designed for the Android flash app: the app drops a driver tree + manifest.json
# onto the offline Windows volume; every Windows boot a SYSTEM scheduled task
# runs this script and applies whatever is new (or forced).
#
#   inject-drivers.ps1              (interactive; defaults Root = <script dir>)
#   inject-drivers.ps1 -Auto        (no UI; logs to %SystemRoot%\caihong\inject.log)
#   inject-drivers.ps1 -Only gpu -Force
#
# Layout (Root, e.g. C:\Windows\caihong\win-drivers):
#   manifest.json     {schema, packages:[{id, version, certs[], infs[], infNames[],
#                      nodes[], umd{arm64,x86}, firmware, reg[]}]}
#   touch\... wifi\... gpu\...
# State:
#   %SystemRoot%\caihong\inject-state.json   per-package applied version + ok
#   %SystemRoot%\caihong\inject.log
#   %SystemRoot%\caihong\inject-result.json  this run's outcome
#
# Why this shape: adding a new driver = drop files + add one manifest entry;
# updating a driver = raise its version (or set a "force" flag file) and the
# next boot re-applies only that package. Nothing in the script hard-codes
# package lists.

param(
    [string]$Root = $PSScriptRoot,
    [switch]$Auto,
    [switch]$Force,
    [string]$Only = '',
    [int]$WaitSeconds = 90
)

$ErrorActionPreference = 'Continue'
$StateDir = Join-Path $env:SystemRoot 'caihong'
if (-not (Test-Path -LiteralPath $StateDir)) { New-Item -ItemType Directory -Force -Path $StateDir | Out-Null }
$LogPath = if ($Auto) { Join-Path $StateDir 'inject.log' } else { Join-Path $Root 'inject.log' }
$StateFile = Join-Path $StateDir 'inject-state.json'
$ResultFile = Join-Path $StateDir 'inject-result.json'
$ManifestPath = Join-Path $Root 'manifest.json'

function L([string]$m) {
    Write-Host $m
    try { [System.IO.File]::AppendAllText($LogPath, (Get-Date).ToString('s') + ' ' + $m + "`r`n") } catch {}
}
function Run([string]$exe, [string]$argline, [int]$timeoutMs = 180000) {
    L ("RUN {0} {1}" -f $exe, $argline)
    try {
        $p = Start-Process -FilePath $exe -ArgumentList $argline -NoNewWindow -PassThru
        if (-not $p.WaitForExit($timeoutMs)) { try { $p.Kill() } catch {}; L ' TIMEOUT'; return 124 }
        L (" exit={0}" -f $p.ExitCode); return $p.ExitCode
    } catch { L (" spawn error: " + $_.Exception.Message); return 255 }
}
function IsAdmin {
    try { return ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator) } catch { return $false }
}

if (-not (IsAdmin)) {
    L 'NOT ELEVATED'
    if ($Auto) { exit 1 }
    Start-Process -FilePath 'powershell.exe' -Verb RunAs -ArgumentList @('-NoProfile','-ExecutionPolicy','Bypass','-File',$PSCommandPath,'-Root',$Root,'-Only',$Only) | Out-Null
    exit 1
}

L ("=== inject {0} auto={1} force={2} only='{3}' root={4}" -f (Get-Date).ToString('o'), $Auto, $Force, $Only, $Root)
if (-not (Test-Path -LiteralPath $ManifestPath)) { L "ABORT: manifest missing at $ManifestPath"; exit 1 }
$mf = $null
try { $mf = Get-Content -LiteralPath $ManifestPath -Raw | ConvertFrom-Json } catch { L ("ABORT: manifest unreadable: " + $_.Exception.Message); exit 1 }

$state = @{}
if (Test-Path -LiteralPath $StateFile) {
    try { $state = @{}; (Get-Content -LiteralPath $StateFile -Raw | ConvertFrom-Json).packages.PSObject.Properties | ForEach-Object { $state[$_.Name] = $_.Value } } catch { $state = @{} }
}

# touch-only force marker the caller can drop next to the manifest
if (Test-Path -LiteralPath (Join-Path $Root 'force.flag')) { $Force = $true; L 'force.flag present -> Force' }

# testsigning (informational; set if off, note reboot)
try {
    $bcd = & bcdedit.exe /enum '{current}' 2>&1 | Out-String
    if ($bcd -match 'testsigning\s+Yes') { L 'testsigning ON' }
    else { L 'testsigning OFF -> bcdedit /set testsigning on (reboot needed)'; [void](Run 'bcdedit.exe' '/set testsigning on') }
} catch {}

if ($Auto) {
    $deadline = (Get-Date).AddSeconds($WaitSeconds); $ready = $false
    while ((Get-Date) -lt $deadline) {
        try { $null = Get-PnpDevice -ErrorAction Stop | Select-Object -First 1; $ready = $true; break } catch { Start-Sleep -Seconds 3 }
    }
    L ("pnp-ready={0}" -f $ready)
}

$result = [ordered]@{ time = (Get-Date).ToString('o'); auto = [bool]$Auto; packages = @(); ok = $true }

function Add-Cert([string]$rel) {
    $cer = Join-Path $Root $rel
    if (-not (Test-Path -LiteralPath $cer)) { L ("missing cert {0}" -f $rel); return $false }
    $a = Run 'certutil.exe' ('-addstore -f Root "{0}"' -f $cer)
    $b = Run 'certutil.exe' ('-addstore -f TrustedPublisher "{0}"' -f $cer)
    return (($a -eq 0) -and ($b -eq 0))
}
function Add-Inf([string]$rel) {
    $inf = Join-Path $Root $rel
    if (-not (Test-Path -LiteralPath $inf)) { L ("missing inf {0}" -f $rel); return $false }
    for ($i = 1; $i -le 3; $i++) {
        $c = Run 'pnputil.exe' ('/add-driver "{0}" /install' -f $inf)
        # 0 = installed, 259 (ERROR_NO_MORE_ITEMS) = package staged but no device needed an update
        if ($c -eq 0 -or $c -eq 259) { return $true }
        Start-Sleep -Seconds 5
    }
    return $false
}
function Verify-Package($pkg) {
    $ok = $true
    try {
        $enum = & pnputil.exe /enum-drivers 2>&1 | Out-String
        foreach ($n in @($pkg.infNames)) { if ($n -and ($enum -notmatch [regex]::Escape($n))) { $ok = $false; L ("verify: inf not present " + $n) } }
    } catch { $ok = $false }
    foreach ($n in @($pkg.nodes)) {
        if (-not $n) { continue }
        try {
            $d = Get-PnpDevice -InstanceId $n -ErrorAction Stop | Select-Object -First 1
            if ($d.Status -ne 'OK') { $ok = $false; L ("verify: {0} status={1} problem={2}" -f $n, $d.Status, $d.Problem) }
        } catch { $ok = $false; L ("verify: {0} not present" -f $n) }
    }
    return $ok
}

foreach ($pkg in @($mf.packages)) {
    $id = [string]$pkg.id
    if ($Only -and ($id -ne $Only)) { continue }
    $ver = [string]$pkg.version
    $prev = $state[$id]
    $applied = $false
    if ($prev -and ($prev.version -eq $ver) -and ($prev.ok -eq $true)) { $applied = $true }

    L ("--- package {0} v{1} (applied={2})" -f $id, $ver, $applied)
    $entryOk = $true
    if ($applied -and (-not $Force)) {
        if (-not (Verify-Package $pkg)) { L 'state says ok but verification fails -> reinstall'; $applied = $false }
    }
    if ((-not $applied) -or $Force) {
        foreach ($c in @($pkg.certs)) { if ($c) { if (-not (Add-Cert $c)) { $entryOk = $false } } }
        foreach ($i in @($pkg.infs)) { if ($i) { if (-not (Add-Inf $i)) { $entryOk = $false } } }
        if ($pkg.umd) {
            $sys32 = Join-Path $env:SystemRoot 'System32'; $wow = Join-Path $env:SystemRoot 'SysWOW64'
            foreach ($pair in @(@{ s = $pkg.umd.arm64; d = $sys32 }, @{ s = $pkg.umd.x86; d = $wow })) {
                $sd = Join-Path $Root ([string]$pair.s)
                if (Test-Path -LiteralPath $sd) { foreach ($f in Get-ChildItem -LiteralPath $sd -File) { try { Copy-Item -LiteralPath $f.FullName -Destination (Join-Path $pair.d $f.Name) -Force } catch { $entryOk = $false } } }
            }
        }
        if ($pkg.firmware) {
            $fd = Join-Path $pkg.firmware.dest ''  # e.g. System32\drivers\adreno750
            $dst = Join-Path $env:SystemRoot $fd
            New-Item -ItemType Directory -Force -Path $dst | Out-Null
            $fs = Join-Path $Root ([string]$pkg.firmware.src)
            if (Test-Path -LiteralPath $fs) { foreach ($f in Get-ChildItem -LiteralPath $fs -File) { try { Copy-Item -LiteralPath $f.FullName -Destination (Join-Path $dst $f.Name) -Force } catch { $entryOk = $false } } }
        }
        foreach ($r in @($pkg.reg)) {
            if ($r) { [void](Run 'reg.exe' ([string]$r)) }
        }
        if ($entryOk) { $entryOk = Verify-Package $pkg }
        $state[$id] = [ordered]@{ version = $ver; ok = [bool]$entryOk; time = (Get-Date).ToString('o') }
    }
    $result.packages += [ordered]@{ id = $id; version = $ver; ok = [bool]$entryOk }
    if (-not $entryOk) { $result.ok = $false }
}

L '--- rescan devices ---'
[void](Run 'pnputil.exe' '/scan-devices')

try {
    $st = @{ packages = @{} }
    foreach ($k in $state.Keys) { $st.packages[$k] = $state[$k] }
    ($st | ConvertTo-Json -Depth 6) | Set-Content -LiteralPath $StateFile -Encoding UTF8
} catch { L ("state write failed: " + $_.Exception.Message) }
try { ($result | ConvertTo-Json -Depth 6) | Set-Content -LiteralPath $ResultFile -Encoding UTF8 } catch {}

L ("RESULT ok={0} -> {1}" -f $result.ok, $ResultFile)

Write-Host ''
Write-Host '========== inject-drivers summary =========='
foreach ($p in $result.packages) {
    $mark = if ($p.ok) { 'OK  ' } else { 'FAIL' }
    Write-Host ("[{0}] {1} v{2}" -f $mark, $p.id, $p.version)
}
Write-Host ("OVERALL: {0}" -f $(if ($result.ok) { 'ALL OK' } else { 'SOME FAILED' }))
Write-Host ("LOG:    {0}" -f $LogPath)
Write-Host ("RESULT: {0}" -f $ResultFile)
Write-Host ("STATE:  {0}" -f $StateFile)
Write-Host '============================================'
if (-not $Auto) { try { Read-Host 'Press Enter to close' | Out-Null } catch {} }

if ($result.ok) { exit 0 } else { exit 1 }
