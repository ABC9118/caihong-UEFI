# pe-usbphy-live.ps1 - run from the ESP by the WinPE boot stub (pe-usbphy-boot.cmd).
#
# Mirror of pe-touch-live.ps1 for caihongusbphy: each boot loads the small
# package once via drvload (single instance - run 3 showed the PnP restart
# choreography spawns a conflicting second instance that truncates the log
# and fails its mappings), then snapshots the driver log back to the same FAT
# directory.  Only the ~10 KB package changes between iterations - no 967 MB
# WIM rebuild.
#
# NOTE: caihongusbphy logs to \SystemRoot\caihongusbphy.log (PE ramdisk).  The
# read-only probe is low-bugcheck-risk, so the ramdisk log is snapshotted to the
# ESP after the run.  (For the write-sequence phase we will add touch-style
# LogPath-registry ESP-native logging so a crash cannot lose the log.)

param([string]$Root = $PSScriptRoot)

$ErrorActionPreference = 'Continue'
$RunLog = Join-Path $Root 'run-usbphy.txt'
$Inf = Join-Path $Root 'caihongusbphy.inf'
$Sys = Join-Path $Root 'caihongusbphy.sys'
$Cat = Join-Path $Root 'caihongusbphy.cat'
$Cer = Join-Path $Root 'caihongusbphy-test.cer'
$DriverLog = Join-Path $env:SystemRoot 'caihongusbphy.log'
$SetupApiLog = Join-Path $env:SystemRoot 'INF\setupapi.dev.log'

function Add-Log([string]$Message) {
    Write-Host $Message
    # WinPE PowerShell cannot resolve [System.IO.File]::Open overloads (proven on
    # the touch harness); AppendAllText works, Add-Content is the last-resort fallback.
    try { [System.IO.File]::AppendAllText($RunLog, $Message + "`r`n") }
    catch { try { Add-Content -LiteralPath $RunLog -Value $Message -ErrorAction Stop } catch {} }
}

function Get-Sha256([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return 'missing' }
    try {
        $sha = [System.Security.Cryptography.SHA256]::Create()
        $stream = [System.IO.File]::OpenRead($Path)
        try { return ([BitConverter]::ToString($sha.ComputeHash($stream))).Replace('-', '').ToLowerInvariant() }
        finally { $sha.Dispose(); $stream.Dispose() }
    } catch { return 'hash-error' }
}

function Invoke-Capture {
    param([Parameter(Mandatory = $true)][string]$Exe, [string]$Arguments = '', [int]$TimeoutMs = 30000)
    $stdout = ''; $stderr = ''; $rc = 127; $p = $null
    try {
        # WinPE PowerShell can leave Start-Process -PassThru ExitCode null; drive the
        # .NET Process object directly so numeric exit codes are reliable.
        $psi = New-Object System.Diagnostics.ProcessStartInfo
        $psi.FileName = $Exe; $psi.Arguments = $Arguments
        $psi.UseShellExecute = $false; $psi.CreateNoWindow = $true
        $psi.RedirectStandardOutput = $true; $psi.RedirectStandardError = $true
        $p = New-Object System.Diagnostics.Process; $p.StartInfo = $psi
        if (-not $p.Start()) { throw "process did not start: $Exe" }
        $outTask = $p.StandardOutput.ReadToEndAsync(); $errTask = $p.StandardError.ReadToEndAsync()
        if (-not $p.WaitForExit($TimeoutMs)) { try { $p.Kill() } catch {}; try { [void]$p.WaitForExit(5000) } catch {}; $rc = 124 }
        else { $p.Refresh(); $rc = [int]$p.ExitCode }
        try { $stdout = $outTask.GetAwaiter().GetResult() } catch {}
        try { $stderr = $errTask.GetAwaiter().GetResult() } catch {}
    } catch { $rc = 127; $stderr = $_.ToString() }
    $parts = @(); if ($stdout) { $parts += @($stdout) }; if ($stderr) { $parts += @($stderr) }
    return [pscustomobject]@{ ExitCode = $rc; Output = (($parts | ForEach-Object { "$_" }) -join "`r`n").Trim() }
}

function Report-Capture([string]$Label, $Result) {
    Add-Log ("[{0}] exit={1}" -f $Label, $Result.ExitCode)
    if ($Result.Output) { foreach ($line in ($Result.Output -split "`r?`n")) { if ($line.Trim().Length -gt 0) { Add-Log ("  " + $line.TrimEnd()) } } }
}

# Fresh run log (WriteAllText is the only proven truncation API on this PE).
try { [System.IO.File]::WriteAllText($RunLog, "") } catch {}

$Started = Get-Date
Add-Log ("=== caihongusbphy ESP live package {0} ===" -f ($Started.ToString('yyyy-MM-dd HH:mm:ss')))
Add-Log ("root={0} systemRoot={1}" -f $Root, $env:SystemRoot)

# Preserve any probe log produced by a driver already baked into this WIM.
if (Test-Path -LiteralPath $DriverLog) {
    try { Copy-Item -LiteralPath $DriverLog (Join-Path $Root 'driver-log-embedded.txt') -Force; Add-Log 'saved pre-existing driver log as driver-log-embedded.txt' }
    catch { Add-Log ("could not snapshot pre-existing driver log: {0}" -f $_.Exception.Message) }
}

$missing = @($Inf, $Sys, $Cat, $Cer) | Where-Object { -not (Test-Path -LiteralPath $_) }
if ($missing.Count -gt 0) { Add-Log ("ABORT missing package files: {0}" -f (($missing | ForEach-Object { Split-Path $_ -Leaf }) -join ', ')); exit 2 }

Add-Log ("package sha256 sys={0}" -f (Get-Sha256 $Sys))
Add-Log ("package sha256 inf={0} cat={1} cer={2}" -f (Get-Sha256 $Inf), (Get-Sha256 $Cat), (Get-Sha256 $Cer))

# testsigning must be on for the throwaway CI cert to load.
$bcd = Invoke-Capture 'bcdedit.exe' '/enum {current}'
Report-Capture 'bcdedit current' $bcd
if ($bcd.Output -notmatch 'testsigning\s+Yes') { Add-Log 'WARNING PE loader does not report testsigning Yes; test-signed package may not load' }

# Trust the ephemeral CI certificate in the RAM registry.
Report-Capture 'cert Root' (Invoke-Capture 'certutil.exe' ('-addstore -f Root "{0}"' -f $Cer))
Report-Capture 'cert TrustedPublisher' (Invoke-Capture 'certutil.exe' ('-addstore -f TrustedPublisher "{0}"' -f $Cer))

# Locate the borrowed GPU node we bind (ACPI\QCOM0750).  Needed to restart it
# after installing so the fresh driver runs DriverEntry in this session.
$InstanceId = $null
try {
    $d = Get-PnpDevice -ErrorAction Stop | Where-Object { $_.InstanceId -like 'ACPI\QCOM0750*' } | Select-Object -First 1
    if ($d) { $InstanceId = $d.InstanceId }
} catch {}
if (-not $InstanceId) {
    $enum = Invoke-Capture 'pnputil.exe' '/enum-devices' 45000
    foreach ($line in ($enum.Output -split "`r?`n")) {
        if ($line -match 'ACPI\\QCOM0750\\[0-9A-Za-z]+') { $InstanceId = $Matches[0]; break }
    }
}
Add-Log ("QCOM0750 instance id: {0}" -f $(if ($InstanceId) { $InstanceId } else { 'NOT FOUND' }))

# Purge any stale caihongusbphy package/service from a previous iteration.
Add-Log 'stage: purge stale package + service'
$oldInfs = @(Get-ChildItem -LiteralPath (Join-Path $env:SystemRoot 'INF') -Filter 'oem*.inf' -ErrorAction SilentlyContinue |
    Where-Object { try { (Get-Content -LiteralPath $_.FullName -Raw -ErrorAction Stop) -match 'caihongusbphy' } catch { $false } })
foreach ($old in $oldInfs) {
    Add-Log ("purging DriverStore package {0}" -f $old.Name)
    Report-Capture ("delete-driver " + $old.Name) (Invoke-Capture 'pnputil.exe' ('/delete-driver "{0}" /uninstall' -f $old.Name) 45000)
}
Report-Capture 'sc delete old' (Invoke-Capture 'sc.exe' 'delete caihongusbphy')
$OldSys = Join-Path $env:SystemRoot 'System32\drivers\caihongusbphy.sys'
if (Test-Path -LiteralPath $OldSys) { Remove-Item -LiteralPath $OldSys -Force -ErrorAction SilentlyContinue }
Start-Sleep -Milliseconds 500

# ESP-native log channel (touch-proven): point the driver's LogPath at this ESP
# directory BEFORE drvload so its per-line-flushed log lands on the FAT volume
# and survives a bugcheck mid-probe (runs 5/6 crashed WHEA_UNCORRECTABLE_ERROR
# with zero ESP traces under ramdisk-only logging).  Control key instead of the
# service key: drvload rewrites service keys, package staging never touches
# Control keys.
$EspLog = Join-Path $Root 'driver-live-usbphy.txt'
if (Test-Path -LiteralPath $EspLog) {
    try { Move-Item -LiteralPath $EspLog (Join-Path $Root ('driver-log-' + (Get-Date -Format 'HHmmss') + '.txt')) -Force; Add-Log 'archived previous ESP-native driver log' }
    catch { Add-Log ("archive previous ESP log failed: " + $_.Exception.Message) }
}
$NtLogPath = '\??\' + $Root.TrimEnd('\') + '\driver-live-usbphy.txt'
Report-Capture 'reg LogPath' (Invoke-Capture 'reg.exe' ('add "HKLM\SYSTEM\CurrentControlSet\Control\CaiHongUsbPhyLog" /v LogPath /t REG_SZ /d "{0}" /f' -f $NtLogPath))

# Snapshot setupapi before install (crash evidence).
if (Test-Path -LiteralPath $SetupApiLog) { try { Copy-Item -LiteralPath $SetupApiLog (Join-Path $Root 'setupapi-pre-install.log') -Force } catch {} }

# Install the package - staging only, single instance.  Run 3 proved the
# multi-instance choreography is harmful: a PnP-started second instance
# truncates the log (FILE_OVERWRITE_IF) and its MmMapIoSpaceEx mappings
# conflict with the first instance's live mappings, so the captured log was
# the second instance's 116-byte FATAL stub while the first instance's full
# probe log had been overwritten.  PnP binding was already validated in runs
# 1-3 (the node reports 0x25 CM_PROB_FAILED_DRIVER_ENTRY - expected without
# AddDevice); drvload is the execution path and stays the only one.
Add-Log 'stage: install package (staging only, single instance)'
Report-Capture 'drvload' (Invoke-Capture 'drvload.exe' ('"{0}"' -f $Inf) 30000)
Report-Capture 'pnputil add-driver (no /install)' (Invoke-Capture 'pnputil.exe' ('/add-driver "{0}"' -f $Inf) 45000)
Start-Sleep -Seconds 3

# The borrowed node's instance id stays logged above for the record; the
# disable/enable/scan restart choreography is removed (see the run 3 note).

# The single drvload instance stays resident and SCM-invisible (run 2: sc
# stop -> 1052, sc query STOPPED/1077 while the log handle stayed open), so
# retrieval uses a method chain: Copy-Item (file free), cmd type (full-
# sharing opener, works against the ShareAccess build), .NET Open with
# FileShare.ReadWrite (last resort).
# Snapshot the driver log + setupapi back to the ESP (FAT survives the session).
if (Test-Path -LiteralPath $DriverLog) {
    $Snap = Join-Path $Root ('driver-log-' + (Get-Date -Format 'HHmmss') + '.txt')
    $Copied = $false
    try { Copy-Item -LiteralPath $DriverLog $Snap -Force; $Copied = $true; Add-Log 'driver log snapshotted to ESP (Copy-Item)' }
    catch { Add-Log ("snapshot Copy-Item failed: " + $_.Exception.Message) }
    if (-not $Copied) {
        $r = Invoke-Capture 'cmd.exe' ('/c type "{0}" > "{1}"' -f $DriverLog, $Snap) 30000
        if ($r.ExitCode -eq 0 -and (Test-Path -LiteralPath $Snap) -and ((Get-Item -LiteralPath $Snap).Length -gt 0)) {
            $Copied = $true; Add-Log 'driver log snapshotted to ESP (cmd type)'
        } else { Add-Log ("snapshot cmd type failed exit={0}" -f $r.ExitCode) }
    }
    if (-not $Copied) {
        $fs = $null; $out = $null
        try {
            $fs = [System.IO.File]::Open($DriverLog, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite)
            $out = [System.IO.File]::OpenWrite($Snap)
            $fs.CopyTo($out)
            $Copied = $true; Add-Log 'driver log snapshotted to ESP (.NET Open FileShare.ReadWrite)'
        } catch { Add-Log ("snapshot .NET Open failed: " + $_.Exception.Message) }
        finally { if ($fs) { try { $fs.Dispose() } catch {} }; if ($out) { try { $out.Dispose() } catch {} } }
    }
    if (-not $Copied) { Add-Log 'driver log snapshot FAILED by all methods (log still locked)' }
} else {
    Add-Log 'no \SystemRoot\caihongusbphy.log yet (driver may not have loaded)'
}
if (Test-Path -LiteralPath $SetupApiLog) { try { Copy-Item -LiteralPath $SetupApiLog (Join-Path $Root 'setupapi.dev.log') -Force } catch {} }

Report-Capture 'sc qc' (Invoke-Capture 'sc.exe' 'qc caihongusbphy')
Report-Capture 'sc query' (Invoke-Capture 'sc.exe' 'query caihongusbphy')
Report-Capture 'driver package state' (Invoke-Capture 'pnputil.exe' '/enum-drivers' 45000)

Add-Log ("=== live package pass complete in {0:N1}s ===" -f ((Get-Date) - $Started).TotalSeconds)
exit 0
