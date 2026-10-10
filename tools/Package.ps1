param([string]$DestinationFolder = 'dist')
$ErrorActionPreference = 'Stop'
$projectRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$buildRoot = Join-Path $projectRoot 'build\Release'
$dist = Join-Path $projectRoot $DestinationFolder
$archive = Join-Path $projectRoot 'BmsPlayer-7plus1-Windows-x64.zip'
if (-not (Test-Path (Join-Path $buildRoot 'BmsPlayer.exe'))) { throw 'Release 빌드가 없습니다. 먼저 CMake 빌드를 실행하세요.' }
if (-not (Test-Path $dist)) { New-Item -ItemType Directory -Path $dist | Out-Null }
Copy-Item (Join-Path $buildRoot 'BmsPlayer.exe') $dist -Force
Copy-Item (Join-Path $projectRoot 'README.md') $dist -Force
Copy-Item (Join-Path $projectRoot 'Validation\Performance\RESULTS.md') (Join-Path $dist 'Performance.md') -Force
Copy-Item (Join-Path $buildRoot 'Samples') $dist -Recurse -Force
Copy-Item (Join-Path $projectRoot 'Fonts') $dist -Recurse -Force
Compress-Archive -Path (Join-Path $dist '*') -DestinationPath $archive -CompressionLevel Optimal -Update
Write-Output $dist
Write-Output $archive
