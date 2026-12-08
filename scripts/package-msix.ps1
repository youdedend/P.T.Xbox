<#
.SYNOPSIS
    Audits, stages VCLibs UWP CRT DLLs, packs, and signs P.T.Xbox_<version>_x64.msix for Xbox Series X|S Dev Mode.
#>
[CmdletBinding()]
param(
    [string]$BuildDir = "build-uwp",
    [ValidateSet("Release", "RelWithDebInfo", "Debug")]
    [string]$Config = "Release",
    [string]$OutDir = "dist",
    [string]$GameDataDir = "",
    [string]$PfxPath = "",
    [string]$PfxPassword = "ptxboxdev",
    [switch]$SkipBuild,
    [switch]$SkipShaderCountCheck,
    [switch]$NoSign
)

$ErrorActionPreference = "Stop"
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path

function Find-WindowsKitTool([string]$ToolName) {
    $kitsRoot = "${env:ProgramFiles(x86)}\Windows Kits\10\bin"
    if (Test-Path $kitsRoot) {
        $candidates = Get-ChildItem -Path $kitsRoot -Directory |
            Where-Object { $_.Name -match '^10\.0\.\d+\.0$' } |
            Sort-Object { [version]$_.Name } -Descending
        foreach ($dir in $candidates) {
            $exe = Join-Path $dir.FullName "x64\$ToolName"
            if (Test-Path $exe) { return $exe }
        }
    }
    $cmd = Get-Command $ToolName -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw "Could not find $ToolName in Windows 10/11 SDK."
}

function Copy-UwpVcLibs([string]$StageDir, [string]$BuildConfig) {
    $flavor = if ($BuildConfig -eq "Debug") { "Debug" } else { "Retail" }
    $wantDebug = ($BuildConfig -eq "Debug")
    $required = @("vccorlib140_app.dll", "msvcp140_app.dll", "vcruntime140_app.dll", "vcruntime140_1_app.dll")
    $searchRoots = @(
        "${env:ProgramFiles(x86)}\Microsoft SDKs\Windows Kits\10\ExtensionSDKs\Microsoft.VCLibs\14.0\Appx\$flavor\x64",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Enterprise\VC\Redist\MSVC",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Community\VC\Redist\MSVC",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\BuildTools\VC\Redist\MSVC"
    )
    foreach ($root in $searchRoots) {
        if (-not (Test-Path $root)) { continue }
        $appx = Get-ChildItem -Path $root -Filter "Microsoft.VCLibs*.appx" -Recurse -ErrorAction SilentlyContinue |
            Where-Object {
                ($_.Name -match '\.x64\.' -or $_.FullName -match '[\\/]x64[\\/]') -and
                (($_.Name -match 'Debug' -or $_.FullName -match '[\\/]Debug[\\/]') -eq $wantDebug)
            } |
            Select-Object -First 1
        if ($appx) {
            $tmpZip = Join-Path ([System.IO.Path]::GetTempPath()) ("pt_vclibs_" + [guid]::NewGuid().ToString("N") + ".zip")
            $tmpDir = Join-Path ([System.IO.Path]::GetTempPath()) ("pt_vclibs_" + [guid]::NewGuid().ToString("N"))
            Copy-Item $appx.FullName $tmpZip -Force
            Expand-Archive -Path $tmpZip -DestinationPath $tmpDir -Force
            Get-ChildItem -Path $tmpDir -Filter "*_app.dll" -Recurse | ForEach-Object {
                Copy-Item $_.FullName (Join-Path $StageDir $_.Name) -Force
            }
            Remove-Item $tmpZip -Force -ErrorAction SilentlyContinue
            Remove-Item $tmpDir -Recurse -Force -ErrorAction SilentlyContinue
            $missing = @($required | Where-Object { -not (Test-Path (Join-Path $StageDir $_)) })
            if ($missing.Count -gt 0) {
                Write-Host "[package-msix] UWP VCLibs package $($appx.Name) is missing: $($missing -join ', '); checking other runtime sources"
            } else {
                Write-Host "[package-msix] Bundled required UWP VCLibs ($flavor x64) from $($appx.Name)"
                return
            }
        }
    }

    # Newer hosted Windows runners may have the Retail Store VCLibs framework installed but no
    # Microsoft.VCLibs*.appx in the SDK or VS redist trees. Package the app-local *_app.dll files
    # directly from that installed framework as a fallback; never substitute the Retail CRT for a
    # Debug build, which needs the matching debug runtime.
    if (-not $wantDebug) {
        $windowsApps = Join-Path $env:ProgramFiles "WindowsApps"
        $installedPattern = Join-Path $windowsApps "Microsoft.VCLibs.140.00_*_x64__8wekyb3d8bbwe"
        $installedPackages = @(Get-ChildItem -Path $installedPattern -Directory -ErrorAction SilentlyContinue |
            Sort-Object {
                $versionMatch = [regex]::Match($_.Name, '^Microsoft\.VCLibs\.140\.00_(?<version>[^_]+)_x64__8wekyb3d8bbwe$')
                if ($versionMatch.Success) {
                    try { [version]$versionMatch.Groups['version'].Value } catch { [version]'0.0' }
                } else {
                    [version]'0.0'
                }
            } -Descending)
        foreach ($package in $installedPackages) {
            $packageDlls = @(Get-ChildItem -Path $package.FullName -Filter "*_app.dll" -File -Recurse -ErrorAction SilentlyContinue)
            $available = @($packageDlls | ForEach-Object { $_.Name } | Sort-Object -Unique)
            $missing = @($required | Where-Object { $_ -notin $available })
            if ($missing.Count -eq 0) {
                foreach ($dll in $packageDlls) {
                    Copy-Item $dll.FullName (Join-Path $StageDir $dll.Name) -Force
                }
                Write-Host "[package-msix] Bundled required UWP VCLibs (Retail x64) from installed Store framework $($package.Name)"
                return
            }
            Write-Host "[package-msix] Installed VCLibs package $($package.Name) is missing: $($missing -join ', '); trying an older installed version"
        }
    }

    throw "[package-msix] Microsoft.VCLibs.x64.14.00.appx not found and no usable installed Store VCLibs package was available; refusing to produce a package without bundled UWP CRT runtime DLLs."
}

$absBuildDir = if ([System.IO.Path]::IsPathRooted($BuildDir)) { $BuildDir } else { Join-Path $repoRoot $BuildDir }
if (-not $SkipBuild) {
    if (-not (Test-Path (Join-Path $absBuildDir "CMakeCache.txt"))) {
        & cmake -S $repoRoot -B $absBuildDir -G "Visual Studio 17 2022" -A x64 `
            -DCMAKE_SYSTEM_NAME=WindowsStore -DCMAKE_SYSTEM_VERSION=10.0 -DPT_XBOX_UWP=ON
        if ($LASTEXITCODE -ne 0) { throw "CMake configure failed ($LASTEXITCODE)" }
    }
    & cmake --build $absBuildDir --config $Config --target pt --parallel
    if ($LASTEXITCODE -ne 0) { throw "CMake build failed ($LASTEXITCODE)" }
}

$stageDir = Join-Path $absBuildDir "AppxStage"
$ptExe = Join-Path $stageDir "pt.exe"
if (-not (Test-Path $ptExe)) {
    throw "Staged executable not found at $ptExe"
}

$manifestFile = Join-Path $stageDir "AppxManifest.xml"
if (-not (Test-Path $manifestFile)) {
    $pkgManifest = Join-Path $stageDir "Package.appxmanifest"
    if (Test-Path $pkgManifest) {
        Move-Item -Path $pkgManifest -Destination $manifestFile -Force
    } else {
        Copy-Item -Path (Join-Path $repoRoot "uwp\Package.appxmanifest") -Destination $manifestFile -Force
    }
}

# Every CI package version is strictly greater than previous signed builds, preserving
# LocalState during Xbox in-place updates. Keep the checked-in manifest version for local builds.
if ($env:GITHUB_RUN_NUMBER -match '^\d+$') {
    $runNumber = [int]$env:GITHUB_RUN_NUMBER
    if ($runNumber -gt 65535) { throw "GitHub run number $runNumber exceeds the MSIX version component limit." }
    $packageVersion = "1.1.$runNumber.0"
    $manifestXml = [System.Xml.XmlDocument]::new()
    $manifestXml.PreserveWhitespace = $true
    $manifestXml.Load($manifestFile)
    $manifestXml.Package.Identity.SetAttribute("Version", $packageVersion)
    $manifestXml.Save($manifestFile)
    Write-Host "[package-msix] Stamped CI package version $packageVersion (GitHub run $runNumber)"
}

if ($GameDataDir -ne "") {
    if (-not (Test-Path $GameDataDir)) { throw "GameDataDir does not exist: $GameDataDir" }
    $destGame = Join-Path $stageDir "game"
    New-Item -ItemType Directory -Force -Path $destGame | Out-Null
    Copy-Item -Path (Join-Path $GameDataDir "*") -Destination $destGame -Recurse -Force
}

$auditArgs = @((Join-Path $repoRoot "scripts\audit-uwp-imports.py"), $ptExe, "--stage-dir", $stageDir)
if (-not $SkipShaderCountCheck) {
    $auditArgs += @("--expect-shader-count", "66")
}
& python @auditArgs
if ($LASTEXITCODE -ne 0) {
    throw "AppContainer PE/Stage audit failed ($LASTEXITCODE)"
}

Copy-UwpVcLibs -StageDir $stageDir -BuildConfig $Config

$manifestXml = [System.Xml.XmlDocument]::new()
$manifestXml.Load($manifestFile)
$pkgVersion = $manifestXml.Package.Identity.Version

$absOutDir = if ([System.IO.Path]::IsPathRooted($OutDir)) { $OutDir } else { Join-Path $repoRoot $OutDir }
New-Item -ItemType Directory -Force -Path $absOutDir | Out-Null
$msixPath = Join-Path $absOutDir "P.T.Xbox_${pkgVersion}_x64.msix"

$makeAppx = Find-WindowsKitTool "makeappx.exe"
& $makeAppx pack /v /o /d $stageDir /p $msixPath
if ($LASTEXITCODE -ne 0) {
    throw "makeappx.exe pack failed ($LASTEXITCODE)"
}

if (-not $NoSign) {
    $secretPfx = $env:XBOX_CERT_PFX_BASE64
    $secretPassword = $env:XBOX_CERT_PFX_PASSWORD
    $hasSecretPfx = -not [string]::IsNullOrWhiteSpace($secretPfx)
    $hasSecretPassword = -not [string]::IsNullOrWhiteSpace($secretPassword)
    if ($hasSecretPfx -ne $hasSecretPassword) {
        throw "Set both XBOX_CERT_PFX_BASE64 and XBOX_CERT_PFX_PASSWORD, or neither to use the stable repository dev certificate."
    }

    $temporaryPfx = $null
    $signingCert = $null
    try {
        if ($hasSecretPfx) {
            $temporaryPfx = Join-Path ([System.IO.Path]::GetTempPath()) ("pt_xbox_sign_" + [guid]::NewGuid().ToString("N") + ".pfx")
            $pfxBytes = [System.Convert]::FromBase64String(($secretPfx -replace '\s', ''))
            [System.IO.File]::WriteAllBytes($temporaryPfx, $pfxBytes)
            $PfxPath = $temporaryPfx
            $PfxPassword = $secretPassword
            Write-Host "[package-msix] Using XBOX_CERT_PFX_BASE64 signing secret"
        } elseif ([string]::IsNullOrWhiteSpace($PfxPath)) {
            $PfxPath = Join-Path (Join-Path $repoRoot "uwp") "dev-signing.pfx"
            $PfxPassword = "ptxboxdev"
            Write-Host "[package-msix] Using stable repository Xbox Dev Mode signing identity"
        }

        if (-not (Test-Path $PfxPath)) { throw "Signing PFX not found: $PfxPath" }
        $keyFlags = [System.Security.Cryptography.X509Certificates.X509KeyStorageFlags]::Exportable -bor `
                    [System.Security.Cryptography.X509Certificates.X509KeyStorageFlags]::EphemeralKeySet
        $signingCert = [System.Security.Cryptography.X509Certificates.X509Certificate2]::new($PfxPath, $PfxPassword, $keyFlags)
        if (-not $signingCert.HasPrivateKey) { throw "Signing PFX does not contain a private key." }
        if ($signingCert.GetNameInfo([System.Security.Cryptography.X509Certificates.X509NameType]::SimpleName, $false) -ne "PTPortDev") {
            throw "Signing certificate subject must match the MSIX Publisher CN=PTPortDev."
        }
        $cerPath = Join-Path $absOutDir "PTPortDev.cer"
        [System.IO.File]::WriteAllBytes(
            $cerPath,
            $signingCert.Export([System.Security.Cryptography.X509Certificates.X509ContentType]::Cert)
        )

        $signTool = Find-WindowsKitTool "signtool.exe"
        & $signTool sign /v /fd SHA256 /f $PfxPath /p $PfxPassword $msixPath
        if ($LASTEXITCODE -ne 0) {
            throw "signtool.exe sign failed ($LASTEXITCODE)"
        }
    } finally {
        if ($signingCert) { $signingCert.Dispose() }
        if ($temporaryPfx -and (Test-Path $temporaryPfx)) {
            Remove-Item $temporaryPfx -Force -ErrorAction SilentlyContinue
        }
    }
}

Write-Host "[package-msix] Packaged MSIX ready: $msixPath"
