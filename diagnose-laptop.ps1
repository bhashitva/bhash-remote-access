param(
    [datetime]$Start = (Get-Date).AddMinutes(-30),
    [datetime]$End = (Get-Date),
    [string]$DeviceDirectory = "$env:LOCALAPPDATA/RemoteAccess/laptop"
)
$ErrorActionPreference = 'Stop'
if ($End -le $Start) { throw 'End must be after Start.' }
$binary = Join-Path $DeviceDirectory 'remote.exe'
if (Test-Path -LiteralPath $binary -PathType Leaf) {
    "Connector SHA-256: $((Get-FileHash -LiteralPath $binary).Hash)"
}
Get-NetTCPConnection -State Listen -LocalPort 43389,43490 -ErrorAction SilentlyContinue |
    Select-Object LocalPort,OwningProcess
$channels = @(
    'Microsoft-Windows-TerminalServices-RDPClient/Operational',
    'Microsoft-Windows-TerminalServices-ClientActiveXCore/Operational'
)
foreach ($channel in $channels) {
    try {
        $events = Get-WinEvent -FilterHashtable @{LogName=$channel; StartTime=$Start; EndTime=$End} -ErrorAction Stop
    } catch {
        "Channel: $channel ($($_.Exception.Message))"
        continue
    }
    "Channel: $channel"
    foreach ($event in $events | Sort-Object TimeCreated) {
        # Keep only the timestamp, event ID and numerical disconnect/error codes.
        $codes = @()
        foreach ($entry in ([xml]$event.ToXml()).Event.EventData.Data) {
            if ($entry.Name -match 'reason|error|status|result|code' -and $entry.'#text' -match '^(?:-?\d+|0x[0-9a-f]+)$') {
                $codes += "$($entry.Name)=$($entry.'#text')"
            }
        }
        if (!$codes.Count -and $event.Id -eq 1026) {
            $reason = [regex]::Match($event.Message, '(?i)reason\s*(?:code)?\s*[:=]?\s*(\d+)')
            if ($reason.Success) { $codes += "Reason=$($reason.Groups[1].Value)" }
        }
        '{0:yyyy-MM-dd HH:mm:ss.fff} Event={1} {2}' -f $event.TimeCreated,$event.Id,($codes -join ' ')
    }
}
