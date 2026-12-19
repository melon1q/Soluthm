<#
.SYNOPSIS
  Launch Soluthm with an A/B presentation label for presentation-diagnostics.csv.
.DESCRIPTION
  Every switch is read once at startup (close any running BmsPlayer first) and is appended
  to the CSV "variant" label automatically. FPS mode (VSYNC / cap 240 / cap 600) is the
  in-game setting and is recorded separately.

  Upload
    -SkipUnchanged      skip unchanged HUD/overlay uploads (default off; measured worse)
  Pacing
    -CapPacing On|Off   FPS caps at a refresh multiple start each frame before a vblank (default On)
    -VsyncPacing        same alignment in VSync mode (default off)
    -NoReadyWake        VSync+aligned: do NOT fall back to ready-signal painting when the
                        output queue is still busy (default: fallback on)
    -VblankPacing       legacy: turn both cap and VSync alignment on
    -VblankLeadUs N     how early before the vblank a frame starts (default 2000)
    -FrameLatency N     output queue depth (default 1; 2 adds one refresh of latency)
  Notes
    -GpuNotes           built-in gear: draw notes on the GPU and upload the gear column in bands, each
                        only when it changes (default off; not measured yet)
    -DirectBackbuffer   Beatoraja play skin: draw into the back buffer, without the full-screen copy
                        (default off; not measured yet)
  BGA
    -BgaGpuScale        upload plain full-screen BGA stills at source resolution and scale
                        them on the GPU (default off)
    -NoVideoNv12        upload BGA video as RGB again (NV12 GPU conversion is the default;
                        -VideoNv12 is accepted and keeps the default)
  Diagnostics
    -ProfileRendering   record GPU timestamps, process GPU utilization and DXGI memory usage
    -RawStallClassifier with aligned pacing, keep the old loop-stall threshold (1.0x interval)
  Benchmark
    -NoInputBenchmark   every note MISS, keysounds at note time, BGA/notes rendered, no miss
                        layer, gauge never fails, no record saved, keeps running without focus
                        ("BENCH · NO INPUT · n/N" badge at the top-left)
    -BenchRepeat N      with -NoInputBenchmark: the chart you start is played N times in a row
                        (default 2, 0 = off), then the game closes itself
    -NoBenchExit        stay open after the last benchmark play
.EXAMPLE
  .\tools\Start-PresentVariant.ps1 -Variant base -CapPacing Off -NoInputBenchmark
  .\tools\Start-PresentVariant.ps1 -Variant pace -NoInputBenchmark
  .\tools\Start-PresentVariant.ps1 -Variant vsync -VsyncPacing -NoInputBenchmark
  .\tools\Start-PresentVariant.ps1 -Variant vsync -VsyncPacing -NoReadyWake -NoInputBenchmark
#>
param(
    [Parameter(Mandatory)][string]$Variant,
    [switch]$SkipUnchanged,
    [ValidateSet('On', 'Off')][string]$CapPacing = 'On',
    [switch]$VsyncPacing,
    [switch]$NoReadyWake,
    [switch]$VblankPacing,
    [switch]$RawStallClassifier,
    [switch]$ProfileRendering,
    [switch]$BgaGpuScale,
    [switch]$GpuNotes,
    [switch]$DirectBackbuffer,
    [switch]$VideoNv12,
    [switch]$NoVideoNv12,
    [switch]$NoInputBenchmark,
    [ValidateRange(0, 100)][int]$BenchRepeat = 2,
    [switch]$NoBenchExit,
    [ValidateRange(200, 8000)][int]$VblankLeadUs = 2000,
    [ValidateRange(1, 3)][int]$FrameLatency = 1,
    [string]$Exe
)
$root = Split-Path -Parent $PSScriptRoot
if (-not $Exe) { $Exe = Join-Path $root 'Build-Release\Release\Soluthm.exe' }
if (-not (Test-Path -LiteralPath $Exe -PathType Leaf)) { throw "Soluthm executable not found: $Exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
$on = { param($value) if ($value) { '1' } else { '0' } }
Remove-Item Env:SOLUTHM_VBLANK_PACING -ErrorAction SilentlyContinue
$env:SOLUTHM_DIAG_VARIANT = $Variant
$env:SOLUTHM_SKIP_UNCHANGED_UPLOADS = & $on $SkipUnchanged
$env:SOLUTHM_CAP_VBLANK_PACING = & $on ($VblankPacing -or $CapPacing -eq 'On')
$env:SOLUTHM_VSYNC_VBLANK_PACING = & $on ($VblankPacing -or $VsyncPacing)
$env:SOLUTHM_VSYNC_READY_WAKE = & $on (-not $NoReadyWake)
$env:SOLUTHM_ALIGNED_STALL_CLASSIFIER = & $on (-not $RawStallClassifier)
$env:SOLUTHM_PROFILE_RENDERING = & $on $ProfileRendering
$env:SOLUTHM_VBLANK_LEAD_US = "$VblankLeadUs"
$env:SOLUTHM_FRAME_LATENCY = "$FrameLatency"
$env:SOLUTHM_BGA_GPU_SCALE = & $on $BgaGpuScale
$env:SOLUTHM_GPU_NOTES = & $on $GpuNotes
$env:SOLUTHM_DIRECT_BACKBUFFER = & $on $DirectBackbuffer
$env:SOLUTHM_VIDEO_NV12 = & $on (-not $NoVideoNv12)
$env:SOLUTHM_NO_INPUT_BENCHMARK = & $on $NoInputBenchmark
$env:SOLUTHM_BENCH_REPEAT = "$BenchRepeat"
$env:SOLUTHM_BENCH_EXIT = & $on (-not $NoBenchExit)
Start-Process -FilePath $Exe -WorkingDirectory (Split-Path -Parent $Exe)
Write-Host ("Started $Exe`n  variant=$Variant  cap-vblank=$($env:SOLUTHM_CAP_VBLANK_PACING)  vsync-vblank=$($env:SOLUTHM_VSYNC_VBLANK_PACING)" +
    "  ready-wake=$($env:SOLUTHM_VSYNC_READY_WAKE)  lead=${VblankLeadUs}us  latency=$FrameLatency" +
    "`n  skip-unchanged=$($env:SOLUTHM_SKIP_UNCHANGED_UPLOADS)  aligned-stall-classifier=$($env:SOLUTHM_ALIGNED_STALL_CLASSIFIER)  bga-gpu-scale=$($env:SOLUTHM_BGA_GPU_SCALE)  gpu-notes=$($env:SOLUTHM_GPU_NOTES)  direct-backbuffer=$($env:SOLUTHM_DIRECT_BACKBUFFER)  video-nv12=$($env:SOLUTHM_VIDEO_NV12)  noinput=$($env:SOLUTHM_NO_INPUT_BENCHMARK) repeat=$BenchRepeat exit=$($env:SOLUTHM_BENCH_EXIT)")
