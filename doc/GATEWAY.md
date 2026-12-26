# Configure the Linux VPS gateway

[हिंदी](GATEWAY.hi.md) · [Windows setup](INSTALL.md) · [Troubleshooting](DEBUGGING.md)

These steps use an Ubuntu VPS with an administrator account, `sudo` and access to the provider's console. Complete the [Windows pairing and key generation](INSTALL.md#3-create-the-device-pair-and-ssh-keys) first. Keep the administrator session open until a second login succeeds.

## 1. Prepare SSH on the VPS

In the provider's console, note the public DNS name or IPv4 address and the SSH port. The commands below assume port 22. Use your actual port throughout. Allow inbound TCP on that port in the provider firewall and the VPS firewall. Keep 3389, 43389, 43489 and 43490 closed to the public internet.

In the **VPS terminal**, check SSH and the listening port. If the server already has OpenSSH installed, skip the installation commands.

```bash
sudo apt update
sudo apt install openssh-server
sudo systemctl enable --now ssh
sudo sshd -t
sudo ss -ltnp
```

On Ubuntu, the SSH socket may be managed by `ssh.socket`. If SSH is already reachable, retain the existing service configuration. Check the [Ubuntu OpenSSH guide](https://ubuntu.com/server/docs/how-to/security/openssh-server/) for the server version in use.

## 2. Create two forwarding accounts

Use dedicated accounts with no administrator privileges. For a new VPS setup, create these accounts once. If either name already exists, inspect that account before proceeding.

```bash
sudo adduser --disabled-password --gecos '' --shell /usr/sbin/nologin rdp-home
sudo adduser --disabled-password --gecos '' --shell /usr/sbin/nologin rdp-laptop
for user in rdp-home rdp-laptop; do
    sudo install -d -m 700 -o "$user" -g "$user" "/home/$user/.ssh"
done
```

## 3. Install the public keys

On each Windows computer, in its own device folder, display only the public key.

```powershell
Get-Content .\gateway_key.pub
```

In the VPS console, use `sudoedit` to create the files below. Paste one complete public key line beginning with `ssh-ed25519` into each file. The workstation key belongs to `rdp-home` and the laptop key belongs to `rdp-laptop`. Keep private files `gateway_key` and `device.key` on their respective computers.

```bash
sudoedit /home/rdp-home/.ssh/authorized_keys
sudoedit /home/rdp-laptop/.ssh/authorized_keys
for user in rdp-home rdp-laptop; do
    sudo chown "$user:$user" "/home/$user/.ssh/authorized_keys"
    sudo chmod 600 "/home/$user/.ssh/authorized_keys"
    sudo ssh-keygen -lf "/home/$user/.ssh/authorized_keys"
done
```

Compare the two fingerprints with `ssh-keygen.exe -lf .\gateway_key.pub` on the corresponding devices. They should differ from each other.

## 4. Restrict forwarding

Back up the SSH configuration. Open it with `sudoedit` and append the contents of [gateway.conf](../gateway/gateway.conf) once, after the global settings. Check any existing `Match` rules for these accounts before adding the block.

```bash
sudo cp -p /etc/ssh/sshd_config /etc/ssh/sshd_config.before-bhash
sudoedit /etc/ssh/sshd_config
```

The following block is the configuration to paste into the file.

```text
Match User rdp-home,rdp-laptop
    AuthenticationMethods publickey
    PasswordAuthentication no
    KbdInteractiveAuthentication no
    AllowAgentForwarding no
    X11Forwarding no
    AllowStreamLocalForwarding no
    PermitTTY no
    PermitTunnel no
    MaxSessions 0
    GatewayPorts no
Match User rdp-home
    AllowTcpForwarding remote
    PermitListen 127.0.0.1:43489
Match User rdp-laptop
    AllowTcpForwarding local
    PermitOpen 127.0.0.1:43489
Match all
```

The workstation establishes the reverse forward on VPS loopback port 43489. The laptop can connect only to that destination through its local SSH forward. `MaxSessions 0` blocks shell and subsystem sessions while allowing forwarding. See the [OpenSSH configuration reference](https://man.openbsd.org/sshd_config).

Check syntax and effective settings before reloading. Substitute the real client addresses for the example `addr` values if you use address-based SSH rules.

```bash
sudo sshd -t
for user in rdp-home rdp-laptop; do
    sudo sshd -T -C "user=$user,host=client,addr=192.0.2.10" |
        grep -E '^(authenticationmethods|allowtcpforwarding|permitlisten|permitopen|gatewayports|maxsessions) '
done
```

Confirm `remote` and `permitlisten 127.0.0.1:43489` for the home account, `local` and `permitopen 127.0.0.1:43489` for the laptop, and `gatewayports no` and `maxsessions 0` for both. If validation succeeds, run `sudo systemctl reload ssh` and test a separate administrator login. If it fails, restore the backup from the still-open console and validate before reloading.

## 5. Verify the VPS identity on both devices

From the **trusted provider console**, obtain the server's public host key and its fingerprint. Use the Ed25519 key enabled by the server.

```bash
sudo cat /etc/ssh/ssh_host_ed25519_key.pub
sudo ssh-keygen -lf /etc/ssh/ssh_host_ed25519_key.pub
```

On **each Windows device**, open PowerShell 7 in its own `home` or `laptop` folder. Replace the example hostname and port and paste the complete public host key line from the console when prompted. The launcher expects one verified host entry. The command refuses to overwrite an existing file.

```powershell
$gateway = 'gateway.example.org'
$port = 22
$hostKey = (Read-Host 'Paste the VPS public host key').Trim()
if ($hostKey -notmatch '^ssh-ed25519\s+\S+') { throw 'Expected the Ed25519 host public key' }
$entry = if ($port -eq 22) { $gateway } else { "[$gateway]:$port" }
if (Test-Path .\known_hosts) { throw 'Review the existing known_hosts first' }
Set-Content -LiteralPath .\known_hosts -Value "$entry $hostKey" -Encoding ascii
ssh-keygen.exe -lf .\known_hosts
```

Compare the resulting SHA-256 fingerprint to the one from the console on both computers. Stop if they differ. A custom port uses the format `[gateway.example.org]:2222`. Keep strict host checking enabled.

## 6. Confirm the relay

Start the [home launcher](INSTALL.md#5-start-the-workstation-and-laptop). On the VPS, check for the reverse listener.

```bash
sudo ss -ltnp 'sport = :43489'
```

The local address should be `127.0.0.1:43489`. A wildcard address means the forwarding configuration needs correction. Start the laptop launcher and complete the [RDP sign-in](INSTALL.md#6-open-remote-desktop). The VPS carries the encrypted Bhash records; Windows credentials stay inside the tunnel.
