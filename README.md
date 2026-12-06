# Soluthm

**Soluthm** is a high-performance BMS player for Windows 10 and 11 (64-bit), currently in active development. It supports 5-key, 7-key, 10-key DP, 14-key DP, and 9-key PMS charts.

Import your BMS library, preview songs, and switch between charts for the same track. Adjust scroll speed, timing difficulty, and gauge settings to suit your play style. Use Practice or Auto Play to get familiar with a chart, and replay your best or most recent run.

## Getting started

1. Download the Windows build from the [Soluthm releases page](https://github.com/melon1q/Soluthm/releases) and extract it to a folder you can write to. Keep `Soluthm.exe`, `SoluthmLauncher.exe`, and the `Assets` folder together.
2. Open `SoluthmLauncher.exe` to choose a resolution and display mode, then start the game. You can also launch `Soluthm.exe` directly.
3. Press **F2** on the song select screen and choose a song folder or the parent folder of your BMS library. You can also place song folders inside `Songs` and press **F5** to rescan. Keep each chart, its audio, and its BGA files in their original folder structure.
4. Use **Up / Down** to select a song and **Left / Right** to change charts, then press **Enter** to play. If a song is missing from the list, press **Tab** until the key mode filter shows **ALL**.

Bring your own charts. The download contains no songs. Soluthm reads `.bms`, `.bme`, `.bml`, `.pms`, and `.bmson` charts in supported modes.

## Controls

### Song select

| Key | Action |
| --- | --- |
| Up / Down | Select a song |
| Left / Right | Switch charts for the selected song |
| Enter | Play |
| Shift + Enter | Start Practice mode |
| Ctrl + Enter | Start Auto Play (run excluded from records) |
| Tab | Cycle the key mode filter (7K, 5K, 14K, 10K, PMS, ALL) |
| Space | Open settings |
| F2 / F5 | Add a song folder / Rescan the library |
| F6 / F7 | Replay your best run / Replay your most recent run |
| F11 | Open Internet Ranking for the selected chart |

### During play

| Key | Action |
| --- | --- |
| Left Shift | Scratch (default 7-key binding) |
| S / D / F / Space / J / K / L | Keys 1–7 (default 7-key bindings) |
| F1 / F2 | Decrease / Increase scroll speed |
| Esc | Pause |

To change key bindings or audio levels, press **Space** on the song select screen.

## Internet Ranking

Connect to a self-hosted Soluthm IR server with a participant token. Press **F11** on song select to look up a chart or on the result screen to submit your score. See the [server and player guide (Korean)](docs/InternetRanking.md).

## LR2 skins

Place your LR2 skin in the game's `Theme` folder, then select it on the skin selection screen.

## Help

- [Compatibility, save locations, and logs (Korean)](docs/BetaREADME.md)
- [Report a bug](https://github.com/melon1q/Soluthm/issues)
