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
    [string]$ZstdExe = ""   # 空=自动定位：v2 winflash.zip 根 / v1 tools\ 子目录
)

$ErrorActionPreference = "Stop"

if (-not (Test-Path $Manifest)) { throw "manifest not found: $Manifest" }
if (-not $ZstdExe) {
    # v2 winflash.zip: zstd.exe at zip root; legacy v1 tools artifact: tools\ subdir
    $rootZ = Join-Path $PSScriptRoot "zstd.exe"
    $ZstdExe = if (Test-Path $rootZ) { $rootZ } else { Join-Path $PSScriptRoot "tools\zstd.exe" }
}
if (-not (Test-Path $ZstdExe)) { throw "zstd.exe not found: $ZstdExe (expected bundled at zip root or tools\)" }
$man = Get-Content -Raw -Encoding UTF8 $Manifest | ConvertFrom-Json

    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $fs = [System.IO.File]::Create($OutFile)
    $segIdx = 0
    $segTotal = @($man.segments).Count
    $cumBytes = 0L
    try {
        foreach ($seg in $man.segments) {
            $segIdx++
            $p = Join-Path $SegmentsDir $seg.file
            if (-not (Test-Path $p)) { throw "segment missing: $p" }
            $h = (Get-FileHash -Algorithm SHA256 -Path $p).Hash.ToLower()
            if ($h -ne $seg.sha256) { throw "sha256 mismatch on $($seg.file): got $h want $($seg.sha256)" }
            $cumBytes += [long]$seg.uncompressed_bytes
            $pct = [math]::Min(100.0, 100.0 * $cumBytes / [long]$man.source_bytes)
            $rate = if ($sw.Elapsed.TotalSeconds -gt 0) { $cumBytes / $sw.Elapsed.TotalSeconds / 1MB } else { 0 }
            $eta = if ($rate -gt 0) { ([long]$man.source_bytes - $cumBytes) / 1MB / $rate } else { 0 }
            Write-Host ("merge [{0}/{1}] {2} ({3:N0} -> {4:N0} bytes) — {5:F1}% cum {6:N0} B, {7:F1} MB/s, ETA {8:F0}s" `
                -f $segIdx, $segTotal, $seg.file, $seg.uncompressed_bytes, $seg.compressed_bytes, $pct, $cumBytes, $rate, $eta)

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
Write-Host "Next (v2 carve model): run .\flash-windows.ps1 (PC orchestration:"
Write-Host "  preflight/model-lock -> GPT backup -> recovery GPT patch -> ESP seed ->"
Write-Host "  fastboot flash windows -> verify). On-device alternative (root, two-phase):"
Write-Host "  flash-android.sh phase 1 (GPT+data reformat) then phase 2 (ESP seed + write)."
Write-Host "Legacy sda17-reuse writer flash_windows.sh remains in the tools artifact only."
