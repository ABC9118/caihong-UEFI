# install-probe.ps1 - create the root-enumerated device ROOT\CHPROBE and install probe.sys.
# Run INSIDE Windows (via the ESP run.cmd loop) from the package dir holding probe.inf/probe.sys
# (e.g. on the ESP). Mirrors rm9 guest/hidinstall.ps1. Test-signing must be ON.
param([string]$Src = "$PSScriptRoot", [switch]$Remove)
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class Di {
  [StructLayout(LayoutKind.Sequential)] public struct DID { public int cbSize; public Guid g; public int di; public IntPtr r; }
  [DllImport("setupapi.dll",SetLastError=true)] public static extern IntPtr SetupDiCreateDeviceInfoList(ref Guid g, IntPtr p);
  [DllImport("setupapi.dll",SetLastError=true,CharSet=CharSet.Unicode)] public static extern bool CreateDev(IntPtr s,string n,ref Guid g,string d,IntPtr p,uint f,ref DID o);
  [DllImport("setupapi.dll",SetLastError=true,CharSet=CharSet.Unicode)] public static extern bool SetReg(IntPtr s,ref DID o,uint prop,byte[] b,int len);
  [DllImport("setupapi.dll",SetLastError=true)] public static extern bool CallClassInst(uint fn,IntPtr s,ref DID o);
  [DllImport("setupapi.dll",SetLastError=true)] public static extern bool Destroy(IntPtr s);
  [DllImport("newdev.dll",SetLastError=true,CharSet=CharSet.Unicode)] public static extern bool UpdateDrv(IntPtr h,string hwid,string inf,uint f,out bool rb);
}
'@
$log = Join-Path $Src 'install-probe.log'
function W($m){ "$(Get-Date -Format HH:mm:ss) $m" | Out-File -Append -Encoding ascii $log }
if ($Remove) {
  foreach($d in (Get-PnpDevice | ?{ $_.InstanceId -like 'ROOT\CHPROBE*' })){ pnputil /remove-device $d.InstanceId }
  foreach($b in ((pnputil /enum-drivers|Out-String) -split "(?:\r?\n){2,}")){ if($b -match 'probe\.inf' -and $b -match '(oem\d+\.inf)'){ pnputil /delete-driver $Matches[1] /uninstall /force } }
  W 'removed'; return
}
if (-not (Get-PnpDevice | ?{ $_.HardwareID -contains 'ROOT\CHPROBE' })) {
  $g=[Guid]'4d36e97d-e325-11ce-bfc1-08002be10318'
  $set=[Di]::SetupDiCreateDeviceInfoList([ref]$g,[IntPtr]::Zero)
  $o=New-Object Di+DID; $o.cbSize=[Runtime.InteropServices.Marshal]::SizeOf($o)
  $ok=[Di]::CreateDev($set,'CHPROBE',[ref]$g,'caihong KMDF probe',[IntPtr]::Zero,1,[ref]$o); W "CreateDev ok=$ok"
  $hw=[Text.Encoding]::Unicode.GetBytes("ROOT\CHPROBE`0`0")
  $ok=[Di]::SetReg($set,[ref]$o,1,$hw,$hw.Length); W "SetHwId ok=$ok"
  $ok=[Di]::CallClassInst(0x19,$set,[ref]$o); W "Register ok=$ok"
  [void][Di]::Destroy($set)
}
$null = (& pnputil /add-driver "$Src\probe.inf" /install 2>&1 | Out-String)
$rb=$false; $ok=[Di]::UpdateDrv([IntPtr]::Zero,'ROOT\CHPROBE',"$Src\probe.inf",1,[ref]$rb); W "UpdateDrv ok=$ok err=$([Runtime.InteropServices.Marshal]::GetLastWin32Error())"
Get-PnpDevice | ?{ $_.InstanceId -like 'ROOT\CHPROBE*' } | Format-Table Status,FriendlyName,InstanceId | Out-File -Append -Encoding ascii $log
Write-Host "[install-probe] see $log"
