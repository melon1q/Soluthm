# Soluthm

**Soluthm** is a high-performance BMS player for Windows 10 and 11 (64-bit), currently in active development. It supports 5-key, 7-key, 10-key DP, 14-key DP, and 9-key PMS charts.

Import your BMS library, preview songs, and browse charts individually or use the **RANDOM** entry in a song folder to play a random chart. Adjust scroll speed, timing difficulty, and gauge settings to suit your play style. Use Practice or Auto Play to get familiar with a chart, and replay your highest EX score, latest play, fewest misses, or longest combo.

## Getting started

1. Download a Windows build from the [Soluthm releases page](https://github.com/melon1q/Soluthm/releases). The installer lets you choose song folders, a skin, and automatic or manual updates during setup. If you use the ZIP, extract it to a folder you can write to and keep `Soluthm.exe`, `SoluthmLauncher.exe`, and the `Assets` folder together.
2. Open `SoluthmLauncher.exe` to add folders under **Songs** or adjust display, audio, and BGA settings under **Others**, then select **Start Game**. You can also launch `Soluthm.exe` directly.
3. In-game, add folders from **SETTINGS > SYSTEM > Song Library** or drag them onto the game window. You can also place song folders inside `Songs` and press **F2** to rescan. Keep each chart, its audio, and its BGA files in their original folder structure.
4. Use **Up / Down** to select a chart and **Enter** to play. Use **Right / Left** to open or close folders. If a chart is missing from the list, press **1** until the key mode filter shows **ALL**.

Bring your own charts. The download contains no songs. Soluthm reads `.bms`, `.bme`, `.bml`, `.pms`, and `.bmson` charts in supported modes.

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

To change key bindings or audio levels, use **SETTINGS > KEY & INPUT** or **SETTINGS > SOUND** on the song select screen. Press **F6** on any game screen to save a PNG in the `screenshot` folder next to `Soluthm.exe`.

Under **SETTINGS > GAMEPLAY**, **BPM Guide** marks upcoming BPM changes and STOPs. Practice always shows the guide, and courses disable it. On charts with BPM changes, using the guide excludes the run from records and replays. **Show Hidden Notes** and **Mark Processed Notes** let you see hidden keysound notes and already judged tap notes before they reach the judgment line.

## Internet Ranking

Soluthm IR is self-hosted, and no server address is built into the download: you need one from an operator. Press **F11**, enter the HTTPS address and create an account or sign in (the password needs at least 15 characters). Use **F11** on song select to look up a chart, or on the result screen to submit your score; scores are never submitted automatically. Submitting a chart the server does not know sends the chart file to it for registration. See the [server and player guide (Korean)](tools/ir/cloudflare/README.md).

## Skins

Place your LR2 or beatoraja skin folder in `Theme`, then press **F12** to choose a skin for each screen. Soluthm supports compatible beatoraja `.json` and `.luaskin` skins. Use the launcher's **Skin** tab to select skins and adjust the options they expose, including file choices and offsets for beatoraja skins.

## Help

- [Compatibility, save locations, and logs (Korean)](docs/BetaREADME.md)
- [Report a bug](https://github.com/melon1q/Soluthm/issues)
