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

while ((Get-Date) -lt $Deadline) {
    try {
        if (Test-Path -LiteralPath $Source) {
            $bytes = [System.IO.File]::ReadAllBytes($Source)
            $Now = [Convert]::ToBase64String($bytes)
            if ($Now -ne $Last) {
                $Seq++
                $Tmp = Join-Path $Root 'driver-log.tmp'
                $Dst = Join-Path $Root ('driver-log-{0:D3}.txt' -f $Seq)
                [System.IO.File]::WriteAllBytes($Tmp, $bytes)
                Move-Item -LiteralPath $Tmp -Destination $Dst -Force -ErrorAction Stop
                [System.IO.File]::WriteAllText(
                    $Status,
                    ("seq={0} bytes={1} utc={2}" -f $Seq, $bytes.Length, [DateTime]::UtcNow.ToString('o')),
                    [System.Text.Encoding]::ASCII)
                $Last = $Now
            }
        }
    } catch {}
    Start-Sleep -Milliseconds 200
}
