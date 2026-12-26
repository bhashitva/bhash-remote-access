# Troubleshoot a VPS connection

[हिंदी](DEBUGGING.hi.md) · [Installation](INSTALL.md) · [VPS setup](GATEWAY.md) · [Upgrade](UPGRADE.md)

Check the three machines in order. Keep the private keys and the contents of the paired folders out of screenshots and support messages.

## 1. Check the home agent

In the workstation's `home` folder, confirm the `role` file says `home`. Check the local RDP listener and the agent. For a scheduled task, inspect its last result and any configured log. A manually started launcher reports to its console.

```powershell
Get-Content .\role
Get-NetTCPConnection -State Listen -LocalPort 3389,43489 | Select-Object LocalAddress,LocalPort
```

The agent listens on `127.0.0.1:43489`. If it is missing, start `.\connect.ps1` in the home folder or run the existing startup task. If port 3389 is missing, check Windows Remote Desktop in Settings. Keep the workstation awake.

## 2. Check the gateway

On the VPS, confirm the reverse listener and inspect recent SSH service events.

```bash
sudo ss -ltnp 'sport = :43489'
sudo journalctl -u ssh -n 30 --no-pager
```

The VPS must show `127.0.0.1:43489` while the home launcher runs. If absent, check the `rdp-home` public key, the server's `PermitListen` rule and whether another instance already owns the port. For a rejected laptop forward, check the `rdp-laptop` public key and `PermitOpen` rule.

## 3. Check the laptop

Run these commands in the laptop's paired directory. Replace the example with the verified VPS hostname and SSH port.

```powershell
Get-Content .\role
Test-NetConnection gateway.example.org -Port 22
ssh-keygen.exe -lf .\known_hosts
Get-NetTCPConnection -State Listen -LocalPort 43389,43490 | Select-Object LocalAddress,LocalPort
```

The role should be `laptop`. Port 43389 is the viewer listener and 43490 is the SSH forward. A successful TCP probe to the VPS confirms only SSH reachability. Compare the host fingerprint to the one from the trusted VPS console before retrying.

- **Gateway prompt** — check that `known_hosts` contains exactly one verified host. For a custom port use `[gateway.example.org]:2222`. You can also specify `.\connect.ps1 -Gateway gateway.example.org -Port 2222`.
- **Permission denied (publickey)** — verify that the key matches the role's `authorized_keys` and that the SSH agent has unlocked a passphrase-protected key.
- **Host key verification failed** — verify the VPS identity with the provider console. Keep strict checking enabled.
- **Address already in use** — close the duplicate launcher or stop the existing task before starting a manual copy.
- **Missing files** — check `role`, `remote.exe`, `connect.ps1`, `device.der`, `device.key`, `ca.der`, `peer.sha256`, `gateway_key` and `known_hosts`. Restore the matching backup. Running `pair.ps1` creates a new trust relationship for both devices.

## 4. Interpret the tunnel and sign-in events

| Message | Meaning and next check |
| --- | --- |
| `Bhash tunnel #1 connected` | The tunnel is established. Open `mstsc.exe /v:127.0.0.1:43389 /prompt` on the laptop. |
| `Bhash tunnel #1 closed` | Clean closure. A single RDP sign-in can open a second tunnel. |
| `failed (1)` | Check the local listener, SSH relay and credential files. |
| `failed (2)` | Check the device certificates, expiry, clocks and peer fingerprints. |
| `failed (3)` | Check the workstation's RDP service on loopback port 3389. |
| `failed (4)` | Compare socket or TLS errors in both consoles. Check whether the SSH connection dropped during transfer or shutdown. |

The connector records failure times as `unix_ms`. To compare a failure with Windows events, substitute the recorded number below.

```powershell
$unix_ms = 1798246255746
[DateTimeOffset]::FromUnixTimeMilliseconds($unix_ms).LocalDateTime
```

For laptop diagnostics, run `.\scripts\diagnose-laptop.ps1` from the source checkout or `.\diagnose-laptop.ps1` from the release ZIP. It reports the connector hash, listener ports and recent RDP event IDs.

On the **workstation**, use Event Viewer under **Applications and Services Logs → Microsoft → Windows → TerminalServices-LocalSessionManager → Operational**. Event 21 records a session logon and event 25 a reconnection. The home agent opens RDP through `127.0.0.1`, so Windows sees a local source. Compare the event time with the Bhash log. If Windows rejects credentials, use the workstation account and password and check the account's Remote Desktop permissions.
