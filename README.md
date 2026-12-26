# Bhash Remote Access

**अपने लैपटॉप से घर के कंप्यूटर पर काम करें।** यह प्रोजेक्ट दिखाता है कि हिंदी में लिखे प्रोग्राम से दो कंप्यूटरों की पहचान कैसे जाँची जाती है और उनके बीच सुरक्षित कनेक्शन कैसे बनता है।

[हिंदी में निर्माण और स्थापना](doc/INSTALL.hi.md) · [Build and install in English](doc/INSTALL.md) · [Troubleshooting](doc/DEBUGGING.md)

Use a Windows laptop to reach your own Windows workstation from another network. The same Bhash executable runs on both machines. It carries Remote Desktop traffic through a mutually authenticated TLS 1.3 tunnel using [BhashOpenSSL](https://github.com/bhashitva/bhash-openssl). Windows handles the desktop sign-in.

For personal use, you can do this **without a new subscription or a rented server** if you already have a Windows workstation that supports incoming Remote Desktop. Use [Tailscale Personal](https://tailscale.com/pricing) on the two computers. Windows Home can run the laptop client. The workstation needs an [RDP-capable edition](https://learn.microsoft.com/en-us/windows-server/remote/remote-desktop-services/clients/remote-desktop-allow-access) such as Pro, Education or Enterprise.

## How a connection works

```mermaid
flowchart LR
    RDP["Remote Desktop on laptop"] -->|"127.0.0.1:43389"| L["Bhash laptop"]
    L <-->|"TLS 1.3 over Tailscale or SSH"| H["Bhash home agent"]
    H -->|"127.0.0.1:3389"| W["Windows workstation"]
```

Both devices verify the other's certificate against the pair's private CA and the expected SHA-256 fingerprint. The laptop checks the home identity `home.remote.invalid`. Only after authentication does the home agent connect to the local Windows desktop. You can keep your router's incoming ports closed and use a changing home IP address.

## Read the Hindi source

This is the entry point for one tunnel in [src/session.bhash](src/session.bhash). The return values distinguish authentication, opening the desktop and moving data.

```bhash
फलन दूरसत्र(सत्र: पूर्णांक) -> पूर्णांक {
    यदि (प्रमाणित(सत्र) != 1) { लौटाओ 2; }
    // The home socket is opened only after both certificates have been checked.
    यदि (डेस्कटॉपजोड़ो(सत्र) != 1) { लौटाओ 3; }
    यदि (प्रवाह(सत्र) < 0) { लौटाओ 4; }
    लौटाओ 0;
}
```

`फलन` defines a function, `पूर्णांक` is an integer, `यदि` tests a condition and `लौटाओ` returns a value. Follow [प्रमाणित](src/session.bhash) into [सत्यापनचरण](src/tls.bhash) to see how the application uses the security library. The [Hindi guide](doc/INSTALL.hi.md) walks through the same code.

## Repository

| Folder | What to explore |
| --- | --- |
| [src](src/) | Bhash entry points, socket I/O, TLS, session logic and the message catalog |
| [build](build/) | Windows build script. Downloads and generated files stay under `build/out/`. |
| [scripts](scripts/) | Create a private device pair, launch either role and inspect laptop events |
| [tests](tests/) | Exercise the connector against a simulated desktop using temporary credentials |
| [doc](doc/) | English and Hindi installation guides, troubleshooting and upgrades |
| [gateway](gateway/) | Optional OpenSSH configuration for a server you already manage |

## Build and test

On Windows x64, install the [build prerequisites](doc/INSTALL.md#2-build-on-the-workstation), then run these commands in PowerShell 7 from the repository root.

```powershell
./build/build.ps1 -Test
python -u tests/test.py
```

The build verifies the Bhash compiler checksum and checks out a pinned BhashOpenSSL revision. The test covers failed authentication, empty probes, immediate reconnection and simultaneous transfers. The [installation guide](doc/INSTALL.md) explains how to create a private pair and connect from another network.

Already paired? Follow the [upgrade guide](doc/UPGRADE.md) before using a [release ZIP](https://github.com/bhashitva/bhash-remote-access/releases/latest). For an existing SSH server, see the [optional gateway guide](doc/GATEWAY.md).
