# हिंदी में Bhash Remote Access बनाना और चलाना

[English guide](INSTALL.md) · [समस्या का पता लगाएँ](DEBUGGING.md) · [पुराने संस्करण को अपडेट करें](UPGRADE.md)

मान लीजिए आपका कंप्यूटर घर पर है और आप यात्रा के दौरान अपने लैपटॉप से उस पर काम करना चाहते हैं। दोनों मशीनों पर एक ही प्रोग्राम चलता है। घर की मशीन पर इसकी भूमिका `home` है और लैपटॉप पर `laptop`। दोनों एक-दूसरे का प्रमाणपत्र जाँचते हैं। इसके बाद Windows Remote Desktop में आप अपने खाते से साइन इन करते हैं।

## क्या इसके लिए पैसे देने होंगे?

अगर आपके घर के कंप्यूटर पर पहले से Windows Pro, Education या Enterprise है, तो निजी इस्तेमाल के लिए आप [Tailscale का निःशुल्क Personal प्लान](https://tailscale.com/pricing) चुन सकते हैं। इस तरीके में सर्वर किराये पर लेने, राउटर पर पोर्ट खोलने या घर का स्थायी सार्वजनिक IP लेने की ज़रूरत नहीं है। दफ़्तर के कंप्यूटर के लिए पहले अपने संस्थान की अनुमति और सेवा की शर्तें जाँचें।

दोनों मशीनों पर Windows 10 या 11 का x64 संस्करण चाहिए। लैपटॉप पर Windows Home भी चलेगा। घर के कंप्यूटर पर Windows Home से आने वाला Remote Desktop कनेक्शन स्वीकार नहीं किया जा सकता। संस्करण देखने के लिए **Settings → System → About** खोलें। [Microsoft की जानकारी](https://learn.microsoft.com/en-us/windows-server/remote/remote-desktop-services/clients/remote-desktop-allow-access)

## 1. घर के कंप्यूटर को तैयार करें

**Settings → System → Remote Desktop** में Remote Desktop चालू करें। Network Level Authentication चालू रखें और **Remote Desktop users** में अपना खाता जाँचें। खाते का पासवर्ड याद रखें। Windows Hello का PIN उस मशीन के लिए होता है। बिजली से जुड़े रहने पर कंप्यूटर को स्लीप में जाने से रोकें।

पहली बार जुड़ने पर सही कंप्यूटर की पहचान के लिए उसके RDP प्रमाणपत्र का फ़िंगरप्रिंट लिख लें। घर के कंप्यूटर पर व्यवस्थापक के रूप में PowerShell खोलें। Windows के सामान्य RDP प्रमाणपत्र के लिए यह कमांड चलाएँ।

```powershell
Get-ChildItem 'Cert:\LocalMachine\Remote Desktop' | Select-Object Subject, Thumbprint, NotAfter
```

## 2. स्रोत कोड से प्रोग्राम बनाएँ

दोनों कंप्यूटरों पर [PowerShell 7](https://learn.microsoft.com/en-us/powershell/scripting/install/installing-powershell-on-windows) स्थापित करें। नीचे के औज़ार केवल उस कंप्यूटर पर चाहिए जहाँ आप प्रोग्राम बनाएँगे।

- [Git for Windows](https://git-scm.com/install/windows) और [Java JDK](https://adoptium.net/temurin/releases/) का x64 संस्करण, जैसे Temurin 25।
- [LLVM](https://github.com/llvm/llvm-project/releases) का Windows x64 संस्करण। `C:\Program Files\LLVM\bin` में `clang.exe` और `lld-link.exe` होने चाहिए।
- [Windows SDK](https://learn.microsoft.com/en-us/windows/apps/windows-sdk/downloads) की x64 डेस्कटॉप लाइब्रेरी।
- जाँच चलाने के लिए [Python 3](https://www.python.org/downloads/windows/)। यह वैकल्पिक है।

PowerShell 7 की नई विंडो में ऐसा फ़ोल्डर खोलें जहाँ आप फ़ाइलें लिख सकते हैं। ये कमांड चलाएँ।

```powershell
git --version
java -version
git clone https://github.com/bhashitva/bhash-remote-access.git
Set-Location bhash-remote-access
./build/build.ps1
Get-Item ./build/out/remote.exe
```

पहली बार स्क्रिप्ट Bhash 0.34.0 का कंपाइलर डाउनलोड करके उसका SHA-256 मिलाती है। फिर BhashOpenSSL का तय संस्करण लेकर दोनों को साथ संकलित करती है। तैयार फ़ाइल `build/out/remote.exe` है।

अगर आप पहले अभ्यास करना चाहते हैं, तो इसी फ़ोल्डर से ये दो कमांड चलाएँ।

```powershell
./build/build.ps1 -Test
python -u tests/test.py
```

जाँच में अस्थायी कुंजियाँ और एक नकली डेस्कटॉप इस्तेमाल होते हैं। इसमें गलत प्रमाणपत्र को रोकना, कनेक्शन टूटने के बाद फिर जुड़ना और दोनों दिशाओं में डेटा भेजना शामिल है। असली कनेक्शन के लिए `remote.exe` इस्तेमाल करें।

## 3. दोनों मशीनों की जोड़ी बनाएँ

घर के कंप्यूटर पर अपने सामान्य Windows खाते से, प्रोजेक्ट के फ़ोल्डर में यह कमांड केवल एक बार चलाएँ।

```powershell
./scripts/pair.ps1
Get-ChildItem "$env:LOCALAPPDATA\RemoteAccess" -Name
```

यह `home` और `laptop` नाम के दो फ़ोल्डर बनाएगा। दोनों की निजी कुंजियाँ अलग हैं। हर मशीन के पास दूसरी मशीन के प्रमाणपत्र का फ़िंगरप्रिंट है। अगर पुरानी जोड़ी पहले से मौजूद है, तो [अपडेट के निर्देश](UPGRADE.md) अपनाएँ।

**केवल `laptop` फ़ोल्डर** किसी एन्क्रिप्टेड ड्राइव से लैपटॉप के `%LOCALAPPDATA%\RemoteAccess\laptop` में ले जाएँ। `home` फ़ोल्डर घर पर ही रखें। दोनों फ़ोल्डर Git, ईमेल और क्लाउड सिंक से दूर रखें। `device.key` निजी है और फ़ाइल में बिना एन्क्रिप्शन के रखी जाती है। फ़ोल्डर की पहुँच अपने खाते तक सीमित रखें।

दोनों मशीनों पर अपने फ़ोल्डर में `role`, `remote.exe`, `connect.ps1`, `ca.der`, `device.der`, `device.key` और `peer.sha256` देखें। लैपटॉप की प्रति जाँचने के बाद घर के कंप्यूटर और ड्राइव से उसकी अतिरिक्त प्रति हटाएँ। स्क्रिप्ट प्रमाणपत्र की समाप्ति तिथि बताती है। एक साल पूरा होने से पहले दोनों मशीनों की जोड़ी फिर बनाएँ। लैपटॉप खोने पर घर का एजेंट रोकें, नेटवर्क से खोया हुआ उपकरण हटाएँ और नई जोड़ी बनाएँ।

## 4. निजी नेटवर्क से जुड़ें

दोनों मशीनों पर [Tailscale](https://tailscale.com/download/windows) स्थापित करें। दोनों को एक ही निजी नेटवर्क में जोड़ें। हर मशीन पर यह कमांड चलाकर उसका IPv4 पता लिख लें।

```powershell
& "$env:ProgramFiles\Tailscale\tailscale.exe" ip -4
```

आगे लैपटॉप पर **घर के कंप्यूटर का Tailscale पता** इस्तेमाल करें। अगर फ़ायरवॉल कनेक्शन रोकता है, तो घर के कंप्यूटर पर व्यवस्थापक के रूप में PowerShell 7 खोलें। नीचे दोनों उदाहरण पतों को अपनी मशीनों के असली Tailscale पतों से बदलें। यह नियम केवल आपके लैपटॉप से घर के एजेंट तक TCP पोर्ट 43489 की पहुँच देता है।

```powershell
$homeIp = '100.90.10.20'
$laptopIp = '100.90.10.21'
$agent = "$env:LOCALAPPDATA\RemoteAccess\home\remote.exe"
New-NetFirewallRule -DisplayName 'Bhash Remote Access from my laptop' -Direction Inbound `
    -Action Allow -Program $agent -Protocol TCP -LocalPort 43489 `
    -LocalAddress $homeIp -RemoteAddress $laptopIp
```

अगर व्यवस्थापक का खाता अलग है तो `$agent` में फ़ाइल का पूरा सही पथ दें। सुरक्षा सुविधाएँ चालू रखें। राउटर पर पोर्ट 3389 खोलने की ज़रूरत नहीं है।

## 5. लैपटॉप पर डेस्कटॉप खोलें

**घर के कंप्यूटर** पर यह कमांड चलाएँ। `Waiting for laptop.` दिखने पर विंडो खुली रखें।

```powershell
Set-Location "$env:LOCALAPPDATA\RemoteAccess\home"
./connect.ps1 -Mode Tailscale
```

**लैपटॉप** पर यह कमांड चलाएँ। उदाहरण के पते की जगह घर के कंप्यूटर का Tailscale पता लिखें।

```powershell
Set-Location "$env:LOCALAPPDATA\RemoteAccess\laptop"
./connect.ps1 -Mode Tailscale -HomeAddress 100.90.10.20
```

जब `Connect Remote Desktop to 127.0.0.1:43389.` दिखे, तो लैपटॉप पर दूसरी विंडो में यह कमांड चलाएँ।

```powershell
mstsc.exe /v:127.0.0.1:43389 /prompt
```

Remote Desktop में दिखने वाला फ़िंगरप्रिंट पहले लिखे हुए फ़िंगरप्रिंट से मिलाएँ। मेल न खाने पर रुकें। घर के कंप्यूटर के खाते से साइन इन करें। Microsoft खाते के लिए `MicrosoftAccount\you@example.com` और खाते का पासवर्ड इस्तेमाल करें।

`Bhash tunnel #1 connected` का मतलब है कि सुरक्षित कनेक्शन बन गया है। एक ही बार साइन इन करते समय Remote Desktop पहला कनेक्शन बंद करके दूसरा खोल सकता है। ऐसे में स्क्रिप्ट दोबारा चलाने की ज़रूरत नहीं है। मैन्युअल रूप से शुरू किया गया एजेंट रोकने के लिए Ctrl+C दबाएँ।

## 6. रीस्टार्ट के बाद भी जुड़ें

घर के कंप्यूटर पर Tailscale की **Preferences** में [Run unattended](https://tailscale.com/docs/how-to/run-unattended) चालू करें। फिर Windows **Task Scheduler → Create Task** में उसी खाते से एक कार्य बनाएँ जिसके पास `home` फ़ोल्डर है।

1. **Run whether user is logged on or not** चुनें। **Triggers** में **At startup** चुनें और नेटवर्क तैयार होने के लिए थोड़ी देरी रखें।
2. **Actions → Start a program** में `(Get-Command pwsh).Source` से मिला पूरा पथ दें।
3. **Add arguments** में `-NoProfile -File "C:\Users\YOURNAME\AppData\Local\RemoteAccess\home\connect.ps1" -Mode Tailscale` लिखें। उदाहरण का पथ अपने असली पथ से बदलें। **Start in** में `home` फ़ोल्डर का पूरा पथ दें।
4. कार्य के चलने की समय सीमा हटाएँ और विफलता पर उसे फिर शुरू करने का विकल्प चुनें। कार्य सहेजें। पहले से चल रहे एजेंट को रोकें।
5. कंप्यूटर रीस्टार्ट करें और साइन इन किए बिना छोड़ दें। लैपटॉप को किसी दूसरे नेटवर्क से जोड़ें और चरण 5 में दिए गए केवल लैपटॉप वाले कमांड चलाएँ।

## हिंदी में लिखा प्रोग्राम कैसे काम करता है?

[session.bhash](../src/session.bhash) में `दूरसत्र` पढ़ें। `फलन` से फ़ंक्शन बनता है, `पूर्णांक` संख्या का प्रकार है, `यदि` शर्त जाँचता है और `लौटाओ` परिणाम देता है।

पहले `प्रमाणित` दोनों मशीनों की पहचान जाँचता है। उसके बाद ही `डेस्कटॉपजोड़ो` घर के कंप्यूटर पर Windows से कनेक्शन खोलता है। फिर `प्रवाह` दोनों दिशाओं में डेटा भेजता है। [tls.bhash](../src/tls.bhash) में `दूरछापजाँच` देखिए। यहाँ हिंदी में लिखी शर्त तय करती है कि दूसरी मशीन का प्रमाणपत्र उसी जोड़ी का है या नहीं।

आप चाहें तो [messages.json](../src/messages.json) में `दूरसंदेशप्रतीक्षा` का अंग्रेज़ी संदेश बदलकर `लैपटॉप की प्रतीक्षा है।\r\n` लिखें। फिर प्रोग्राम दोबारा बनाएँ। जाँच में मूल अंग्रेज़ी संदेश का मिलान होता है, इसलिए जाँच चलाने से पहले मूल संदेश वापस रखें।
