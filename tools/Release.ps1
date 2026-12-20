# One command for a release: build the Release targets, then package the folder, ZIP and setup exe.
#
#   powershell -ExecutionPolicy Bypass -File tools\Release.ps1
#   powershell -ExecutionPolicy Bypass -File tools\Release.ps1 -Force    (replace this version's outputs)
#
# It does not commit, push or publish anything. The version comes from src/AppVersion.h.
# Keep this file ASCII-only: Windows PowerShell 5.1 reads BOM-less scripts in the ANSI code page.
param(
    [string]$BuildFolder = 'Build-Release',
    [string]$OutputRoot = 'dist',   # relative to the project folder
    [switch]$Force
)
$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
if ([IO.Path]::IsPathRooted($BuildFolder) -or [IO.Path]::IsPathRooted($OutputRoot)) {
    throw '-BuildFolder and -OutputRoot must be relative to the project folder.'
}
$buildPath = [IO.Path]::GetFullPath((Join-Path $projectRoot $BuildFolder))

# The version text and the four numbers are edited by hand, so make sure they agree.
$header = Get-Content -LiteralPath (Join-Path $projectRoot 'src/AppVersion.h') -Raw
if ($header -notmatch '#define\s+SOLUTHM_VERSION_TEXT\s+"([^"]+)"') { throw 'SOLUTHM_VERSION_TEXT not found in src/AppVersion.h.' }
$version = $Matches[1]
$numbers = @(foreach ($part in 'MAJOR', 'MINOR', 'PATCH', 'BUILD') {
    if ($header -notmatch "#define\s+SOLUTHM_VERSION_$part\s+(\d+)") { throw "SOLUTHM_VERSION_$part not found in src/AppVersion.h." }
    $Matches[1]
})
$core = @((($version -split '[-+]')[0]) -split '\.')
if ($core.Count -eq 3) { $core += '0' }
if (($core -join '.') -ne ($numbers -join '.')) {
    throw "src/AppVersion.h disagrees: VERSION_TEXT is '$version' but MAJOR.MINOR.PATCH.BUILD is $($numbers -join '.')."
}

# Fail before the build, not after it, when the outputs are already there.
$outputPath = Join-Path $projectRoot $OutputRoot
$folder = Join-Path $outputPath "Soluthm-$version"
$zip = Join-Path $outputPath "Soluthm-$version.zip"
$setup = Join-Path $outputPath "SoluthmSetup-$version.exe"
$existing = @($folder, $zip, $setup | Where-Object { Test-Path -LiteralPath $_ })
if ($existing.Count) {
    if (-not $Force) { throw "Outputs for $version already exist (use -Force to replace them):`n  $($existing -join "`n  ")" }
    # A package folder that was used to try the game may hold songs or skins: never delete those.
    foreach ($name in 'Songs', 'Theme') {
        $inside = Join-Path $folder $name
        if ((Test-Path -LiteralPath $inside) -and @(Get-ChildItem -LiteralPath $inside -Force | Where-Object Name -ne 'README.txt').Count) {
            throw "$inside holds your own files. Move them out, then run again."
        }
    }
}

# A running exe from the build folder cannot be replaced by the linker.
$running = @(Get-Process -Name 'Soluthm', 'Soluthm Skin Editor', 'SoluthmMaintenance' -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -and $_.Path.StartsWith("$buildPath\", [StringComparison]::OrdinalIgnoreCase) })
if ($running.Count) { throw "Close these first: $(($running | ForEach-Object ProcessName) -join ', ')" }

if ((Get-Command git -ErrorAction SilentlyContinue) -and (git -C $projectRoot status --porcelain)) {
    Write-Warning 'There are uncommitted changes. The package will include them.'
}

Write-Output "== Building Soluthm $version"
if (-not (Test-Path -LiteralPath (Join-Path $buildPath 'CMakeCache.txt'))) {
    cmake -S $projectRoot -B $buildPath -G 'Visual Studio 18 2026' -A x64
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed (exit $LASTEXITCODE)." }
}
cmake --build $buildPath --config Release --target BmsPlayer SoluthmSkinEditor SoluthmMaintenance --parallel 4
if ($LASTEXITCODE -ne 0) { throw "Build failed (exit $LASTEXITCODE)." }

# Old outputs are removed only after the build succeeded.
foreach ($path in $existing) { Remove-Item -LiteralPath $path -Recurse -Force }

Write-Output "== Packaging"
& (Join-Path $PSScriptRoot 'Package.ps1') -BuildFolder "$BuildFolder/Release" -DestinationFolder "$OutputRoot/Soluthm-$version" -Zip -Installer

Write-Output "== SHA-256 (paste into the release notes)"
foreach ($file in $setup, $zip) {
    Write-Output "$((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash.ToLowerInvariant())  $(Split-Path $file -Leaf)"
}
