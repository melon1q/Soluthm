<#
.SYNOPSIS
  Launch SevenMania with an A/B presentation label for presentation-diagnostics.csv.
.DESCRIPTION
  -Variant labels the run (CSV "variant" column). -FullHudUpload restores the previous
  always-upload HUD/overlay behaviour (SEVENMANIA_SKIP_UNCHANGED_UPLOADS=0) and appends
  "+full-hud-upload" to the label automatically.
  FPS mode (VSYNC / cap 240 / cap 600) is the in-game setting and is recorded separately.
.EXAMPLE
  .\tools\Start-PresentVariant.ps1 -Variant skip
  .\tools\Start-PresentVariant.ps1 -Variant full -FullHudUpload
#>
param(
    [Parameter(Mandatory)][string]$Variant,
    [switch]$FullHudUpload,
    [string]$Exe
)
$root = Split-Path -Parent $PSScriptRoot
if (-not $Exe) { $Exe = Join-Path $root 'build-rmlui-song-list\Release\BmsPlayer.exe' }
if (-not (Test-Path $Exe)) { throw "BmsPlayer.exe not found: $Exe" }
$env:SEVENMANIA_DIAG_VARIANT = $Variant
$env:SEVENMANIA_SKIP_UNCHANGED_UPLOADS = if ($FullHudUpload) { '0' } else { '1' }
Start-Process -FilePath $Exe -WorkingDirectory (Split-Path -Parent $Exe)
Write-Host "Started $Exe  variant=$Variant  skip-unchanged=$($env:SEVENMANIA_SKIP_UNCHANGED_UPLOADS)"
