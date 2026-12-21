# install-touch.ps1 - runs INSIDE WinPE from \Program Files\StartAllBack\caihong\
# (winpeshl.ini [LaunchApps] -> touch-install.cmd -> this script).
#
# Evidence policy: every line goes to the console (that window is the primary report,
# because this WinPE could not write to the ESP in earlier attempts) AND to
# X:\caihong-touch-log.txt; if the ESP can be mounted the log is copied to
# \caihong\touch-log.txt on it (readable later from Android).
#
# Steps: find ESP -> trust bundled test cert -> report BCD testsigning ->
#        pnputil add-driver + drvload (bounded) -> device/driver status -> driver log.

$ErrorActionPreference = 'Continue'
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$Budget = 100          # seconds; hard bail so the PE is never held hostage
$Src = if ($env:CH_SRC) { $env:CH_SRC.TrimEnd('\') } else { $PSScriptRoot }
$LogFile = 'X:\caihong-touch-log.txt'
$Esp = $null

function Out-All([string]$m) {
    Write-Host $m
    try { Add-Content -LiteralPath $LogFile -Value $m -Encoding UTF8 -ErrorAction Stop } catch {}
}
function Run-Cap([string]$exe, [string]$args, [int]$ms) {
    # native call with a timeout so no single tool can wedge the session
    $p = Start-Process -FilePath $exe -ArgumentList $args -PassThru -NoNewWindow -ErrorAction SilentlyContinue
    if (-not $p) { return "cannot start $exe" }
    if (-not $p.WaitForExit($ms)) { try { $p.Kill() } catch {}; return "TIMEOUT>${ms}ms (killed)" }
    return "exit=$($p.ExitCode)"
}

Out-All "=== caihongtouch install (WinPE) $(Get-Date -Format s) src=$Src ==="

# --- 1. locate the ESP (partition that holds the BCD we booted) ---
$espPaths = @()
try { $espPaths = @(Get-ChildItem -Path '\\' -Directory -EA SilentlyContinue | ForEach-Object { $_.FullName }) } catch {}
foreach ($g in (cmd /c 'mountvol 2>nul')) {
    if ($g -match '^\s*(\\\\\?\\Volume\{[0-9a-f-]+\}\\)\s*$') {
        $gp = $Matches[1]
        if (Test-Path "${gp}EFI\Microsoft\Boot\bcd") { $Esp = $gp; break }
    }
}
if (-not $Esp) {
    foreach ($d in @('S','T','U','V','W','X','Y','Z','C','D','E','F','G','H')) {
        if (Test-Path "${d}:\EFI\Microsoft\Boot\bcd") { $Esp = "${d}:\"; break }
    }
}
if (-not $Esp) {
    # last resort: ask diskpart to give the EFI System Partition a letter
    Out-All 'ESP not visible; asking diskpart to mount it as S:'
    @(
        'list volume'
    ) | ForEach-Object { Out-All ("  dp: " + (cmd /c "echo $_ | diskpart 2>&1" | Out-String).Trim().Replace("`r`n", ' | ')) }
    Out-All ("  " + (Run-Cap 'diskpart.exe' '/c list volume' 20000))
    foreach ($d in @('S','T','U')) {
        $sc = "$env:TEMP\dp$d.txt"
        "@echo off`r`nselect volume $d`r`nassign letter=$d" | Out-File -FilePath $sc -Encoding ASCII
        Out-All ("  assign " + (Run-Cap 'diskpart.exe' "/s $sc" 15000))
        if (Test-Path "${d}:\EFI\Microsoft\Boot\bcd") { $Esp = "${d}:\"; break }
    }
}
Out-All "ESP=$Esp"
if ($Esp) {
    try {
        New-Item -ItemType Directory -Force -Path (Join-Path $Esp 'caihong') | Out-Null
        Copy-Item $LogFile (Join-Path $Esp 'caihong\touch-log.txt') -Force -EA SilentlyContinue
        Out-All "ESP writable: $(Join-Path $Esp 'caihong')"
    } catch { Out-All "ESP write failed: $_" }
}

# --- 2. trust the bundled test cert (PE registry is RAM, so every boot) ---
$cer = Join-Path $Src 'caihongtouch-test.cer'
if (Test-Path $cer) {
    foreach ($st in 'Root','TrustedPublisher') {
        try {
            Import-Certificate -FilePath $cer -CertStoreLocation "Cert:\LocalMachine\$st" -EA Stop | Out-Null
            Out-All "cert -> $st : OK"
        } catch {
            Out-All "cert -> $st : Import-Certificate failed; certutil: $(cmd /c "certutil -addstore -f $st `"$cer`" 2>&1" | Select-Object -Last 1)"
        }
    }
} else { Out-All "WARN cert missing: $cer" }

# --- 3. BCD: is test signing actually on for this boot? (we set it from the host) ---
if ($Esp) {
    $bcd = Join-Path $Esp 'EFI\Microsoft\Boot\bcd'
    $enum = (cmd /c "bcdedit /store `"$bcd`" /enum {7619dcc8-fafe-11d9-b411-000476eba25f} 2>&1" | Out-String)
    Out-All ("bcd: testsigning=" + [bool]($enum -match 'testsigning\s+Yes') + " nointegritychecks=" + [bool]($enum -match 'nointegritychecks\s+Yes'))
    if ($enum -notmatch 'testsigning\s+Yes') {
        Out-All ("setting testsigning from PE: " + (cmd /c "bcdedit /store `"$bcd`" /set {7619dcc8-fafe-11d9-b411-000476eba25f} testsigning on 2>&1" | Select-Object -Last 1))
    }
}
Out-All ("runtime IsRealTimeSigned/CI hints: " + (cmd /c 'bcdedit /enum {current} 2>&1' | Select-String 'testsigning' | Select-Object -First 1))

# --- 4. is our ACPI node even there? ---
Out-All '--- ACPI\NVT36532 as seen by PnP (before install) ---'
Out-All ((cmd /c 'pnputil /enum-devices /instanceid "ACPI\NVT36532" 2>&1' | Out-String).Trim())

# --- 5. load it: drvload (bounded) then pnputil ---
Out-All ('--- drvload caihongtouch.inf --- ' + (Run-Cap 'drvload.exe' "`"$Src\caihongtouch.inf`"" 30000))
Out-All ('--- pnputil /add-driver --- ' + (cmd /c "pnputil /add-driver `"$Src\caihongtouch.inf`" /install 2>&1" | Out-String).Trim())

for ($i = 1; $i -le 3; $i++) {
    $dev = Get-PnpDevice -PresentOnly -EA SilentlyContinue | Where-Object { $_.InstanceId -like 'ACPI\NVT36532*' } | Select-Object -First 1
    if ($dev) {
        Out-All ("try{0}: Status={1} Problem={2} Name={3}" -f $i, $dev.Status, $dev.Problem, $dev.FriendlyName)
        if ($dev.Status -eq 'OK') { break }
        Out-All ('  retry add-driver: ' + (cmd /c "pnputil /add-driver `"$Src\caihongtouch.inf`" /install 2>&1" | Select-Object -Last 2 | Out-String).Trim())
        Out-All ('  pnputil /scan-devices: ' + (cmd /c 'pnputil /scan-devices 2>&1' | Select-Object -Last 1))
    } else {
        Out-All "try${i}: ACPI\NVT36532 NOT enumerated (SSDT node not accepted or still starting)"
    }
    if ($sw.Elapsed.TotalSeconds -gt $Budget) { Out-All 'budget reached, stopping retries'; break }
    Start-Sleep -Seconds 3
}

Out-All '--- final device state ---'
Get-PnpDevice -PresentOnly -EA SilentlyContinue |
    Where-Object { $_.InstanceId -like 'ACPI\NVT36532*' -or $_.InstanceId -like 'HID*' -or $_.FriendlyName -match 'NT36532|Touch|HID' } |
    Format-Table Status,Problem,Class,FriendlyName,InstanceId -AutoSize | Out-String -Width 200 | ForEach-Object { Out-All $_.Trim() }

# --- 6. the driver's own log (X:\Windows\caihongtouch.log) ---
$drvlog = Join-Path $env:SystemRoot 'caihongtouch.log'
if (Test-Path $drvlog) {
    Out-All "=== driver log ($drvlog) ==="
    Get-Content $drvlog -EA SilentlyContinue | Select-Object -Last 60 | ForEach-Object { Out-All $_ }
} else { Out-All "no driver log at $drvlog (driver never started)" }

Copy-Item $LogFile 'X:\caihong-touch-log-copy.txt' -Force -EA SilentlyContinue
if ($Esp) { try { Copy-Item $LogFile (Join-Path $Esp 'caihong\touch-log.txt') -Force } catch {} }
Out-All ("=== done in {0:N0}s (log: X:\caihong-touch-log.txt, ESP copy: $(if($Esp){'yes'}else{'no'})) ===" -f $sw.Elapsed.TotalSeconds)
