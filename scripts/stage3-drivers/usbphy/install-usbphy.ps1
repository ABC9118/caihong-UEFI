# install-usbphy.ps1 - install/remove the caihongusbphy driver package (online
# Windows or a PE shell). The driver borrow-binds ACPI\QCOM0750 (the node
# exists in every boot), so no root device creation is needed.
# Run from the package dir holding caihongusbphy.inf + caihongusbphy.sys.
# Test signing must be ON for the throwaway CI cert.
param([string]$Src = "$PSScriptRoot", [switch]$Remove)
$log = Join-Path $Src 'install-usbphy.log'
function W($m){ "$(Get-Date -Format HH:mm:ss) $m" | Out-File -Append -Encoding ascii $log }
if ($Remove) {
  foreach($b in ((pnputil /enum-drivers|Out-String) -split "(?:\r?\n){2,}")){
    if($b -match 'caihongusbphy\.inf' -and $b -match '(oem\d+\.inf)'){
      pnputil /delete-driver $Matches[1] /uninstall /force | Out-Null
      W "deleted $($Matches[1])"
    }
  }
  W 'removed'
  return
}
$out = (& pnputil /add-driver "$Src\caihongusbphy.inf" /install 2>&1 | Out-String)
W "add-driver: $out"
Get-PnpDevice | Where-Object { $_.InstanceId -like 'ACPI\QCOM0750*' } |
  Format-Table Status,FriendlyName,InstanceId | Out-File -Append -Encoding ascii $log
W 'installed; driver log target = <SystemRoot>\caihongusbphy.log'
Write-Host "[install-usbphy] see $log"
