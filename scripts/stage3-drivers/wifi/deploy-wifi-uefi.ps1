# deploy-wifi-uefi.ps1 - one-time ESP boot-chain deploy for PcieWifiLoader.efi.
#
# Run once from PE (or full Windows) with the CI wifi artifacts staged under
# %ESP%\caihong\wifi-live\uefi\ (PcieWifiLoader.efi + WCN7850.aml). It swaps
# the ESP boot chain so every boot goes through the loader: PCIe0 power-on +
# SMMU bypass + MCFG/WCN7850 SSDT install, then chain-loads the untouched
# bootmgfw copy (BCD still decides PE vs Windows).
#
#   deploy:  .\deploy-wifi-uefi.ps1
#   rollback: .\deploy-wifi-uefi.ps1 -Rollback
#
# Backups use the .wbak discipline (created only if absent, so re-running never
# overwrites the pristine originals). Every touched file is sha256-logged to
# deploy-log.txt next to this script. NOTE: reformatting/recreating the ESP
# (e.g. flash-app ESP format chain) wipes this deploy - re-run afterwards.

param(
    [string]$Root = $PSScriptRoot,
    [switch]$Rollback,
    [switch]$NoSkipQmp
)

$ErrorActionPreference = 'Continue'
$DeployLog = Join-Path $Root 'deploy-log.txt'

function Add-Log([string]$Message) {
    Write-Host $Message
    try {
        [System.IO.File]::AppendAllText($DeployLog, (Get-Date).ToString('o') + ' ' + $Message + "`r`n")
    } catch {
        try { Add-Content -LiteralPath $DeployLog -Value $Message -ErrorAction Stop } catch {}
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

function Find-Esp {
    # Prefer a mounted S:, then scan drive letters for the ESP marker file.
    & mountvol.exe S: /s *> $null
    if ((Test-Path -LiteralPath 'S:\EFI\Microsoft\Boot\bcd')) { return 'S:' }
    foreach ($d in 'T','U','V','W','X','Y','Z','D','E','F','G','H','J','K','L','M','N','P','Q','R') {
        if (Test-Path -LiteralPath ($d + ':\EFI\Microsoft\Boot\bcd')) { return ($d + ':') }
    }
    return $null
}

$Esp = Find-Esp
if (-not $Esp) {
    Add-Log 'ABORT: ESP not found (no drive with \EFI\Microsoft\Boot\bcd)'
    exit 2
}
Add-Log ("ESP = {0}" -f $Esp)

$BootEfi = Join-Path $Esp 'EFI\BOOT\BOOTAA64.EFI'
$BootMgw = Join-Path $Esp 'EFI\Microsoft\Boot\bootmgfw.efi'
$BootMgwWin = Join-Path $Esp 'EFI\Microsoft\Boot\bootmgfw_win.efi'
$PcieDir = Join-Path $Esp 'EFI\CAIHONG\PCIE'

if ($Rollback) {
    Add-Log '=== ROLLBACK ==='
    foreach ($pair in @(
        @($BootEfi, ($BootEfi + '.wbak')),
        @($BootMgw, ($BootMgw + '.wbak'))
    )) {
        $target = $pair[0]; $backup = $pair[1]
        if (-not (Test-Path -LiteralPath $backup)) {
            Add-Log ("ABORT rollback: backup missing {0}" -f $backup)
            exit 3
        }
        Copy-Item -LiteralPath $backup -Destination $target -Force
        Add-Log ("restored {0} sha256={1}" -f $target, (Get-Sha256 $target))
    }
    Add-Log 'rollback done; loader + aml + switches left in place (harmless). Reboot to take effect.'
    exit 0
}

$LoaderSrc = Join-Path $Root 'uefi\PcieWifiLoader.efi'
$AmlSrc = Join-Path $Root 'uefi\WCN7850.aml'
$missing = @($LoaderSrc, $AmlSrc) | Where-Object { -not (Test-Path -LiteralPath $_) }
if ($missing.Count -gt 0) {
    Add-Log ("ABORT missing uefi artifacts under {0}: {1}" -f (Join-Path $Root 'uefi'),
        (($missing | ForEach-Object { Split-Path $_ -Leaf }) -join ', '))
    exit 2
}
foreach ($req in @($BootEfi, $BootMgw)) {
    if (-not (Test-Path -LiteralPath $req)) {
        Add-Log ("ABORT expected ESP boot file missing: {0}" -f $req)
        exit 2
    }
}

Add-Log '=== DEPLOY PcieWifiLoader ==='
Add-Log ("pre  BOOTAA64.EFI sha256={0}" -f (Get-Sha256 $BootEfi))
Add-Log ("pre  bootmgfw.efi  sha256={0}" -f (Get-Sha256 $BootMgw))
Add-Log ("src  loader        sha256={0}" -f (Get-Sha256 $LoaderSrc))
Add-Log ("src  aml           sha256={0}" -f (Get-Sha256 $AmlSrc))

New-Item -ItemType Directory -Force -Path $PcieDir | Out-Null
Copy-Item -LiteralPath $LoaderSrc (Join-Path $PcieDir 'PcieWifiLoader.efi') -Force
Copy-Item -LiteralPath $AmlSrc (Join-Path $PcieDir 'WCN7850.aml') -Force
Add-Log ("staged {0}\PcieWifiLoader.efi + WCN7850.aml" -f $PcieDir)

if (-not $NoSkipQmp) {
    # ycccx's verified OPD2404 config skips the legacy AOP QMP path (wlan_pdc
    # only affects sleep corners, not link/MSI/driver). Delete this empty file
    # to retry with QMP enabled.
    $skip = Join-Path $PcieDir 'SKIP_QMP'
    [System.IO.File]::WriteAllText($skip, "")
    Add-Log ("created switch file {0} (-NoSkipQmp to omit)" -f $skip)
}

# Pristine backups (only once - never overwrite the originals).
if (-not (Test-Path -LiteralPath ($BootEfi + '.wbak'))) {
    Copy-Item -LiteralPath $BootEfi -Destination ($BootEfi + '.wbak') -Force
    Add-Log ("backup {0} sha256={1}" -f ($BootEfi + '.wbak'), (Get-Sha256 ($BootEfi + '.wbak')))
} else {
    Add-Log 'BOOTAA64.EFI.wbak already exists; keeping pristine original'
}
if (-not (Test-Path -LiteralPath ($BootMgw + '.wbak'))) {
    Copy-Item -LiteralPath $BootMgw -Destination ($BootMgw + '.wbak') -Force
    Add-Log ("backup {0} sha256={1}" -f ($BootMgw + '.wbak'), (Get-Sha256 ($BootMgw + '.wbak')))
} else {
    Add-Log 'bootmgfw.efi.wbak already exists; keeping pristine original'
}

# Chain target: pristine bootmgfw copy the loader hands off to after ACPI install.
if (-not (Test-Path -LiteralPath $BootMgwWin)) {
    Copy-Item -LiteralPath ($BootMgw + '.wbak') -Destination $BootMgwWin -Force
    Add-Log ("chain target bootmgfw_win.efi sha256={0}" -f (Get-Sha256 $BootMgwWin))
} else {
    Add-Log ("bootmgfw_win.efi already present sha256={0}" -f (Get-Sha256 $BootMgwWin))
}

# Swap in the loader on both BDS-visible paths.
Copy-Item -LiteralPath (Join-Path $PcieDir 'PcieWifiLoader.efi') -Destination $BootEfi -Force
Copy-Item -LiteralPath (Join-Path $PcieDir 'PcieWifiLoader.efi') -Destination $BootMgw -Force
Add-Log ("post BOOTAA64.EFI sha256={0}" -f (Get-Sha256 $BootEfi))
Add-Log ("post bootmgfw.efi  sha256={0}" -f (Get-Sha256 $BootMgw))
Add-Log 'deploy done; reboot to activate. Verify: %ESP%\EFI\CAIHONG\PCIE\PCIE_WIFI.LOG appears, then run pe-wifi-live.ps1.'
exit 0
