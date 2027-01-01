# pe-wifi-live.ps1 - WCN7850 Wi-Fi ESP live package harness (OPD2404).
#
# Run from the ESP package dir (e.g. S:\caihong\wifi-live\) manually inside PE,
# or wire pe-wifi-boot.cmd into winpeshl.ini like the touch/usbphy stubs.
# Mirrors pe-touch-live.ps1 patterns plus the Windows-side flow of ycccx's
# tools/wcn7850_pcie_loader/windows/install_and_verify.ps1.
#
# Prerequisite (one-time, outside this script): deploy-wifi-uefi.ps1 must have
# replaced the ESP boot chain with PcieWifiLoader.efi so PCIe0 is powered and
# MCFG + WCN7850 SSDT (ACPI\TBI0001 + PCI root) are installed before Windows.
# This script verifies the loader log and reports if the chain did not run.
#
# Expected package layout under $Root:
#   bridge\tb710wcn.sys / tb710wcn.inf / tb710wcn.cat
#   qcwlan\qcwlanhmt8380.sys / qcwlanhmt8380.inf / qcwlanhmt8380.cat (+cab extras)
#   caihong-woa-wifi-test.cer
#
# PE caveat: WinPE may lack the WLAN autoconfig stack; netsh steps are
# best-effort and logged, never fatal. Driver install + PnP enumeration +
# qcwlan service state are the hard evidence either way.

param(
    [string]$Root = $PSScriptRoot,
    [string]$ProfileXml = '',
    [string]$Ssid = '',
    [string]$Passphrase = ''
)

$ErrorActionPreference = 'Continue'
$RunLog = Join-Path $Root 'run.txt'
$BridgeDir = Join-Path $Root 'bridge'
$QcwlanDir = Join-Path $Root 'qcwlan'
$BridgeInf = Join-Path $BridgeDir 'tb710wcn.inf'
$BridgeSys = Join-Path $BridgeDir 'tb710wcn.sys'
$BridgeCat = Join-Path $BridgeDir 'tb710wcn.cat'
$QcInf = Join-Path $QcwlanDir 'qcwlanhmt8380.inf'
$QcSys = Join-Path $QcwlanDir 'qcwlanhmt8380.sys'
$QcCat = Join-Path $QcwlanDir 'qcwlanhmt8380.cat'
$Cer = Join-Path $Root 'caihong-woa-wifi-test.cer'
$SetupApiLog = Join-Path $env:SystemRoot 'INF\setupapi.dev.log'

function Add-Log([string]$Message) {
    Write-Host $Message
    try {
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

try {
    [System.IO.File]::WriteAllText($RunLog, "")
} catch {
    try {
        [System.IO.File]::WriteAllText((Join-Path $Root 'run-open-error.txt'),
            (Get-Date).ToString('o') + ' ' + $_.ToString())
    } catch {}
}

$Started = Get-Date
Add-Log ("=== WCN7850 Wi-Fi PE live harness {0} ===" -f ($Started.ToString('yyyy-MM-dd HH:mm:ss')))
Add-Log ("root={0} systemRoot={1}" -f $Root, $env:SystemRoot)

$missing = @($BridgeInf, $BridgeSys, $BridgeCat, $QcInf, $QcSys, $QcCat, $Cer) |
    Where-Object { -not (Test-Path -LiteralPath $_) }
if ($missing.Count -gt 0) {
    Add-Log ("ABORT missing package files: {0}" -f (($missing | ForEach-Object { $_.Substring($Root.Length) }) -join ', '))
    exit 2
}

Add-Log ("package sha256 bridge sys={0}" -f (Get-Sha256 $BridgeSys))
Add-Log ("package sha256 qcwlan sys={0}" -f (Get-Sha256 $QcSys))
Add-Log ("package sha256 inf bridge={0} qcwlan={1} cat={2} cer={3}" -f
    (Get-Sha256 $BridgeInf), (Get-Sha256 $QcInf), (Get-Sha256 $BridgeCat), (Get-Sha256 $Cer))

$bcd = Invoke-Capture 'bcdedit.exe' '/enum {current}'
Report-Capture 'bcdedit current' $bcd
if ($bcd.Output -notmatch 'testsigning\s+Yes') {
    Add-Log 'WARNING testsigning not reported Yes; test-signed packages may not load'
}

Report-Capture 'cert Root' (Invoke-Capture 'certutil.exe' ('-addstore -f Root "{0}"' -f $Cer))
Report-Capture 'cert TrustedPublisher' (Invoke-Capture 'certutil.exe' ('-addstore -f TrustedPublisher "{0}"' -f $Cer))

# --- UEFI loader evidence ----------------------------------------------------
# deploy-wifi-uefi.ps1 put PcieWifiLoader.efi + WCN7850.aml under
# %ESP%\EFI\CAIHONG\PCIE\; the loader writes PCIE_WIFI.LOG there each boot.
$EspRoot = Split-Path (Split-Path $Root -Parent)
$PcieDir = Join-Path $EspRoot 'EFI\CAIHONG\PCIE'
$LoaderLog = Join-Path $PcieDir 'PCIE_WIFI.LOG'
if (Test-Path -LiteralPath $LoaderLog) {
    try {
        Copy-Item -LiteralPath $LoaderLog (Join-Path $Root 'pcie-loader.log') -Force
        Add-Log ("copied loader log ({0} bytes) -> pcie-loader.log" -f (Get-Item -LiteralPath $LoaderLog).Length)
        foreach ($line in (Get-Content -LiteralPath $LoaderLog -ErrorAction SilentlyContinue)) {
            if ($line -match 'linkup|InstallAcpiTable|PASS|FAIL|error|watchdog') {
                Add-Log ("  loader: " + $line.TrimEnd())
            }
        }
    } catch {
        Add-Log ("loader log copy failed: {0}" -f $_.Exception.Message)
    }
} else {
    Add-Log ("WARNING no loader log at {0} - PcieWifiLoader.efi did not run this boot; check deploy-wifi-uefi.ps1 + BOOTAA64.EFI replacement" -f $LoaderLog)
}

# --- hardware presence snapshot (before install) ------------------------------
foreach ($pat in 'TBI0001', '17CB&DEV_1107', '17CB&DEV_0113', 'PNP0A08') {
    $hits = @(Find-Instances $pat)
    Add-Log ("PnP [{0}]: {1}" -f $pat, $(if ($hits.Count) { $hits -join ', ' } else { 'none' }))
}
$ep = @(Find-Instances '17CB&DEV_1107')
if ($ep.Count -eq 0) {
    Add-Log 'WARNING WCN7850 EP (17CB:1107) not enumerated - PCIe0 likely down; driver install below will still run for evidence'
}

# --- purge stale packages ------------------------------------------------------
$oldInfs = @(Get-ChildItem -LiteralPath (Join-Path $env:SystemRoot 'INF') -Filter 'oem*.inf' -ErrorAction SilentlyContinue |
    Where-Object {
        try { (Get-Content -LiteralPath $_.FullName -Raw -ErrorAction Stop) -match 'tb710wcn|qcwlanhmt8380' }
        catch { $false }
    })
foreach ($old in $oldInfs) {
    Add-Log ("purging DriverStore package {0}" -f $old.Name)
    Report-Capture ("delete-driver " + $old.Name) (Invoke-Capture 'pnputil.exe' ('/delete-driver "{0}" /uninstall' -f $old.Name) 45000)
}

if (Test-Path -LiteralPath $SetupApiLog) {
    try {
        Copy-Item -LiteralPath $SetupApiLog (Join-Path $Root 'setupapi-pre-install.log') -Force
        Add-Log 'copied setupapi.dev.log (pre-install) to package dir'
    } catch {}
}

# --- install interrupt bridge (ACPI\TBI0001) ----------------------------------
Add-Log 'stage: install tb710wcn bridge'
Report-Capture 'drvload bridge' (Invoke-Capture 'drvload.exe' ('"{0}"' -f $BridgeInf) 30000)
Report-Capture 'pnputil add-driver bridge' (Invoke-Capture 'pnputil.exe' ('/add-driver "{0}" /install' -f $BridgeInf) 60000)
Start-Sleep -Seconds 2
foreach ($node in @(Find-Instances 'TBI0001')) {
    Report-Capture ("node state " + $node) (Invoke-Capture 'pnputil.exe' ('/enum-devices /instanceid "{0}"' -f $node) 30000)
}

# --- install patched qcwlan (PCI\VEN_17CB&DEV_1107) ---------------------------
Add-Log 'stage: install patched qcwlanhmt8380'
Report-Capture 'drvload qcwlan' (Invoke-Capture 'drvload.exe' ('"{0}"' -f $QcInf) 30000)
Report-Capture 'pnputil add-driver qcwlan' (Invoke-Capture 'pnputil.exe' ('/add-driver "{0}" /install' -f $QcInf) 60000)

Start-Sleep -Seconds 10
foreach ($node in @(Find-Instances '17CB&DEV_1107')) {
    Report-Capture ("node state " + $node) (Invoke-Capture 'pnputil.exe' ('/enum-devices /instanceid "{0}"' -f $node) 30000)
    $Enabled = Invoke-Capture 'pnputil.exe' ('/restart-device /instanceid "{0}"' -f $node) 30000
    Report-Capture 'pnputil restart-device' $Enabled
}
Report-Capture 'sc qc tb710wcn' (Invoke-Capture 'sc.exe' 'qc tb710wcn')
Report-Capture 'sc query tb710wcn' (Invoke-Capture 'sc.exe' 'query tb710wcn')
Report-Capture 'sc query qcwlan' (Invoke-Capture 'sc.exe' 'query qcwlan')
Report-Capture 'pnputil enum-drivers' (Invoke-Capture 'pnputil.exe' '/enum-drivers' 60000)

# --- WLAN stack (best effort in PE) -------------------------------------------
Report-Capture 'netsh wlan show interfaces' (Invoke-Capture 'netsh.exe' 'wlan show interfaces' 20000)

$xmlPath = $ProfileXml
if (-not $xmlPath -and $Ssid -and $Passphrase) {
    $xmlPath = Join-Path $env:SystemRoot ('Temp\caihong-wifi-{0}.xml' -f $Ssid)
    $xml = @"
<?xml version="1.0"?>
<WLANProfile xmlns="http://www.microsoft.com/networking/WLAN/profile/v1">
  <name>$Ssid</name>
  <MSM>
    <security>
      <authEncryption>
        <authentication>WPA2PSK</authentication>
        <encryption>AES</encryption>
        <useOneX>false</useOneX>
      </authEncryption>
      <sharedKey>
        <keyType>passPhrase</keyType>
        <protected>false</protected>
        <passPhrase>$Passphrase</passPhrase>
      </sharedKey>
    </security>
  </MSM>
</WLANProfile>
"@
    try {
        [System.IO.File]::WriteAllText($xmlPath, $xml)
        Add-Log ("generated WLAN profile XML for SSID {0}" -f $Ssid)
    } catch {
        Add-Log ("profile XML write failed: {0}" -f $_.Exception.Message)
        $xmlPath = ''
    }
}

if ($xmlPath -and (Test-Path -LiteralPath $xmlPath)) {
    Report-Capture 'netsh wlan add profile' (Invoke-Capture 'netsh.exe' ('wlan add profile filename="{0}" user=all' -f $xmlPath) 30000)
    $up = $false
    for ($i = 1; $i -le 30; $i++) {
        Start-Sleep -Seconds 3
        $iface = Invoke-Capture 'netsh.exe' 'wlan show interfaces' 20000
        if ($iface.Output -match 'State\s*:\s*connected|状态\s*:\s*已连接') { $up = $true; Add-Log ("WLAN connected at ~{0}s" -f ($i * 3)); break }
    }
    Add-Log ("CONNECT_RESULT up={0}" -f $up)
    $ipcfg = Invoke-Capture 'ipconfig.exe' '/all' 30000
    Report-Capture 'ipconfig' $ipcfg
    if ($up) {
        $gwIp = $null
        $route = Invoke-Capture 'powershell.exe' '-NoProfile -Command "(Get-NetRoute -DestinationPrefix ''0.0.0.0/0'' -ErrorAction SilentlyContinue | Select-Object -First 1).NextHop"' 20000
        $rm = ($route.Output | Select-String -Pattern '(\d+\.\d+\.\d+\.\d+)' | Select-Object -First 1)
        if ($rm) { $gwIp = $rm.Matches[0].Value }
        if (-not $gwIp) {
            # Fallback: parse the ipconfig default-gateway line (PE may lack NetTCPIP).
            foreach ($line in ($ipcfg.Output -split "`r?`n")) {
                if ($line -match '(?:(Default Gateway)|(默认网关))[^0-9]*(\d+\.\d+\.\d+\.\d+)') { $gwIp = $Matches[3]; break }
            }
        }
        if ($gwIp) {
            Add-Log ("gateway={0}" -f $gwIp)
            Report-Capture 'ping gateway' (Invoke-Capture 'ping.exe' ('-n 3 ' + $gwIp) 30000)
        } else {
            Add-Log 'no default gateway found (WLAN stack limited in PE?)'
        }
    }
} else {
    Add-Log 'no WLAN profile supplied (-ProfileXml or -Ssid/-Passphrase); skipping association'
}

# --- collect logs ---------------------------------------------------------------
$BridgeLog = Join-Path $env:SystemRoot 'tb710wcn.log'
if (Test-Path -LiteralPath $BridgeLog) {
    try {
        Copy-Item -LiteralPath $BridgeLog (Join-Path $Root 'bridge-log.txt') -Force
        Add-Log 'copied tb710wcn.log -> bridge-log.txt'
    } catch {}
} else {
    Add-Log 'no tb710wcn.log'
}

Start-Sleep -Seconds 3
if (Test-Path -LiteralPath $SetupApiLog) {
    try {
        Copy-Item -LiteralPath $SetupApiLog (Join-Path $Root 'setupapi.dev.log') -Force
        Add-Log 'copied setupapi.dev.log (final) to package dir'
    } catch {}
}

Add-Log ("=== wifi live pass complete in {0:N1}s ===" -f ((Get-Date) - $Started).TotalSeconds)
exit 0
