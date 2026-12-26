# Upgrade an existing VPS pair

[हिंदी](UPGRADE.hi.md) · [New installation](INSTALL.md) · [VPS setup](GATEWAY.md) · [Troubleshooting](DEBUGGING.md)

Use the same paired folders and gateway settings for a software update. The Windows x64 release ZIP contains the production connector, launcher, diagnostics and guides. Each device keeps its own credentials.

## Update both devices

1. Download the ZIP and `SHA256SUMS.txt` from the same GitHub release. In the download directory run `Get-FileHash -Algorithm SHA256 -LiteralPath 'your-download.zip'` with the actual ZIP name. Compare the result with the ZIP entry before extracting.
2. Close the RDP session. Stop both launchers with Ctrl+C. For a scheduled installation, stop the home task first and record its working directory. Back up the current `remote.exe` and `connect.ps1` on each computer.
3. Copy the new `remote.exe` and `connect.ps1` into each existing role directory. The defaults are `%LOCALAPPDATA%\RemoteAccess\home` and `%LOCALAPPDATA%\RemoteAccess\laptop`. A source build supplies `build/out/remote.exe` and `scripts/connect.ps1`. If a task runs `remote.exe` directly, replace that executable in the task's directory.
4. Keep `role`, `ca.der`, `device.der`, `device.key`, `peer.sha256`, `gateway_key` and `known_hosts`. Existing `-Mode VPS` commands and the startup command `remote.exe home 127.0.0.1` remain supported.
5. Start the home task or `.\connect.ps1` in the home directory. Verify the reverse listener on the VPS. Run `.\connect.ps1` on the laptop, then `mstsc.exe /v:127.0.0.1:43389 /prompt`. Verify the workstation certificate before signing in.

To roll back, stop both launchers and restore the backed-up files in their original directories. Restart the workstation side first.

## Renew or replace credentials

For expiring certificates, create a fresh pair in a new directory with `.\scripts\pair.ps1 -Destination "$env:LOCALAPPDATA\RemoteAccess-New"`. Transfer only the new laptop folder privately. Update both endpoints together and verify the connection before retiring the old pair. Keep the verified gateway settings and SSH keys for the same trusted devices.

If a laptop is lost, stop the home agent and remove the lost device's public key from `rdp-laptop` on the VPS. Create a new pair and a new laptop SSH key. Follow the gateway guide to install the new public key. Start the home agent with the new pair only after the lost device is revoked.
