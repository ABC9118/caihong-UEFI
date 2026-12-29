# pe-touch-watch.ps1 - persist changed RAM-disk driver logs to the ESP.
param(
    [string]$Root = $PSScriptRoot,
    [int]$DurationSeconds = 900
)

$Source = Join-Path $env:SystemRoot 'caihongtouch.log'
$Status = Join-Path $Root 'watch-status.txt'
$Seq = 0
$Last = ''
$Deadline = (Get-Date).AddSeconds($DurationSeconds)

function Write-Flushed([string]$Path, [byte[]]$Bytes) {
    $share = [System.IO.FileShare]::ReadWrite -bor [System.IO.FileShare]::Delete
    $stream = [System.IO.File]::Open(
        $Path, [System.IO.FileMode]::Create, [System.IO.FileAccess]::Write,
        $share, 4096, [System.IO.FileOptions]::WriteThrough)
    try {
        $stream.Write($Bytes, 0, $Bytes.Length)
        $stream.Flush($true)
    } finally {
        $stream.Dispose()
    }
}

try {
    Write-Flushed $Status ([System.Text.Encoding]::ASCII.GetBytes(
        ("seq=0 armed source={0} utc={1}" -f $Source, [DateTime]::UtcNow.ToString('o'))))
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
    Start-Sleep -Milliseconds 10
}
