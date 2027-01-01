# pe-gpu-live.ps1 - Adreno750 KMD ESP live package harness (OPD2404 GPU test).
#
# Run from the ESP package dir (e.g. S:\caihong\gpu-live\) manually inside PE,
# or wire pe-gpu-boot.cmd into winpeshl.ini like the touch/usbphy stubs.
# Mirrors the proven pe-touch-live.ps1 patterns, WinPE PowerShell quirks included.
#
# Node conflict: Adreno750 binds ACPI\QCOM0750 - the same SSDT_gpu node that
# caihongusbphy / caihongprobe borrow. This harness purges those packages and,
# with -DisableUsbphy, renames the usbphy ESP script away so a later PE boot
# cannot re-install it. Pause the USB line before running this.
#
# PE evidence ceiling: WinPE has no dxgmms2/D3D stack behind a WDDM KMD, so the
# provable facts are: package installs, node binds, service starts, the driver
# log (hardcoded \??\C:\Users\Public\adreno750.log - we best-effort map C: to a
# ramdisk folder so it lands somewhere readable) appears, no bugcheck. Panel
# init / scanout / GravityMark validation needs a full Windows session.

param(
    [string]$Root = $PSScriptRoot,
    [switch]$DisableUsbphy
)

$ErrorActionPreference = 'Continue'
$RunLog = Join-Path $Root 'run.txt'
$Inf = Join-Path $Root 'Adreno750.inf'
$Sys = Join-Path $Root 'Adreno750.sys'
$Cat = Join-Path $Root 'Adreno750.cat'
$Cer = Join-Path $Root 'caihong-woa-gpu-test.cer'
$NodePattern = 'QCOM0750'
$ServiceName = 'Adreno750'
$SetupApiLog = Join-Path $env:SystemRoot 'INF\setupapi.dev.log'
$FakeCRoot = Join-Path $env:SystemRoot 'gpu-c-fake'

function Add-Log([string]$Message) {
    Write-Host $Message
    try {
        # WinPE PowerShell cannot resolve [System.IO.File]::Open overloads;
        # AppendAllText is proven (pe-touch-live.ps1 v1.4.0.12 note).
        [System.IO.File]::AppendAllText($RunLog, $Message + "`r`n")
    } catch {
        try { Add-Content -LiteralPath $RunLog -Value $Message -ErrorAction Stop } catch {}
    }
}

function Get-Sha256([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return 'missing' }
    try {
        $sha = [System.Security.Cryptography.SHA256]::Create()
        $stream = [System.IO.File]::OpenRead($Path)
        try {
            return ([BitConverter]::ToString($sha.ComputeHash($stream))).Replace('-', '').ToLowerInvariant()
        } finally {
            $stream.Dispose()
            $sha.Dispose()
        }
    } catch {
        return 'hash-error'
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
        # WinPE can leave Start-Process -PassThru ExitCode null; drive the .NET
        # Process object directly so numeric exit codes stay usable.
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

function Find-Instances([string]$Pattern) {
    # pnputil /enum-devices is the PE-safe enumerator; Get-PnpDevice may be absent.
    $ids = @()
    try {
        if (Get-Command Get-PnpDevice -ErrorAction SilentlyContinue) {
            $ids = @(Get-PnpDevice -ErrorAction SilentlyContinue |
                Where-Object { $_.InstanceId -match $Pattern } |
                ForEach-Object { $_.InstanceId })
        }
    } catch {}
    if ($ids.Count -eq 0) {
        $enum = Invoke-Capture 'pnputil.exe' '/enum-devices' 60000
        foreach ($line in ($enum.Output -split "`r?`n")) {
            if ($line -match '((ACPI|PCI|USB|HID)\\[A-Za-z0-9_&\.\\]+)') {
                $id = $Matches[1].TrimEnd('\')
                if ($id -match $Pattern -and $ids -notcontains $id) { $ids += $id }
            }
        }
    }
    return $ids
}

function Copy-IfExists([string]$Src, [string]$DestName) {
    if (Test-Path -LiteralPath $Src) {
        try {
            Copy-Item -LiteralPath $Src (Join-Path $Root $DestName) -Force
            Add-Log ("copied {0} -> {1}" -f $Src, $DestName)
            return $true
        } catch {
            Add-Log ("copy failed {0}: {1}" -f $Src, $_.Exception.Message)
        }
    }
    return $false
}

if (-not (Test-Path -LiteralPath $env:SystemRoot)) {
    New-Item -ItemType Directory -Force -Path $env:SystemRoot | Out-Null
}
try {
    [System.IO.File]::WriteAllText($RunLog, "")
} catch {
    try {
        [System.IO.File]::WriteAllText((Join-Path $Root 'run-open-error.txt'),
            (Get-Date).ToString('o') + ' ' + $_.ToString())
    } catch {}
}

$Started = Get-Date
Add-Log ("=== Adreno750 PE live harness {0} ===" -f ($Started.ToString('yyyy-MM-dd HH:mm:ss')))
Add-Log ("root={0} systemRoot={1} disableUsbphy={2}" -f $Root, $env:SystemRoot, $DisableUsbphy.IsPresent)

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
    Add-Log 'WARNING testsigning not reported Yes; test-signed KMD may not load'
}

Report-Capture 'cert Root' (Invoke-Capture 'certutil.exe' ('-addstore -f Root "{0}"' -f $Cer))
Report-Capture 'cert TrustedPublisher' (Invoke-Capture 'certutil.exe' ('-addstore -f TrustedPublisher "{0}"' -f $Cer))

# --- conflict guard: free ACPI\QCOM0750 from the USB line -------------------
Add-Log 'stage: purge QCOM0750 borrowers (caihongusbphy / caihongprobe)'
$oldInfs = @(Get-ChildItem -LiteralPath (Join-Path $env:SystemRoot 'INF') -Filter 'oem*.inf' -ErrorAction SilentlyContinue |
    Where-Object {
        try { (Get-Content -LiteralPath $_.FullName -Raw -ErrorAction Stop) -match 'caihongusbphy|caihongprobe' }
        catch { $false }
    })
foreach ($old in $oldInfs) {
    Add-Log ("purging DriverStore package {0}" -f $old.Name)
    Report-Capture ("delete-driver " + $old.Name) (Invoke-Capture 'pnputil.exe' ('/delete-driver "{0}" /uninstall' -f $old.Name) 45000)
}
foreach ($svc in 'caihongusbphy', 'caihongprobe') {
    Report-Capture ("sc delete " + $svc) (Invoke-Capture 'sc.exe' ('delete ' + $svc))
    $oldSys = Join-Path $env:SystemRoot ('System32\drivers\' + $svc + '.sys')
    if (Test-Path -LiteralPath $oldSys) {
        Remove-Item -LiteralPath $oldSys -Force -ErrorAction SilentlyContinue
    }
}

if ($DisableUsbphy) {
    $usbphyScript = Join-Path (Split-Path $Root -Parent) 'usbphy-live\pe-usbphy-live.ps1'
    if (Test-Path -LiteralPath $usbphyScript) {
        try {
            Rename-Item -LiteralPath $usbphyScript -NewName 'pe-usbphy-live.ps1.disabled' -Force
            Add-Log ("renamed {0} -> pe-usbphy-live.ps1.disabled (USB line paused)" -f $usbphyScript)
        } catch {
            Add-Log ("rename failed: {0}" -f $_.Exception.Message)
        }
    } else {
        Add-Log 'usbphy-live script not present; nothing to disable'
    }
} else {
    $usbphyScript = Join-Path (Split-Path $Root -Parent) 'usbphy-live\pe-usbphy-live.ps1'
    if (Test-Path -LiteralPath $usbphyScript) {
        Add-Log 'WARNING usbphy-live script still on ESP; a dispatcher-driven PE boot may re-install caihongusbphy and re-take QCOM0750. Re-run with -DisableUsbphy or pause the USB line manually.'
    }
}

$nodes = @(Find-Instances $NodePattern)
Add-Log ("QCOM0750 instances: {0}" -f $(if ($nodes.Count) { $nodes -join ', ' } else { 'none' }))
foreach ($node in $nodes) {
    Add-Log ("stage: disable {0} before touching any driver package" -f $node)
    $Disabled = Invoke-Capture 'pnputil.exe' ('/disable-device /instanceid "{0}"' -f $node) 30000
    Report-Capture 'pnputil disable-device' $Disabled
}

if (Test-Path -LiteralPath $SetupApiLog) {
    try {
        Copy-Item -LiteralPath $SetupApiLog (Join-Path $Root 'setupapi-pre-install.log') -Force
        Add-Log 'copied setupapi.dev.log (pre-install) to package dir'
    } catch {
        Add-Log ("could not copy setupapi.dev.log pre-install: {0}" -f $_.Exception.Message)
    }
} else {
    Add-Log 'no setupapi.dev.log yet (pre-install)'
}

# --- best-effort C: mapping so the driver's hardcoded log path resolves -----
# log.c writes \??\C:\Users\Public\adreno750.log; PE has no C: by default.
$substOk = $false
if (-not (Test-Path -LiteralPath 'C:\')) {
    try {
        New-Item -ItemType Directory -Force -Path (Join-Path $FakeCRoot 'Users\Public') | Out-Null
        $subst = Invoke-Capture 'subst.exe' ('C: "{0}"' -f $FakeCRoot) 15000
        Report-Capture 'subst C: -> ramdisk folder' $subst
        $substOk = (Test-Path -LiteralPath 'C:\')
        Add-Log ("fake C: available: {0}" -f $substOk)
    } catch {
        Add-Log ("subst failed: {0}" -f $_.Exception.Message)
    }
} else {
    $substOk = $true
    Add-Log 'C: already present'
    try { New-Item -ItemType Directory -Force -Path 'C:\Users\Public' | Out-Null } catch {}
}

Add-Log 'stage: remove stale service and system driver copy'
Report-Capture 'sc delete old' (Invoke-Capture 'sc.exe' ('delete ' + $ServiceName))
$OldSystemDriver = Join-Path $env:SystemRoot 'System32\drivers\Adreno750.sys'
if (Test-Path -LiteralPath $OldSystemDriver) {
    Remove-Item -LiteralPath $OldSystemDriver -Force -ErrorAction SilentlyContinue
}
Start-Sleep -Milliseconds 500

Add-Log 'stage: install Adreno750 PE package'
Report-Capture 'drvload' (Invoke-Capture 'drvload.exe' ('"{0}"' -f $Inf) 30000)
Report-Capture 'pnputil add-driver' (Invoke-Capture 'pnputil.exe' ('/add-driver "{0}" /install' -f $Inf) 60000)

Start-Sleep -Seconds 2
foreach ($node in @(Find-Instances $NodePattern)) {
    Report-Capture ("node state " + $node) (Invoke-Capture 'pnputil.exe' ('/enum-devices /instanceid "{0}"' -f $node) 30000)
}
if (Test-Path -LiteralPath $SetupApiLog) {
    try {
        Copy-Item -LiteralPath $SetupApiLog (Join-Path $Root 'setupapi-after-install.log') -Force
        Add-Log 'copied setupapi.dev.log (after-install) to package dir'
    } catch {}
}

Add-Log 'stage: enable nodes with the new driver'
foreach ($node in @(Find-Instances $NodePattern)) {
    $Enabled = Invoke-Capture 'pnputil.exe' ('/enable-device /instanceid "{0}"' -f $node) 30000
    Report-Capture 'pnputil enable-device' $Enabled
    if ($Enabled.ExitCode -ne 0) {
        Report-Capture 'pnputil restart-device fallback' (Invoke-Capture 'pnputil.exe' ('/restart-device "{0}"' -f $node) 30000)
    }
}
Report-Capture 'pnputil scan-devices' (Invoke-Capture 'pnputil.exe' '/scan-devices' 30000)
Start-Sleep -Seconds 5

Report-Capture 'sc qc' (Invoke-Capture 'sc.exe' ('qc ' + $ServiceName))
Report-Capture 'sc query' (Invoke-Capture 'sc.exe' ('query ' + $ServiceName))
foreach ($node in @(Find-Instances $NodePattern)) {
    Report-Capture ("node state " + $node) (Invoke-Capture 'pnputil.exe' ('/enum-devices /instanceid "{0}"' -f $node) 30000)
}
Report-Capture 'driver package state' (Invoke-Capture 'pnputil.exe' '/enum-drivers' 60000)

# --- collect the driver log --------------------------------------------------
$logCandidates = @(
    'C:\Users\Public\adreno750.log',
    'C:\Users\Public\adreno740.log',
    (Join-Path $FakeCRoot 'Users\Public\adreno750.log')
)
$gotLog = $false
foreach ($cand in $logCandidates) {
    if (Copy-IfExists $cand 'driver-log.txt') { $gotLog = $true; break }
}
if (-not $gotLog) {
    Add-Log 'no adreno750/adreno740 log found (driver log path unresolved or driver did not reach the logger)'
}

if (Test-Path -LiteralPath $SetupApiLog) {
    try {
        Copy-Item -LiteralPath $SetupApiLog (Join-Path $Root 'setupapi.dev.log') -Force
        Add-Log 'copied setupapi.dev.log (final) to package dir'
    } catch {}
}

Add-Log ("=== gpu live pass complete in {0:N1}s ===" -f ((Get-Date) - $Started).TotalSeconds)
exit 0
