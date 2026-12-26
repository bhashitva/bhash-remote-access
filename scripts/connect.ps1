param(
    [Parameter(Mandatory)][ValidateSet('Tailscale','VPS')][string]$Mode,
    [string]$HomeAddress,
    [string]$Gateway,
    [string]$DeviceDirectory = $PSScriptRoot,
    [ValidateRange(1,65535)][int]$Port = 22
)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $DeviceDirectory
$role = (Get-Content role -Raw).Trim()
if ($role -notin 'home','laptop') { throw 'Invalid device role.' }
if ($Mode -eq 'Tailscale') {
    if (!$HomeAddress -and $role -eq 'home') {
        $HomeAddress = (& "$env:ProgramFiles/Tailscale/tailscale.exe" ip -4).Trim()
    }
    if (!$HomeAddress) { throw 'Supply the home Tailscale address with -HomeAddress.' }
    & ./remote.exe $role $HomeAddress
    exit $LASTEXITCODE
}
$known = (Resolve-Path -LiteralPath ./known_hosts).Path
if (!$Gateway) {
    # A paired device has one verified host. Require explicit selection for ambiguous files.
    $hosts = @(Get-Content -LiteralPath $known | Where-Object { $_ -match '^\s*[^#\s]' } |
        ForEach-Object { ($_.Trim() -split '\s+')[0] } | Sort-Object -Unique)
    if ($hosts.Count -ne 1) { throw 'Specify -Gateway and -Port for the pinned VPS in known_hosts.' }
    $Gateway = $hosts[0]
    if ($Gateway -match '^\[([^\]]+)\]:(\d+)$') {
        $Gateway = $Matches[1]
        if (!$PSBoundParameters.ContainsKey('Port')) { $Port = [int]$Matches[2] }
    }
}
if ($Gateway -notmatch '^[a-zA-Z0-9][a-zA-Z0-9.-]*$') { throw 'Supply a VPS DNS name or IPv4 address with -Gateway.' }
$key = (Resolve-Path -LiteralPath ./gateway_key).Path
$binary = (Resolve-Path -LiteralPath ./remote.exe).Path
$ssh = "$env:WINDIR/System32/OpenSSH/ssh.exe"
$forward = if ($role -eq 'home') { '-R' } else { '-L' }
$listenPort = if ($role -eq 'home') { 43489 } else { 43490 }
$address = if ($role -eq 'home') { '127.0.0.1' } else { '127.0.0.1:43490' }
$options = @('-F','none','-N','-T','-p',"$Port",'-i',"`"$key`"",'-o','IdentitiesOnly=yes',
    '-o','BatchMode=yes','-o','StrictHostKeyChecking=yes','-o',"`"UserKnownHostsFile=$known`"",
    '-o','GlobalKnownHostsFile=none','-o','UpdateHostKeys=no','-o','ConnectTimeout=15',
    '-o','ExitOnForwardFailure=yes','-o','ServerAliveInterval=20','-o','ServerAliveCountMax=3',
    $forward,"127.0.0.1:${listenPort}:127.0.0.1:43489","rdp-$role@$Gateway")
$endpoint = Start-Process -FilePath $binary -WorkingDirectory (Get-Location).Path -ArgumentList $role,$address -NoNewWindow -PassThru
try {
    do {
        $relay = Start-Process -FilePath $ssh -ArgumentList $options -NoNewWindow -PassThru
        while (!$relay.WaitForExit(500) -and !$endpoint.HasExited) {}
        if ($endpoint.HasExited) {
            if ($endpoint.ExitCode) { Write-Warning "Remote Access listener exited (code $($endpoint.ExitCode))." }
            exit $endpoint.ExitCode
        }
        if ($role -eq 'laptop') { throw "The VPS SSH relay exited (code $($relay.ExitCode)). Restart the launcher; check the SSH output above." }
        $relay.Dispose()
        $relay = $null
        Write-Warning 'VPS connection ended. Retrying in 15 seconds.'
        Start-Sleep -Seconds 15
    } while (!$endpoint.HasExited)
    exit $endpoint.ExitCode
} finally {
    if ($relay) {
        if (!$relay.HasExited) { $relay.Kill() }
        $relay.Dispose()
    }
    if (!$endpoint.HasExited) { $endpoint.Kill() }
    $endpoint.Dispose()
}
