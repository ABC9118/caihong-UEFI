# install-touch.ps1 - runs INSIDE WinPE (SYSTEM) at startup, injected via boot.wim
# (StartAllBack\username.bat calls ..\caihong\touch-install.cmd -> this script).
# 1) trust the bundled test cert  2) add-driver / install ACPI\NVT36532
# 3) if testsigning is off on the ESP BCD, turn it on (needs one reboot to take effect)
# 4) log everything to S:\caihong\touch-log.txt (ESP, readable from Android later)
param([string]$Src = $PSScriptRoot)

$ErrorActionPreference = 'Continue'
$log = $null
function Log([string]$m) {
    $line = "$(Get-Date -Format 'HH:mm:ss') $m"
    if ($log) { Add-Content -LiteralPath $log -Value $line -Encoding UTF8 }
}
function Out2Log($txt) { if ($txt) { ($txt | Out-String).Trim() -split "`r?`n" | ForEach-Object { Log $_ } } }

# --- locate ESP (holds the BCD we booted from) & open the log ---
cmd /c "mountvol S: /S" 2>$null | Out-Null
$esp = $null
foreach ($d in @('S','T','U','V','W')) { if (Test-Path "${d}:\EFI\Microsoft\Boot\BCD") { $esp = "${d}:"; break } }
if ($esp) {
    New-Item -ItemType Directory -Force -Path "$esp\caihong" | Out-Null
    $log = "$esp\caihong\touch-log.txt"
} else {
    $log = 'X:\caihong-touch-log.txt'
}
Log "=== caihongtouch install (WinPE) $(Get-Date -Format s) ==="
Log "esp=$esp src=$Src"

# --- trust our test-signing cert (RAM registry -> re-done every boot) ---
# Import-Certificate first: certutil.exe is not in every WinPE feature set.
$cer = Join-Path $Src 'caihongtouch-test.cer'
if (Test-Path $cer) {
    foreach ($store in 'Root', 'TrustedPublisher') {
        try {
            Import-Certificate -FilePath $cer -CertStoreLocation "Cert:\LocalMachine\$store" -ErrorAction Stop | Out-Null
            Log "cert -> $store : ok (Import-Certificate)"
        } catch {
            Log "cert -> $store : Import-Certificate failed ($_); trying certutil"
            Out2Log (cmd /c "certutil -addstore -f $store `"$cer`" 2>&1")
        }
    }
} else { Log "WARN: $cer missing" }

# --- BCD: testsigning / nointegritychecks (needed for the test-signed driver) ---
if ($esp) {
    $bcd = "$esp\EFI\Microsoft\Boot\BCD"
    $enum = (bcdedit /store $bcd /enum "{default}" 2>&1 | Out-String)
    $tsOn = $enum -match 'testsigning\s+Yes'
    Log "bcd testsigning=$tsOn"
    if (-not $tsOn) {
        Out2Log (bcdedit /store $bcd /set "{default}" testsigning on 2>&1)
        Out2Log (bcdedit /store $bcd /set "{default}" nointegritychecks on 2>&1)
        Log "SET testsigning/nointegritychecks -> takes effect on NEXT boot"
    }
} else { Log "WARN: ESP/BCD not found; cannot check testsigning" }

# --- the ACPI device as seen by this boot ---
Start-Sleep -Seconds 1
Out2Log (pnputil /enum-devices /instanceid 'ACPI\NVT36532' 2>&1)

# --- install ---
Out2Log (cmd /c "pnputil /add-driver `"$Src\caihongtouch.inf`" /install 2>&1")
Out2Log (cmd /c "pnputil /scan-devices 2>&1")

# fallback: UpdateDriverForPlugAndPlayDevicesW (retry a few times, device may still be enumerating)
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class ChTouchInstall {
  [DllImport("newdev.dll", SetLastError=true, CharSet=CharSet.Unicode)]
  public static extern bool UpdateDriverForPlugAndPlayDevicesW(IntPtr h, string hwid, string inf, uint flags, out bool reboot);
}
'@ -ErrorAction SilentlyContinue
for ($i = 1; $i -le 3; $i++) {
    $dev = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object { $_.InstanceId -like 'ACPI\NVT36532*' } | Select-Object -First 1
    if ($dev) {
        Log ("try{0}: device Present Status={1} Problem={2}" -f $i, $dev.Status, $dev.Problem)
        if ($dev.Status -eq 'OK') { break }
        $rb = $false
        $ok = [ChTouchInstall]::UpdateDriverForPlugAndPlayDevicesW([IntPtr]::Zero, 'ACPI\NVT36532', "$Src\caihongtouch.inf", 1, [ref]$rb)
        Log ("  UpdateDriver ok={0} err={1} reboot={2}" -f $ok, [Runtime.InteropServices.Marshal]::GetLastWin32Error(), $rb)
    } else { Log "try$i : ACPI\NVT36532 device NOT enumerated yet" }
    Start-Sleep -Seconds 2
}
Out2Log (pnputil /enum-devices /instanceid 'ACPI\NVT36532' 2>&1)
Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object { $_.FriendlyName -match 'NT36532|Touch' -or $_.InstanceId -like 'HID\*' } | Format-Table Class,Status,Problem,FriendlyName,InstanceId -AutoSize | Out-String | ForEach-Object { Log $_.Trim() }

# --- driver's own log (X:\Windows\caihongtouch.log) ---
if (Test-Path "$env:SystemRoot\caihongtouch.log") {
    Log "=== $env:SystemRoot\caihongtouch.log ==="
    Get-Content "$env:SystemRoot\caihongtouch.log" -ErrorAction SilentlyContinue | Select-Object -Last 80 | ForEach-Object { Log $_ }
} else { Log "no $env:SystemRoot\caihongtouch.log" }
Log "=== done ==="
