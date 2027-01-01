# run-probes.ps1 - full-Windows GPU capability probe runner (OPD2404 retest stage).
#
# Runs the five vendored gpu_probes executables (CI artifact gpu-probes-arm64),
# one after another, and copies every C:\Users\Public\*.log they write back to
# the results folder. The probes need a full Windows session with the Adreno750
# KMD + UMD bound (WinPE has no dxgmms2/D3D stack).
#
# Usage (elevated PowerShell, from the folder holding the exes):
#   powershell -NoProfile -ExecutionPolicy Bypass -File .\run-probes.ps1
#   powershell -NoProfile -ExecutionPolicy Bypass -File .\run-probes.ps1 -IncludeRefresh
#
# RefreshProbe switches the panel through its refresh-rate modes and restores
# 120 Hz at the end - only run it while you can watch the screen.

param(
    [string]$Root = $PSScriptRoot,
    [string]$OutDir = '',
    [switch]$IncludeRefresh,
    [int]$PresentSeconds = 0
)

$ErrorActionPreference = 'Continue'
if (-not $OutDir) { $OutDir = Join-Path $Root 'probe-results' }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$Summary = Join-Path $OutDir 'summary.txt'
$PublicDir = $env:PUBLIC
if (-not $PublicDir) { $PublicDir = 'C:\Users\Public' }

function Add-Summary([string]$Line) {
    Write-Host $Line
    try { [System.IO.File]::AppendAllText($Summary, $Line + "`r`n") } catch {}
}

$probes = New-Object System.Collections.ArrayList
[void]$probes.Add(@{ Name = 'draw';     Exe = 'DrawProbe.exe';   Log = 'draw_probe.log';   Args = @() })
[void]$probes.Add(@{ Name = 'vk';       Exe = 'VkProbe.exe';     Log = 'vk_test.log';      Args = @() })
[void]$probes.Add(@{ Name = 'gl';       Exe = 'GlProbe.exe';     Log = 'gl_probe.log';     Args = @() })
[void]$probes.Add(@{ Name = 'present';  Exe = 'PresentTest.exe'; Log = 'present_test.log'; Args = $(if ($PresentSeconds -gt 0) { @('--seconds', "$PresentSeconds") } else { @() }) })
if ($IncludeRefresh) {
    [void]$probes.Add(@{ Name = 'refresh'; Exe = 'RefreshProbe.exe'; Log = 'api_probe.log'; Args = @() })
}

if (Test-Path -LiteralPath $Summary) { Remove-Item -LiteralPath $Summary -Force }
Add-Summary ("probe run {0}  host={1}  root={2}" -f (Get-Date -Format 's'), $env:COMPUTERNAME, $Root)

foreach ($p in $probes) {
    $exe = Join-Path $Root $p.Exe
    $log = Join-Path $PublicDir $p.Log
    if (-not (Test-Path -LiteralPath $exe)) { Add-Summary ("SKIP  {0}: {1} missing" -f $p.Name, $p.Exe); continue }
    if (Test-Path -LiteralPath $log) { Remove-Item -LiteralPath $log -Force }
    Add-Summary ("---- RUN {0} {1} {2}" -f $p.Name, $p.Exe, ($p.Args -join ' '))
    try {
        $proc = Start-Process -FilePath $exe -ArgumentList $p.Args -Wait -PassThru
        Add-Summary ("exit  {0}: {1}" -f $p.Name, $(if ($proc) { $proc.ExitCode } else { 'unknown' }))
    } catch {
        Add-Summary ("ERR   {0}: {1}" -f $p.Name, $_.Exception.Message)
    }
    if (Test-Path -LiteralPath $log) {
        $dest = Join-Path $OutDir $p.Log
        Copy-Item -LiteralPath $log -Destination $dest -Force
        $size = (Get-Item -LiteralPath $dest).Length
        Add-Summary ("log   {0}: {1} ({2} bytes)" -f $p.Name, $dest, $size)
        Get-Content -LiteralPath $dest -Tail 6 | ForEach-Object { Add-Summary ("      {0}" -f $_) }
    } else {
        Add-Summary ("log   {0}: not produced" -f $p.Name)
    }
}

Add-Summary ("probe run done -> {0}" -f $OutDir)
Write-Host ("results in {0}" -f $OutDir)
