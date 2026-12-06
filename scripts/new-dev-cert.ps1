<#
.SYNOPSIS
    Creates a self-signed SHA-256 Code Signing certificate (.pfx + .cer) for Xbox Series X|S Dev Mode MSIX sideloading.
#>
[CmdletBinding()]
param(
    [string]$Subject = "CN=PTPortDev",
    [string]$OutDir = (Join-Path $PSScriptRoot "..\certs"),
    [string]$CertName = "PTPortDev",
    [string]$Password = "ptxboxdev",
    [switch]$KeepInStore
)

$ErrorActionPreference = "Stop"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDir = (Resolve-Path $OutDir).Path

$pfxPath = Join-Path $OutDir "$CertName.pfx"
$cerPath = Join-Path $OutDir "$CertName.cer"

# Pure .NET X.509 generation (works identically in PowerShell 7 pwsh and Windows PowerShell 5.1):
# BasicConstraints CA=false + DigitalSignature KeyUsage + Code Signing EKU (1.3.6.1.5.5.7.3.3),
# matching MakeAppx / SignTool / Xbox Device Portal AppX signature requirements.
$rsa = [System.Security.Cryptography.RSA]::Create(2048)
try {
    $dn = [System.Security.Cryptography.X509Certificates.X500DistinguishedName]::new($Subject)
    $req = [System.Security.Cryptography.X509Certificates.CertificateRequest]::new(
        $dn,
        $rsa,
        [System.Security.Cryptography.HashAlgorithmName]::SHA256,
        [System.Security.Cryptography.RSASignaturePadding]::Pkcs1
    )
    $req.CertificateExtensions.Add(
        [System.Security.Cryptography.X509Certificates.X509BasicConstraintsExtension]::new($false, $false, 0, $true)
    )
    $req.CertificateExtensions.Add(
        [System.Security.Cryptography.X509Certificates.X509KeyUsageExtension]::new(
            [System.Security.Cryptography.X509Certificates.X509KeyUsageFlags]::DigitalSignature, $true
        )
    )
    $ekuOids = [System.Security.Cryptography.OidCollection]::new()
    [void]$ekuOids.Add([System.Security.Cryptography.Oid]::new("1.3.6.1.5.5.7.3.3", "Code Signing"))
    $req.CertificateExtensions.Add(
        [System.Security.Cryptography.X509Certificates.X509EnhancedKeyUsageExtension]::new($ekuOids, $false)
    )
    $req.CertificateExtensions.Add(
        [System.Security.Cryptography.X509Certificates.X509SubjectKeyIdentifierExtension]::new($req.PublicKey, $false)
    )

    $notBefore = [System.DateTimeOffset]::UtcNow.AddMinutes(-5)
    $notAfter = [System.DateTimeOffset]::UtcNow.AddYears(5)
    $cert = $req.CreateSelfSigned($notBefore, $notAfter)

    [System.IO.File]::WriteAllBytes(
        $pfxPath,
        $cert.Export([System.Security.Cryptography.X509Certificates.X509ContentType]::Pfx, $Password)
    )
    [System.IO.File]::WriteAllBytes(
        $cerPath,
        $cert.Export([System.Security.Cryptography.X509Certificates.X509ContentType]::Cert)
    )
    $thumb = $cert.Thumbprint

    if ($KeepInStore) {
        $persistFlags = [System.Security.Cryptography.X509Certificates.X509KeyStorageFlags]::UserKeySet -bor
                        [System.Security.Cryptography.X509Certificates.X509KeyStorageFlags]::PersistKeySet
        $persisted = [System.Security.Cryptography.X509Certificates.X509Certificate2]::new($pfxPath, $Password, $persistFlags)
        $store = [System.Security.Cryptography.X509Certificates.X509Store]::new("My", "CurrentUser")
        $store.Open([System.Security.Cryptography.X509Certificates.OpenFlags]::ReadWrite)
        $store.Add($persisted)
        $store.Close()
    }
    $cert.Dispose()
} finally {
    $rsa.Dispose()
}

Write-Host "[new-dev-cert] Created signing certificate ($Subject, Thumbprint=$thumb)"
Write-Host "  PFX: $pfxPath"
Write-Host "  CER: $cerPath  (upload alongside the .msix in Xbox Device Portal)"
