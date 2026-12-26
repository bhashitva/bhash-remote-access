# Debugging a paired Windows laptop

Keep the paired device directory private. From the Git checkout use `./scripts/connect.ps1` and `./scripts/diagnose-laptop.ps1`. From the extracted release ZIP use `./connect.ps1` and `./diagnose-laptop.ps1`. For example, in PowerShell 7 from the checkout, run these commands for a VPS connection.

```powershell
$device = "$env:LOCALAPPDATA/RemoteAccess/laptop"
Get-ChildItem -LiteralPath $device -Name
./scripts/connect.ps1 -Mode VPS -DeviceDirectory $device
```

Both modes need `role`, `remote.exe`, `device.der`, `device.key`, `ca.der` and `peer.sha256`. VPS mode also needs `gateway_key` and `known_hosts`. The role should be `laptop`. If files are missing, securely transfer the current laptop folder from the home PC. Running `scripts/pair.ps1` creates a new trust relationship and invalidates the existing pairing if you replace only one device.

## Where the connection stops

- **Address prompt** means the installed script may predate address detection. Use the checkout command above or supply `-Gateway` with the hostname or IP from the verified `known_hosts` entry. For a nonstandard SSH port, also supply `-Port`.
- **SSH error** means the laptop needs to reach the VPS over SSH and authenticate with the dedicated relay key. Check the exact message in the launcher. Keep strict host checking enabled.
- **Connect Remote Desktop** means the local listener is ready. Leave that window open and run `mstsc.exe /v:127.0.0.1:43389` in a second window. The laptop SSH forward should listen on loopback port 43490. The laptop's RDP listener uses 43389. Use `Get-NetTCPConnection -LocalPort 43389 -State Listen` to check it without opening a connection. A bare TCP probe is ignored by current builds; older builds may exit after it.
- **Bhash tunnel #1 connected** means the devices authenticated over TLS. The number counts tunnel attempts in that connector process. Windows handles sign-in separately. A single Remote Desktop sign-in can open two consecutive tunnels, so a close followed by a new connection can be normal.
- **Bhash tunnel #1 closed** means the encrypted connection ended cleanly. An RDP client can close its local socket and immediately open another one. The connector keeps listening. Check the Remote Desktop window or Windows session events to confirm a desktop sign-in.
- **Bhash tunnel #1 failed (1)** indicates socket setup or credential loading failed. **(2)** indicates the TLS handshake or peer identity check failed. **(3)** indicates the home agent could not connect to its local RDP service. **(4)** indicates a transfer or shutdown error. Check the failed operation and Winsock or TLS/BIO result. Both agents keep listening after a tunnel failure.

For repeated status 4 errors, compare the laptop output with the home agent's console or redirected logs. Check whether the failure happened before or after the Windows prompt. A normal viewer disconnect can produce a clean close followed by a new tunnel number.

The Bhash connector records failure times as `unix_ms` (milliseconds since the Unix epoch). To compare a failure with Windows events, convert the value to local time with `[DateTimeOffset]::FromUnixTimeMilliseconds($unix_ms).LocalDateTime`.

For Windows sign-in, use the destination account name and password. The home agent must be running and the desktop awake. If you use the manual launcher, restart it after reboot with `./connect.ps1 -Mode VPS` from the installed home folder.

For laptop-side diagnostics, run `./scripts/diagnose-laptop.ps1` from the checkout. It reports recent RDP client event IDs, numeric error codes, listener ports and the connector hash. Use `-Start` and `-End` to narrow the time range.

For the source build and loopback tests, see the [installation guide](https://github.com/bhashitva/bhash-remote-access/blob/main/doc/INSTALL.md). The test uses a simulated desktop. Use the production `build/out/remote.exe` for actual RDP access.
