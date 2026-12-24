# Builds the public distribution folder (and optionally a ZIP and an NSIS setup exe) from the Release build.
# Whitelist only: nothing is copied unless it is listed here, so third-party skins in
# Assets/Skins or Theme, test executables, personal songs and settings never ship.
#
#   powershell -ExecutionPolicy Bypass -File tools/Package.ps1 -Zip -Installer
#
# Build first:  cmake --build Build-Release --config Release --target BmsPlayer SoluthmSkinEditor SoluthmMaintenance
# The launcher (SoluthmLauncher.exe) is not shipped since 0.5.5: its settings are in the game's settings window.
# Keep this file ASCII-only: Windows PowerShell 5.1 reads BOM-less scripts in the ANSI code page.
param(
    [string]$BuildFolder = 'Build-Release/Release',
    [string]$DestinationFolder = '',
    [switch]$Zip,
    [switch]$Installer,
    [string]$Makensis = ''
)
$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$buildRoot = [IO.Path]::GetFullPath((Join-Path $projectRoot $BuildFolder))

# Version: the single source is src/AppVersion.h.
$versionHeader = Get-Content -LiteralPath (Join-Path $projectRoot 'src/AppVersion.h') -Raw
if ($versionHeader -notmatch '#define\s+SOLUTHM_VERSION_TEXT\s+"([^"]+)"') { throw 'SOLUTHM_VERSION_TEXT not found in src/AppVersion.h.' }
$version = $Matches[1]
$packageName = "Soluthm-$version"
if (-not $DestinationFolder) { $DestinationFolder = "dist/$packageName" }
$destination = [IO.Path]::GetFullPath((Join-Path $projectRoot $DestinationFolder))

# Files taken from the build output (built, or copied there by post-build steps).
$buildFiles = @(
    'Soluthm.exe', 'Tools/Soluthm Skin Editor.exe', 'Assets/Licenses/FSR1-LICENSE.txt',
    'Assets/startup-splash.png',
    'Assets/Licenses/FreeType-Licenses.txt', 'Assets/Licenses/FreeType.txt', 'Assets/Licenses/NVIDIA-NVAPI.txt',
    'Assets/Licenses/PL_MPEG.txt', 'Assets/Licenses/RmlUi-Containers.txt', 'Assets/Licenses/RmlUi.txt',
    'Assets/Licenses/Signalsmith-Linear.txt', 'Assets/Licenses/Signalsmith-Stretch.txt', 'Assets/Licenses/Zlib.txt',
    'Assets/Licenses/Lua.txt', 'Assets/Licenses/ASIO-SDK.txt'
)
# License texts taken from the source tree: package path = source path.
$licenseFiles = @{
    'LICENSE.txt'                          = 'LICENSE'
    'Assets/Licenses/beatoraja-GPL-3.0.txt' = 'docs/licenses/beatoraja-GPL-3.0.txt'
}
# Folders taken from the source tree (git-tracked, so no leftovers from local experiments).
$sourceFolders = @('Assets/Fonts', 'Assets/Skins/DefaultSkin', 'Assets/Skins/Lr2Default', 'Assets/Songs/Soluthm Test')
# Meridian has a fixed set of assets; do not ship locally saved skin options or experiments.
$meridianFiles = @(
    'select.json', 'play7.json', 'decide.json', 'result.json',
    'img/bg.png', 'img/parts.png', 'img/nyc.jpg', 'img/play7-bg.png', 'img/play7-parts.png',
    'img/decide-nyc.jpg', 'img/decide-parts.png', 'img/result-parts.png'
) | ForEach-Object { "Assets/Skins/Meridian/$_" }
$uiFolder = 'Assets/UI'   # *.rml and *.rcss only
$readme = Join-Path $projectRoot 'docs/BetaREADME.md'

foreach ($relative in $buildFiles) {
    if (-not (Test-Path -LiteralPath (Join-Path $buildRoot $relative) -PathType Leaf)) {
        throw "Missing in build output: $relative. Build BmsPlayer and SoluthmSkinEditor (Release) first."
    }
}
foreach ($relative in $sourceFolders + $uiFolder) {
    if (-not (Test-Path -LiteralPath (Join-Path $projectRoot $relative) -PathType Container)) { throw "Missing source folder: $relative" }
}
foreach ($relative in $meridianFiles) {
    if (-not (Test-Path -LiteralPath (Join-Path $projectRoot $relative) -PathType Leaf)) { throw "Missing Meridian asset: $relative" }
}
if (-not (Test-Path -LiteralPath $readme -PathType Leaf)) { throw 'docs/BetaREADME.md is missing.' }
foreach ($relative in $licenseFiles.Values) {
    if (-not (Test-Path -LiteralPath (Join-Path $projectRoot $relative) -PathType Leaf)) { throw "Missing license file: $relative" }
}

# Refuse a stale build: every shipped exe must carry the version in src/AppVersion.h.
foreach ($exe in @('Soluthm.exe', 'Tools/Soluthm Skin Editor.exe')) {
    $actual = (Get-Item -LiteralPath (Join-Path $buildRoot $exe)).VersionInfo.ProductVersion
    if ($actual -ne $version) { throw "$exe has version '$actual', expected '$version'. Rebuild the Release targets." }
}

# The setup needs NSIS 3 (makensis) and the helper built from src/installer.
$helper = Join-Path $buildRoot 'Tools/SoluthmMaintenance.exe'
if ($Installer) {
    if (-not (Test-Path -LiteralPath $helper -PathType Leaf)) { throw 'Missing Tools/SoluthmMaintenance.exe. Build SoluthmMaintenance (Release) first.' }
    $helperVersion = (Get-Item -LiteralPath $helper).VersionInfo.ProductVersion
    if ($helperVersion -ne $version) { throw "SoluthmMaintenance.exe has version '$helperVersion', expected '$version'. Rebuild it." }
    if (-not $Makensis) {
        $command = Get-Command makensis.exe -ErrorAction SilentlyContinue
        if ($command) { $Makensis = $command.Source }
        else { $Makensis = Join-Path ${env:ProgramFiles(x86)} 'NSIS/makensis.exe' }
    }
    if (-not (Test-Path -LiteralPath $Makensis -PathType Leaf)) { throw 'makensis.exe not found. Install NSIS 3 or pass -Makensis <path>.' }
    $numbers = foreach ($part in 'MAJOR', 'MINOR', 'PATCH', 'BUILD') {
        if ($versionHeader -notmatch "#define\s+SOLUTHM_VERSION_$part\s+(\d+)") { throw "SOLUTHM_VERSION_$part not found in src/AppVersion.h." }
        $Matches[1]
    }
}

if (Test-Path -LiteralPath $destination) {
    throw "Destination already exists: $destination. Remove it or choose another -DestinationFolder."
}
New-Item -ItemType Directory -Path $destination | Out-Null

function Copy-Relative([string]$root, [string]$relative, [string]$output = $relative) {
    $target = Join-Path $destination $output
    New-Item -ItemType Directory -Force -Path (Split-Path $target -Parent) | Out-Null
    Copy-Item -LiteralPath (Join-Path $root $relative) -Destination $target
}
foreach ($relative in $buildFiles) {
    if ($relative -eq 'Tools/Soluthm Skin Editor.exe') {
        Copy-Relative $buildRoot $relative 'Soluthm Skin Editor.exe'
    } else {
        Copy-Relative $buildRoot $relative
    }
}
foreach ($folder in $sourceFolders) {
    $target = Join-Path $destination $folder
    New-Item -ItemType Directory -Force -Path (Split-Path $target -Parent) | Out-Null
    Copy-Item -LiteralPath (Join-Path $projectRoot $folder) -Destination $target -Recurse
}
foreach ($relative in $meridianFiles) { Copy-Relative $projectRoot $relative }
# These two older sounds stay in the source tree for local builds but are not distributed.
foreach ($name in 'click.mp3', 'songlistscroll.mp3') {
    $unshipped = Join-Path $destination "Assets/Skins/DefaultSkin/sounds/$name"
    if (Test-Path -LiteralPath $unshipped) { Remove-Item -LiteralPath $unshipped -Force }
}
New-Item -ItemType Directory -Force -Path (Join-Path $destination $uiFolder) | Out-Null
Get-ChildItem -LiteralPath (Join-Path $projectRoot $uiFolder) -File |
    Where-Object { $_.Extension -in '.rml', '.rcss' } |
    ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination (Join-Path $destination $uiFolder) }

foreach ($entry in $licenseFiles.GetEnumerator()) { Copy-Relative $projectRoot $entry.Value $entry.Key }
Copy-Item -LiteralPath $readme -Destination (Join-Path $destination 'README.txt')
$utf8Bom = New-Object System.Text.UTF8Encoding $true
New-Item -ItemType Directory -Path (Join-Path $destination 'Songs') | Out-Null
[IO.File]::WriteAllText((Join-Path $destination 'Songs/README.txt'),
    "Put your own BMS song folders here, or add a song folder from the game.`r`n", $utf8Bom)
New-Item -ItemType Directory -Path (Join-Path $destination 'Theme') | Out-Null
[IO.File]::WriteAllText((Join-Path $destination 'Theme/README.txt'),
    "Put LR2 or beatoraja skin folders you own here (for example Theme/MySkin/...). They appear in the skin select screen.`r`n", $utf8Bom)

# Final guard against anything that must not ship.
$skinDirs = @(Get-ChildItem -LiteralPath (Join-Path $destination 'Assets/Skins') -Directory | ForEach-Object Name)
$unexpectedSkins = @($skinDirs | Where-Object { $_ -notin 'DefaultSkin', 'Lr2Default', 'Meridian' })
if ($unexpectedSkins.Count) { throw "Unexpected skin folders in package: $($unexpectedSkins -join ', ')" }
$themeItems = @(Get-ChildItem -LiteralPath (Join-Path $destination 'Theme') -Force | Where-Object Name -ne 'README.txt')
if ($themeItems.Count) { throw 'Theme folder must ship empty (README only).' }
$forbidden = @(Get-ChildItem -LiteralPath $destination -Recurse -File | Where-Object {
    $_.Extension -in '.pdb', '.ilk', '.lib', '.obj', '.ini', '.dmp', '.log' -or
    ($_.Extension -eq '.exe' -and $_.Name -notin 'Soluthm.exe', 'Soluthm Skin Editor.exe')
})
if ($forbidden.Count) { throw "Forbidden files in package: $($forbidden.FullName -join ', ')" }
$songFiles = @(Get-ChildItem -LiteralPath (Join-Path $destination 'Songs') -Recurse -File | Where-Object Name -ne 'README.txt')
if ($songFiles.Count) { throw 'Songs folder must ship empty (README only).' }

$files = @(Get-ChildItem -LiteralPath $destination -Recurse -File)
$sizeMiB = [math]::Round((($files | Measure-Object Length -Sum).Sum) / 1MB, 1)
Write-Output "Package: $destination"
Write-Output "Version: $version, files: $($files.Count), size: $sizeMiB MiB"

if ($Zip) {
    $zipPath = Join-Path (Split-Path $destination -Parent) "$packageName.zip"
    if (Test-Path -LiteralPath $zipPath) { throw "ZIP already exists: $zipPath" }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::CreateFromDirectory($destination, $zipPath, [IO.Compression.CompressionLevel]::Optimal, $true)
    $zipMiB = [math]::Round((Get-Item -LiteralPath $zipPath).Length / 1MB, 1)
    Write-Output "ZIP: $zipPath ($zipMiB MiB)"
}

if ($Installer) {
    # The release asset the automatic update looks for: its name must stay SoluthmSetup-<version>.exe.
    $setupPath = Join-Path (Split-Path $destination -Parent) "SoluthmSetup-$version.exe"
    if (Test-Path -LiteralPath $setupPath) { throw "Setup already exists: $setupPath" }
    $script = Join-Path $projectRoot 'src/installer/Soluthm.nsi'
    $icon = Join-Path $projectRoot 'Assets/app-icon.ico'
    & $Makensis /INPUTCHARSET UTF8 /V2 /WX "/DVERSION=$version" "/DVERSION4=$($numbers -join '.')" `
        "/DPACKAGE=$destination" "/DHELPER=$([IO.Path]::GetFullPath($helper))" "/DICON=$([IO.Path]::GetFullPath($icon))" `
        "/DOUTFILE=$setupPath" ([IO.Path]::GetFullPath($script))
    if ($LASTEXITCODE -ne 0) { throw "makensis failed (exit $LASTEXITCODE)." }
    $setupMiB = [math]::Round((Get-Item -LiteralPath $setupPath).Length / 1MB, 1)
    Write-Output "Setup: $setupPath ($setupMiB MiB)"
}
