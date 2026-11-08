<#
.SYNOPSIS
  Launch SevenMania with an A/B presentation label for presentation-diagnostics.csv.
.DESCRIPTION
  -Variant labels the run (CSV "variant" column). HUD/overlay regions are uploaded whole
  every frame by default. -SkipUnchanged opts into skipping unchanged uploads
  (SEVENMANIA_SKIP_UNCHANGED_UPLOADS=1) and appends "+skip-hud-upload" to the label.
  FPS mode (VSYNC / cap 240 / cap 600) is the in-game setting and is recorded separately.
.EXAMPLE
  .\tools\Start-PresentVariant.ps1 -Variant full
  .\tools\Start-PresentVariant.ps1 -Variant skip -SkipUnchanged
#>
param(
    [Parameter(Mandatory)][string]$Variant,
    [switch]$SkipUnchanged,
    [string]$Exe
)
$root = Split-Path -Parent $PSScriptRoot
if (-not $Exe) { $Exe = Join-Path $root 'build-rmlui-song-list\Release\BmsPlayer.exe' }
if (-not (Test-Path $Exe)) { throw "BmsPlayer.exe not found: $Exe" }
$env:SEVENMANIA_DIAG_VARIANT = $Variant
$env:SEVENMANIA_SKIP_UNCHANGED_UPLOADS = if ($SkipUnchanged) { '1' } else { '0' }
Start-Process -FilePath $Exe -WorkingDirectory (Split-Path -Parent $Exe)
Write-Host "Started $Exe  variant=$Variant  skip-unchanged=$($env:SEVENMANIA_SKIP_UNCHANGED_UPLOADS)"
