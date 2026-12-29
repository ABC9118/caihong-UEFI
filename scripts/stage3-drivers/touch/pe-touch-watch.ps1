# pe-touch-watch.ps1 - persist changed RAM-disk driver logs and the setupapi
# install log to the ESP. v1.4.0.10: WriteThrough-open fallback (the
# 2026-12-29 boot produced no watch-status.txt, suggesting the WriteThrough
# open failed on this PE's vfat) plus a setupapi.dev.log mirror so the
# post-START REMOVE evidence survives a hang.
param(
    [string]$Root = $PSScriptRoot,
    [int]$DurationSeconds = 900
)

$Source = Join-Path $env:SystemRoot 'caihongtouch.log'
$SetupSource = Join-Path $env:SystemRoot 'INF\setupapi.dev.log'
$Status = Join-Path $Root 'watch-status.txt'
$Seq = 0
$Last = ''
$LastSetup = ''
$Deadline = (Get-Date).AddSeconds($DurationSeconds)

function Write-Flushed([string]$Path, [byte[]]$Bytes) {
    $share = [System.IO.FileShare]::ReadWrite -bor [System.IO.FileShare]::Delete
    try {
        $stream = [System.IO.File]::Open(
            $Path, [System.IO.FileMode]::Create, [System.IO.FileAccess]::Write,
            $share, 4096, [System.IO.FileOptions]::WriteThrough)
    } catch {
        $stream = [System.IO.File]::Open(
            $Path, [System.IO.FileMode]::Create, [System.IO.FileAccess]::Write,
            $share, 4096)
    }
    try {
        $stream.Write($Bytes, 0, $Bytes.Length)
        $stream.Flush($true)
    } finally {
        $stream.Dispose()
    }
}

try {
    Write-Flushed $Status ([System.Text.Encoding]::ASCII.GetBytes(
        ("seq=0 armed v10 source={0} setup={1} utc={2}" -f $Source, $SetupSource, [DateTime]::UtcNow.ToString('o'))))
} catch {}

while ((Get-Date) -lt $Deadline) {
    try {
        if (Test-Path -LiteralPath $Source) {
            $bytes = [System.IO.File]::ReadAllBytes($Source)
            $Now = [Convert]::ToBase64String($bytes)
            if ($Now -ne $Last) {
                $Seq++
                $Tmp = Join-Path $Root 'driver-log.tmp'
                $Dst = Join-Path $Root ('driver-log-{0:D3}.txt' -f $Seq)
                Write-Flushed $Tmp $bytes
                Move-Item -LiteralPath $Tmp -Destination $Dst -Force -ErrorAction Stop
                Write-Flushed $Status ([System.Text.Encoding]::ASCII.GetBytes(
                    ("seq={0} bytes={1} utc={2}" -f $Seq, $bytes.Length, [DateTime]::UtcNow.ToString('o'))))
                $Last = $Now
            }
        }
    } catch {}
    try {
        if (Test-Path -LiteralPath $SetupSource) {
            $sbytes = [System.IO.File]::ReadAllBytes($SetupSource)
            $sNow = [Convert]::ToBase64String($sbytes)
            if ($sNow -ne $LastSetup) {
                $STmp = Join-Path $Root 'setupapi-mirror.tmp'
                Write-Flushed $STmp $sbytes
                Move-Item -LiteralPath $STmp -Destination (Join-Path $Root 'setupapi-mirror.log') -Force -ErrorAction Stop
                $LastSetup = $sNow
            }
        }
    } catch {}
    Start-Sleep -Milliseconds 10
}
