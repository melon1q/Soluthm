# Soluthm

**Soluthm** is a high-performance BMS player for Windows 10 and 11 (64-bit), currently in active development. It supports 5-key, 7-key, 10-key DP, 14-key DP, 9-key PMS, 4-key, 6-key, 8-key (`#4K` / `#6K` / `#8K`), and 24-key keyboard (bmson) charts.

Import your BMS library, preview songs, and browse charts individually or use the **RANDOM** entry in a song folder to play a random chart. Adjust scroll speed, timing difficulty, and gauge settings to suit your play style. Use Practice or Auto Play to get familiar with a chart, and replay your highest EX score, latest play, fewest misses, or longest combo.

[초기 설정 마법사, 설정 검색, 오디오 출력, 리플레이와 커스텀 코스 안내](docs/PlayOptions.md)

## Getting started

1. Download a Windows build from the [Soluthm releases page](https://github.com/melon1q/Soluthm/releases). The installer lets you choose song folders, a skin, and automatic or manual updates during setup. If you use the ZIP, extract it to a folder you can write to and keep `Soluthm.exe` and the `Assets` folder together.
2. Launch `Soluthm.exe`. Press **F1** to add song folders or adjust display, audio, and BGA settings. No separate launcher is included since 0.5.5.
3. To register a song folder in place, use **SETTINGS > SONG LIBRARY**. On the song select screen, drop a song or skin file, its folder, or a ZIP, 7z, RAR or TAR archive onto the game window to copy it into `Songs` or `Theme`. Dropping an individual chart or skin file also copies its containing folder so shared assets stay together. Imported songs are indexed automatically. Select imported LR2 and beatoraja skins from skin settings. You can also place song folders inside `Songs` and press **F2** to rescan.
4. Use **Up / Down** to select a chart and **Enter** to play. Use **Right / Left** to open or close folders. If a chart is missing from the list, press **1** until the key mode filter shows **ALL**.

Bring your own charts. The download contains only two test songs, in the **Soluthm Test** folder: **Audio Check** plays beeps to confirm your sound output, and **Judge Timing** is a metronome chart that suggests a timing offset if you hit consistently early or late. Soluthm reads `.bms`, `.bme`, `.bml`, `.pms`, and `.bmson` charts in supported modes.

To practise part of a chart, open **Chart > Chart Preview**, drag across the bars on the lanes, then click **Practice This Section** or press **Enter**. After the run, the practice setup lets you play the same section again.

During a replay, **Left / Right** seeks by 5 seconds, **Page Up / Page Down** moves back or forward by 30 seconds, and **Home** restarts the replay. **Ctrl + Left / Right** seeks to the previous or next measure marker when the chart supplies them.

In **Settings > Graphics > BGA**, choose the chart BGA, a universal image or looping video, a live key viewer with per-key press counts, or a webcam preview in the skin's BGA area. The key viewer can keep counts between songs for the current session. The webcam is active only during manual play while the game is focused. Configure the output before starting a chart.

## Controls

Soluthm uses beatoraja-style controls. **Q** is START and **W** is SELECT. Song select uses the 7-key layout in every key mode.

### Song select

| Key | Action |
| --- | --- |
| Up / Down | Move through the list |
| Enter / Right | Open a folder or play the selected chart |
| Left | Close the current folder or change sorting at the root |
| Key 1 / 3 / 5 / 7 (Z / X / C / V by default) | Play / Practice / Auto Play / Replay |
| Key 6 (F by default) or number 4 | Cycle through available replay slots |
| Number 1 | Cycle the key mode filter |
| Number 6 | Open key configuration |
| F1 | Open settings |
| F2 | Rescan the library |
| F3 | Toggle resource usage on song select, or undo edits on the LR2 key configuration screen |
| F5 | Open or close the performance profiler (any screen) |
| F11 | Open Internet Ranking for the selected chart |
| F12 | Open skin selection |

### During play

| Key | Action |
| --- | --- |
| Left Shift / Left Ctrl | Scratch A / B (default 7-key bindings) |
| Z / S / X / D / C / F / V | Keys 1–7 (default 7-key bindings) |
| START + odd / even key | Decrease / Increase scroll speed |
| START + scratch / Up / Down / mouse wheel | Adjust lane cover |
| Esc or START + SELECT (hold for 1 second) | End the run |

To change key bindings or audio levels, use **SETTINGS > INPUT** or **SETTINGS > AUDIO** on the song select screen. Press **F6** on any game screen to save a PNG in the `screenshot` folder next to `Soluthm.exe`.

Under **SETTINGS > GAMEPLAY**, **BPM Guide** marks upcoming BPM changes and STOPs. Practice always shows the guide, and courses disable it. On charts with BPM changes, using the guide excludes the run from records and replays. **Show Hidden Notes** and **Mark Processed Notes** let you see hidden keysound notes and already judged tap notes before they reach the judgment line.

## Per-chart play options

On song select, the **채보 (Chart)** menu saves the current play options for the selected chart, loads them again (both list the options in a window), and resets (removes) what was saved; resetting leaves the options in use unchanged. A chart has one slot: saving replaces it. It holds the gauge (with gauge auto shift), lane, DP and auto scratch options, the scroll speed (hi-speed fix, speed and green number), lane cover, hidden cover, BPM guide, LN mode, and the NO MINE, LEGACY NOTE, EXPAND JUDGE, JUDGE AREA, EX NOTE, EX LONG NOTE and 7KEY trainer options. Options are applied only when you load them, and stay in effect until you change them.

## Library tools

The **도구 (Tools)** menu of the top menu bar works on the whole song library from song select.

- **BMS 무결성 검사 (BMS Integrity Check)** parses every chart again and lists unplayable charts, missing sounds and images, and chart errors. Only one branch of a `#RANDOM` chart is checked.
- **중복 채보 관리 (Duplicate Charts)** groups byte-identical chart files. Selected copies go to the Recycle Bin; sounds and folders stay, and at least one file of each group is kept.

## Discord Rich Presence

**F1 → 일반(General) → Discord Rich Presence**에서 켜면 Discord 데스크톱 앱의 활동에 선곡·플레이·결과 등의 화면 상태와 플레이 중인 곡 제목이 표시됩니다. 기본값은 꺼짐입니다. Discord의 활동 공유 설정이 켜져 있어야 다른 사람에게 표시됩니다.

## Internet Ranking

Soluthm IR is self-hosted, and no server address is built into the download: you need one from an operator. Press **F11**, enter the HTTPS address and create an account or sign in (the password needs at least 15 characters). Use **F11** on song select to look up a chart, or on the result screen to submit your score; automatic submission is off by default and can be turned on in the IR settings (every eligible result, cleared results only, or new records only). Submitting a chart the server does not know sends the chart file to it for registration. See the [server and player guide (Korean)](tools/ir/cloudflare/README.md).

## Skins

Place your LR2 or beatoraja skin folder in `Theme`, then press **F12** to choose a skin for each screen. Soluthm supports compatible beatoraja `.json` and `.luaskin` skins. The same screen lists the options a skin exposes, including file choices and offsets for beatoraja skins.

## Help

The **도움말 (Help)** menu of the top menu bar has **사용 가이드 (User Guide)**, a short in-game guide to setup, controls, playing and settings, and **Soluthm 정보 (About Soluthm)**, with the version, license and the open-source components used.

- [Compatibility, save locations, and logs (Korean)](docs/BetaREADME.md)
- [Report a bug](https://github.com/melon1q/Soluthm/issues)
