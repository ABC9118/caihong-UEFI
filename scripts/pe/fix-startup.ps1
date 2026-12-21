# fix-startup.ps1 - insert the probe hook into the mounted PE's StartUp.cmd
# at the exact 3 anchors used by the proven rd-era hook, and clean up any
# leftover winpeshl probe entries from the failed v1/v2 attempts.
# Idempotent: strips previous caihong-probe lines first.
param([string]$Root)   # mounted wim root, e.g. ...\pemount

$sup = Join-Path $Root 'Program Files\StartAllBack\StartUp.cmd'
$wpi = Join-Path $Root 'Windows\System32\winpeshl.ini'
if (-not (Test-Path $sup)) { Write-Output "ERR: $sup not found"; exit 1 }

$hook = 'start "caihong-probe" cmd /k "X:\Program Files\StartAllBack\caihong\probe-run.cmd"'
$l = @(Get-Content $sup -Encoding ascii)
Write-Output ("StartUp.cmd lines before: " + $l.Count)

# 1) strip old hooks (any variant from earlier attempts)
$l = @($l | Where-Object { $_ -notmatch 'caihong-probe|caihong-touch' })

# 2) insert after each anchor line
$anchors = @('StartAllBack\.ps1', 'MyDrive\.cmd', 'wmic process where.*terminate')
$out = New-Object System.Collections.Generic.List[string]
$hit = @{}
foreach ($line in $l) {
  $out.Add($line)
  foreach ($a in $anchors) {
    if (-not $hit[$a] -and $line -match $a) { $out.Add($hook); $hit[$a] = $true }
  }
}
foreach ($a in $anchors) { if (-not $hit[$a]) { Write-Output ("WARN anchor missing: " + $a) } }

Set-Content $sup -Value ([string[]]$out) -Encoding ascii
Write-Output ("StartUp.cmd lines after: " + $out.Count + "  hooks inserted: " + ($hit.Count))

# 3) clean winpeshl leftovers from v1/v2 (remove probe-cycle entries only)
if (Test-Path $wpi) {
  $w = @(Get-Content $wpi -Encoding ascii | Where-Object { $_ -notmatch 'probe-cycle' })
  Set-Content $wpi -Value $w -Encoding ascii
  Write-Output 'winpeshl.ini cleaned of probe-cycle entries:'
  Get-Content $wpi -Encoding ascii | ForEach-Object { Write-Output ("  | " + $_) }
}

# 4) show the inserted context for the console transcript
Write-Output '--- StartUp.cmd hook context ---'
$nl = @(Get-Content $sup -Encoding ascii)
for ($j = 0; $j -lt $nl.Count; $j++) {
  if ($nl[$j] -match 'caihong-probe') { Write-Output (("$j").ToString() + ': ' + $nl[$j-1].TrimEnd()); Write-Output (("$j+1").ToString() + ': ' + $nl[$j].TrimEnd()) }
}
exit 0
