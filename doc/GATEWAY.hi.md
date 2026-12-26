# Linux VPS को SSH गेटवे बनाएँ

[English](GATEWAY.md) · [Windows की तैयारी](INSTALL.hi.md) · [समस्या का समाधान](DEBUGGING.hi.md)

यह उदाहरण Ubuntu VPS के लिए है। आपके पास व्यवस्थापक खाता, `sudo` और सेवा प्रदाता के कंसोल की पहुँच होनी चाहिए। पहले [Windows पर जोड़ी और SSH कुंजियाँ बनाएँ](INSTALL.hi.md)। जब तक दूसरी विंडो से व्यवस्थापक के रूप में लॉग इन न हो जाए, पहला सत्र खुला रखें।

## 1. VPS पर SSH तैयार करें

सेवा प्रदाता के कंसोल से VPS का सार्वजनिक DNS नाम या IPv4 पता और SSH पोर्ट लिख लें। उदाहरण में पोर्ट 22 है। अगर आपका पोर्ट अलग है तो हर जगह वही इस्तेमाल करें। सेवा प्रदाता और VPS के फ़ायरवॉल में उसी TCP पोर्ट की अनुमति दें। इंटरनेट के लिए 3389, 43389, 43489 और 43490 बंद रखें।

**VPS के टर्मिनल** में SSH की जाँच करें। अगर OpenSSH पहले से स्थापित है तो स्थापना वाले कमांड छोड़ दें।

```bash
sudo apt update
sudo apt install openssh-server
sudo systemctl enable --now ssh
sudo sshd -t
sudo ss -ltnp
```

Ubuntu पर `ssh.socket` भी SSH का पोर्ट संभाल सकता है। अगर SSH पहले से काम कर रहा है तो उसकी सेवा की मौजूदा व्यवस्था रखें। [Ubuntu के OpenSSH निर्देश](https://ubuntu.com/server/docs/how-to/security/openssh-server/) में अपने संस्करण की जानकारी देखें।

## 2. फ़ॉरवर्डिंग के लिए दो खाते बनाएँ

दोनों खातों को व्यवस्थापक अधिकार देने की ज़रूरत नहीं है। पहली बार सेटअप करते समय ये कमांड चलाएँ। अगर कोई नाम पहले से मौजूद है तो आगे बढ़ने से पहले उस खाते की जाँच करें।

```bash
sudo adduser --disabled-password --gecos '' --shell /usr/sbin/nologin rdp-home
sudo adduser --disabled-password --gecos '' --shell /usr/sbin/nologin rdp-laptop
for user in rdp-home rdp-laptop; do
    sudo install -d -m 700 -o "$user" -g "$user" "/home/$user/.ssh"
done
```

## 3. सार्वजनिक कुंजियाँ लगाएँ

दोनों Windows कंप्यूटरों पर अपने-अपने फ़ोल्डर में केवल सार्वजनिक कुंजी देखें।

```powershell
Get-Content .\gateway_key.pub
```

VPS के कंसोल में `sudoedit` से नीचे दी गई फ़ाइलें बनाएँ। हर फ़ाइल में `ssh-ed25519` से शुरू होने वाली एक पूरी पंक्ति चिपकाएँ। घर के कंप्यूटर की कुंजी `rdp-home` के लिए है। लैपटॉप की कुंजी `rdp-laptop` के लिए है। निजी फ़ाइलें `gateway_key` और `device.key` अपनी-अपनी मशीन पर रखें।

```bash
sudoedit /home/rdp-home/.ssh/authorized_keys
sudoedit /home/rdp-laptop/.ssh/authorized_keys
for user in rdp-home rdp-laptop; do
    sudo chown "$user:$user" "/home/$user/.ssh/authorized_keys"
    sudo chmod 600 "/home/$user/.ssh/authorized_keys"
    sudo ssh-keygen -lf "/home/$user/.ssh/authorized_keys"
done
```

दोनों फ़िंगरप्रिंट संबंधित कंप्यूटर पर `ssh-keygen.exe -lf .\gateway_key.pub` से मिले परिणाम से मिलाएँ। दोनों कंप्यूटरों के फ़िंगरप्रिंट अलग होने चाहिए।

## 4. फ़ॉरवर्डिंग की सीमा तय करें

SSH की कॉन्फ़िगरेशन का बैकअप लें। `sudoedit` से फ़ाइल खोलकर सामान्य सेटिंग के बाद [gateway.conf](../gateway/gateway.conf) की सामग्री एक बार जोड़ें। इन खातों के लिए पहले से बने `Match` नियम भी जाँच लें।

```bash
sudo cp -p /etc/ssh/sshd_config /etc/ssh/sshd_config.before-bhash
sudoedit /etc/ssh/sshd_config
```

फ़ाइल में यह हिस्सा चिपकाएँ।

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

घर का कंप्यूटर VPS के स्थानीय पोर्ट 43489 पर रिवर्स फ़ॉरवर्ड बनाता है। लैपटॉप अपने स्थानीय SSH फ़ॉरवर्ड से केवल उसी पते पर जुड़ सकता है। `MaxSessions 0` फ़ॉरवर्डिंग की अनुमति देता है और शेल व सबसिस्टम सत्र रोकता है। [OpenSSH के नियम](https://man.openbsd.org/sshd_config) देखें।

सेवा को दोबारा लोड करने से पहले कॉन्फ़िगरेशन और लागू नियम जाँचें। अगर आपके नियम IP पते पर निर्भर हैं तो `addr` में उदाहरण की जगह असली क्लाइंट पता दें।

```bash
sudo sshd -t
for user in rdp-home rdp-laptop; do
    sudo sshd -T -C "user=$user,host=client,addr=192.0.2.10" |
        grep -E '^(authenticationmethods|allowtcpforwarding|permitlisten|permitopen|gatewayports|maxsessions) '
done
```

घर के खाते के लिए `remote` और `permitlisten 127.0.0.1:43489` देखें। लैपटॉप के लिए `local` और `permitopen 127.0.0.1:43489` देखें। दोनों में `gatewayports no` और `maxsessions 0` होना चाहिए। जाँच सफल हो तो `sudo systemctl reload ssh` चलाएँ और दूसरी विंडो में व्यवस्थापक के रूप में लॉग इन करें। समस्या आने पर खुले कंसोल से बैकअप वापस रखें और फिर से जाँच करके सेवा लोड करें।

## 5. दोनों कंप्यूटरों पर VPS की पहचान जाँचें

**सेवा प्रदाता के विश्वसनीय कंसोल** से सर्वर की सार्वजनिक होस्ट कुंजी और उसका फ़िंगरप्रिंट लें। सर्वर पर चालू Ed25519 कुंजी इस्तेमाल करें।

```bash
sudo cat /etc/ssh/ssh_host_ed25519_key.pub
sudo ssh-keygen -lf /etc/ssh/ssh_host_ed25519_key.pub
```

**हर Windows कंप्यूटर** पर अपने `home` या `laptop` फ़ोल्डर में PowerShell 7 खोलें। उदाहरण के नाम और पोर्ट को अपने VPS के नाम और पोर्ट से बदलें। पूछे जाने पर कंसोल से ली गई पूरी सार्वजनिक होस्ट कुंजी चिपकाएँ। स्क्रिप्ट को एक सत्यापित होस्ट प्रविष्टि चाहिए। यह कमांड पुरानी फ़ाइल को नहीं बदलेगा।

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

दोनों कंप्यूटरों पर SHA-256 फ़िंगरप्रिंट को कंसोल वाले फ़िंगरप्रिंट से मिलाएँ। अंतर हो तो रुकें। अलग पोर्ट देने का प्रारूप `[gateway.example.org]:2222` है। होस्ट की सख़्त जाँच चालू रखें।

## 6. फ़ॉरवर्ड की जाँच करें

[घर के कंप्यूटर की स्क्रिप्ट](INSTALL.hi.md) चलाएँ। VPS पर रिवर्स फ़ॉरवर्ड का पता देखें।

```bash
sudo ss -ltnp 'sport = :43489'
```

स्थानीय पता `127.0.0.1:43489` होना चाहिए। अगर सभी इंटरफ़ेस का पता दिखे तो पहले फ़ॉरवर्डिंग की सेटिंग सुधारें। फिर लैपटॉप की स्क्रिप्ट चलाकर [RDP में साइन इन करें](INSTALL.hi.md)। VPS से Bhash का एन्क्रिप्ट किया हुआ डेटा गुज़रता है। Windows खाते की जानकारी टनल के अंदर रहती है।
