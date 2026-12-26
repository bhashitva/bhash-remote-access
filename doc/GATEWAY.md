# Use an existing OpenSSH gateway

The [Tailscale setup](INSTALL.md) works without a server. This alternative uses an existing Linux SSH server you administer. A hosting provider may charge for that server. The workstation and laptop each open an outbound SSH connection. The gateway forwards the encrypted Bhash tunnel on its own loopback interface.

## Prepare the devices

Complete the [Windows setup, build and pairing](INSTALL.md) first. Use the built-in [Windows OpenSSH client](https://learn.microsoft.com/windows-server/administration/openssh/openssh_overview) on both devices. Check that `ssh.exe` exists under `C:\Windows\System32\OpenSSH`.

In the corresponding role directory on **each machine**, create a separate SSH key. The following example uses the laptop folder. On the workstation change `laptop` to `home`.

```powershell
Set-Location "$env:LOCALAPPDATA\RemoteAccess\laptop"
ssh-keygen.exe -t ed25519 -f .\gateway_key
```

The launcher uses SSH batch mode. An encrypted SSH key needs an available agent with the key unlocked. For unattended startup, a dedicated key without a passphrase requires a private directory accessible only to the intended account and strict forwarding limits on the server. Never overwrite an existing key or copy the private key to the server.

## Configure the gateway

1. Create two dedicated, unprivileged accounts, `rdp-home` and `rdp-laptop`. Put each device's **public** `gateway_key.pub` line in its corresponding account's `~/.ssh/authorized_keys`. Set ownership to that account and permissions to 700 for `.ssh` and 600 for `authorized_keys`.
2. Review [gateway.conf](../gateway/gateway.conf) against your server's [OpenSSH configuration](https://man.openbsd.org/sshd_config). Add the matching rules after global directives. These accounts need forwarding only. The home account can listen on gateway loopback port 43489. The laptop account can forward only to that address and port.
3. Keep the administrative session open. Validate the configuration with `sudo sshd -t` before reloading the SSH service. Verify a new administrative login separately. Only the SSH port needs to be reachable from the two devices.
4. From the trusted server console, obtain the public host key with `sudo cat /etc/ssh/ssh_host_ed25519_key.pub`. Copy its key type and Base64 value into a single `known_hosts` entry in each role directory. Use the server's actual DNS name or address. For port 22 the entry format is `gateway.example.org ssh-ed25519 PUBLIC_KEY_VALUE`. For another port use `[gateway.example.org]:2222 ssh-ed25519 PUBLIC_KEY_VALUE`. Use the verified public host key from your own server.

## Start the tunnel

Stop the Tailscale launchers if running. From the home role directory, then the laptop role directory, run the following in PowerShell 7.

```powershell
./connect.ps1 -Mode VPS
```

The script reads the single pinned host entry. If using explicit arguments, supply the same hostname and port as in `known_hosts`, for example `./connect.ps1 -Mode VPS -Gateway gateway.example.org -Port 2222`. Use the [same Remote Desktop sign-in steps](INSTALL.md#5-connect-and-sign-in) as for Tailscale. The laptop forwards loopback port 43490 to the gateway's loopback port 43489. The viewer still uses `127.0.0.1:43389`.

The home launcher retries a disconnected SSH session. If the laptop SSH process exits, restart the laptop launcher. For startup before sign-in, follow the [Task Scheduler instructions](INSTALL.md#6-access-after-a-restart) with `-Mode VPS` and the correct account's key files. Test from another network after a reboot.
