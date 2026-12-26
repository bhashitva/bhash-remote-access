# कंप्यूटर चालू होते ही होम एजेंट और VPS टनल शुरू करें

[English](STARTUP.md) · [स्थापना](INSTALL.hi.md) · [VPS की तैयारी](GATEWAY.hi.md) · [समस्या का समाधान](DEBUGGING.hi.md)

Windows में साइन इन करने से पहले ही Bhash Remote Access के दोनों हिस्से शुरू हो सकते हैं। **Bhash Remote Access - Home** घर के कंप्यूटर के स्थानीय पोर्ट 43489 पर कनेक्शन लेता है। **Bhash Remote Access - VPS** OpenSSH के ज़रिए VPS के स्थानीय पोर्ट 43489 से घर के एजेंट तक रिवर्स फ़ॉरवर्ड बनाता है। दोनों कार्य Windows के Local Service खाते से चलते हैं। लैपटॉप पर पहले की तरह स्क्रिप्ट चलाएँ।

## 1. मौजूदा कनेक्शन जाँचें

पहले [मैन्युअल कनेक्शन की जाँच](INSTALL.hi.md) पूरी करें। घर का कंप्यूटर साइन इन से पहले नेटवर्क से जुड़ना चाहिए और स्लीप में नहीं जाना चाहिए। घर की SSH कुंजी को Local Service खाते से बैच मोड में काम करना चाहिए। इसके लिए हर बार पासफ़्रेज़ डालने या किसी उपयोगकर्ता का SSH एजेंट खोलने की ज़रूरत नहीं होनी चाहिए। निजी कुंजी सुरक्षित रखें और [सीमित अधिकार वाला गेटवे खाता](GATEWAY.hi.md) इस्तेमाल करें।

RDP सत्र बंद करें और दोनों मैन्युअल स्क्रिप्ट Ctrl+C से रोकें। चरण 2 से 4 तक **घर के कंप्यूटर पर व्यवस्थापक के रूप में खोली गई एक ही PowerShell 7 विंडो** में चलाएँ। उस Windows खाते का इस्तेमाल करें जिसके पास `home` फ़ोल्डर है। अगर आप दूसरे व्यवस्थापक खाते से काम कर रहे हैं तो नीचे `$source` में मूल उपयोगकर्ता के `home` फ़ोल्डर का पूरा पथ दें।

अगर ये दोनों कार्य पहले से बने हैं तो सीधे चरण 5 पर जाएँ। अगर पहले एक ही स्क्रिप्ट से दोनों हिस्से चलाने वाला कार्य बनाया था तो नया सेटअप करने से पहले उसे रोककर अक्षम करें। दोनों सेटअप एक साथ चलने पर पोर्ट टकराएँगे।

## 2. सत्यापित गेटवे का पता पढ़ें

कमांड `known_hosts` की एक सत्यापित प्रविष्टि पढ़ते हैं। केवल होस्ट नाम या IPv4 पता होने पर पोर्ट 22 इस्तेमाल होता है। दूसरे पोर्ट के लिए `[gateway.example.org]:2222` जैसा प्रारूप होता है। दिखने वाला पता और पोर्ट VPS के कंसोल से मिलाएँ।

```powershell
$ErrorActionPreference = 'Stop'
$source = Join-Path $env:LOCALAPPDATA 'RemoteAccess\home'
$root = 'C:\ProgramData\BhashRemoteAccess'
$logs = Join-Path $root 'logs'
$homeTask = 'Bhash Remote Access - Home'
$vpsTask = 'Bhash Remote Access - VPS'
$files = 'remote.exe','ca.der','device.der','device.key','peer.sha256','gateway_key','known_hosts'
if (Test-Path -LiteralPath $root) { throw 'Existing installation. Check the tasks before proceeding.' }
foreach ($name in $homeTask,$vpsTask) {
    if (Get-ScheduledTask -TaskName $name -ErrorAction SilentlyContinue) { throw "Task already exists: $name" }
}
foreach ($file in $files) {
    if (!(Test-Path -LiteralPath "$source\$file" -PathType Leaf)) { throw "Missing: $file" }
}
$entry = @(Get-Content "$source\known_hosts" | Where-Object { $_ -match '^\s*[^#\s]' })
if ($entry.Count -ne 1) { throw 'Expected one verified VPS entry.' }
$gateway = ($entry[0].Trim() -split '\s+')[0]
$port = 22
if ($gateway -match '^\[([^\]]+)\]:(\d+)$') {
    $gateway = $Matches[1]
    $port = [int]$Matches[2]
}
if ($gateway -notmatch '^[a-zA-Z0-9][a-zA-Z0-9.-]*$' -or $port -lt 1 -or $port -gt 65535) {
    throw 'Check the VPS hostname and SSH port in known_hosts.'
}
"$gateway port $port"
```

## 3. सेवा की फ़ाइलें सुरक्षित रखें

नीचे दिया गया पथ ही इस्तेमाल करें। एजेंट के कमांड में ऐसा पथ चाहिए जिसमें खाली जगह न हो। SYSTEM और Administrators को पूरा नियंत्रण मिलता है। Local Service फ़ाइलें पढ़ और चला सकता है और `logs` में लिख सकता है। फ़ोल्डर की अनुमति तय करने के बाद केवल घर के कंप्यूटर की फ़ाइलें कॉपी करें। [Windows में फ़ाइल की अनुमतियाँ](https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/icacls)

```powershell
New-Item -ItemType Directory -Path $root | Out-Null
icacls.exe $root /inheritance:r /grant:r '*S-1-5-18:(OI)(CI)F' '*S-1-5-32-544:(OI)(CI)F' '*S-1-5-19:(OI)(CI)RX'
if ($LASTEXITCODE -ne 0) { throw 'Could not secure the agent folder.' }
New-Item -ItemType Directory -Path $logs | Out-Null
icacls.exe $logs /grant:r '*S-1-5-19:(OI)(CI)M'
if ($LASTEXITCODE -ne 0) { throw 'Could not set log permissions.' }
foreach ($file in $files) {
    Copy-Item -LiteralPath "$source\$file" -Destination "$root\$file"
}
icacls.exe "$root\gateway_key"
icacls.exe "$root\device.key"
icacls.exe $logs
```

जाँचें कि कुंजियों तक केवल इन तीन खातों या समूहों की पहुँच है और Local Service कुंजियों में लिख नहीं सकता। मूल जोड़ी को निजी रखें। आगे चलकर एजेंट को अपडेट करने के लिए `C:\ProgramData\BhashRemoteAccess` में प्रोग्राम बदलें।

## 4. दोनों स्टार्टअप कार्य बनाएँ

दोनों कार्य कंप्यूटर चालू होने पर बिना डेस्कटॉप सत्र के शुरू होते हैं। कोई कार्य विफल हो तो Windows एक मिनट बाद फिर कोशिश करता है। अधिकतम 999 प्रयास होते हैं। कार्य के चलने की समय सीमा नहीं है और एक ही कार्य की दूसरी प्रति शुरू नहीं होती। एजेंट अपने संदेश और त्रुटियाँ `logs\agent.log` में जोड़ता है। SSH की जानकारी `logs\ssh.log` में मिलती है। [Task Scheduler के सेवा खाते](https://learn.microsoft.com/en-us/powershell/module/scheduledtasks/new-scheduledtaskprincipal) · [OpenSSH के विकल्प](https://man.openbsd.org/ssh)

```powershell
$principal = New-ScheduledTaskPrincipal -UserId 'LOCALSERVICE' -LogonType ServiceAccount
$trigger = New-ScheduledTaskTrigger -AtStartup
$settings = New-ScheduledTaskSettingsSet -StartWhenAvailable -MultipleInstances IgnoreNew `
    -ExecutionTimeLimit ([TimeSpan]::Zero) -RestartCount 999 -RestartInterval (New-TimeSpan -Minutes 1)
$homeAction = New-ScheduledTaskAction -Execute "$env:WINDIR\System32\cmd.exe" `
    -Argument "/d /c $root\remote.exe home 127.0.0.1 >> $logs\agent.log 2>&1" -WorkingDirectory $root
$sshArgs = @(
    '-F none -N -T', "-p $port", "-i $root\gateway_key", "-E $logs\ssh.log"
    '-o IdentitiesOnly=yes -o BatchMode=yes -o StrictHostKeyChecking=yes'
    "-o UserKnownHostsFile=$root\known_hosts -o GlobalKnownHostsFile=none"
    '-o UpdateHostKeys=no -o ConnectTimeout=15 -o ExitOnForwardFailure=yes'
    '-o ServerAliveInterval=20 -o ServerAliveCountMax=3'
    '-R 127.0.0.1:43489:127.0.0.1:43489', "rdp-home@$gateway"
) -join ' '
$vpsAction = New-ScheduledTaskAction -Execute "$env:WINDIR\System32\OpenSSH\ssh.exe" `
    -Argument $sshArgs -WorkingDirectory $root
$common = @{ Principal = $principal; Trigger = $trigger; Settings = $settings }
Register-ScheduledTask -TaskName $homeTask -Action $homeAction @common
Register-ScheduledTask -TaskName $vpsTask -Action $vpsAction @common
```

दोनों कमांड के परिणाम में पंजीकृत कार्य दिखाई देना चाहिए। अगर बीच में त्रुटि आए तो दोबारा कोशिश करने से पहले Task Scheduler में देखें कि कौन सा कार्य बन चुका है। SSH में `-N -T` से बिना शेल के फ़ॉरवर्डिंग होती है और `-R` से रिवर्स फ़ॉरवर्ड बनता है। होस्ट कुंजी की सख़्त जाँच चालू रहती है। VPS का केवल SSH पोर्ट इंटरनेट से खुला होना चाहिए।

## 5. दोनों कार्य जाँचें

नए सेटअप में उसी व्यवस्थापक विंडो से दोनों कार्य एक बार शुरू करें। पहले से बने कार्यों के लिए **Task Scheduler → Task Scheduler Library** में उनकी स्थिति देखें। दोनों में **Running** और **At startup** ट्रिगर दिखना चाहिए।

```powershell
Start-ScheduledTask -TaskName $homeTask
Start-ScheduledTask -TaskName $vpsTask
Start-Sleep -Seconds 5
Get-ScheduledTask -TaskName $homeTask,$vpsTask | Select-Object TaskName,State
Get-NetTCPConnection -LocalAddress 127.0.0.1 -LocalPort 43489 -State Listen
Get-Content "$logs\agent.log" -Tail 10
if (Test-Path "$logs\ssh.log") { Get-Content "$logs\ssh.log" -Tail 10 }
```

`127.0.0.1:43489` पर एजेंट सुन रहा हो और लॉग में `Waiting for laptop.` दिखे। कोई त्रुटि न हो तो SSH लॉग खाली रह सकता है। अब **VPS पर** फ़ॉरवर्ड का दूसरा सिरा जाँचें।

```bash
sudo ss -ltnp 'sport = :43489'
```

VPS पर भी `127.0.0.1:43489` दिखना चाहिए। यह न दिखे तो `ssh.log`, SSH पोर्ट, सत्यापित होस्ट कुंजी और `rdp-home` की सार्वजनिक कुंजी जाँचें। दूसरी समस्याओं के लिए [जाँच के निर्देश](DEBUGGING.hi.md) देखें।

## 6. रीस्टार्ट के बाद जाँचें

घर का कंप्यूटर रीस्टार्ट करें और उसे Windows की साइन इन स्क्रीन पर छोड़ दें। नेटवर्क जुड़ने और ज़रूरत पड़ने पर SSH के दोबारा प्रयास के लिए थोड़ा समय दें। **लैपटॉप पर** PowerShell 7 से स्क्रिप्ट चलाएँ।

```powershell
Set-Location "$env:LOCALAPPDATA\RemoteAccess\laptop"
.\connect.ps1
```

कनेक्टर तैयार होने पर लैपटॉप पर दूसरी विंडो खोलकर Remote Desktop चलाएँ।

```powershell
mstsc.exe /v:127.0.0.1:43389 /prompt
```

घर के कंप्यूटर के RDP प्रमाणपत्र का फ़िंगरप्रिंट मिलाएँ और उसी कंप्यूटर के Windows खाते से साइन इन करें। Bhash टनल जुड़ने से दोनों मशीनों की पहचान की पुष्टि होती है। डेस्कटॉप दिखने पर Windows साइन इन की पुष्टि होती है।

जुड़ने के बाद घर के कंप्यूटर पर व्यवस्थापक विंडो में दोनों कार्यों का शुरू होने का समय और एजेंट के हाल के संदेश देखें।

```powershell
Get-ScheduledTaskInfo -TaskName 'Bhash Remote Access - Home','Bhash Remote Access - VPS' |
    Select-Object TaskName,LastRunTime,LastTaskResult
Get-Content 'C:\ProgramData\BhashRemoteAccess\logs\agent.log' -Tail 10
```

दोनों कार्य रीस्टार्ट के बाद और लैपटॉप के जुड़ने से पहले शुरू हुए होने चाहिए। अगर लैपटॉप से कनेक्शन न बने तो किसी कार्य को दोबारा शुरू करने से पहले VPS का पोर्ट और दोनों लॉग जाँचें।
