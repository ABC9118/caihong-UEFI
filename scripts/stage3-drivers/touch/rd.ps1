# rd.ps1 - WinPE touch bring-up readout. ASCII ONLY, numeric problem codes only:
# WinPE ships no Consolas/Segoe (a WinForms textbox renders as an empty shell) and
# diskpart/bcdedit emit localized text that garbles on the console codepage.
$ErrorActionPreference = 'Continue'
$sr = 'X:\Windows\System32\drivers'
Write-Output ('CAIHONG TOUCH READOUT ' + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'))

$oem = @(Select-String -Path 'X:\Windows\INF\oem*.inf' -Pattern 'NVT36532' -EA SilentlyContinue)
if ($oem) { Write-Output ('PKGINF=' + (($oem | ForEach-Object { [IO.Path]::GetFileName($_.Path) } | Select-Object -Unique) -join ',')) } else { Write-Output 'PKGINF=ABSENT (no oem*.inf matches NVT36532)' }
Write-Output ('SYSFILE=' + (Test-Path (Join-Path $sr 'caihongtouch.sys')))

foreach ($ek in @(Get-ChildItem 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI' -EA SilentlyContinue)) {
  if ($ek.PSChildName -notlike 'NVT36532*') { continue }
  foreach ($inst in @(Get-ChildItem $ek.PSPath -EA SilentlyContinue)) {
    $p = Get-ItemProperty $inst.PSPath -EA SilentlyContinue
    Write-Output ('ENUM ' + $ek.PSChildName + '\' + $inst.PSChildName + ' Service=' + $p.Service + ' Class=' + $p.Class + ' Problem=' + $p.Problem + ' Upper=' + ($p.UpperFilters -join '+') + ' Lower=' + ($p.LowerFilters -join '+'))
    $dp = Get-ItemProperty (Join-Path $inst.PSPath 'Device Parameters') -EA SilentlyContinue
    if ($dp) { Write-Output ('   DEVPARAM ' + (($dp.PSObject.Properties | ForEach-Object { $_.Name + '=' + $_.Value }) -join ' ')) }
  }
}

$ents = @(Get-CimInstance Win32_PnPEntity -EA SilentlyContinue | Where-Object { "$($_.PNPDeviceID)" -match 'NVT36532' })
Write-Output ('PNP_NVT36532=' + $ents.Count)
foreach ($d in $ents) { Write-Output ('  id=' + $d.PNPDeviceID + ' name=' + $d.Name + ' status=' + $d.Status + ' cmerr=' + $d.ConfigManagerErrorCode) }

$svc = @(Get-CimInstance Win32_SystemDriver -EA SilentlyContinue | Where-Object { "$($_.Name)" -match 'caihongtouch' })
if ($svc) { foreach ($s in $svc) { Write-Output ('SERVICE ' + $s.Name + ' state=' + $s.State + ' start=' + $s.StartMode + ' path=' + $s.PathName) } } else { Write-Output 'SERVICE caihongtouch: NOT REGISTERED' }

$hid = @(Get-CimInstance Win32_PnPEntity -EA SilentlyContinue | Where-Object { "$($_.PNPDeviceID)" -like 'HID\*' })
Write-Output ('HID_COUNT=' + $hid.Count)
foreach ($h in ($hid | Select-Object -First 10)) { Write-Output ('  ' + $h.PNPDeviceID + ' | ' + $h.Name + ' | ' + $h.Status + ' | err=' + $h.ConfigManagerErrorCode) }
$touch = @($hid | Where-Object { "$($_.Name)" -match 'Touch|NT36532' })
Write-Output ('HID_TOUCH=' + $touch.Count)
foreach ($t in $touch) { Write-Output ('  TOUCH ' + $t.PNPDeviceID + ' | ' + $t.Status + ' | err=' + $t.ConfigManagerErrorCode) }

$dl = 'X:\Windows\caihongtouch.log'
if (Test-Path $dl) { Write-Output 'DRIVERLOG:'; Get-Content $dl -EA SilentlyContinue | Select-Object -Last 22 | ForEach-Object { Write-Output ('  ' + $_) } } else { Write-Output 'DRIVERLOG=ABSENT (DriverEntry/AddDevice never ran)' }

try {
  $ci = @(Get-WinEvent -LogName 'Microsoft-Windows-Code Integrity/Operational' -MaximumEvents 6 -EA SilentlyContinue)
  if ($ci) { foreach ($e in $ci) { $m = ($e.Message -replace '\s+', ' '); if ($m.Length -gt 110) { $m = $m.Substring(0, 110) }; if ($m -match '[^\x20-\x7E]') { $m = '' }; if ($m) { Write-Output ('CI [' + $e.Id + '] ' + $m) } } } else { Write-Output 'CILOG=EMPTY or unavailable' }
} catch { Write-Output 'CILOG=query failed' }

# only attempt an ESP mount for the file copy; print nothing from the tools themselves
cmd /c 'mountvol S: /S >nul 2>&1'
$Esp = $null
foreach ($g in @(cmd /c 'mountvol 2>nul')) { if ("$g" -match '(\\\\\?\\Volume\{[0-9a-fA-F-]+\}\\)') { if (Test-Path ($Matches[1] + 'EFI\Microsoft\Boot\bcd')) { $Esp = $Matches[1]; break } } }
if (-not $Esp) { foreach ($l in @('S','T','U','V','W','R','Q','P','O','N','M','L','K','J','I','H','G','F','E','D','C')) { if (Test-Path ($l + ':\EFI\Microsoft\Boot\bcd')) { $Esp = $l + ':\'; break } } }
if (-not $Esp) {
  1,2,3 | ForEach-Object { Set-Content -LiteralPath ('X:\dp' + $_ + '.txt') -Value ("select volume " + $_ + "`r`nassign letter=S") -Encoding ASCII; cmd /c ('diskpart /s X:\dp' + $_ + '.txt >nul 2>&1') | Out-Null; if (Test-Path 'S:\EFI\Microsoft\Boot\bcd') { $Esp = 'S:\'; break } }
}
if ($Esp) { try { New-Item -ItemType Directory -Force ($Esp + 'caihong') | Out-Null; Write-Output ('ESP=' + $Esp) } catch { Write-Output ('ESP=' + $Esp + ' WRITE FAILED') } } else { Write-Output 'ESP=NONE visible from WinPE' }
Write-Output 'END'
