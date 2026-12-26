# Connect a Windows laptop to your workstation

[हिंदी में पढ़ें](INSTALL.hi.md) · [Troubleshooting](DEBUGGING.md) · [Existing installation](UPGRADE.md)

This guide uses the free [Tailscale Personal plan](https://tailscale.com/pricing) for two computers you own. It works behind a home router, including one with a changing public IP. You need an internet connection and an existing Windows installation that can host Remote Desktop. For an organization, check the network administrator's policy and the provider's terms.

| Machine | What you need |
| --- | --- |
| Workstation (`home`) | Windows 10 or 11 x64 with Remote Desktop hosting, an account allowed to sign in remotely, and administrator access for setup |
| Laptop (`laptop`) | Windows 10 or 11 x64, PowerShell 7, Tailscale and the built-in Remote Desktop client |

Check **Settings → System → About → Windows specifications** on the workstation. Windows Pro, Enterprise and Education support incoming RDP. Windows Home can be the client only. With an eligible host, the steps below require no extra software purchase or VPS. [Microsoft's edition requirements](https://learn.microsoft.com/en-us/windows-server/remote/remote-desktop-services/clients/remote-desktop-allow-access)

## 1. Prepare Windows

On the workstation, open **Settings → System → Remote Desktop**, turn on Remote Desktop and keep Network Level Authentication enabled. Under **Remote Desktop users**, authorize the account you intend to use. Check that you know its password. A Windows Hello PIN is specific to the device.

Keep the workstation awake while plugged in. Keep RDP firewall access limited to your intended networks. The agent uses loopback port 3389, so it needs no public RDP rule. Leave router port forwarding off.

To recognize the workstation at the first connection, record its RDP certificate thumbprint locally. In an elevated PowerShell window on the workstation, run the following for the default Windows certificate.

```powershell
Get-ChildItem 'Cert:\LocalMachine\Remote Desktop' | Select-Object Subject, Thumbprint, NotAfter
```

If the workstation uses a managed certificate, check the certificate assigned to the RDP listener with your administrator.

## 2. Build on the workstation

Install [PowerShell 7](https://learn.microsoft.com/en-us/powershell/scripting/install/installing-powershell-on-windows) on both machines. Install these tools only on the build machine.

- [Git for Windows](https://git-scm.com/install/windows) and an x64 [JDK](https://adoptium.net/temurin/releases/) such as Temurin 25. The build uses Java to run the Bhash compiler and native emitter.
- [LLVM for Windows x64](https://github.com/llvm/llvm-project/releases) with `clang.exe` and `lld-link.exe` under `C:\Program Files\LLVM\bin`. For another location pass `-Llvm 'D:\LLVM\bin'` to the build script.
- The standalone [Windows SDK](https://learn.microsoft.com/en-us/windows/apps/windows-sdk/downloads) with x64 desktop libraries. The build looks for `kernel32.lib` under the installed Windows Kits directory.
- [Python 3](https://www.python.org/downloads/windows/) for the optional loopback test.

Open a new PowerShell 7 window in a writable folder. Run the commands from the same window so the repository stays the current directory.

```powershell
git --version
java -version
git clone https://github.com/bhashitva/bhash-remote-access.git
Set-Location bhash-remote-access
./build/build.ps1
Get-Item ./build/out/remote.exe
```

The first build downloads Bhash 0.34.0, checks the compiler JAR against its SHA-256 digest and checks out the pinned BhashOpenSSL revision under `build/out/`. The script uses that directory on later builds. If PowerShell blocks a script, inspect the source and follow your computer's script policy.

To run the optional test, build both entry points and run the Python harness. It creates temporary keys, uses a simulated desktop and checks that both listeners survive failures.

```powershell
./build/build.ps1 -Test
python -u tests/test.py
```

Look for `Both session listeners remain available after every attempt.` Only `remote.exe` is for installation. The test binary uses separate loopback ports.

## 3. Pair the devices once

From the checkout on the workstation, run the pairing script as the user who will run the home agent.

```powershell
./scripts/pair.ps1
Get-ChildItem "$env:LOCALAPPDATA\RemoteAccess" -Name
```

The new directory contains `home` and `laptop`. Each has a different private key and a fingerprint of the other device's certificate. The script refuses to overwrite an existing pair. Use the [upgrade guide](UPGRADE.md) for an existing installation.

Transfer **only the laptop folder** to `%LOCALAPPDATA%\RemoteAccess\laptop` on the laptop. Use an encrypted removable drive or another private transfer you control. Keep the folders outside the repository and cloud sync. Limit access to the intended user because `device.key` is stored unencrypted. After verifying the transfer, remove the extra laptop copy from the workstation and the transfer medium.

Check the file names on the laptop without displaying their contents.

```powershell
Get-ChildItem "$env:LOCALAPPDATA\RemoteAccess\laptop" -Name
```

On the workstation, substitute `home` for `laptop`. Expect `role`, `remote.exe`, `connect.ps1`, `ca.der`, `device.der`, `device.key` and `peer.sha256`. Record the expiry date printed by the pairing script. Renew both sides together before the one-year expiry. If the laptop is lost, stop the home agent, revoke the laptop's network access and replace both device folders with a fresh pair.

## 4. Join the private network

Install [Tailscale for Windows](https://tailscale.com/download/windows) on both computers. Sign in to the same private network (tailnet) and confirm that both machines are online. Run the following on each device and record the two different IPv4 addresses.

```powershell
& "$env:ProgramFiles\Tailscale\tailscale.exe" ip -4
```

The home address will be in `100.64.0.0/10`. Use that address for the laptop command. If your tailnet uses custom access rules, allow the laptop to reach the workstation on TCP 43489.

If the workstation firewall blocks the connector, use an elevated PowerShell 7 window on the workstation. Replace the example addresses with the actual Tailscale addresses. This rule permits only the laptop, the home Tailscale address and the installed connector.

```powershell
$homeIp = '100.90.10.20'
$laptopIp = '100.90.10.21'
$agent = "$env:LOCALAPPDATA\RemoteAccess\home\remote.exe"
New-NetFirewallRule -DisplayName 'Bhash Remote Access from my laptop' -Direction Inbound `
    -Action Allow -Program $agent -Protocol TCP -LocalPort 43489 `
    -LocalAddress $homeIp -RemoteAddress $laptopIp
```

Use the actual installation path if the elevated prompt belongs to another administrator. For other firewall products, apply the same scope through the product's settings. Keep security protections enabled.

## 5. Connect and sign in

On the **workstation**, start the agent and leave the window open. You should see `Waiting for laptop.`

```powershell
Set-Location "$env:LOCALAPPDATA\RemoteAccess\home"
./connect.ps1 -Mode Tailscale
```

On the **laptop**, start the connector with the workstation's Tailscale address. Replace the example IP.

```powershell
Set-Location "$env:LOCALAPPDATA\RemoteAccess\laptop"
./connect.ps1 -Mode Tailscale -HomeAddress 100.90.10.20
```

When the laptop shows `Connect Remote Desktop to 127.0.0.1:43389.`, open a second laptop window.

```powershell
mstsc.exe /v:127.0.0.1:43389 /prompt
```

Compare the certificate thumbprint shown by Remote Desktop with the one recorded on the workstation. Stop if it differs. Sign in with the workstation account. For a Microsoft account, try `MicrosoftAccount\you@example.com` and the account password. For a local account, use `WORKSTATION\username`.

`Bhash tunnel #1 connected` confirms a tunnel. The Windows desktop confirms sign-in. Remote Desktop can close one tunnel and open another during the same sign-in. Leave the connector open and use Ctrl+C to stop manual launchers when finished.

## 6. Access after a restart

For access before anyone signs in, enable [Run unattended](https://tailscale.com/docs/how-to/run-unattended) under Tailscale **Preferences** on the workstation. Then configure the home agent separately.

1. In Task Scheduler choose **Create Task**. Use the account that owns the home folder. Select **Run whether user is logged on or not** and keep the default privilege level.
2. Add an **At startup** trigger with a short delay for network startup. Choose **Start a program**. For the program, use the absolute path returned by `(Get-Command pwsh).Source`.
3. Set arguments to `-NoProfile -File "C:\Users\YOURNAME\AppData\Local\RemoteAccess\home\connect.ps1" -Mode Tailscale`. Replace the path with the actual one from `(Resolve-Path "$env:LOCALAPPDATA\RemoteAccess\home\connect.ps1").Path`. Set **Start in** to the same home folder without the filename.
4. In **Settings**, allow restart on failure and clear the time limit for stopping a long-running task. Save the task and enter the Windows account credentials in the Windows prompt if requested.
5. Stop the manual home agent before testing the task. Restart the workstation and leave it at the sign-in screen. From the laptop on another network, repeat only the laptop commands in step 5. Confirm that the desktop opens and that you can reconnect after disconnecting.

If you have an existing private SSH server, the [optional gateway guide](GATEWAY.md) describes the alternative transport. Use one mode at a time.
