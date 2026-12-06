<#
.SYNOPSIS
    Deploys P.T.Xbox MSIX + signing certificate to an Xbox Series X|S in Retail Dev Mode via Xbox Device Portal REST API,
    optionally launches the title and streams live TCP logs from port 9000.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$XboxIp,
    [int]$PortalPort = 11443,
    [string]$MsixPath = "",
    [string]$CerPath = "",
    [string]$Username = "",
    [string]$Password = "",
    [switch]$Launch,
    [switch]$TailLogs,
    [int]$LogPort = 9000
)

$ErrorActionPreference = "Stop"
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path

if ($MsixPath -eq "") {
    $found = Get-ChildItem -Path (Join-Path $repoRoot "dist") -Filter "P.T.Xbox_*_x64.msix" -ErrorAction SilentlyContinue |
        Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if (-not $found) { throw "No MSIX found in dist/. Pass -MsixPath or run scripts/package-msix.ps1 first." }
    $MsixPath = $found.FullName
}
if ($CerPath -eq "") {
    $candCer = Join-Path (Split-Path $MsixPath -Parent) "PTPortDev.cer"
    if (-not (Test-Path $candCer)) { $candCer = Join-Path $repoRoot "certs\PTPortDev.cer" }
    if (Test-Path $candCer) { $CerPath = $candCer }
}

Add-Type -AssemblyName System.Net.Http
$handler = New-Object System.Net.Http.HttpClientHandler
$handler.ServerCertificateCustomValidationCallback = { param($req, $cert, $chain, $errs) return $true }
$client = New-Object System.Net.Http.HttpClient($handler)
$client.Timeout = [TimeSpan]::FromMinutes(15)

if ($Username -ne "") {
    $pair = "${Username}:${Password}"
    $b64 = [Convert]::ToBase64String([Text.Encoding]::ASCII.GetBytes($pair))
    $client.DefaultRequestHeaders.Authorization = New-Object System.Net.Http.Headers.AuthenticationHeaderValue("Basic", $b64)
}

$baseUrl = "https://${XboxIp}:${PortalPort}"
$pkgName = [System.IO.Path]::GetFileName($MsixPath)
Write-Host "[deploy-xbox] Uploading $pkgName to $baseUrl ..."

$multipart = New-Object System.Net.Http.MultipartFormDataContent
$msixStream = [System.IO.File]::OpenRead($MsixPath)
$msixContent = New-Object System.Net.Http.StreamContent($msixStream)
$multipart.Add($msixContent, $pkgName, $pkgName)

$cerStream = $null
if ($CerPath -ne "" -and (Test-Path $CerPath)) {
    $cerName = [System.IO.Path]::GetFileName($CerPath)
    $cerStream = [System.IO.File]::OpenRead($CerPath)
    $cerContent = New-Object System.Net.Http.StreamContent($cerStream)
    $multipart.Add($cerContent, $cerName, $cerName)
}

try {
    $uploadUri = "${baseUrl}/api/app/packagemanager/package?package=$([uri]::EscapeDataString($pkgName))"
    $resp = $client.PostAsync($uploadUri, $multipart).GetAwaiter().GetResult()
    if (-not $resp.IsSuccessStatusCode) {
        $body = $resp.Content.ReadAsStringAsync().GetAwaiter().GetResult()
        throw "Upload failed ($($resp.StatusCode)): $body"
    }

    Write-Host "[deploy-xbox] Waiting for Xbox Device Portal package registration..."
    for ($i = 0; $i -lt 180; $i++) {
        Start-Sleep -Seconds 1
        $stResp = $client.GetAsync("${baseUrl}/api/app/packagemanager/state").GetAwaiter().GetResult()
        if ($stResp.StatusCode -eq [System.Net.HttpStatusCode]::OK) {
            $json = $stResp.Content.ReadAsStringAsync().GetAwaiter().GetResult() | ConvertFrom-Json
            if (-not $json.Success) {
                throw "Xbox registration failed: $($json.Reason) (Code=$($json.Code))"
            }
            Write-Host "[deploy-xbox] Package registered cleanly on Xbox!"
            break
        }
    }
} finally {
    $msixStream.Dispose()
    if ($cerStream) { $cerStream.Dispose() }
}

if ($Launch) {
    $pkgs = ($client.GetAsync("${baseUrl}/api/app/packagemanager/packages").GetAwaiter().GetResult().Content.ReadAsStringAsync().GetAwaiter().GetResult() | ConvertFrom-Json).InstalledPackages
    $ptPkg = $pkgs | Where-Object { $_.PackageFullName -like "PTPort.Xbox*" } | Select-Object -First 1
    if ($ptPkg) {
        $appidB64 = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($ptPkg.PackageRelativeId))
        $pkgFull = [uri]::EscapeDataString($ptPkg.PackageFullName)
        $launchResp = $client.PostAsync("${baseUrl}/api/taskmanager/app?appid=${appidB64}&package=${pkgFull}", $null).GetAwaiter().GetResult()
        Write-Host "[deploy-xbox] Launch status: $($launchResp.StatusCode)"
    }
}

if ($TailLogs) {
    Write-Host "[deploy-xbox] Connecting to P.T. TCP log server at ${XboxIp}:${LogPort} (Ctrl+C to stop)..."
    Start-Sleep -Seconds 2
    $tcp = New-Object System.Net.Sockets.TcpClient
    $tcp.Connect($XboxIp, $LogPort)
    $reader = New-Object System.IO.StreamReader($tcp.GetStream(), [Text.Encoding]::UTF8)
    try {
        while (-not $reader.EndOfStream) {
            Write-Host $reader.ReadLine()
        }
    } finally {
        $reader.Dispose()
        $tcp.Dispose()
    }
}
