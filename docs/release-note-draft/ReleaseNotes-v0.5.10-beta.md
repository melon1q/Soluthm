# Soluthm v0.5.10-beta

Since v0.5.9-beta: new 4K, 6K, 8K and 24KEY modes, a regrouped settings window with dark and light themes, audio output device selection, custom courses, IR rival G-BATTLE, and wider BMZ / beatoraja skin support.

## New features

### Key modes
- **4K / 6K / 8K**: BMS files with a `#4K`, `#6K` or `#8K` line are now played in that mode. Each has its own key profile and beatoraja play skin slot.
- **24KEY**: bmson charts with `mode_hint: keyboard-24k` can be played with 24 keys and a two-way wheel. Keyboard input only (no MIDI).

### Play
- **Replay auto save**: choose a rule for each of slots 1–4 (better EX score, clear lamp, BP, max combo, any of these, or always) from **Game → 판정 · 리플레이 자동 저장**. All are off by default. A matching play overwrites that slot.
- **FAST/SLOW threshold** (1–500 ms) in the same window, to also show timing on PGREATs that are off by more than the value.
- **Custom courses**: **Play → 커스텀 코스 제작**. Search, drag charts into order, and save up to 10 courses of 32 charts.
- **IR rival G-BATTLE**: play against a rival's best EX score from IR (`@name` or `best` as the F7 target with DP option G-BATTLE).
- **Auto judge calibration**: after a song, choose whether the suggestion changes audio latency, note display or judge timing.

### Settings and windows
- **Ten settings categories**, with Quick Settings on top. Custom Random is now under Gameplay.
- **Settings search** (**Ctrl+F**), with defaults, changed values and per-item reset.
- **Setup wizard** on first launch: keys, song folders, skin. Run it again from **F1 → General**.
- **Dark / light window theme** in **F1 → General → Window Theme**. Dark is the default.
- The F7 play tools window now follows your language (Korean, English, Japanese).

### Audio
- **Output device selection** in **F1 → Audio**: Windows default, a specific WASAPI device (shared or exclusive) or an ASIO driver, plus an automatic buffer size.
- **Device recovery**: if the default device changes or the output fails during play, the game pauses so you can continue.

### Skins
- Skin lists are tagged **[LR2]**, **[beatoraja]** or **[BMZ]**.
- More BMZ and beatoraja values are connected: today's statistics, FLOATING, lane arrangement, per-key judgements, table and target names, and coloured panels.

## Improvements

- The settings skin page opens much faster with many skins (about 4.3 s → 0.11 s with 271 skins in our test).
- Note positions change smoothly when you change the scroll speed during play.
- S-RANDOM avoids reusing a lane within 40 ms where possible.
- Loading shows the current step and elapsed time; replays show which lanes are being pressed.
- Clearer sliders and scroll bar in settings.

## Fixes

- Plays with realtime judge auto-adjust are now submitted to IR.
- Skins with two options of the same name (such as Luxez-Flat) no longer disappear from the skin list.
- A Lua skin that failed to load (for example while its folder was still being copied) is read again.
- LR2 skins saved as UTF-8 with BOM, or with indented commands, now load correctly.
- beatoraja skins: file pickers can now select folders.

## Good to know

- **The first launch after updating reads your whole song library once again**, so it takes longer. Older replays of `#4K` / `#6K` / `#8K` charts no longer match.
- The new key modes have been checked by build and automated tests, **not yet by hand on real charts**. Please report problems.
- Some new windows and menu items are still in Korean only.
- G-BATTLE plays are not saved to your records or submitted to IR.

## Install and update

- Installer: `SoluthmSetup-0.5.10-beta.exe`. Portable package: `Soluthm-0.5.10-beta.zip`.

SHA-256:

```
<hash>  SoluthmSetup-0.5.10-beta.exe
<hash>  Soluthm-0.5.10-beta.zip
```

---

# Soluthm v0.5.10-beta (한국어)

v0.5.9-beta 이후 4K·6K·8K·24KEY 모드, 새로 나눈 설정창과 다크·라이트 테마, 오디오 출력 장치 선택, 커스텀 코스, IR 라이벌 G-BATTLE을 추가하고 BMZ·beatoraja 스킨 지원을 넓혔습니다.

## 새 기능

### 키 모드
- **4K / 6K / 8K**: `#4K`, `#6K`, `#8K` 줄이 있는 BMS를 해당 모드로 플레이합니다. 모드마다 키 설정과 beatoraja 플레이 스킨 슬롯이 따로 있습니다.
- **24KEY**: `mode_hint: keyboard-24k`인 bmson을 건반 24개와 휠 위·아래로 플레이합니다. 키보드 입력만 지원합니다(MIDI 미지원).

### 플레이
- **리플레이 자동 저장**: **게임 → 판정 · 리플레이 자동 저장**에서 슬롯 1~4의 조건(EX SCORE, 클리어 램프, BP, 최대 콤보 갱신, 하나라도 갱신, 항상)을 정합니다. 기본값은 모두 꺼짐이며, 조건에 맞으면 그 슬롯을 덮어씁니다.
- **FAST/SLOW 추가 표시 기준**(1~500ms): 같은 창에서 정하면, 기준 이상 어긋난 PGREAT에도 표시합니다.
- **커스텀 코스**: **플레이 → 커스텀 코스 제작**에서 채보를 검색해 끌어다 순서를 정하고, 최대 32곡짜리 코스를 10개까지 저장합니다.
- **IR 라이벌 G-BATTLE**: F7 타깃에 `@라이벌` 또는 `best`를 지정하고 DP 옵션을 G-BATTLE로 두면 IR의 라이벌 최고 EX SCORE와 겨룹니다.
- **자동 판정 보정**: 곡이 끝난 뒤 제안을 오디오 지연·노트 표시·판정 시점 중 어디에 적용할지 고릅니다.

### 설정과 창
- 설정을 **10개 분류**로 다시 나눴습니다(빠른 설정은 맨 위). 커스텀 랜덤은 **플레이** 분류로 옮겼습니다.
- **설정 검색**(**Ctrl+F**): 기본값과 변경한 값을 보고, 항목별로 되돌립니다.
- **초기 설정 마법사**: 첫 실행에서 키 → 곡 폴더 → 스킨 순으로 안내합니다. **F1 → 일반**에서 다시 열 수 있습니다.
- **다크·라이트 창 테마**: **F1 → 일반 → 창 테마**. 기본값은 다크입니다.
- F7 플레이 도구 창이 설정 언어(한국어·영어·일본어)를 따릅니다.

### 오디오
- **출력 장치 선택**: **F1 → 오디오**에서 Windows 기본 출력, 개별 WASAPI 장치(공유·독점), ASIO 드라이버를 고릅니다. 버퍼 크기 자동도 추가했습니다.
- **장치 복구**: 플레이 중 기본 장치가 바뀌거나 출력에 오류가 나면 일시정지하고, 이어서 플레이할 수 있습니다.

### 스킨
- 스킨 목록에 **[LR2]**, **[beatoraja]**, **[BMZ]** 형식을 표시합니다.
- 오늘 통계, FLOATING, 레인 배치, 키별 판정, 난이도표·타깃 이름, 색 패널 등 BMZ·beatoraja 값을 더 연결했습니다.

## 개선

- 스킨이 많아도 설정의 스킨 페이지가 훨씬 빨리 열립니다(테스트 환경 스킨 271개 기준 약 4.3초 → 0.11초).
- 플레이 중 배속을 바꾸면 노트 위치가 부드럽게 변합니다.
- S-RANDOM이 40ms 안에 같은 레인을 다시 쓰지 않도록 가능한 한 피합니다.
- 로딩 중 현재 단계와 경과 시간을, 리플레이에서는 누르는 레인을 표시합니다.
- 설정의 슬라이더와 스크롤바를 알아보기 쉽게 바꿨습니다.

## 수정

- 실시간 자동 판정 보정을 켠 플레이도 IR에 제출됩니다.
- 이름이 같은 옵션이 두 개인 스킨(Luxez-Flat 등)이 목록에서 사라지던 문제를 고쳤습니다.
- 불러오기에 실패한 Lua 스킨(폴더 복사 중이던 경우 등)을 다시 읽습니다.
- BOM이 있는 UTF-8이거나 명령이 들여쓰기된 LR2 스킨을 제대로 읽습니다.
- beatoraja 스킨의 파일 선택 옵션에서 폴더도 고를 수 있습니다.

## 알아 둘 점

- **업데이트 후 첫 실행에서는 곡 라이브러리를 한 번 전부 다시 읽어** 시간이 더 걸립니다. `#4K`·`#6K`·`#8K` 채보의 이전 리플레이는 맞지 않습니다.
- 새 키 모드는 빌드와 자동 테스트로 확인했고, **실제 채보를 손으로 플레이해 확인하지는 않았습니다.** 문제가 있으면 알려 주세요.
- 새로 추가한 일부 창과 메뉴는 아직 한국어로만 표시됩니다.
- G-BATTLE 플레이는 개인 기록에 저장하거나 IR에 제출하지 않습니다.

## 설치 및 업데이트

- 설치 파일은 `SoluthmSetup-0.5.10-beta.exe`, ZIP 배포본은 `Soluthm-0.5.10-beta.zip`입니다.

SHA-256:

```
<해시>  SoluthmSetup-0.5.10-beta.exe
<해시>  Soluthm-0.5.10-beta.zip
```

**Full Changelog**: https://github.com/melon1q/Soluthm/compare/v0.5.9-beta...v0.5.10-beta
