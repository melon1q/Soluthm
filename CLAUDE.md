# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

Windows-only (MSVC, Win32, D3D11/WASAPI) C++20 BMS rhythm-game player, product name "Soluthm" (binary/target `BmsPlayer`). Docs and commit/summary language is Korean; `docs/Soluthm-Project-Guide.md` is the map to all detailed reports.

## Testing policy: keep it minimal

Requested by the user on 2026-11-29; mirrors `AGENTS.md` and overrides any other verification guidance here.

- The default check is a successful Release build of the deliverable `BmsPlayer`. Update the deliverable before spending time on tests.
- Beyond the build, pick only the one or two tests that directly cover the change and run each once. If none applies, or only docs changed, skip testing and say so.
- Unless the user asks: no full `ctest` run, no repeated runs of the same test, no re-running with the change reverted for comparison, and no root-causing failures that look unrelated.
- GUI tests that open windows, and new checking tools, only when the user asks for them.
- If a test fails or is flaky, stop investigating: report what was and was not verified and let the user decide.

## Build and test

The commands below are a reference; the testing policy above decides what to actually run.

```powershell
git submodule update --init --recursive      # third_party/RmlUi and freetype are required by default
cmake -S . -B Build-Release -G "Visual Studio 18 2026" -A x64
cmake --build Build-Release --config Release --target BmsPlayer --parallel 4
ctest --test-dir Build-Release -C Release --output-on-failure
```

- Single test: `ctest --test-dir Build-Release -C Release -R BmsJudgementTests --output-on-failure`. Each test is its own executable target (`Bms*Tests`, `Soluthm*Tests`) defined in `CMakeLists.txt`/`cmake/*.cmake`; build the target first (`--target BmsJudgementTests`) since `--target BmsPlayer` alone does not build tests.
- `EXCLUDE_FROM_ALL` targets (`BmsPlayerProfile`, `BmsRenderTests`, `BmsPerformanceExperiment`, `BmsGameplayProfile`, `BmsOutputCadenceProfile`, …) are diagnostics/profiling and must be built explicitly.
- No linter is configured; the compiler runs `/W4 /permissive-`.
- Release builds use the Rust song-selection static lib (pinned in `rust-toolchain.toml`); Debug falls back to the C++ implementation (CRT mismatch), so behavior must stay equivalent across both.
- Options (defaults): `BMS_ENABLE_RUST_SONG_SELECTION` ON, `BMS_USE_RUST_BACKEND` OFF (experimental Rust parser helpers, not the default parser), `BMS_ENABLE_RMLUI*` ON, `BMS_HYBRID_RENDERER` ON, `BMS_ENABLE_NVIDIA_REFLEX` ON, `BMS_USE_TRACY/MIMALLOC/ONETBB` OFF. The many `build-*` directories are old experiment caches whose options may differ from source defaults — check `CMakeCache.txt` before trusting one.

## Repo rules (from AGENTS.md)

- `Build-Release/` is the main (deliverable) build folder as of 2026-11-18: the user-facing exe is `Build-Release/Release/BmsPlayer.exe`, built there in Release config — update the deliverable only there, and don't create feature-named executables. `build-rmlui-song-list/` is FROZEN as of 2026-11-09: do not build into it or overwrite its `BmsPlayer.exe`. If the deliverable exe is locked by a running process, do not kill it or ship under another name — tell the user. Scratch build dirs and test exes are exempt.
- Small edits: don't auto-commit. Medium+ work (features, structural or multi-file changes): after implementing and verifying, commit only the related changes. Check `git status` and the staged diff first; never commit build outputs, distribution ZIPs, personal song folders (`Songs/`), or temp test output.
- Summarize what you changed in the reply.
- Deployment/upload/push/release target: the only GitHub repository is https://github.com/melon1q/Soluthm. Never push or publish to any other repository (e.g. the old `BMS-Emulator`); check `git remote -v` before pushing.

## Architecture

Flow: song folders → `SongIndexWorker`/`SongCatalog`/`SongLibrary` (index + metadata cache) → `BmsParser` / `BmsonParser` into a common `Chart` → `SongSelection` (grouping, sorting, difficulty variants) → Win32 select host + RmlUi rows → `PlaybackLoadState` staged async load → `AudioEngine` + BGA layers + judgement/gauge → `CompositionPresenter` (D3D11) or GDI fallback → result screen → back to selection.

Things that require reading several files to understand:

- **`src/Main.cpp` (~6.4k lines) is the host.** It owns the Win32 message loop and the select/prepare/play/pause/result state machine. Much of it is split into `.inl` files (`PlaybackLoading.inl`, `PlaybackLoadRuntime.inl`, `Settings*.inl`, `SkinApplicationHost.inl`, `SongIntroHost.inl`, `LaneSeparator.inl`, …) that are textually included into it, not separate translation units. Keep changes scoped; avoid unrelated refactors there.
- **Header-heavy design.** Most subsystems (`Judgement.h`, `GrooveGauge.h`, `BgaTimeline.h`, `FramePacer.h`, `SettingsController.h`, …) are header-only so each test executable compiles just what it needs; only a few (`AudioEngine.cpp`, `SystemResources.cpp`, `BmsParser.cpp`, `Launcher.cpp`, `src/skin/*`, `src/editor/*`) are compiled units, and tests that touch them list those sources explicitly.
- **Rust/C++ boundary.** `rust/song_selection` exposes a fixed-width C ABI (`BmsSongSelectionAbi.h`, UTF-8 pointer+length, opaque handles, caller-owned output buffers); `src/SongSelectionRust.cpp` adapts it. Win32 stays authoritative for input/focus/scroll; Rust holds only the grouping/sort/selection model. See `docs/RustSongSelectionFfiContract.md`.
- **RmlUi is display-only.** `Assets/UI/*.rml/.rcss` + `RmlSongListRenderer`/`RmlSettingsHost` draw rows and settings; selection state and input are not owned by RmlUi. Settings have a native fallback path.
- **Skins.** `.semaskin` packages are loaded by `src/skin/` (data, bindings, layout, animation, `SkinRenderer`); `src/editor/` is the in-repo skin editor. A skin may replace only some screens — the engine still draws the rest. Default skin: `Assets/Skins/DefaultSkin/`; format in `docs/SoluthmSkinFormat-v1.md`.
- **Playback loading** is a generation-numbered, cancellable staged pipeline (`PlaybackLoadState/Job/Worker`); library-only metadata charts may be fully re-parsed before play. Respect cancel/generation checks and resource ownership when touching it.
- **Timing/metrics vocabulary matters:** update FPS ≠ draw FPS ≠ Present submit interval ≠ real output FPS; DirectComposition toggle ≠ `BMS_HYBRID_RENDERER`; "GPU rendering" on still leaves BGA scaling/layering, HUD, and backbuffer upload on the CPU.

## Performance work

Past measurements (see `docs/frame_bottleneck_analysis.md`, `HybridUploadOptimization-2026-11-02.md`) found input/judgement/audio-lock cost negligible; text cache misses and BGA frame copy/upload were stronger bottleneck candidates. Compare only same binary + chart + seed + settings + input replay, repeated in alternating order, judged on P99/P99.9/1% Low rather than average FPS; don't sum nested scopes or call CPU API time "GPU time". Dated reports describe that moment's commit/exe, not the current build. Measurement scripts live in `tools/` (PowerShell/Python); output goes to `Validation/` or `PerformanceSamples/`, which are artifacts, not source.

## Working-tree caveats

The tree is often dirty with in-flight work and untracked artifacts (`Validation/`, `PerformanceSamples/`, `GitHub-Upload/`, `.vs/`, `dist-trial/`, `build-*`). Don't assume the checked-out files match HEAD or the deployed exe. Config lives at `%APPDATA%\BmsPlayer\keybindings.ini`; personal songs go in `Songs/` next to the exe and must never be committed.

Once all development work is complete, check your changes as the testing policy above describes and commit them to your current working branch. Next, check for differences between your branch and the `main` branch of the original repository, and report whether a merge is possible. If any conflicts arise, propose a solution. Do not merge into the original branch or overwrite existing work without prior approval. At the end of your final report, be sure to indicate the status as either "[머지 필요함]" or "[머지 완료]."