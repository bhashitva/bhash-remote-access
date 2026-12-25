# Debugging a paired Windows laptop

The Git checkout contains source code. The paired device directory is a separate, private folder. Keep its credentials out of the repository and out of chat. Use PowerShell 7 from the checkout to run the current launcher with the installed laptop package.

```powershell
$device = "$env:LOCALAPPDATA/RemoteAccess/laptop"
Get-ChildItem -LiteralPath $device -Name
./connect.ps1 -Mode VPS -DeviceDirectory $device
```

The package needs `role`, `remote.exe`, `device.der`, `device.key`, `ca.der`, `peer.sha256`, `gateway_key`, and `known_hosts`. The role should be `laptop`. If files are missing, securely transfer the current laptop folder from the home PC. Running `pair.ps1` creates a new trust relationship and invalidates the existing pairing if you replace only one device.

## Where the connection stops

- **Address prompt** means the installed script may predate address detection. Use the checkout command above or supply `-Gateway` with the hostname or IP from the verified `known_hosts` entry. For a nonstandard SSH port, also supply `-Port`.
- **SSH error** means the laptop needs to reach the VPS over SSH and authenticate with the dedicated relay key. Check the exact message in the launcher. Keep strict host checking enabled.
- **Connect Remote Desktop** means the local listener is ready. Leave that window open and run `mstsc.exe /v:127.0.0.1:43389` in a second window. The laptop SSH forward should listen on loopback port 43490. The laptop's RDP listener uses 43389. Use `Get-NetTCPConnection -LocalPort 43389 -State Listen` to check it without opening a connection. A bare TCP probe is ignored by current builds; older builds may exit after it.
- **Session failed (1)** indicates socket setup or credential loading failed. **(2)** indicates the TLS handshake or peer identity check failed. **(3)** indicates the home agent could not connect to its local RDP service. **(4)** indicates a transfer or shutdown error, not a Windows password error. Current builds log the failed operation and Winsock error or TLS/BIO result; check the home agent log for the matching event. Both agents keep listening after per-session failures.

The packaged launchers successfully negotiated Windows RDP through the live VPS when both roles ran on the home PC. The checkout launcher also passed the same test using `-DeviceDirectory`. Both tests stopped before Windows sign-in. Earlier home logs contained repeated status 4 errors. If they recur, compare the laptop output with `agent.log` and `agent-error.log` in the home folder and note whether the failure happened before or after the Windows prompt.

For Windows sign-in, use the destination account's password (not its Windows Hello PIN) and correct account name. The authenticated desktop session message confirms the application-level TLS connection, not Windows sign-in. The remaining live test is a connection from the physical laptop. The home agent must be running and the desktop awake. The home launcher can be restarted after reboot with `./connect.ps1 -Mode VPS` from the installed home folder.

To debug native code, see [build instructions](README.md#build-and-verify). Build and test separately from the paired folder. The test executable uses a simulated desktop, with repeated connections on one laptop process, probes, bad pins, and simultaneous transfers. The real VPS and Windows sign-in are not exercised by that fixture. Only the production `build/remote.exe` should be installed for actual RDP access.
