# fix-winpeshl.ps1 - rewrite the probe hook inside the mounted PE, idempotently.
# Entry uses the CreateProcess-safe form: "cmd.exe" /c "...probe-cycle.cmd"
# Position: immediately BEFORE the 'WinPE Shell.exe' line (so wpeinit has already run,
# drive letters exist), or at the end of [LaunchApps] if no shell line is present.
param([string]$Ini)

$entry = '"X:\Windows\System32\cmd.exe" /c "X:\Program Files\StartAllBack\caihong\probe-cycle.cmd"'
$l = @(Get-Content $Ini -Encoding ascii)
Write-Output "--- winpeshl.ini BEFORE ---"
$l | ForEach-Object { Write-Output $_ }

# 1) remove any previous probe-cycle entries
$l = @($l | Where-Object { $_ -notmatch 'probe-cycle' })

# 2) find insert position: line before the Shell.exe entry
$idx = -1
for ($j = 0; $j -lt $l.Count; $j++) {
  if ($l[$j] -match 'Shell\.exe') { $idx = $j; break }
}
if ($idx -lt 0) {
  # fall back: after the last non-section line of [LaunchApps]
  $i = ($l | Select-String -Pattern '^\[LaunchApps\]').LineNumber | Select-Object -First 1
  if ($i) {
    $idx = $i  # 1-based number = 0-based index right after header
    for ($j = $i - 1; $j -lt $l.Count; $j++) { if ($l[$j] -match '^\[') { break }; $idx = $j + 1 }
  } else {
    $l += '[LaunchApps]'
    $idx = $l.Count
  }
}
$l = @($l[0..($idx - 1)]) + $entry + @($l[$idx..($l.Count - 1)])

Set-Content $Ini -Value $l -Encoding ascii
Write-Output "--- winpeshl.ini AFTER ---"
Get-Content $Ini -Encoding ascii | ForEach-Object { Write-Output $_ }
exit 0
