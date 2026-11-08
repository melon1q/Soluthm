<#
.SYNOPSIS
  Launch SevenMania with an A/B presentation label for presentation-diagnostics.csv.
.DESCRIPTION
  -Variant labels the run (CSV "variant" column). HUD/overlay regions are uploaded whole
  every frame by default. -SkipUnchanged opts into skipping unchanged uploads
  (SEVENMANIA_SKIP_UNCHANGED_UPLOADS=1) and appends "+skip-hud-upload" to the label.
  -VblankPacing aligns frame starts to DWM vblanks (VSync, or a cap at 1x/2x.. the refresh);
  -VblankLeadUs sets how early before the vblank a frame starts (default 2000).
  -FrameLatency sets the output queue depth (default 1; 2 adds one refresh of latency).
  -NoInputBenchmark plays without input: every note MISS, keysounds at note time, BGA and
  notes rendered normally, gauge never fails, no play record is saved, keeps running when the
  window loses focus ("BENCH · NO INPUT" badge at the top-left).
  Close any running BmsPlayer first: switches are read once at startup.
  Each switch is appended to the CSV variant label automatically.
  FPS mode (VSYNC / cap 240 / cap 600) is the in-game setting and is recorded separately.
.EXAMPLE
  .\tools\Start-PresentVariant.ps1 -Variant full
  .\tools\Start-PresentVariant.ps1 -Variant skip -SkipUnchanged
  .\tools\Start-PresentVariant.ps1 -Variant pace -VblankPacing
  .\tools\Start-PresentVariant.ps1 -Variant pace -VblankPacing -FrameLatency 2
#>
param(
    [Parameter(Mandatory)][string]$Variant,
    [switch]$SkipUnchanged,
    [switch]$VblankPacing,
    [switch]$NoInputBenchmark,
    [ValidateRange(200, 8000)][int]$VblankLeadUs = 2000,
    [ValidateRange(1, 3)][int]$FrameLatency = 1,
    [string]$Exe
)
$root = Split-Path -Parent $PSScriptRoot
if (-not $Exe) { $Exe = Join-Path $root 'build-rmlui-song-list\Release\BmsPlayer.exe' }
if (-not (Test-Path $Exe)) { throw "BmsPlayer.exe not found: $Exe" }
$env:SEVENMANIA_DIAG_VARIANT = $Variant
$env:SEVENMANIA_SKIP_UNCHANGED_UPLOADS = if ($SkipUnchanged) { '1' } else { '0' }
$env:SEVENMANIA_VBLANK_PACING = if ($VblankPacing) { '1' } else { '0' }
$env:SEVENMANIA_VBLANK_LEAD_US = "$VblankLeadUs"
$env:SEVENMANIA_FRAME_LATENCY = "$FrameLatency"
$env:SEVENMANIA_NO_INPUT_BENCHMARK = if ($NoInputBenchmark) { '1' } else { '0' }
Start-Process -FilePath $Exe -WorkingDirectory (Split-Path -Parent $Exe)
Write-Host "Started $Exe  variant=$Variant  skip-unchanged=$($env:SEVENMANIA_SKIP_UNCHANGED_UPLOADS)  vblank=$($env:SEVENMANIA_VBLANK_PACING) lead=${VblankLeadUs}us  latency=$FrameLatency  noinput=$($env:SEVENMANIA_NO_INPUT_BENCHMARK)"
