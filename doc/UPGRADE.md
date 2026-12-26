# Upgrade an existing Bhash Remote Access pair

For a new installation, start with the [English guide](https://github.com/bhashitva/bhash-remote-access/blob/main/doc/INSTALL.md) or [हिंदी निर्देश](https://github.com/bhashitva/bhash-remote-access/blob/main/doc/INSTALL.hi.md). The release ZIP contains the production connector and scripts. Each pair needs its own device credentials.

1. Download the Windows x64 ZIP and `SHA256SUMS.txt` from the same [release](https://github.com/bhashitva/bhash-remote-access/releases/latest). Run `Get-FileHash -Algorithm SHA256 -LiteralPath 'your-download.zip'` with the actual ZIP name. Compare the hash to the ZIP entry before extracting.
2. Stop both launchers with Ctrl+C. If the workstation uses a scheduled task, stop it from Task Scheduler. Back up the current executable and launcher separately on each device.
3. Copy only `remote.exe` and `connect.ps1` into each existing role directory. The default is `%LOCALAPPDATA%\RemoteAccess\home` or `%LOCALAPPDATA%\RemoteAccess\laptop`. Preserve `role`, the certificates, private key, peer fingerprint and any SSH files. The source build produces the executable at `build/out/remote.exe` and the launcher at `scripts/connect.ps1`.
4. Start the home agent, then the laptop connector using your existing mode. Open `mstsc.exe /v:127.0.0.1:43389 /prompt` and verify the workstation certificate. If you need to roll back, stop both launchers and restore the backed-up files in their original folders.

See [troubleshooting](DEBUGGING.md) for the meaning of the tunnel messages. For an expired certificate or lost device, create a new pair on both machines.
