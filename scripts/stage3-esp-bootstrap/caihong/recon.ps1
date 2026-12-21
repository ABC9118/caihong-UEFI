# recon.ps1 - One-shot daily-use hardware gap capture. Run as SYSTEM (from the CaiHongLoop
# on-start task) with the ESP mounted as S:. Writes S:\caihong\logs\recon.txt (detail) and
# S:\caihong\logs\summary.txt (compact PRESENT/DRIVER matrix we can read from Android in seconds).
# All strings ASCII (PS 5.1 + console-safe). Each section is best-effort/try-caught so one failure
# never aborts the whole capture.
$ErrorActionPreference = 'SilentlyContinue'
$dir = if ($PSScriptRoot) { $PSScriptRoot } else { 'S:\caihong' }
$log = Join-Path $dir 'logs'
if (-not (Test-Path $log)) { New-Item -ItemType Directory -Force -Path $log | Out-Null }
$R = Join-Path $log 'recon.txt'
$S = Join-Path $log 'summary.txt'
$ts = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'

function Sec($t){ "`n==== $t ====" | Tee-Object -FilePath $R -Append }
$null = "==== caihong RECON $ts ====" | Out-File -FilePath $R -Encoding ascii
$rows = @()

function Probe([string]$name, [scriptblock]$sb){
  try {
    $out = & $sb 2>&1
    $cnt = @($out | Where-Object { $_ }).Count
    $ok  = if ($cnt -gt 0) { 'PRESENT' } else { 'ABSENT' }
    ("{0,-12} {1} ({2})" -f $name, $ok, $cnt) | Tee-Object -FilePath $R -Append
    $rows += [pscustomobject]@{ Sub=$name; State=$ok; Count=$cnt }
  } catch {
    ("{0,-12} ERROR {1}" -f $name, $_.Exception.Message) | Tee-Object -FilePath $R -Append
    $rows += [pscustomobject]@{ Sub=$name; State='ERROR'; Count=0 }
  }
}

# OS / platform
Sec('OS')
systeminfo | Select-String 'OS Name','OS Version','BIOS','Processor','System Manufacturer','System Model' | Tee-Object -FilePath $R -Append

# GPU / display (headline goal)
Sec('GPU / DISPLAY')
Probe 'GPU' { Get-CimInstance Win32_VideoController | Select-Object Name,DriverVersion,Status,PNPDeviceID | Tee-Object -FilePath $R -Append }
Probe 'Display-PnP' { Get-PnpDevice -Class Display | Select-Object Status,FriendlyName,InstanceId | Tee-Object -FilePath $R -Append }

# Storage (sanpolicy / WP verification + LUN/GUID topology)
Sec('STORAGE')
Probe 'Disk' { Get-Disk | Select-Object Number,FriendlyName,BusType,IsOffline,IsReadOnly,PartitionStyle,UniqueId | Tee-Object -FilePath $R -Append }
Probe 'Partition' { Get-Partition | Select-Object DiskNumber,PartitionNumber,Type,GPTType | Tee-Object -FilePath $R -Append }
Probe 'Volume' { Get-Volume | Select-Object DriveLetter,FileSystem,HealthStatus | Tee-Object -FilePath $R -Append }

# USB (host controller present? device/function present?)
Sec('USB')
Probe 'USB-ctrl' { Get-PnpDevice -Class USB | Where-Object { $_.FriendlyName -match 'Host|XHCI|Controller' } | Select-Object Status,FriendlyName | Tee-Object -FilePath $R -Append }
Probe 'USB-kbd' { Get-PnpDevice -Class Keyboard | Select-Object Status,FriendlyName | Tee-Object -FilePath $R -Append }
Probe 'USB-mouse' { Get-PnpDevice -Class Mouse | Select-Object Status,FriendlyName | Tee-Object -FilePath $R -Append }

# Network / Wi-Fi (WCN7850 over PCIe)
Sec('NETWORK / WIFI / BT')
Probe 'NIC' { Get-NetAdapter | Select-Object Name,InterfaceDescription,Status,LinkSpeed | Tee-Object -FilePath $R -Append }
Probe 'WiFi-ctrl' { Get-PnpDevice -Class Net | Where-Object { $_.FriendlyName -match 'WCN|Wi-?Fi|Wireless|QCA|IPN|Qualcomm' } | Select-Object Status,FriendlyName | Tee-Object -FilePath $R -Append }
Probe 'Bluetooth' { Get-PnpDevice -Class Bluetooth | Select-Object Status,FriendlyName | Tee-Object -FilePath $R -Append }

# Audio (codec / DSP) - user target
Sec('AUDIO')
Probe 'SoundDevice' { Get-CimInstance Win32_SoundDevice | Select-Object Name,Status | Tee-Object -FilePath $R -Append }
Probe 'Audio-PnP' { Get-PnpDevice | Where-Object { $_.Class -in 'MEDIA','AudioEndpoint','Audio' -or $_.FriendlyName -match 'WCD|WSA|Audio|Codec|ADSP|Qualcomm' } | Select-Object Status,Class,FriendlyName | Tee-Object -FilePath $R -Append }

# Camera - user target
Sec('CAMERA')
Probe 'Camera-PnP' { Get-PnpDevice | Where-Object { $_.Class -in 'Image','Camera' -or $_.FriendlyName -match 'Camera|ISP|IPU|CCI|OV|IMX|S5K' } | Select-Object Status,Class,FriendlyName | Tee-Object -FilePath $R -Append }

# Sensors / touch
Sec('SENSORS / TOUCH')
Probe 'HID-touch' { Get-PnpDevice | Where-Object { $_.Class -eq 'HIDClass' -or $_.FriendlyName -match 'Touch|HID|Goodix|Synaptics|NT3|Focal|Ilitek|elan' } | Select-Object Status,Class,FriendlyName | Tee-Object -FilePath $R -Append }
Probe 'Sensor' { Get-PnpDevice -Class Sensor | Select-Object Status,FriendlyName | Tee-Object -FilePath $R -Append }

# Battery / thermal / power
Sec('BATTERY / THERMAL / POWER')
Probe 'Battery' { Get-CimInstance Win32_Battery | Select-Object Name,EstimatedChargeRemaining,Status | Tee-Object -FilePath $R -Append }
Probe 'Thermal' { Get-CimInstance -Namespace root/wmi -ClassName MSAcpi_ThermalZoneTemperature | Select-Object InstanceName,CriticalTripPoint | Tee-Object -FilePath $R -Append }

# PCIe enumeration (WCN7850/GPU hang off PCIe; presence of a root complex)
Sec('PCIe')
Probe 'PCIe-dev' { Get-CimInstance Win32_PnPEntity | Where-Object { $_.PNPDeviceID -match 'PCI\\' } | Select-Object Name | Tee-Object -FilePath $R -Append }

# The gap list: anything not OK / missing drivers
Sec('PROBLEM / MISSING-DRIVER DEVICES')
Get-PnpDevice | Where-Object { $_.Status -ne 'OK' } | Select-Object Status,Class,FriendlyName,InstanceId,Problem | Tee-Object -FilePath $R -Append
$null = "`n" | Out-File -FilePath $R -Append

# 3rd-party / Qualcomm drivers actually installed
Sec('INSTALLED 3rd-party drivers')
Get-WindowsDriver -Online | Where-Object { $_.ProviderName -match 'Qualcomm|QTI|NXP|Goodix|Synaptics|Realtek|Samsung|Microsoft.*Camera' } | Select-Object Driver,ProviderName,ClassName | Tee-Object -FilePath $R -Append

# compact matrix
$rows | Format-Table -AutoSize | Out-String -Width 200 | Tee-Object -FilePath $R -Append
($rows | Format-Table Sub,State,Count -AutoSize | Out-String -Width 120) | Out-File -FilePath $S -Encoding ascii
"done $ts" | Out-File -FilePath (Join-Path $log 'recon.done') -Encoding ascii
Write-Host "[recon] wrote $R and $S"
