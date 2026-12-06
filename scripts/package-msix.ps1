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
    $searchRoots = @(
        "${env:ProgramFiles(x86)}\Microsoft SDKs\Windows Kits\10\ExtensionSDKs\Microsoft.VCLibs\14.0\Appx\$flavor\x64",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Enterprise\VC\Redist\MSVC",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Community\VC\Redist\MSVC",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\BuildTools\VC\Redist\MSVC"
    )
    $wantDebug = ($BuildConfig -eq "Debug")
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
            $required = @("vccorlib140_app.dll", "msvcp140_app.dll", "vcruntime140_app.dll", "vcruntime140_1_app.dll")
            $missing = @($required | Where-Object { -not (Test-Path (Join-Path $StageDir $_)) })
            if ($missing.Count -gt 0) {
                throw "[package-msix] UWP VCLibs package $($appx.Name) did not stage required runtime DLLs: $($missing -join ', ')"
            }
            Write-Host "[package-msix] Bundled required UWP VCLibs ($flavor x64) from $($appx.Name)"
            return
        }
    }
    throw "[package-msix] Microsoft.VCLibs.x64.14.00.appx not found; refusing to produce a package without bundled UWP CRT runtime DLLs."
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

$manifestFile = Join-Path $stageDir "AppxManifest.xml"
if (-not (Test-Path $manifestFile)) {
    $pkgManifest = Join-Path $stageDir "Package.appxmanifest"
    if (Test-Path $pkgManifest) {
        Move-Item -Path $pkgManifest -Destination $manifestFile -Force
    } else {
        Copy-Item -Path (Join-Path $repoRoot "uwp\Package.appxmanifest") -Destination $manifestFile -Force
    }
}
[xml]$manifestXml = Get-Content $manifestFile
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
    if ($PfxPath -eq "") {
        $certDir = Join-Path $repoRoot "certs"
        $defaultPfx = Join-Path $certDir "PTPortDev.pfx"
        if (-not (Test-Path $defaultPfx)) {
            & (Join-Path $PSScriptRoot "new-dev-cert.ps1") -OutDir $certDir -Password $PfxPassword
        }
        $PfxPath = $defaultPfx
        $cerSrc = Join-Path $certDir "PTPortDev.cer"
        if (Test-Path $cerSrc) {
            Copy-Item $cerSrc (Join-Path $absOutDir "PTPortDev.cer") -Force
        }
    }
    $signTool = Find-WindowsKitTool "signtool.exe"
    & $signTool sign /v /fd SHA256 /f $PfxPath /p $PfxPassword $msixPath
    if ($LASTEXITCODE -ne 0) {
        throw "signtool.exe sign failed ($LASTEXITCODE)"
    }
}

Write-Host "[package-msix] Packaged MSIX ready: $msixPath"
