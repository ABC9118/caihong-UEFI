# pull-caihong-esp-logs.ps1 - bring a new UEFI diagnostic log and the latest
# usbphy/SetupAPI evidence from the ESP to this computer over ADB.
#
# Typical use after booting a fresh UEFI/PE image, returning to Android, and
# leaving Android unlocked with root ADB available:
#
#   .\scripts\tools\pull-caihong-esp-logs.ps1
#
# The script copies only evidence into a timestamped directory outside the
# public repository.  It does not modify the ESP and always unmounts the
# read-only ESP mount it creates.

[CmdletBinding()]
param(
    [string]$Adb = 'C:\platform-tools-latest-windows\platform-tools\adb.exe',
    [string]$Serial = '6b0b02a',
    [string]$DestinationRoot = ''
)

$ErrorActionPreference = 'Stop'
$Mount = '/data/local/tmp/mnt_espro'

if (-not $DestinationRoot) {
    # Build the Chinese directory names from code points. Windows PowerShell
    # 5 may read UTF-8 without BOM as ANSI, which would corrupt this path.
    $materials = -join [char[]](0x53C2, 0x8003, 0x8D44, 0x6599)
    $deviceLogs = -join [char[]](0x8BBE, 0x5907, 0x65E5, 0x5FD7)
    $workspace = Join-Path $env:USERPROFILE 'caihong-woa-readonly'
    $DestinationRoot = Join-Path (Join-Path $workspace $materials) $deviceLogs
}

if (-not (Test-Path -LiteralPath $Adb)) {
    throw "adb not found: $Adb"
}
$devices = & $Adb devices
if (-not ($devices -match "^$([regex]::Escape($Serial))\s+device$")) {
    throw "Android device $Serial is not online"
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$dest = Join-Path $DestinationRoot ("${stamp}-uefi-logs")
New-Item -ItemType Directory -Path $dest -Force | Out-Null

function Invoke-Android([string]$Command) {
    $args = @('-s', $Serial, 'shell', $Command)
    & $Adb @args
    if ($LASTEXITCODE -ne 0) {
        throw "adb shell failed ($LASTEXITCODE): $Command"
    }
}

$mountedByUs = $false
try {
    $isMounted = (& $Adb -s $Serial shell "mount | grep -F '$Mount ' || true")
    if (-not $isMounted) {
        Invoke-Android "su 0 mkdir -p $Mount" | Out-Null
        Invoke-Android "su 0 mount -o ro /dev/block/by-name/esp $Mount" | Out-Null
        $mountedByUs = $true
    }

    $uefi = Join-Path $dest 'uefi'
    $usbphy = Join-Path $dest 'usbphy'
    New-Item -ItemType Directory -Path $uefi, $usbphy -Force | Out-Null

    # Fresh numbered UEFI logs only.  The legacy fixed-name file is
    # intentionally excluded: with the old writer it may contain a tail from
    # another boot.  Its absence is useful evidence if the new image ran.
    $rootNames = & $Adb -s $Serial shell "ls -1 $Mount"
    if ($LASTEXITCODE -ne 0) {
        throw "Could not list mounted ESP at $Mount"
    }
    $uefiLogs = @($rootNames | Where-Object { $_ -match '^caihong-log-[0-9]{3}\.txt$' })
    foreach ($name in $uefiLogs) {
        & $Adb -s $Serial pull "$Mount/$name" (Join-Path $uefi $name) | Out-Null
        if ($LASTEXITCODE -ne 0) {
            throw "adb pull failed for $name"
        }
    }

    # usbphy driver's ESP-native log, harness output, timestamped snapshots,
    # and SetupAPI log are the evidence set for the current PE iteration.
    $usbDir = "$Mount/caihong/usbphy-live"
    $usbFiles = & $Adb -s $Serial shell "ls -1 $usbDir"
    if ($LASTEXITCODE -eq 0) {
        $evidence = @($usbFiles | Where-Object {
            $_ -eq 'driver-live-usbphy.txt' -or
            $_ -eq 'run-usbphy.txt' -or
            $_ -eq 'setupapi.dev.log' -or
            $_ -match '^driver-log-.*\.txt$'
        })
        foreach ($name in $evidence) {
            & $Adb -s $Serial pull "$usbDir/$name" (Join-Path $usbphy $name) | Out-Null
            if ($LASTEXITCODE -ne 0) {
                throw "adb pull failed for usbphy/$name"
            }
        }
    }

    if ($uefiLogs.Count -eq 0) {
        throw 'No numbered caihong-log-NNN.txt was found. The new UEFI logger did not leave a session file; only the legacy fixed-name log may exist.'
    }
    Write-Host "Saved UEFI/usbphy evidence to $dest"
}
finally {
    if ($mountedByUs) {
        & $Adb -s $Serial shell "su 0 umount $Mount"
    }
}
