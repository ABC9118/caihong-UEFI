# pe-esp-dispatcher.ps1 - ESP-side dispatcher deployed 2026-12-31 as
# %ESP%\caihong\touch-live\pe-touch-live.ps1 so caihongusbphy loads at PE
# entry through the already-wired touch boot chain, with no WIM rebuild.
#
# Background: the one-time WIM hook (winpeshl.ini [LaunchApps] after
# wpeinit.exe -> Windows\System32\caihong-touch-boot.cmd) launches exactly
# %ESP%\caihong\touch-live\pe-touch-live.ps1.  The ESP has only ~48 MB free,
# so a second 925 MB WIM cannot be staged; instead the original touch harness
# is preserved untouched as pe-touch-live-main.ps1 in the same directory and
# this dispatcher takes over the name.  Boot order becomes: usbphy live
# install first (current USB focus), then the original touch harness.
#
# Isolation: each child script runs via the call operator in its own scope;
# an exit N inside either child only ends that child, never the dispatcher
# or the other harness.  A missing usbphy-live package is skipped silently.
#
# Revert: delete this dispatcher and rename pe-touch-live-main.ps1 back to
# pe-touch-live.ps1.  A proper independent winpeshl.ini line for usbphy
# (pe-usbphy-boot.cmd in Windows\System32\) will be added at the next WIM
# rebuild; pe-usbphy-boot.cmd is carried in the ESP package for that day.

$ErrorActionPreference = 'Continue'
$here = $PSScriptRoot
$usbphy = Join-Path (Split-Path $here -Parent) 'usbphy-live\pe-usbphy-live.ps1'
if (Test-Path -LiteralPath $usbphy) {
    try { & $usbphy } catch { Write-Host ("usbphy chain error: " + $_.Exception.Message) }
}
$touch = Join-Path $here 'pe-touch-live-main.ps1'
if (Test-Path -LiteralPath $touch) { & $touch @args }
exit 0
