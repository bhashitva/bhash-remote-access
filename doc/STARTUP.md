# Start the home agent and VPS tunnel at boot

[हिंदी](STARTUP.hi.md) · [Installation](INSTALL.md) · [VPS setup](GATEWAY.md) · [Troubleshooting](DEBUGGING.md)

Windows can start both parts of Bhash Remote Access before anyone signs in. **Bhash Remote Access - Home** listens on the workstation's loopback port 43489. **Bhash Remote Access - VPS** runs OpenSSH and keeps a reverse forward from the VPS's loopback port 43489 to that listener. Both tasks run as Windows Local Service. The laptop still uses its normal launcher.

## 1. Check the working pair

Complete the [manual connection test](INSTALL.md#6-open-remote-desktop) first. The workstation needs a network connection before sign-in and must stay awake. The home SSH key must work in batch mode under Local Service without an interactive passphrase or a desktop user's SSH agent. Keep the private key protected and use the [restricted gateway account](GATEWAY.md#4-restrict-forwarding).

Close the RDP session and stop the manual launchers with Ctrl+C. Run steps 2–4 in **one elevated PowerShell 7 window on the workstation**. Use the account that owns the paired `home` folder. If you elevate as a different administrator, replace `$source` below with the original user's full home folder path.

If these tasks already exist, skip to step 5. For a previous single-launcher setup, stop and disable that task before creating the two tasks. Running both setups would cause a port conflict.

## 2. Read the verified gateway

The commands use the single pinned entry in `known_hosts`. A bare hostname or IPv4 address uses port 22. A custom port uses `[gateway.example.org]:2222`. Check the printed address and port against your VPS console.

```powershell
$ErrorActionPreference = 'Stop'
$source = Join-Path $env:LOCALAPPDATA 'RemoteAccess\home'
$root = 'C:\ProgramData\BhashRemoteAccess'
$logs = Join-Path $root 'logs'
$homeTask = 'Bhash Remote Access - Home'
$vpsTask = 'Bhash Remote Access - VPS'
$files = 'remote.exe','ca.der','device.der','device.key','peer.sha256','gateway_key','known_hosts'
if (Test-Path -LiteralPath $root) { throw 'Existing installation. Check the tasks before proceeding.' }
foreach ($name in $homeTask,$vpsTask) {
    if (Get-ScheduledTask -TaskName $name -ErrorAction SilentlyContinue) { throw "Task already exists: $name" }
}
foreach ($file in $files) {
    if (!(Test-Path -LiteralPath "$source\$file" -PathType Leaf)) { throw "Missing: $file" }
}
$entry = @(Get-Content "$source\known_hosts" | Where-Object { $_ -match '^\s*[^#\s]' })
if ($entry.Count -ne 1) { throw 'Expected one verified VPS entry.' }
$gateway = ($entry[0].Trim() -split '\s+')[0]
$port = 22
if ($gateway -match '^\[([^\]]+)\]:(\d+)$') {
    $gateway = $Matches[1]
    $port = [int]$Matches[2]
}
if ($gateway -notmatch '^[a-zA-Z0-9][a-zA-Z0-9.-]*$' -or $port -lt 1 -or $port -gt 65535) {
    throw 'Check the VPS hostname and SSH port in known_hosts.'
}
"$gateway port $port"
```

## 3. Protect the service files

Use the fixed path below. The command for the home agent relies on this path having no spaces. The permissions give SYSTEM and Administrators full control, Local Service read and execute access, and Local Service permission to write in `logs`. Copy only the home files after securing the directory. [Windows file permissions](https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/icacls)

```powershell
New-Item -ItemType Directory -Path $root | Out-Null
icacls.exe $root /inheritance:r /grant:r '*S-1-5-18:(OI)(CI)F' '*S-1-5-32-544:(OI)(CI)F' '*S-1-5-19:(OI)(CI)RX'
if ($LASTEXITCODE -ne 0) { throw 'Could not secure the agent folder.' }
New-Item -ItemType Directory -Path $logs | Out-Null
icacls.exe $logs /grant:r '*S-1-5-19:(OI)(CI)M'
if ($LASTEXITCODE -ne 0) { throw 'Could not set log permissions.' }
foreach ($file in $files) {
    Copy-Item -LiteralPath "$source\$file" -Destination "$root\$file"
}
icacls.exe "$root\gateway_key"
icacls.exe "$root\device.key"
icacls.exe $logs
```

Check that only those three identities have access to the keys and that Local Service has no write access to them. Keep the original pair private. Future updates to the running agent go in `C:\ProgramData\BhashRemoteAccess`.

## 4. Register both startup tasks

The boot trigger runs without a desktop session. Each task retries after one minute on failure, up to 999 times. The tasks have no execution time limit and ignore duplicate starts. The agent appends its output and errors to `logs\agent.log`. SSH writes diagnostics to `logs\ssh.log`. [Task Scheduler service accounts](https://learn.microsoft.com/en-us/powershell/module/scheduledtasks/new-scheduledtaskprincipal) · [OpenSSH options](https://man.openbsd.org/ssh)

```powershell
$principal = New-ScheduledTaskPrincipal -UserId 'LOCALSERVICE' -LogonType ServiceAccount
$trigger = New-ScheduledTaskTrigger -AtStartup
$settings = New-ScheduledTaskSettingsSet -StartWhenAvailable -MultipleInstances IgnoreNew `
    -ExecutionTimeLimit ([TimeSpan]::Zero) -RestartCount 999 -RestartInterval (New-TimeSpan -Minutes 1)
$homeAction = New-ScheduledTaskAction -Execute "$env:WINDIR\System32\cmd.exe" `
    -Argument "/d /c $root\remote.exe home 127.0.0.1 >> $logs\agent.log 2>&1" -WorkingDirectory $root
$sshArgs = @(
    '-F none -N -T', "-p $port", "-i $root\gateway_key", "-E $logs\ssh.log"
    '-o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=yes'
    "-o UserKnownHostsFile=$root\known_hosts -o GlobalKnownHostsFile=none"
    '-o UpdateHostKeys=no -o ConnectTimeout=15 -o ExitOnForwardFailure=yes'
    '-o ServerAliveInterval=20 -o ServerAliveCountMax=3'
    '-R 127.0.0.1:43489:127.0.0.1:43489', "rdp-home@$gateway"
) -join ' '
$vpsAction = New-ScheduledTaskAction -Execute "$env:WINDIR\System32\OpenSSH\ssh.exe" `
    -Argument $sshArgs -WorkingDirectory $root
$common = @{ Principal = $principal; Trigger = $trigger; Settings = $settings }
Register-ScheduledTask -TaskName $homeTask -Action $homeAction @common
Register-ScheduledTask -TaskName $vpsTask -Action $vpsAction @common
```

Both commands should return a registered task. If registration stops partway through, inspect Task Scheduler before retrying. The SSH command uses `-N -T` for forwarding without a shell, `-R` for the reverse forward and strict host key checking. The VPS needs only its SSH port open publicly.

## 5. Test the tasks

For a new setup, start the tasks once from the same elevated window. For an existing setup, inspect the running tasks in **Task Scheduler → Task Scheduler Library**. Both should show **Running** and have an **At startup** trigger.

```powershell
Start-ScheduledTask -TaskName $homeTask
Start-ScheduledTask -TaskName $vpsTask
Start-Sleep -Seconds 5
Get-ScheduledTask -TaskName $homeTask,$vpsTask | Select-Object TaskName,State
Get-NetTCPConnection -LocalAddress 127.0.0.1 -LocalPort 43489 -State Listen
Get-Content "$logs\agent.log" -Tail 10
if (Test-Path "$logs\ssh.log") { Get-Content "$logs\ssh.log" -Tail 10 }
```

Expect a listener on `127.0.0.1:43489` and `Waiting for laptop.` in the agent log. The SSH log can be empty when there are no errors. On the **VPS**, check the other end of the forward.

```bash
sudo ss -ltnp 'sport = :43489'
```

Expect `127.0.0.1:43489` on the VPS as well. If it is absent, check `ssh.log`, the configured port, the pinned host key and the `rdp-home` public key. Check the [troubleshooting guide](DEBUGGING.md) for other failures.

## 6. Verify after reboot

Restart the workstation and leave it at the Windows sign-in screen. Allow time for the network and any SSH retry. From the **laptop**, start the launcher in PowerShell 7.

```powershell
Set-Location "$env:LOCALAPPDATA\RemoteAccess\laptop"
.\connect.ps1
```

When the listener is ready, open a second laptop window and start Remote Desktop.

```powershell
mstsc.exe /v:127.0.0.1:43389 /prompt
```

Compare the workstation's RDP certificate thumbprint and sign in with its Windows account. A connected Bhash tunnel confirms device authentication. Seeing the desktop confirms the Windows sign-in.

After connecting, check both task start times and the latest agent messages in an elevated window on the workstation.

```powershell
Get-ScheduledTaskInfo -TaskName 'Bhash Remote Access - Home','Bhash Remote Access - VPS' |
    Select-Object TaskName,LastRunTime,LastTaskResult
Get-Content 'C:\ProgramData\BhashRemoteAccess\logs\agent.log' -Tail 10
```

The tasks should have started after the reboot and before the laptop connection. If the laptop cannot connect, check the VPS listener and both logs before restarting any task.
