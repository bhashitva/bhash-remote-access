# Bhash Remote Access

The Windows home agent and laptop connector handle one Bhash tunnel at a time. The laptop connector listens on loopback port 43389 for Windows Remote Desktop and remains available for subsequent connections. Bhash controls session admission and data transfer. BhashOpenSSL verifies a private CA, the home DNS identity and the exact peer certificate on each side using TLS 1.3. The home agent then opens TCP 3389 on its own loopback address. Windows still requires the desktop account's credentials.

## Download and upgrade

Download the Windows x64 ZIP and SHA-256 checksums from [GitHub Releases](https://github.com/bhashitva/bhash-remote-access/releases/latest). For an existing pair, stop both launchers and copy only `remote.exe` and `connect.ps1` from the extracted ZIP into each existing device folder. Keep all private credentials, certificate pins and role files unchanged; restart the home connector first. The same production executable supports both roles. The ZIP is an upgrade package, not a paired installation; build from source to create a new pair.

## Move the laptop package

The paired folders are under `%LOCALAPPDATA%\RemoteAccess` on the home PC. Transfer only the **laptop** folder to the equivalent location on the travel laptop over an encrypted channel. Keep the folders private. Each contains an unencrypted device key and a separate SSH identity. Keep keys out of cloud-synced directories and chat. After confirming the copy, remove the extra laptop package from home. The certificates expire after one year. To replace a lost laptop, stop the agent and create a fresh pair in a new directory.

Use PowerShell 7 on both computers. Keep the desktop awake, connected and running the home agent. Start the home side first. Use one transport at a time.

## Tailscale

Install Tailscale on both machines, sign in to the same tailnet and obtain each device's IPv4 address with `tailscale ip -4`. If needed, allow TCP 43489 on the desktop only on the Tailscale interface, scoped to the laptop's Tailscale IP and the home executable. Check existing Windows Remote Desktop firewall rules before exposing the machine to the tailnet. Use the [Tailscale guide](https://tailscale.com/docs/how-to/run-unattended) for unattended network connectivity.

Home

```powershell
cd "$env:LOCALAPPDATA/RemoteAccess/home"
./connect.ps1 -Mode Tailscale
```

Laptop

```powershell
cd "$env:LOCALAPPDATA/RemoteAccess/laptop"
./connect.ps1 -Mode Tailscale -HomeAddress HOME_TAILSCALE_IP
```

## Hostinger VPS

The relay uses the configured Hostinger VPS with OpenSSH. The two devices make outbound SSH connections. The home forward listens on VPS loopback port 43489. The laptop forwards its own loopback port 43490 to that listener. Only SSH needs a public port. The VPS sees encrypted BhashOpenSSL records.

The VPS already has the dedicated `rdp-home` and `rdp-laptop` SSH accounts, the corresponding public keys and [gateway.conf](gateway.conf). Each device has the verified VPS public host key in `known_hosts`. See the [OpenSSH configuration manual](https://man.openbsd.org/sshd_config).

Run from each device's own folder. The launcher reads the single pinned VPS address from `known_hosts` and defaults to SSH port 22.

```powershell
./connect.ps1 -Mode VPS
```

If the laptop asks for a VPS address, follow the [laptop debugging guide](DEBUGGING.md). An earlier copy of the launcher requires the address explicitly.

The home launcher retries disconnected SSH sessions. The laptop connector and its SSH relay remain active when a tunnel closes or fails, so you can reconnect without restarting the launcher. If the laptop SSH relay itself exits, restart the launcher. Stop the launcher using Ctrl+C. After a reboot, start the home launcher again if you use manual startup.

## Open the desktop

`Bhash tunnel #1 connected` confirms that the devices authenticated. Windows sign-in happens in Remote Desktop. Remote Desktop may close the first tunnel and open a second one during a single sign-in. Each connector numbers its own tunnels, starting at 1 when it launches.

On the laptop, use a second window to run `mstsc.exe /v:127.0.0.1:43389 /prompt`. To verify the listener without consuming a connection, run `Get-NetTCPConnection -LocalPort 43389 -State Listen`. Empty TCP probes are ignored before opening a remote desktop session. Verify the Windows RDP certificate against the home desktop before signing in. The Windows account may require its password instead of a Windows Hello PIN. Test from a separate network before traveling. Both modes work without a Fios port forward or a fixed public home IP.

## Build and verify

Use PowerShell 7, a JDK 17 or newer, LLVM with clang and lld, and Visual Studio C++ build tools with the Windows SDK. From the repository root, install the pinned dependencies and build.

```powershell
git clone https://github.com/bhashitva/bhash-openssl.git ../BhashOpenSSL
git -C ../BhashOpenSSL checkout --detach 18440f1b720f8670badc5b864d1c0a89685ae1cb
New-Item -ItemType Directory -Force build | Out-Null
$env:BHASH_COMPILER_JAR = "$PWD/build/bhash-compiler.jar"
Invoke-WebRequest https://github.com/bhashitva/bhash/releases/download/bhash-0.34.0/bhash-compiler-0.34.0.jar -OutFile $env:BHASH_COMPILER_JAR
./build.ps1
```

The build checks the Bhash 0.34.0 compiler SHA-256 and produces `build/remote.exe`. Run `pwsh -File pair.ps1` only for a new installation. This creates a new pair and refuses to overwrite existing files. For new VPS pairs, generate a separate SSH identity in each device directory and configure the matching public keys on the gateway.

Run `pwsh -File build.ps1 -ReuseProvider -Test` followed by `python test.py` to exercise a simulated desktop on port 43390. The test uses a temporary pair and verifies pin rejection, repeated connections using the same laptop process, empty TCP probes, bidirectional transfers (including concurrent large transfers) and clean shutdown. The Windows CI workflow runs the same fixture. The release executable always targets the real desktop on port 3389.
