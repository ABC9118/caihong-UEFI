# pe-touch-live.ps1 - run from the ESP by the one-time WinPE boot stub.
#
# Each boot installs the small package in this directory, restarts the PnP
# device, and snapshots the driver log back to the same FAT directory.  The
# package is therefore the only thing that changes between driver iterations.

param([string]$Root = $PSScriptRoot)

$ErrorActionPreference = 'Continue'
$RunLog = Join-Path $Root 'run.txt'
$Watch = Join-Path $Root 'pe-touch-watch.ps1'
$Inf = Join-Path $Root 'caihongtouch.inf'
$Sys = Join-Path $Root 'caihongtouch.sys'
$Cat = Join-Path $Root 'caihongtouch.cat'
$Cer = Join-Path $Root 'caihongtouch-test.cer'
$DriverLog = Join-Path $env:SystemRoot 'caihongtouch.log'
$DirectLog = Join-Path $Root 'driver-live.txt'
$TempDir = Join-Path $env:SystemRoot 'Temp'
$InstanceId = 'ACPI\NVT36532\0'
$script:RunStream = $null

function Add-Log([string]$Message) {
    Write-Host $Message
    try {
        if ($null -eq $script:RunStream) {
            $share = [System.IO.FileShare]::ReadWrite -bor [System.IO.FileShare]::Delete
            $script:RunStream = [System.IO.File]::Open(
                $RunLog,
                [System.IO.FileMode]::Append,
                [System.IO.FileAccess]::Write,
                $share,
                4096,
                [System.IO.FileOptions]::WriteThrough)
        }
        $bytes = [System.Text.Encoding]::ASCII.GetBytes($Message + "`r`n")
        $script:RunStream.Write($bytes, 0, $bytes.Length)
        $script:RunStream.Flush($true)
    } catch {}
}

function Get-Sha256([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return 'missing' }
    $sha = [System.Security.Cryptography.SHA256]::Create()
    $stream = [System.IO.File]::OpenRead($Path)
    try {
        return ([BitConverter]::ToString($sha.ComputeHash($stream))).Replace('-', '').ToLowerInvariant()
    } finally {
        $stream.Dispose()
        $sha.Dispose()
    }
}

function Invoke-Capture {
    param(
        [Parameter(Mandatory = $true)][string]$Exe,
        [string]$Arguments = '',
        [int]$TimeoutMs = 30000
    )

    $stdout = ''
    $stderr = ''
    $rc = 127
    $p = $null
    try {
        # WinPE PowerShell can leave Start-Process -PassThru ExitCode null even
        # after WaitForExit. Drive the .NET Process object directly so callers
        # can safely use numeric exit codes for destructive-path decisions.
        $psi = New-Object System.Diagnostics.ProcessStartInfo
        $psi.FileName = $Exe
        $psi.Arguments = $Arguments
        $psi.UseShellExecute = $false
        $psi.CreateNoWindow = $true
        $psi.RedirectStandardOutput = $true
        $psi.RedirectStandardError = $true
        $p = New-Object System.Diagnostics.Process
        $p.StartInfo = $psi
        if (-not $p.Start()) { throw "process did not start: $Exe" }
        $outTask = $p.StandardOutput.ReadToEndAsync()
        $errTask = $p.StandardError.ReadToEndAsync()
        if (-not $p.WaitForExit($TimeoutMs)) {
            try { $p.Kill() } catch {}
            try { [void]$p.WaitForExit(5000) } catch {}
            $rc = 124
        } else {
            $p.Refresh()
            $rc = [int]$p.ExitCode
        }
        try { $stdout = $outTask.GetAwaiter().GetResult() } catch {}
        try { $stderr = $errTask.GetAwaiter().GetResult() } catch {}
    } catch {
        $rc = 127
        $stderr = $_.ToString()
    }

    $parts = @()
    if ($stdout) { $parts += @($stdout) }
    if ($stderr) { $parts += @($stderr) }
    return [pscustomobject]@{
        ExitCode = $rc
        Output = (($parts | ForEach-Object { "$_" }) -join "`r`n").Trim()
    }
}

function Report-Capture([string]$Label, $Result) {
    Add-Log ("[{0}] exit={1}" -f $Label, $Result.ExitCode)
    if ($Result.Output) {
        foreach ($line in ($Result.Output -split "`r?`n")) {
            if ($line.Trim().Length -gt 0) { Add-Log ("  " + $line.TrimEnd()) }
        }
    }
}

if (-not (Test-Path -LiteralPath $TempDir)) {
    New-Item -ItemType Directory -Force -Path $TempDir | Out-Null
}
try {
    $share = [System.IO.FileShare]::ReadWrite -bor [System.IO.FileShare]::Delete
    $script:RunStream = [System.IO.File]::Open(
        $RunLog,
        [System.IO.FileMode]::Create,
        [System.IO.FileAccess]::Write,
        $share,
        4096,
        [System.IO.FileOptions]::WriteThrough)
    $script:RunStream.Flush($true)
# v1.4.0.10: the 2026-12-29 boot left run.txt stale while Copy-Item to the
# same dir succeeded, so capture why the WriteThrough open failed and fall
# back to a plain open (Flush($true) still pushes to the device).
} catch {
    try {
        [System.IO.File]::WriteAllText((Join-Path $Root 'run-open-error.txt'), (Get-Date).ToString('o') + ' ' + $_.ToString())
    } catch {}
    try {
        $share = [System.IO.FileShare]::ReadWrite -bor [System.IO.FileShare]::Delete
        $script:RunStream = [System.IO.File]::Open(
            $RunLog,
            [System.IO.FileMode]::Create,
            [System.IO.FileAccess]::Write,
            $share,
            4096)
        $script:RunStream.Flush($true)
    } catch {}
}

$Started = Get-Date
Add-Log ("=== caihongtouch ESP live package {0} ===" -f ($Started.ToString('yyyy-MM-dd HH:mm:ss')))
Add-Log 'harness revision: persistent driver logging v4 + setupapi capture/mirror'
Add-Log ("root={0} systemRoot={1}" -f $Root, $env:SystemRoot)
foreach ($oldLog in @($DirectLog, (Join-Path $Root 'watch-status.txt'))) {
    try { Remove-Item -LiteralPath $oldLog -Force -ErrorAction SilentlyContinue } catch {}
}
Get-ChildItem -LiteralPath $Root -Filter 'driver-log-*.txt' -ErrorAction SilentlyContinue |
    Remove-Item -Force -ErrorAction SilentlyContinue

# Preserve any probe log produced by a driver already baked into this WIM
# before the live package replaces it.
if (Test-Path -LiteralPath $DriverLog) {
    try {
        Copy-Item -LiteralPath $DriverLog (Join-Path $Root 'driver-log-embedded.txt') -Force
        Add-Log 'saved pre-existing driver log as driver-log-embedded.txt'
    } catch {
        Add-Log ("could not snapshot pre-existing driver log: {0}" -f $_.Exception.Message)
    }
}

Add-Log ("mshidkmdf.sys present in PE: {0}" -f (Test-Path -LiteralPath (Join-Path $env:SystemRoot 'System32\drivers\mshidkmdf.sys')))
Report-Capture 'sc query mshidkmdf' (Invoke-Capture 'sc.exe' 'query mshidkmdf')

$missing = @($Inf, $Sys, $Cat, $Cer) | Where-Object { -not (Test-Path -LiteralPath $_) }
if ($missing.Count -gt 0) {
    Add-Log ("ABORT missing package files: {0}" -f (($missing | ForEach-Object { Split-Path $_ -Leaf }) -join ', '))
    exit 2
}

Add-Log ("package sha256 sys={0}" -f (Get-Sha256 $Sys))
Add-Log ("package sha256 inf={0} cat={1} cer={2}" -f (Get-Sha256 $Inf), (Get-Sha256 $Cat), (Get-Sha256 $Cer))

$bcd = Invoke-Capture 'bcdedit.exe' '/enum {current}'
Report-Capture 'bcdedit current' $bcd
if ($bcd.Output -notmatch 'testsigning\s+Yes') {
    Add-Log 'WARNING current PE loader does not report testsigning Yes; test-signed package may not load'
}

# Trust the matching ephemeral CI certificate in the RAM registry.
Report-Capture 'cert Root' (Invoke-Capture 'certutil.exe' ('-addstore -f Root "{0}"' -f $Cer))
Report-Capture 'cert TrustedPublisher' (Invoke-Capture 'certutil.exe' ('-addstore -f TrustedPublisher "{0}"' -f $Cer))

# A WIM may carry an older pre-bound package. Quiesce through PnP first: the
# old v1.4.0.2 image crashed with 0xCE when SCM unloaded it while HIDCLASS
# still held pending reads. /force and sc stop bypass that safe boundary.
Add-Log ("stage: disable {0} before touching any driver package" -f $InstanceId)
$Disabled = Invoke-Capture 'pnputil.exe' ('/disable-device /instanceid "{0}"' -f $InstanceId) 30000
Report-Capture 'pnputil disable-device' $Disabled
if ($Disabled.ExitCode -ne 0) {
    Add-Log 'ABORT: target device did not quiesce; refusing unsafe unload'
    exit 3
}
Start-Sleep -Milliseconds 1000
Report-Capture 'ACPI NVT36532 disabled state' (Invoke-Capture 'pnputil.exe' ('/enum-devices /instanceid "{0}"' -f $InstanceId))

# The device is stopped now, so remove the old DriverStore package without
# /force. A failure here is recorded but is not escalated to a forced unload.
$oldInfs = @(Get-ChildItem -LiteralPath (Join-Path $env:SystemRoot 'INF') -Filter 'oem*.inf' -ErrorAction SilentlyContinue |
    Where-Object {
        try { (Get-Content -LiteralPath $_.FullName -Raw -ErrorAction Stop) -match 'caihongtouch' }
        catch { $false }
    })
foreach ($old in $oldInfs) {
    Add-Log ("purging DriverStore package {0}" -f $old.Name)
    Report-Capture ("delete-driver " + $old.Name) (Invoke-Capture 'pnputil.exe' ('/delete-driver "{0}" /uninstall' -f $old.Name) 45000)
}

# v1.4.0.10: the old WIM-baked INF wrote UpperFilters=mshidkmdf into the
# device hardware key; package removal does not reliably roll AddReg values
# back, so clear them explicitly before installing the filter-free package.
$EnumKey = 'HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\NVT36532\0'
Report-Capture 'reg del UpperFilters' (Invoke-Capture 'reg.exe' ('delete "{0}" /v UpperFilters /f' -f $EnumKey))
Report-Capture 'reg del MultiportDevice' (Invoke-Capture 'reg.exe' ('delete "{0}" /v MultiportDevice /f' -f $EnumKey))

Add-Log 'stage: remove stale service and system driver copy'
Report-Capture 'sc delete old' (Invoke-Capture 'sc.exe' 'delete caihongtouch')
$OldSystemDriver = Join-Path $env:SystemRoot 'System32\drivers\caihongtouch.sys'
if (Test-Path -LiteralPath $OldSystemDriver) {
    Remove-Item -LiteralPath $OldSystemDriver -Force -ErrorAction SilentlyContinue
}
Start-Sleep -Milliseconds 500

# Install and explicitly restart the ACPI node. Restart is what turns a
# freshly imported package into a DriverEntry run in the current PE session.
# v1.4.0.9: snapshot setupapi.dev.log BEFORE enable-device so the install
# evidence survives a crash at START/REMOVE time. A second copy after the
# device settles captures any removal reasons recorded after startup.
$SetupApiLog = Join-Path $env:SystemRoot 'INF\setupapi.dev.log'
if (Test-Path -LiteralPath $SetupApiLog) {
    try {
        Copy-Item -LiteralPath $SetupApiLog (Join-Path $Root 'setupapi-pre-enable.log') -Force
        Add-Log 'copied setupapi.dev.log (pre-enable) to package dir'
    } catch {
        Add-Log ("could not copy setupapi.dev.log pre-enable: {0}" -f $_.Exception.Message)
    }
} else {
    Add-Log 'no setupapi.dev.log yet (pre-enable)'
}

Add-Log 'stage: install v1.4.0.10 package'
Report-Capture 'drvload' (Invoke-Capture 'drvload.exe' ('"{0}"' -f $Inf) 30000)
Report-Capture 'pnputil add-driver' (Invoke-Capture 'pnputil.exe' ('/add-driver "{0}" /install' -f $Inf) 45000)

# v1.4.0.10: /add-driver /install reconfigures and starts the device, so the
# install+start (and any immediate removal) lands in setupapi right here.
# Snapshot before the enable-device steps can add more noise.
Start-Sleep -Seconds 2
Report-Capture 'ACPI NVT36532 state after install' (Invoke-Capture 'pnputil.exe' ('/enum-devices /instanceid "{0}"' -f $InstanceId))
if (Test-Path -LiteralPath $SetupApiLog) {
    try {
        Copy-Item -LiteralPath $SetupApiLog (Join-Path $Root 'setupapi-after-install.log') -Force
        Add-Log 'copied setupapi.dev.log (after-install) to package dir'
    } catch {
        Add-Log ("could not copy setupapi.dev.log after-install: {0}" -f $_.Exception.Message)
    }
}

# Give the driver a native NT path on the ESP. Its PASSIVE-level log flushes
# survive a bugcheck, unlike X:\Windows\caihongtouch.log on the PE ramdisk.
$NativeRoot = $Root.TrimEnd('\')
$NtLogPath = '\??\' + $NativeRoot + '\driver-live.txt'
Report-Capture 'reg service key' (Invoke-Capture 'reg.exe' 'add "HKLM\SYSTEM\CurrentControlSet\Services\caihongtouch" /f')
Report-Capture 'reg LogPath' (Invoke-Capture 'reg.exe' ('add "HKLM\SYSTEM\CurrentControlSet\Services\caihongtouch" /v LogPath /t REG_SZ /d "{0}" /f' -f $NtLogPath))

# Arm the RAM-log watcher before enable-device. The previous order started it
# only after the driver had already crashed, so 0x1E left no snapshot at all.
if (Test-Path -LiteralPath $Watch) {
    try {
        Start-Process -FilePath (Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe') `
            -ArgumentList ('-NoProfile -ExecutionPolicy Bypass -File "{0}" -Root "{1}"' -f $Watch, $Root) `
            -WindowStyle Hidden -ErrorAction Stop
        Start-Sleep -Milliseconds 400
        Add-Log 'watcher armed before enable-device'
    } catch {
        Add-Log ("watcher start failed: {0}" -f $_.Exception.Message)
    }
} else {
    Add-Log 'watcher script missing; persistent ESP logging remains active'
}

Add-Log ("stage: enable {0} with the new driver" -f $InstanceId)
$Enabled = Invoke-Capture 'pnputil.exe' ('/enable-device /instanceid "{0}"' -f $InstanceId) 30000
Report-Capture 'pnputil enable-device' $Enabled
if ($Enabled.ExitCode -ne 0) {
    Report-Capture 'pnputil restart-device fallback' (Invoke-Capture 'pnputil.exe' ('/restart-device "{0}"' -f $InstanceId) 30000)
}
Report-Capture 'pnputil scan-devices' (Invoke-Capture 'pnputil.exe' '/scan-devices' 30000)
Start-Sleep -Seconds 2
Report-Capture 'pnputil scan-devices 2' (Invoke-Capture 'pnputil.exe' '/scan-devices' 30000)
Report-Capture 'pnputil enum HIDClass' (Invoke-Capture 'pnputil.exe' '/enum-devices /class HIDClass' 30000)

# v1.4.0.10: give PnP a few seconds to record any removal/rollback section
# before snapshotting, then snapshot again at the very end as a settle copy.
Start-Sleep -Seconds 5
if (Test-Path -LiteralPath $SetupApiLog) {
    try {
        Copy-Item -LiteralPath $SetupApiLog (Join-Path $Root 'setupapi.dev.log') -Force
        Add-Log 'copied setupapi.dev.log (post-enable) to package dir'
    } catch {
        Add-Log ("could not copy setupapi.dev.log post-enable: {0}" -f $_.Exception.Message)
    }
}

Report-Capture 'sc qc' (Invoke-Capture 'sc.exe' 'qc caihongtouch')
Report-Capture 'sc query' (Invoke-Capture 'sc.exe' 'query caihongtouch')
Report-Capture 'ACPI NVT36532 state' (Invoke-Capture 'pnputil.exe' ('/enum-devices /instanceid "{0}"' -f $InstanceId))
Report-Capture 'driver package state' (Invoke-Capture 'pnputil.exe' '/enum-drivers' 45000)

if (Test-Path -LiteralPath $DriverLog) {
    try {
        Copy-Item -LiteralPath $DriverLog (Join-Path $Root 'driver-log-initial.txt') -Force
        Add-Log 'copied initial driver log to driver-log-initial.txt'
    } catch {}
} else {
    Add-Log 'no X:\Windows\caihongtouch.log yet'
}

Add-Log ("=== live package pass complete in {0:N1}s ===" -f ((Get-Date) - $Started).TotalSeconds)
exit 0
