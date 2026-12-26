# Install Bhash Remote Access over a VPS

[हिंदी में पढ़ें](INSTALL.hi.md) · [VPS setup](GATEWAY.md) · [Troubleshooting](DEBUGGING.md) · [Upgrade an existing pair](UPGRADE.md)

Use this guide for a new pair. You need a Windows workstation you control, a Windows laptop and a Linux VPS with administrator access. The workstation is called `home` and the RDP client is called `laptop`. Use the same pair throughout.

## 1. Prepare Windows

| Machine | Requirements |
| --- | --- |
| Workstation | Windows 10 or 11 x64 Pro, Enterprise or Education, administrator access for setup and a Windows account allowed to use RDP |
| Laptop | Windows 10 or 11 x64, including Home, with Remote Desktop Connection (`mstsc.exe`) |
| Both | [PowerShell 7](https://learn.microsoft.com/en-us/powershell/scripting/install/installing-powershell-on-windows), Windows OpenSSH Client and outbound access to the VPS SSH port |

On both computers, check for `ssh.exe` and `ssh-keygen.exe`. If either is missing, install **OpenSSH Client** in Windows Optional Features or run the following in an administrator PowerShell window. [Microsoft OpenSSH instructions](https://learn.microsoft.com/en-us/windows-server/administration/openssh/openssh_install_firstuse)

```powershell
Add-WindowsCapability -Online -Name OpenSSH.Client~~~~0.0.1.0
```

On the workstation, open **Settings → System → Remote Desktop**, enable Remote Desktop and keep Network Level Authentication enabled. Add the intended account under **Remote Desktop users**. Windows Home can be the client only. [Microsoft's host requirements](https://learn.microsoft.com/en-us/windows-server/remote/remote-desktop-services/clients/remote-desktop-allow-access)

Keep the workstation awake when plugged in. The home agent connects to `127.0.0.1:3389`. Keep the router's inbound ports closed. You can check the local RDP listener and record the default Windows RDP certificate thumbprint in an elevated PowerShell window.

```powershell
Test-NetConnection 127.0.0.1 -Port 3389 -InformationLevel Quiet
Get-ChildItem 'Cert:\LocalMachine\Remote Desktop' | Select-Object Subject, Thumbprint, NotAfter
```

Expect `True` from the first command. For a managed RDP certificate, obtain the assigned thumbprint from the administrator.

## 2. Build the connector

Install these tools on the workstation only.

- [Git for Windows](https://git-scm.com/install/windows) and an x64 [JDK](https://adoptium.net/temurin/releases/) such as Temurin 25.
- [LLVM for Windows x64](https://github.com/llvm/llvm-project/releases) with `clang.exe` and `lld-link.exe` under `C:\Program Files\LLVM\bin`. For a different location pass `-Llvm 'D:\LLVM\bin'` to the build script.
- The standalone [Windows SDK](https://learn.microsoft.com/en-us/windows/apps/windows-sdk/downloads) with x64 desktop libraries.
- [Python 3](https://www.python.org/downloads/windows/) for the optional regression test.

Open a new PowerShell 7 window in a writable directory. Run these commands as the Windows user who will own the home installation.

```powershell
git --version
java -version
git clone https://github.com/bhashitva/bhash-remote-access.git
Set-Location bhash-remote-access
./build/build.ps1
Get-Item ./build/out/remote.exe
```

The script verifies the Bhash 0.34.0 compiler checksum, checks out the pinned BhashOpenSSL revision and builds the production executable. If your organization controls script execution, follow its approved signing process.

Optional local test for certificate rejection, reconnection and bidirectional transfers with a simulated desktop.

```powershell
./build/build.ps1 -Test
python -u tests/test.py
```

Use `build/out/remote.exe` for deployment. The regression fixture uses temporary certificates and separate ports.

## 3. Create the device pair and SSH keys

From the repository root on the workstation, run this once. The script creates both roles and refuses to overwrite an existing pair.

```powershell
./scripts/pair.ps1
Get-ChildItem "$env:LOCALAPPDATA\RemoteAccess" -Name
```

The `home` and `laptop` folders contain different private keys, a shared CA certificate and a fingerprint of the other device's certificate. Record the expiration date. Transfer **only the laptop folder** to `%LOCALAPPDATA%\RemoteAccess\laptop` on the laptop using an encrypted drive or a private transfer. Verify the copy before removing the extra laptop folder from the workstation and transfer medium. Keep both folders private and outside Git and cloud sync.

Generate a separate SSH key on each machine. Use the first block on the **workstation** and the second on the **laptop**. Stop if `gateway_key` already exists. The SSH client uses batch mode, so a passphrase-protected key requires an unlocked SSH agent. If using an unattended key, restrict access to the device directory and apply the forwarding restrictions in the gateway guide.

```powershell
Set-Location "$env:LOCALAPPDATA\RemoteAccess\home"
ssh-keygen.exe -t ed25519 -f .\gateway_key -C rdp-home
ssh-keygen.exe -lf .\gateway_key.pub
```

```powershell
Set-Location "$env:LOCALAPPDATA\RemoteAccess\laptop"
ssh-keygen.exe -t ed25519 -f .\gateway_key -C rdp-laptop
ssh-keygen.exe -lf .\gateway_key.pub
```

Only `gateway_key.pub` goes to the VPS. The private files `device.key` and `gateway_key` stay on their respective computers.

## 4. Configure the VPS

Follow the [step-by-step gateway guide](GATEWAY.md) to create the Ubuntu SSH accounts, install the public keys, limit forwarding, and pin the VPS host key on both Windows computers. Then return here.

Each device directory should contain `role`, `remote.exe`, `connect.ps1`, `device.der`, `device.key`, `ca.der`, `peer.sha256`, `gateway_key` and `known_hosts`. The public `gateway_key.pub` may also be present. Use `Get-ChildItem -Name` to check file names.

## 5. Start the workstation and laptop

On the **workstation**, start the launcher and leave its window open. Expect `Waiting for laptop.`

```powershell
Set-Location "$env:LOCALAPPDATA\RemoteAccess\home"
.\connect.ps1
```

On the **VPS**, verify that the home SSH session opened the reverse forward. Expect `127.0.0.1:43489`.

```bash
sudo ss -ltnp 'sport = :43489'
```

On the **laptop**, start the connector in PowerShell 7. Leave the window open.

```powershell
Set-Location "$env:LOCALAPPDATA\RemoteAccess\laptop"
.\connect.ps1
```

Both launchers read the single verified VPS entry in `known_hosts`. For an explicit address and port, use `.\connect.ps1 -Gateway gateway.example.org -Port 2222` with the actual values from that entry. Existing commands with `-Mode VPS` still work.

The workstation retries a disconnected SSH relay. If the laptop SSH process exits, restart its launcher. Use Ctrl+C to stop either manual launcher.

## 6. Open Remote Desktop

On the laptop, wait for `Connect Remote Desktop to 127.0.0.1:43389.` In a second PowerShell window, check the two local listeners and open RDP.

```powershell
Get-NetTCPConnection -State Listen -LocalPort 43389,43490 | Select-Object LocalAddress,LocalPort
mstsc.exe /v:127.0.0.1:43389 /prompt
```

Port 43389 belongs to the laptop connector. Port 43490 belongs to its SSH forward. Check the RDP certificate against the workstation thumbprint from step 1 before accepting it. Sign in with the workstation account, such as `WORKSTATION\username` or `MicrosoftAccount\you@example.com`, and its password. The Windows Hello PIN is device-specific.

`Bhash tunnel #1 connected` confirms the encrypted tunnel. The desktop appearing confirms Windows sign-in. A single sign-in can open a second tunnel. Test from a different network before traveling.

## 7. Start the home launcher after reboot

For pre-sign-in access, first confirm that the home SSH key works in batch mode without an interactive prompt. A key that needs an agent unlocked after sign-in cannot start unattended. Keep the workstation on a network that connects before login.

1. Stop the manual home launcher. In **Task Scheduler → Create Task**, use the Windows account that owns the home directory. Select **Run whether user is logged on or not**. Use the account's normal privileges and allow network access.
2. Add an **At startup** trigger with a short delay. In **Actions → Start a program**, use the absolute path from `(Get-Command pwsh).Source`.
3. For arguments use `-NoProfile -File "C:\Users\YOURNAME\AppData\Local\RemoteAccess\home\connect.ps1"`. Substitute the actual path from `(Resolve-Path "$env:LOCALAPPDATA\RemoteAccess\home\connect.ps1").Path`. Set **Start in** to the home directory.
4. Enable restart on failure, remove the execution time limit and select **Do not start a new instance**. Save the task and enter the account credentials in the Windows prompt if required.
5. Run the task once, verify the VPS listener, then restart the workstation and leave it at the sign-in screen. Repeat only the laptop steps in sections 5 and 6.

Use the [troubleshooting guide](DEBUGGING.md) for failures. For renewal or a lost device, see [upgrades and key replacement](UPGRADE.md).
