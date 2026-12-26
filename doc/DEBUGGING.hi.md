# VPS कनेक्शन की समस्या हल करें

[English](DEBUGGING.md) · [स्थापना](INSTALL.hi.md) · [VPS की तैयारी](GATEWAY.hi.md) · [अपडेट](UPGRADE.hi.md)

तीनों मशीनें इसी क्रम में जाँचें। निजी कुंजियाँ और जोड़ी के फ़ोल्डरों की सामग्री स्क्रीनशॉट या सहायता संदेश में साझा न करें।

## 1. घर का एजेंट जाँचें

घर के कंप्यूटर के `home` फ़ोल्डर में `role` फ़ाइल में `home` होना चाहिए। स्थानीय RDP सेवा और एजेंट जाँचें। अगर कार्य अपने आप चलता है तो Task Scheduler में उसका पिछला परिणाम और उपलब्ध लॉग देखें। मैन्युअल स्क्रिप्ट की जानकारी उसकी विंडो में मिलती है।

```powershell
Get-Content .\role
Get-NetTCPConnection -State Listen -LocalPort 3389,43489 | Select-Object LocalAddress,LocalPort
```

एजेंट `127.0.0.1:43489` पर सुनता है। यह पोर्ट न दिखे तो `home` में `.\connect.ps1` चलाएँ या पहले से बना स्टार्टअप कार्य शुरू करें। पोर्ट 3389 न दिखे तो Windows Settings में Remote Desktop जाँचें। कंप्यूटर को स्लीप में जाने से रोकें।

## 2. गेटवे जाँचें

VPS पर रिवर्स फ़ॉरवर्ड और SSH सेवा की हाल की घटनाएँ देखें।

```bash
sudo ss -ltnp 'sport = :43489'
sudo journalctl -u ssh -n 30 --no-pager
```

घर की स्क्रिप्ट चलते समय VPS पर `127.0.0.1:43489` दिखना चाहिए। न दिखे तो `rdp-home` की सार्वजनिक कुंजी, सर्वर का `PermitListen` नियम और पोर्ट पर चल रही दूसरी प्रक्रिया जाँचें। लैपटॉप का फ़ॉरवर्ड अस्वीकार होने पर `rdp-laptop` की सार्वजनिक कुंजी और `PermitOpen` नियम देखें।

## 3. लैपटॉप जाँचें

लैपटॉप की जोड़ी वाले फ़ोल्डर में ये कमांड चलाएँ। उदाहरण की जगह सत्यापित VPS नाम और SSH पोर्ट लिखें।

```powershell
Get-Content .\role
Test-NetConnection gateway.example.org -Port 22
ssh-keygen.exe -lf .\known_hosts
Get-NetTCPConnection -State Listen -LocalPort 43389,43490 | Select-Object LocalAddress,LocalPort
```

भूमिका `laptop` होनी चाहिए। पोर्ट 43389 पर RDP क्लाइंट जुड़ता है और 43490 पर SSH फ़ॉरवर्ड चलता है। VPS की TCP जाँच सफल होने से केवल SSH पोर्ट तक पहुँच की पुष्टि होती है। दोबारा प्रयास करने से पहले होस्ट फ़िंगरप्रिंट को VPS के विश्वसनीय कंसोल से मिलाएँ।

- **गेटवे का पता माँगा गया** — `known_hosts` में एक सत्यापित होस्ट रखें। अलग पोर्ट के लिए `[gateway.example.org]:2222` लिखें। आप `.\connect.ps1 -Gateway gateway.example.org -Port 2222` भी चला सकते हैं।
- **Permission denied (publickey)** — संबंधित खाते की `authorized_keys` में सही कुंजी देखें। पासफ़्रेज़ वाली कुंजी के लिए SSH एजेंट में कुंजी खुली होनी चाहिए।
- **Host key verification failed** — सेवा प्रदाता के कंसोल से VPS की पहचान जाँचें। सख़्त जाँच चालू रखें।
- **Address already in use** — दूसरी स्क्रिप्ट बंद करें या मैन्युअल स्क्रिप्ट शुरू करने से पहले मौजूदा कार्य रोकें।
- **फ़ाइल गायब है** — `role`, `remote.exe`, `connect.ps1`, `device.der`, `device.key`, `ca.der`, `peer.sha256`, `gateway_key` और `known_hosts` देखें। उसी जोड़ी का बैकअप वापस रखें। `pair.ps1` चलाने पर दोनों मशीनों की नई जोड़ी बनती है।

## 4. टनल और साइन इन की घटनाएँ समझें

| संदेश | अर्थ और अगली जाँच |
| --- | --- |
| `Bhash tunnel #1 connected` | टनल बन गई है। लैपटॉप पर `mstsc.exe /v:127.0.0.1:43389 /prompt` चलाएँ। |
| `Bhash tunnel #1 closed` | टनल सामान्य रूप से बंद हुई। एक बार साइन इन में दूसरी टनल भी खुल सकती है। |
| `failed (1)` | स्थानीय पोर्ट, SSH फ़ॉरवर्ड और खाते की फ़ाइलें जाँचें। |
| `failed (2)` | दोनों प्रमाणपत्र, उनकी समाप्ति तिथि, मशीनों का समय और फ़िंगरप्रिंट जाँचें। |
| `failed (3)` | घर के कंप्यूटर पर स्थानीय पोर्ट 3389 की RDP सेवा जाँचें। |
| `failed (4)` | दोनों विंडो में सॉकेट या TLS की त्रुटियाँ मिलाएँ। देखें कि डेटा भेजते समय या बंद होते समय SSH टूटा था या नहीं। |

कनेक्टर त्रुटि का समय `unix_ms` में लिखता है। Windows की घटनाओं से मिलाने के लिए नीचे दर्ज संख्या की जगह लॉग वाली संख्या लिखें।

```powershell
$unix_ms = 1798246255746
[DateTimeOffset]::FromUnixTimeMilliseconds($unix_ms).LocalDateTime
```

लैपटॉप की जाँच के लिए स्रोत फ़ोल्डर से `.\scripts\diagnose-laptop.ps1` या रिलीज़ ZIP से `.\diagnose-laptop.ps1` चलाएँ। इसमें कनेक्टर का हैश, स्थानीय पोर्ट और हाल की RDP घटनाओं के नंबर मिलते हैं।

**घर के कंप्यूटर** पर Event Viewer में **Applications and Services Logs → Microsoft → Windows → TerminalServices-LocalSessionManager → Operational** खोलें। घटना 21 साइन इन और 25 दोबारा जुड़ने की जानकारी देती है। घर का एजेंट `127.0.0.1` से RDP खोलता है, इसलिए Windows को स्थानीय पता दिखता है। घटना का समय Bhash लॉग से मिलाएँ। Windows खाते की जानकारी अस्वीकार करे तो घर के कंप्यूटर का खाता, पासवर्ड और Remote Desktop की अनुमति जाँचें।
