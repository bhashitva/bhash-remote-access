# VPS के ज़रिए Bhash Remote Access की स्थापना

[English](INSTALL.md) · [VPS की तैयारी](GATEWAY.hi.md) · [समस्या का समाधान](DEBUGGING.hi.md) · [पुरानी जोड़ी का अपडेट](UPGRADE.hi.md)

नई जोड़ी बनाने के लिए आपको अपने नियंत्रण वाला Windows कंप्यूटर, Windows लैपटॉप और व्यवस्थापक पहुँच वाला Linux VPS चाहिए। घर के कंप्यूटर की भूमिका `home` है और RDP चलाने वाले लैपटॉप की भूमिका `laptop` है। पूरे सेटअप में इसी जोड़ी का इस्तेमाल करें।

## 1. Windows तैयार करें

| मशीन | ज़रूरी चीज़ें |
| --- | --- |
| घर का कंप्यूटर | Windows 10 या 11 x64 Pro, Enterprise या Education, सेटअप के लिए व्यवस्थापक अधिकार और RDP की अनुमति वाला खाता |
| लैपटॉप | Windows 10 या 11 x64, जिसमें Home भी शामिल है, और Remote Desktop Connection (`mstsc.exe`) |
| दोनों | [PowerShell 7](https://learn.microsoft.com/en-us/powershell/scripting/install/installing-powershell-on-windows), Windows OpenSSH Client और VPS के SSH पोर्ट तक बाहर जाने वाले कनेक्शन की अनुमति |

दोनों कंप्यूटरों पर `ssh.exe` और `ssh-keygen.exe` की जाँच करें। कोई फ़ाइल न मिले तो Windows Optional Features में **OpenSSH Client** स्थापित करें या व्यवस्थापक के रूप में PowerShell में यह कमांड चलाएँ। [Microsoft के निर्देश](https://learn.microsoft.com/en-us/windows-server/administration/openssh/openssh_install_firstuse)

```powershell
Add-WindowsCapability -Online -Name OpenSSH.Client~~~~0.0.1.0
```

घर के कंप्यूटर पर **Settings → System → Remote Desktop** में Remote Desktop चालू करें। Network Level Authentication चालू रखें। **Remote Desktop users** में अपना खाता जोड़ें। Windows Home केवल क्लाइंट के रूप में काम करता है। [Microsoft की जानकारी](https://learn.microsoft.com/en-us/windows-server/remote/remote-desktop-services/clients/remote-desktop-allow-access)

बिजली से जुड़े रहने पर कंप्यूटर को स्लीप में जाने से रोकें। घर का एजेंट `127.0.0.1:3389` से जुड़ता है, इसलिए राउटर पर आने वाले पोर्ट बंद रखें। व्यवस्थापक के रूप में PowerShell खोलकर स्थानीय RDP सेवा जाँचें और Windows के RDP प्रमाणपत्र का फ़िंगरप्रिंट लिख लें।

```powershell
Test-NetConnection 127.0.0.1 -Port 3389 -InformationLevel Quiet
Get-ChildItem 'Cert:\LocalMachine\Remote Desktop' | Select-Object Subject, Thumbprint, NotAfter
```

पहले कमांड का परिणाम `True` होना चाहिए। अगर संस्था का अपना RDP प्रमाणपत्र है तो उससे जुड़ा फ़िंगरप्रिंट व्यवस्थापक से लें।

## 2. प्रोग्राम बनाएँ

ये औज़ार केवल घर के कंप्यूटर पर स्थापित करें।

- [Git for Windows](https://git-scm.com/install/windows) और x64 [JDK](https://adoptium.net/temurin/releases/) जैसे Temurin 25।
- [LLVM for Windows x64](https://github.com/llvm/llvm-project/releases)। `C:\Program Files\LLVM\bin` में `clang.exe` और `lld-link.exe` होने चाहिए। किसी दूसरी जगह स्थापित करने पर बिल्ड स्क्रिप्ट में `-Llvm 'D:\LLVM\bin'` जैसा पथ दें।
- x64 डेस्कटॉप लाइब्रेरी वाला [Windows SDK](https://learn.microsoft.com/en-us/windows/apps/windows-sdk/downloads)।
- वैकल्पिक जाँच के लिए [Python 3](https://www.python.org/downloads/windows/)।

अपने सामान्य Windows खाते से PowerShell 7 की नई विंडो खोलें। ऐसे फ़ोल्डर में ये कमांड चलाएँ जहाँ आप फ़ाइलें लिख सकते हैं।

```powershell
git --version
java -version
git clone https://github.com/bhashitva/bhash-remote-access.git
Set-Location bhash-remote-access
./build/build.ps1
Get-Item ./build/out/remote.exe
```

स्क्रिप्ट Bhash 0.34.0 कंपाइलर का चेकसम जाँचती है, BhashOpenSSL का तय संस्करण लेती है और प्रोग्राम बनाती है। अगर आपकी संस्था में स्क्रिप्ट पर डिजिटल हस्ताक्षर ज़रूरी है तो उसकी स्वीकृत प्रक्रिया अपनाएँ।

नकली डेस्कटॉप के साथ गलत प्रमाणपत्र रोकने, दोबारा जुड़ने और दोनों दिशाओं में डेटा भेजने की वैकल्पिक जाँच करें।

```powershell
./build/build.ps1 -Test
python -u tests/test.py
```

असली कनेक्शन के लिए `build/out/remote.exe` इस्तेमाल करें। जाँच में अस्थायी प्रमाणपत्र और अलग पोर्ट इस्तेमाल होते हैं।

## 3. जोड़ी और SSH कुंजियाँ बनाएँ

घर के कंप्यूटर पर प्रोजेक्ट के मुख्य फ़ोल्डर में यह कमांड एक बार चलाएँ। स्क्रिप्ट दोनों भूमिकाओं के फ़ोल्डर बनाती है और पुरानी जोड़ी को नहीं बदलती।

```powershell
./scripts/pair.ps1
Get-ChildItem "$env:LOCALAPPDATA\RemoteAccess" -Name
```

`home` और `laptop` में अलग निजी कुंजियाँ, साझा CA प्रमाणपत्र और दूसरी मशीन के प्रमाणपत्र का फ़िंगरप्रिंट मिलता है। समाप्ति तिथि लिख लें। एन्क्रिप्टेड ड्राइव या किसी निजी माध्यम से **सिर्फ़ laptop फ़ोल्डर** लैपटॉप के `%LOCALAPPDATA%\RemoteAccess\laptop` में ले जाएँ। प्रति की जाँच के बाद घर के कंप्यूटर और ड्राइव से लैपटॉप की अतिरिक्त प्रति हटाएँ। दोनों फ़ोल्डर Git और क्लाउड सिंक से दूर रखें।

हर मशीन पर अलग SSH कुंजी बनाएँ। पहला कमांड **घर के कंप्यूटर** पर और दूसरा **लैपटॉप** पर चलाएँ। `gateway_key` पहले से हो तो रुकें। SSH बैच मोड में चलता है। पासफ़्रेज़ वाली कुंजी के लिए पहले से खुला SSH एजेंट चाहिए। अगर बिना पासफ़्रेज़ की कुंजी इस्तेमाल करते हैं तो फ़ोल्डर की पहुँच सीमित रखें और गेटवे के फ़ॉरवर्डिंग नियम लागू करें।

```powershell
Set-Location "$env:LOCALAPPDATA\RemoteAccess\home"
ssh-keygen.exe -t ed25519 -f .\gateway_key -C rdp-home
ssh-keygen.exe -lf .\gateway_key.pub
```

```powershell
Set-Location "$env:LOCALAPPDATA\RemoteAccess\laptop"
ssh-keygen.exe -t ed25519 -f .\gateway_key -C rdp-laptop
ssh-keygen.exe -lf .\gateway_key.pub
```

VPS पर केवल `gateway_key.pub` भेजें। निजी फ़ाइलें `device.key` और `gateway_key` अपनी-अपनी मशीन पर रखें।

## 4. VPS तैयार करें

[गेटवे के चरणबद्ध निर्देश](GATEWAY.hi.md) से Ubuntu पर SSH खाते बनाएँ, सार्वजनिक कुंजियाँ लगाएँ, फ़ॉरवर्डिंग सीमित करें और दोनों Windows कंप्यूटरों पर VPS की होस्ट कुंजी सत्यापित करें। फिर यहाँ लौटें।

हर मशीन के फ़ोल्डर में `role`, `remote.exe`, `connect.ps1`, `device.der`, `device.key`, `ca.der`, `peer.sha256`, `gateway_key` और `known_hosts` होने चाहिए। सार्वजनिक `gateway_key.pub` भी रह सकती है। फ़ाइलों के नाम देखने के लिए `Get-ChildItem -Name` चलाएँ।

## 5. घर का एजेंट और लैपटॉप का कनेक्टर शुरू करें

**घर के कंप्यूटर** पर स्क्रिप्ट चलाकर विंडो खुली रखें। `Waiting for laptop.` दिखना चाहिए।

```powershell
Set-Location "$env:LOCALAPPDATA\RemoteAccess\home"
.\connect.ps1
```

**VPS** पर जाँचें कि घर के SSH सत्र ने रिवर्स फ़ॉरवर्ड खोला है। `127.0.0.1:43489` दिखना चाहिए।

```bash
sudo ss -ltnp 'sport = :43489'
```

**लैपटॉप** पर PowerShell 7 में कनेक्टर शुरू करें। विंडो खुली रखें।

```powershell
Set-Location "$env:LOCALAPPDATA\RemoteAccess\laptop"
.\connect.ps1
```

दोनों स्क्रिप्ट `known_hosts` की एक सत्यापित प्रविष्टि से VPS का पता और पोर्ट पढ़ती हैं। पता और पोर्ट खुद देना हो तो `.\connect.ps1 -Gateway gateway.example.org -Port 2222` में उसी प्रविष्टि के असली मान लिखें। पुराने `-Mode VPS` वाले कमांड भी चलेंगे।

घर की स्क्रिप्ट SSH टूटने पर फिर प्रयास करती है। लैपटॉप का SSH बंद हो जाए तो उसकी स्क्रिप्ट फिर चलाएँ। दोनों में मैन्युअल रूप से शुरू की गई स्क्रिप्ट को Ctrl+C से रोक सकते हैं।

## 6. Remote Desktop खोलें

लैपटॉप पर `Connect Remote Desktop to 127.0.0.1:43389.` दिखने का इंतज़ार करें। दूसरी PowerShell विंडो में दोनों स्थानीय पोर्ट जाँचें और RDP खोलें।

```powershell
Get-NetTCPConnection -State Listen -LocalPort 43389,43490 | Select-Object LocalAddress,LocalPort
mstsc.exe /v:127.0.0.1:43389 /prompt
```

पोर्ट 43389 लैपटॉप के कनेक्टर का है और 43490 उसके SSH फ़ॉरवर्ड का। RDP प्रमाणपत्र स्वीकार करने से पहले उसका फ़िंगरप्रिंट चरण 1 में लिखे फ़िंगरप्रिंट से मिलाएँ। घर के कंप्यूटर के खाते, जैसे `WORKSTATION\username` या `MicrosoftAccount\you@example.com`, और उसके पासवर्ड से साइन इन करें। Windows Hello का PIN उसी मशीन के लिए होता है।

`Bhash tunnel #1 connected` से सुरक्षित टनल की पुष्टि होती है। डेस्कटॉप खुलने पर Windows साइन इन की पुष्टि होती है। एक बार साइन इन करते समय दूसरी टनल भी खुल सकती है। यात्रा से पहले किसी दूसरे नेटवर्क से जाँचें।

## 7. रीस्टार्ट पर घर की स्क्रिप्ट अपने आप चलाएँ

पहले जाँचें कि घर की SSH कुंजी बिना किसी सवाल के बैच मोड में काम करती है। अगर SSH एजेंट को साइन इन के बाद खोलना पड़ता है तो उससे पहले कनेक्शन नहीं बन सकेगा। ऐसा नेटवर्क इस्तेमाल करें जो Windows में साइन इन से पहले जुड़ता हो।

1. घर की मैन्युअल स्क्रिप्ट रोकें। **Task Scheduler → Create Task** में `home` फ़ोल्डर के मालिक का Windows खाता चुनें। **Run whether user is logged on or not** चुनें। सामान्य अधिकार रखें और नेटवर्क की अनुमति दें।
2. थोड़ी देरी के साथ **At startup** ट्रिगर जोड़ें। **Actions → Start a program** में `(Get-Command pwsh).Source` का पूरा पथ दें।
3. आर्ग्युमेंट में `-NoProfile -File "C:\Users\YOURNAME\AppData\Local\RemoteAccess\home\connect.ps1"` लिखें। उदाहरण का पथ `(Resolve-Path "$env:LOCALAPPDATA\RemoteAccess\home\connect.ps1").Path` से मिले पथ से बदलें। **Start in** में `home` फ़ोल्डर दें।
4. विफलता पर फिर शुरू करने का विकल्प चुनें। समय सीमा हटाएँ और **Do not start a new instance** चुनें। कार्य सहेजें और Windows के पूछने पर खाते की जानकारी दें।
5. कार्य एक बार चलाकर VPS का पोर्ट जाँचें। फिर घर का कंप्यूटर रीस्टार्ट करें और साइन इन स्क्रीन पर छोड़ दें। चरण 5 और 6 में दिए गए केवल लैपटॉप वाले कमांड चलाएँ।

समस्या आने पर [जाँच के निर्देश](DEBUGGING.hi.md) देखें। प्रमाणपत्र बदलने या लैपटॉप खोने पर [अपडेट और कुंजी बदलने के निर्देश](UPGRADE.hi.md) अपनाएँ।
