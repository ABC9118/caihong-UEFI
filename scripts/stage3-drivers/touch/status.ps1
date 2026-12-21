# status.ps1 - WinPE touch bring-up readout.
# The PE cannot reach the ESP at all, so instead of a log we paint the answer on the
# desktop in a topmost fullscreen window and just let the user photograph it.
$ErrorActionPreference = 'Continue'
Start-Sleep -Seconds 30   # let PnP finish installing the DriverStore package first
$L = New-Object System.Collections.Generic.List[string]
function Add([string]$m) { $L.Add($m) }

Add ("CAIHONG TOUCH STATUS   " + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'))
Add ("systemroot=$env:SystemRoot  user=$(whoami)")

# --- 1. is the driver package really in this boot's driver store? ---
$drv = Get-WindowsDriver -Online -EA SilentlyContinue | Where-Object { "$($_.OriginalFileName)" -match 'caihongtouch' }
if ($drv) { foreach ($d in $drv) { Add ("DRIVERSTORE: OK  $($d.Driver)  inf=$($d.InfFileName)  class=$($d.Class)  ver=$($d.Version)") } }
else {
    Add 'DRIVERSTORE: not listed by Get-WindowsDriver; grepping %SystemRoot%\INF\oem*.inf'
    $hits = Select-String -Path "$env:SystemRoot\INF\oem*.inf" -Pattern 'caihongtouch|NVT36532' -EA SilentlyContinue | Select-Object -First 4
    foreach ($h in $hits) { Add ("  $($h.Filename): $($h.Line.Trim())") }
    if (-not $hits) { Add '  NO oem*.inf mentions caihongtouch/NVT36532' }
}

# --- 2. did ACPI enumerate our SSDT node? ---
$acpi = @(Get-PnpDevice -EA SilentlyContinue | Where-Object { $_.InstanceId -like '*NVT36532*' })
Add ("ACPI\NVT36532 devices found: $($acpi.Count)")
foreach ($d in $acpi) { Add ("  status=$($d.Status) problem=$($d.Problem) class=$($d.Class) name=$($d.FriendlyName)  id=$($d.InstanceId)") }
if ($acpi.Count -eq 0) {
    Add '  (none -> Windows did not create the node: check SSDT/_STA/namespace)'
    foreach ($n in @('QCOM8054','QCOM8055','QCOM0750','QCOM8073')) {
        $c = @(Get-PnpDevice -EA SilentlyContinue | Where-Object { $_.InstanceId -like "*$n*" }).Count
        Add ("   other ACPI id $n : $c")
    }
}

# --- 3. service / driver state ---
$svc = Get-CimInstance Win32_SystemDriver -EA SilentlyContinue | Where-Object { $_.Name -match 'caihongtouch|tb710touch' }
if ($svc) { foreach ($s in $svc) { Add ("SERVICE: $($s.Name) state=$($s.State) start=$($s.StartMode) path=$($s.PathName)") } }
else { Add 'SERVICE: caihongtouch not registered' }

# --- 4. what PnP says about the node verbatim (best problem-code source) ---
foreach ($d in $acpi) {
    $o = cmd /c "pnputil /enum-devices /instanceid `" $($d.InstanceId) `" /drivers /class 2>&1" | Out-String
    foreach ($ln in ($o -split "`r?`n")) { if ($ln -match 'Instance|Class|Driver|Status|Problem|Name|caihong|NVT') { Add ('  pnputil: ' + $ln.Trim()) } }
}

# --- 5. HID side: did a touch collection appear? ---
$hid = @(Get-PnpDevice -Class HIDClass -PresentOnly -EA SilentlyContinue)
Add ("HIDCLASS devices present: $($hid.Count)")
foreach ($h in ($hid | Select-Object -First 12)) { Add ("  HID status=$($h.Status) problem=$($h.Problem) $($h.InstanceId)") }

# --- 6. driver's own file log + code-integrity verdicts ---
$dl = Join-Path $env:SystemRoot 'caihongtouch.log'
if (Test-Path $dl) { Add ("DRIVER LOG ($dl):"); Get-Content $dl -Tail 15 -EA SilentlyContinue | ForEach-Object { Add ('  ' + $_) } }
else { Add "DRIVER LOG: absent -> AddDevice/DriverEntry never ran" }

$ci = Get-WinEvent -LogName 'Microsoft-Windows-Code Integrity/Operational' -MaximumEvents 25 -EA SilentlyContinue
if ($ci) {
    Add 'CODE INTEGRITY (last verdicts):'
    foreach ($e in ($ci | Select-Object -First 5)) {
        $m = ($e.Message -replace '\s+', ' ')
        if ($m.Length -gt 170) { $m = $m.Substring(0, 170) }
        Add ("  [$($e.Id)] $m")
    }
} else { Add 'CODE INTEGRITY log unavailable' }

$txt = ($L -join "`r`n")
Set-Content -LiteralPath 'X:\caihong-status.txt' -Value $txt -Encoding UTF8

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
$form = New-Object System.Windows.Forms.Form
$form.Text = 'CAIHONG TOUCH STATUS'
$form.StartPosition = 'Manual'
$form.Location = New-Object System.Drawing.Point(0, 0)
$form.Size = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds.Size
$form.TopMost = $true
$form.FormBorderStyle = 'Sizable'
$tb = New-Object System.Windows.Forms.TextBox
$tb.Multiline = $true
$tb.ReadOnly = $true
$tb.ScrollBars = 'Vertical'
$tb.Dock = 'Fill'
$tb.BackColor = [System.Drawing.Color]::Black
$tb.ForeColor = [System.Drawing.Color]::Lime
$tb.Font = New-Object System.Drawing.Font('Consolas', 15)
$tb.Text = $txt
$tb.Select(0, 0)
$form.Controls.Add($tb)
[void]$form.ShowDialog()
