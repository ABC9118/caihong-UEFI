@echo off
rem ============================================================================
rem  STAGE 00 - recon. First-boot full inventory -> <logs>\recon.txt (+ .done).
rem  Purpose: answer the two open questions with REAL Windows data, no input:
rem   (1) GPU: is Adreno 750 enumerated? any driver? which HW IDs / problem codes?
rem   (2) STORAGE: is each disk Offline/ReadOnly (SanPolicy=4 effect)? partition
rem       GPT types/unique GUIDs (-> fPowerOnWPEn LUN mask + GUID-collision check).
rem ============================================================================
setlocal
set L=%~1
if "%L%"=="" set L=%~dp0logs
if not exist "%L%" mkdir "%L%"

rem Primary: comprehensive categorized capture (writes recon.txt + summary.txt via PowerShell).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0recon.ps1" >>"%L%\recon-err.txt" 2>&1

rem Fallback raw dumps in case PowerShell is restricted on the guest.
set R="%L%\recon.txt"
echo ---- fallback cmd dumps %date% %time% ---- >>%R%

echo ==== RECON %date% %time% ==== >%R%
ver >>%R% 2>&1
echo. >>%R%

echo ---- systeminfo (short) ---- >>%R%
systeminfo 2>&1 | findstr /i /c:"OS Name" /c:"Version" /c:"System Manufacturer" /c:"System Model" /c:"Processor" /c:"BIOS" /c:"Hyper-V" >>%R%
echo. >>%R%

echo ---- VIDEO / GPU (Win32_VideoController) ---- >>%R%
powershell -NoProfile -Command "Get-CimInstance Win32_VideoController | Select-Object Name,AdapterRAM,DriverVersion,DriverDate,Status,PNPDeviceID,VideoProcessor | Format-List" >>%R% 2>&1
echo ---- PnP: display/Adreno/GPU ---- >>%R%
powershell -NoProfile -Command "Get-PnpDevice | Where-Object { $_.FriendlyName -match 'Adreno|GPU|VGA|Display|3D' -or $_.Class -eq 'Display' } | Select-Object Status,Class,FriendlyName,InstanceId,ProblemCode | Format-List" >>%R% 2>&1
echo. >>%R%

echo ---- DISK state (SanPolicy / storage-WP verification) ---- >>%R%
powershell -NoProfile -Command "Get-Disk | Select-Object Number,FriendlyName,BusType,IsOffline,IsReadOnly,PartitionStyle,Size,UniqueId | Format-List" >>%R% 2>&1
echo ---- PARTITIONS + GPT type/GUID (-> UFS LUN map, GUID collisions) ---- >>%R%
powershell -NoProfile -Command "Get-Partition | Select-Object DiskNumber,PartitionNumber,Type,GPTType,IsSystem,IsHidden,AccessPaths | Format-Table -AutoSize" >>%R% 2>&1
echo ---- VOLUMES ---- >>%R%
powershell -NoProfile -Command "Get-Volume | Select-Object DriveLetter,FileSystemLabel,FileSystem,HealthStatus,Size,SizeRemaining | Format-Table -AutoSize" >>%R% 2>&1
echo. >>%R%

echo ---- USB / XHCI present? ---- >>%R%
powershell -NoProfile -Command "Get-PnpDevice | Where-Object { $_.Class -match 'USB|USBDevice|CSC|HIDClass|Keyboard|Mouse' } | Select-Object Status,Class,FriendlyName | Format-Table -AutoSize" >>%R% 2>&1
echo. >>%R%

echo ---- BCD (boot entries / osdevice partition refs) ---- >>%R%
bcdedit /enum all >>%R% 2>&1
echo. >>%R%

echo ---- 3rd-party / signed drivers ---- >>%R%
driverquery /v 2>&1 | findstr /i /c:"Qualcomm" /c:"Adreno" /c:"UFS" /c:"stor" /c:"Qcom" /c:"Goodix" /c:"Synaptics" /c:"Novatek" /c:"NT3" >>%R%
echo. >>%R%

echo ---- Device class census ---- >>%R%
powershell -NoProfile -Command "Get-PnpDevice | Group-Object Class | Sort-Object Name | Format-Table Count,Name -AutoSize" >>%R% 2>&1

echo done %date% %time% >"%L%\recon.done"
exit /b 0
