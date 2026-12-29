# pe-touch-watch.ps1 - persist changed RAM-disk driver logs and the setupapi
# install log to the ESP. v1.4.0.12: cmdlet-only rewrite. WinPE PowerShell on
# this image cannot resolve ANY [System.IO.File]::Open overload (run.txt proved
# "no Open overload with 5/6 arguments"), so the v1.4.0.10/11 watchers built on
# File.Open never produced watch-status.txt or driver-log-*.txt. This version
# uses only Set-Content/Add-Content/Copy-Item/Get-Item/Test-Path. Change
# detection compares length + LastWriteTimeUtc via Get-Item; the driver
# rewrites the whole append-only log on each flush, so a fresh length always
# means new evidence, and the last copy holds the complete log.
param(
    [string]$Root = $PSScriptRoot,
    [int]$DurationSeconds = 900,
    [int]$PollMilliseconds = 200
)

$Source      = Join-Path $env:SystemRoot 'caihongtouch.log'
$SetupSource = Join-Path $env:SystemRoot 'INF\setupapi.dev.log'
$Status      = Join-Path $Root 'watch-status.txt'
$DriverLive  = Join-Path $Root 'driver-log-live.txt'
$SetupMirror = Join-Path $Root 'setupapi-mirror.log'

$Seq = 0
$LastLen = -1
$LastStamp = [DateTime]::MinValue
$LastSetupLen = -1
$LastSetupStamp = [DateTime]::MinValue
$Deadline = (Get-Date).AddSeconds($DurationSeconds)

$armed = "armed v12 poll=${PollMilliseconds}ms source=$Source setup=$SetupSource utc=" + [DateTime]::UtcNow.ToString('o')
Set-Content -LiteralPath $Status -Value $armed -Encoding Ascii

while ((Get-Date) -lt $Deadline) {
    try {
        if (Test-Path -LiteralPath $Source) {
            $item = Get-Item -LiteralPath $Source
            if ($item.Length -ne $LastLen -or $item.LastWriteTimeUtc -ne $LastStamp) {
                $Seq++
                Copy-Item -LiteralPath $Source -Destination $DriverLive -Force -ErrorAction Stop
                $line = "seq=$Seq bytes=$($item.Length) stamp=$($item.LastWriteTimeUtc.ToString('o')) utc=" + [DateTime]::UtcNow.ToString('o')
                Add-Content -LiteralPath $Status -Value $line -Encoding Ascii
                $LastLen = $item.Length
                $LastStamp = $item.LastWriteTimeUtc
            }
        }
    } catch {}
    try {
        if (Test-Path -LiteralPath $SetupSource) {
            $sitem = Get-Item -LiteralPath $SetupSource
            if ($sitem.Length -ne $LastSetupLen -or $sitem.LastWriteTimeUtc -ne $LastSetupStamp) {
                Copy-Item -LiteralPath $SetupSource -Destination $SetupMirror -Force -ErrorAction Stop
                $LastSetupLen = $sitem.Length
                $LastSetupStamp = $sitem.LastWriteTimeUtc
            }
        }
    } catch {}
    Start-Sleep -Milliseconds $PollMilliseconds
}

$done = "done seq=$Seq utc=" + [DateTime]::UtcNow.ToString('o')
Add-Content -LiteralPath $Status -Value $done -Encoding Ascii
