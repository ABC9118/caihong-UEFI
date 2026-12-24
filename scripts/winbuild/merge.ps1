<#
.SYNOPSIS
  Merge zstd-compressed sparse segments into one sparse image (scheme F, PC side).

.DESCRIPTION
  Consumes the artifact layout produced by build-windows-image:
      manifest.json          (segment order, sizes, sha256, source sha256)
      segments\*.zst         (independent zstd frames, ordered by zero-padded name)
      tools\zstd.exe         (bundled official zstd win64 binary, BSD-2-Clause)
  Streams each segment through zstd -d and appends to the merged sparse image,
  verifying per-segment sha256 before decode and the total sha256 after merge.
  No other software required (works on any Windows 10/11, LTSC included).

.EXAMPLE
  .\merge.ps1
  .\merge.ps1 -SegmentsDir .\segments -OutFile .\merged.sparse.img
  # then: fastboot flash windows merged.sparse.img
#>
param(
    [string]$SegmentsDir = (Join-Path $PSScriptRoot "segments"),
    [string]$Manifest = (Join-Path $SegmentsDir "..\manifest.json"),
    [string]$OutFile = (Join-Path $PSScriptRoot "merged.sparse.img"),
    [string]$ZstdExe = (Join-Path $PSScriptRoot "tools\zstd.exe")
)

$ErrorActionPreference = "Stop"

if (-not (Test-Path $Manifest)) { throw "manifest not found: $Manifest" }
if (-not (Test-Path $ZstdExe)) { throw "zstd.exe not found: $ZstdExe (expected bundled in tools\)" }
$man = Get-Content -Raw -Encoding UTF8 $Manifest | ConvertFrom-Json

$sw = [System.Diagnostics.Stopwatch]::StartNew()
$fs = [System.IO.File]::Create($OutFile)
try {
    foreach ($seg in $man.segments) {
        $p = Join-Path $SegmentsDir $seg.file
        if (-not (Test-Path $p)) { throw "segment missing: $p" }
        $h = (Get-FileHash -Algorithm SHA256 -Path $p).Hash.ToLower()
        if ($h -ne $seg.sha256) { throw "sha256 mismatch on $($seg.file): got $h want $($seg.sha256)" }
        Write-Host ("merge {0} ({1:N0} -> {2:N0} bytes)" -f $seg.file, $seg.uncompressed_bytes, $seg.compressed_bytes)

        $psi = New-Object System.Diagnostics.ProcessStartInfo
        $psi.FileName = $ZstdExe
        $psi.Arguments = "-d -c -q `"$p`""
        $psi.UseShellExecute = $false
        $psi.RedirectStandardOutput = $true
        $psi.RedirectStandardError = $true
        $psi.CreateNoWindow = $true
        $proc = [System.Diagnostics.Process]::Start($psi)
        $proc.StandardOutput.BaseStream.CopyTo($fs)
        $proc.WaitForExit()
        if ($proc.ExitCode -ne 0) {
            $err = $proc.StandardError.ReadToEnd()
            throw "zstd failed on $($seg.file) exit=$($proc.ExitCode): $err"
        }
    }
} finally {
    $fs.Dispose()
}

$final = (Get-FileHash -Algorithm SHA256 -Path $OutFile).Hash.ToLower()
if ($final -ne $man.source_sha256) {
    Remove-Item $OutFile -Force -ErrorAction SilentlyContinue
    throw "merged sha256 mismatch: got $final want $($man.source_sha256)"
}
Write-Host ""
Write-Host "merged OK: $OutFile"
Write-Host ("  virtual size : {0:N0} bytes" -f $man.source_bytes)
Write-Host ("  segments     : {0}" -f $man.segment_count)
Write-Host ("  sha256       : $final")
Write-Host ("  elapsed      : {0:s}s" -f $sw.Elapsed)
Write-Host ""
Write-Host "Scheme F flash (PC):"
Write-Host "  fastboot flash windows $OutFile"
Write-Host ""
Write-Host "Scheme D alternative (no fastboot, on-device): push segments\ + sparseflash + flash_windows.sh to the tablet and run it as root."
