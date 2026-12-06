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

# BasicConstraints 2.5.29.19 = empty (End-Entity, CA=false) + Code Signing EKU 1.3.6.1.5.5.7.3.3
# Required by MakeAppx / SignTool / Xbox Device Portal AppX signature validation.
$cert = New-SelfSignedCertificate `
    -Type Custom `
    -Subject $Subject `
    -KeyUsage DigitalSignature `
    -FriendlyName "P.T. Xbox Dev Mode Signing Certificate" `
    -CertStoreLocation "Cert:\CurrentUser\My" `
    -KeyAlgorithm RSA `
    -KeyLength 2048 `
    -HashAlgorithm SHA256 `
    -TextExtension @(
        "2.5.29.37={text}1.3.6.1.5.5.7.3.3",
        "2.5.29.19={text}"
    ) `
    -NotAfter (Get-Date).AddYears(5)

$secPwd = ConvertTo-SecureString -String $Password -Force -AsPlainText
Export-PfxCertificate -Cert $cert -FilePath $pfxPath -Password $secPwd | Out-Null
Export-Certificate -Cert $cert -FilePath $cerPath | Out-Null

$thumb = $cert.Thumbprint
if (-not $KeepInStore) {
    Remove-Item -Path "Cert:\CurrentUser\My\$thumb" -Force -ErrorAction SilentlyContinue
}

Write-Host "[new-dev-cert] Created signing certificate ($Subject, Thumbprint=$thumb)"
Write-Host "  PFX: $pfxPath"
Write-Host "  CER: $cerPath  (upload alongside the .msix in Xbox Device Portal)"
