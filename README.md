# Bhash Remote Access

[हिंदी में पढ़ें](README.hi.md) · [Installation](doc/INSTALL.md) · [VPS setup](doc/GATEWAY.md) · [Troubleshooting](doc/DEBUGGING.md) · [Upgrade](doc/UPGRADE.md)

Reach your Windows workstation from a Windows laptop through a Linux VPS you administer. Both computers initiate outbound SSH connections. The gateway only needs a public SSH port. The workstation can stay behind a router with a changing public IP.

The same Bhash program runs on both computers. [BhashOpenSSL](https://github.com/bhashitva/bhash-openssl) authenticates the two devices and encrypts the RDP traffic with TLS 1.3. Windows handles the desktop sign-in.

## Set up the three machines

1. Follow the [installation guide](doc/INSTALL.md) to prepare the Windows workstation, build the connector and create a private device pair.
2. Follow the [gateway guide](doc/GATEWAY.md) to set up two forwarding-only SSH accounts, install their public keys and verify the server identity.
3. Start `.\connect.ps1` in the workstation's `home` folder, then in the laptop's `laptop` folder. Each launcher reads its VPS address and SSH port from `known_hosts`.
4. Open Remote Desktop on the laptop with `mstsc.exe /v:127.0.0.1:43389 /prompt`. Use the workstation's Windows credentials.
5. For access after a reboot, [start the agent and VPS tunnel automatically](doc/STARTUP.md) on the workstation.

The workstation needs Windows Pro, Enterprise or Education with incoming Remote Desktop enabled. The client can use Windows Home. The project requires no paid remote-access client. Your VPS provider may charge for hosting.

## How the tunnel works

```mermaid
flowchart LR
    RDP["Laptop Remote Desktop"] -->|"127.0.0.1:43389"| L["Bhash laptop"]
    L <-->|"TLS via local SSH port 43490"| G["VPS loopback 43489"]
    G <-->|"Reverse SSH forward"| H["Bhash home agent"]
    H -->|"127.0.0.1:3389"| W["Windows workstation"]
```

The laptop checks the home identity `home.remote.invalid`. Both devices verify the peer's certificate against the pair's private CA and its SHA-256 fingerprint. The home agent opens the local RDP connection only after verification succeeds.

## Read the Hindi source

The [session function](src/session.bhash) calls `प्रमाणित` to authenticate the pair, `डेस्कटॉपजोड़ो` to reach the workstation and `प्रवाह` to relay data. Trace the certificate checks in [tls.bhash](src/tls.bhash) and the loopback sockets in [platform.bhash](src/platform.bhash).

## Repository and tests

[Source](src/) · [Build](build/) · [Windows scripts](scripts/) · [Tests](tests/) · [Guides](doc/) · [OpenSSH configuration](gateway/gateway.conf)

Install the [build prerequisites](doc/INSTALL.md#2-build-the-connector), then run these commands in PowerShell 7 from the repository root.

```powershell
./build/build.ps1 -Test
python -u tests/test.py
```

The test uses temporary credentials and a simulated desktop. It checks address rejection, certificate pinning, reconnection and simultaneous transfers. See the [installation guide](doc/INSTALL.md) for the live VPS test.
