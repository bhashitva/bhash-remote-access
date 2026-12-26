param([string]$Destination = "$env:LOCALAPPDATA/RemoteAccess")
$ErrorActionPreference = 'Stop'
if (Test-Path -LiteralPath $Destination) { throw 'Choose a new directory for this device pair.' }
$binary = (Resolve-Path "$PSScriptRoot/../build/out/remote.exe").Path
$root = (New-Item -ItemType Directory -Path $Destination).FullName
$now = [DateTimeOffset]::UtcNow
$start = $now.AddDays(-1)
$expiry = $now.AddYears(1)
$hash = [Security.Cryptography.HashAlgorithmName]::SHA256
$padding = [Security.Cryptography.RSASignaturePadding]::Pkcs1
$caKey = [Security.Cryptography.RSA]::Create(2048)
try {
    $caRequest = [Security.Cryptography.X509Certificates.CertificateRequest]::new('CN=Remote Access Pair', $caKey, $hash, $padding)
    $caRequest.CertificateExtensions.Add([Security.Cryptography.X509Certificates.X509BasicConstraintsExtension]::new($true,$true,0,$true))
    $caRequest.CertificateExtensions.Add([Security.Cryptography.X509Certificates.X509KeyUsageExtension]::new('KeyCertSign, CrlSign',$true))
    $caRequest.CertificateExtensions.Add([Security.Cryptography.X509Certificates.X509SubjectKeyIdentifierExtension]::new($caRequest.PublicKey,$false))
    $ca = $caRequest.CreateSelfSigned($start, $expiry.AddDays(1))
    $devices = @{}
    foreach ($role in 'home','laptop') {
        $dir = (New-Item -ItemType Directory -Path "$root/$role").FullName
        $key = [Security.Cryptography.ECDsa]::Create([Security.Cryptography.ECCurve]::CreateFromFriendlyName("nistP256"))
        try {
            $name = "$role.remote.invalid"
            $request = [Security.Cryptography.X509Certificates.CertificateRequest]::new("CN=$name", $key, $hash)
            $request.CertificateExtensions.Add([Security.Cryptography.X509Certificates.X509BasicConstraintsExtension]::new($false,$false,0,$true))
            $request.CertificateExtensions.Add([Security.Cryptography.X509Certificates.X509KeyUsageExtension]::new('DigitalSignature',$true))
            $san = [Security.Cryptography.X509Certificates.SubjectAlternativeNameBuilder]::new()
            if ($role -eq 'home') {
                $san.AddDnsName($name)
                $request.CertificateExtensions.Add($san.Build())
            }
            $request.CertificateExtensions.Add([Security.Cryptography.X509Certificates.X509SubjectKeyIdentifierExtension]::new($request.PublicKey,$false))
            $request.CertificateExtensions.Add([Security.Cryptography.X509Certificates.X509AuthorityKeyIdentifierExtension]::CreateFromCertificate($ca,$true,$false))
            $usage = [Security.Cryptography.OidCollection]::new()
            $oid = if ($role -eq 'home') { '1.3.6.1.5.5.7.3.1' } else { '1.3.6.1.5.5.7.3.2' }
            $null = $usage.Add([Security.Cryptography.Oid]::new($oid))
            $request.CertificateExtensions.Add([Security.Cryptography.X509Certificates.X509EnhancedKeyUsageExtension]::new($usage,$false))
            $serial = [Security.Cryptography.RandomNumberGenerator]::GetBytes(16)
            $signer = [Security.Cryptography.X509Certificates.X509SignatureGenerator]::CreateForRSA($caKey,$padding)
            $devices[$role] = $request.Create($ca.SubjectName, $signer, $start, $expiry, $serial)
            [IO.File]::WriteAllBytes("$dir/device.key", $key.ExportECPrivateKey())
            [IO.File]::WriteAllBytes("$dir/device.der", $devices[$role].RawData)
            [IO.File]::WriteAllBytes("$dir/ca.der", $ca.RawData)
            Copy-Item $binary "$dir/remote.exe"
            Copy-Item "$PSScriptRoot/connect.ps1" "$dir/connect.ps1"
            Set-Content "$dir/role" $role -Encoding ascii
        } finally { $key.Dispose() }
    }
    [IO.File]::WriteAllBytes("$root/home/peer.sha256", $devices.laptop.GetCertHash($hash))
    [IO.File]::WriteAllBytes("$root/laptop/peer.sha256", $devices.home.GetCertHash($hash))
    Write-Output "Paired devices in $root. Certificates expire $($expiry.ToString('yyyy-MM-dd'))."
} finally {
    if ($ca) { $ca.Dispose() }
    $caKey.Dispose()
}
