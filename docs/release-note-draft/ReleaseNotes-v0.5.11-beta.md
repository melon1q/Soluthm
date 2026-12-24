# Soluthm v0.5.11-beta

Since v0.5.10.1-beta: a new default skin called Meridian, two test songs for checking sound and judge timing, a frame profiler, play tools moved into the settings window, and fixes for play records, song scanning and frame pacing.

## New features

### Meridian, the new default skin
- An arcade-style skin for **music select, 7KEY play, song start (decide) and result**.
- The result screen shows timing distribution, gauge, judgement and FAST/SLOW graphs, with replay save, favourite and IR buttons.
- Other screens (5KEY, 9KEY, 10KEY and 14KEY play, skin select, course result) keep the previous Soluthm beatoraja skin.

### Test songs
- The **Soluthm Test** folder at the top of the song list has two songs.
- **Audio Check** plays left, right, both, low / mid / high beeps, then the key sound of each key.
- **Judge Timing** is a 120 BPM metronome chart. Play it with automatic judge calibration set to suggest after a song (the default), and an offset is suggested if you are consistently early or late.

### Frame profiler
- **F5** or **Tools → Performance profiler** shows frame rate, CPU and GPU frame time and frame pacing for the last 10 to 30 seconds, and saves them as CSV.

## Improvements

- **The F7 play tools are now in the settings (F1).** Green number, NO MINE, LEGACY NOTE and the 7KEY trainer are on the Play page, volume normalization on Audio, the target on IR, and library filters on Songs. Your saved values are kept.
- **FLOATING**: a sudden BPM or scroll slowdown no longer pushes notes already on screen out of the lane.
- **Smoother select and result screens**: select skins follow the frame limit you set, and moving beatoraja result skins follow the monitor refresh rate.
- Song previews no longer cause short stalls on the select screen, or keep decoding the whole library in the background.

## Fixes

### Records and results
- If the play record file cannot be read, for example because another program has it open, it is no longer overwritten. New plays are merged in once it can be read. The file is also backed up daily.
- Saved replays are no longer replaced while play records cannot be read.
- A missed CN or HCN counted one POOR too few in the result, and IR refused such clears. EX score, gauge and BP are unchanged.
- The result screen no longer closes, or moves on to the next course song, when you switch to another window.

### Play and input
- The song position stays with the sound after an audio dropout.
- Play could run at half the frame limit when the limit matched the monitor refresh rate.
- The controller setting no longer turns itself off when the device is unplugged or missing at startup. It reconnects when the device is back.

### Library and skins
- One folder that cannot be opened no longer makes every song after it disappear from the scan.
- A play skin that fails to load no longer leaves every screen black until restart.
- Previous default select skin: BGA showed ON as OFF, SORT showed nothing for MISS, and the JUDGE TIMING button was missing.

## Good to know

- **After updating, screens that used the previous bundled beatoraja skin, or were never set, switch to the new defaults once.** Other skins you chose stay. To go back, press **F12** and choose `[beatoraja] Soluthm Default …` for each screen.
- F7 no longer does anything on the select screen. F7 to F10 still change the speed during a replay.
- The test song folder is added to your library once. If you remove it in the song library settings, it is not added again.

## Install and update

- Installer: `SoluthmSetup-0.5.11-beta.exe`. Portable package: `Soluthm-0.5.11-beta.zip`.

SHA-256:

```
3a6d9128bda1e6afe115070d7e119dfd50cb13ca9a5d1ae1e72e4e0b7062561b  SoluthmSetup-0.5.11-beta.exe
46624f1748bb370bcf7c158ddad442618b36c273dc7d58d71b6bda2d937875e9  Soluthm-0.5.11-beta.zip
```

---

# Soluthm v0.5.11-beta (한국어)

v0.5.10.1-beta 이후 새 기본 스킨 Meridian, 소리와 판정을 확인하는 테스트 곡 2개, 성능 프로파일러를 추가했습니다. 플레이 도구를 설정창으로 옮기고 플레이 기록, 곡 검색, 프레임 간격 문제를 고쳤습니다.

## 새 기능

### 새 기본 스킨 Meridian
- **선곡, 7KEY 플레이, 곡 시작(결정), 결과** 화면을 제공하는 아케이드풍 스킨입니다.
- 결과 화면에 판정 오차 분포, 게이지, 판정, FAST/SLOW 그래프와 리플레이 저장·즐겨찾기·IR 버튼이 있습니다.
- 나머지 화면(5KEY·9KEY·10KEY·14KEY 플레이, 스킨 선택, 코스 결과)은 기존 Soluthm beatoraja 스킨을 씁니다.

### 테스트 곡
- 곡 목록 맨 위의 **Soluthm Test** 폴더에 두 곡이 있습니다.
- **Audio Check**: 왼쪽, 오른쪽, 양쪽, 저음·중음·고음, 건반별 키음을 차례로 들려줍니다.
- **Judge Timing**: BPM 120 메트로놈 채보입니다. 자동 판정 보정을 곡 종료 후 제안(기본값)으로 두고 플레이하면, 일정하게 빠르거나 느릴 때 보정값을 제안합니다.

### 성능 프로파일러
- **F5** 또는 **도구 → 성능 프로파일러**에서 최근 10~30초의 프레임 레이트, CPU·GPU 프레임 시간, 프레임 간격을 보고 CSV로 저장합니다.

## 개선

- **F7 플레이 도구를 설정창(F1)으로 옮겼습니다.** 녹색 숫자, NO MINE, LEGACY NOTE, 7KEY 트레이너는 플레이, 음량 정규화는 오디오, 타깃은 IR, 라이브러리 필터는 곡 관리 페이지에 있습니다. 저장한 값은 유지됩니다.
- **FLOATING**: BPM이나 스크롤이 갑자기 느려져도 이미 보이던 노트가 레인 밖으로 밀려나지 않습니다.
- **선곡·결과 화면을 더 고르게 그립니다.** 선곡 스킨은 설정한 프레임 제한을 따르고, 움직이는 beatoraja 결과 스킨은 모니터 주사율을 따릅니다.
- 미리듣기 때문에 선곡 화면이 잠깐씩 멈추거나, 백그라운드에서 곡 전체를 계속 디코딩하던 동작을 없앴습니다.

## 수정

### 기록과 결과
- 다른 프로그램이 열고 있는 경우처럼 플레이 기록 파일을 읽지 못할 때, 더는 파일을 덮어쓰지 않습니다. 새 기록은 다시 읽을 수 있을 때 합칩니다. 파일은 하루에 한 번 백업합니다.
- 플레이 기록을 읽지 못하는 동안 저장된 리플레이가 교체되지 않습니다.
- CN·HCN을 놓쳤을 때 결과의 POOR가 하나 적게 집계되고 IR이 해당 클리어를 거부하던 문제를 고쳤습니다. EX 점수, 게이지, BP는 그대로입니다.
- 다른 창으로 전환하면 결과 화면이 닫히거나 코스의 다음 곡으로 넘어가던 문제를 고쳤습니다.

### 플레이와 입력
- 소리가 끊긴 뒤에도 곡 위치가 소리와 어긋나지 않습니다.
- 프레임 제한이 모니터 주사율과 같을 때 플레이가 절반 프레임으로 돌 수 있던 문제를 고쳤습니다.
- 컨트롤러가 빠지거나 연결되지 않은 채 시작해도 사용 설정이 꺼지지 않으며, 다시 연결하면 인식합니다.

### 라이브러리와 스킨
- 열 수 없는 폴더가 하나 있으면 그 뒤의 곡이 모두 목록에서 빠지던 문제를 고쳤습니다.
- 플레이 스킨을 불러오지 못하면 다시 시작할 때까지 모든 화면이 검게 나오던 문제를 고쳤습니다.
- 이전 기본 선곡 스킨에서 BGA의 ON이 OFF로 표시되고, SORT의 MISS가 비어 있고, JUDGE TIMING 버튼이 없던 문제를 고쳤습니다.

## 알아 둘 점

- **업데이트하면 이전 동봉 beatoraja 스킨을 쓰던 화면과 스킨을 정한 적이 없는 화면이 새 기본 스킨으로 한 번 바뀝니다.** 직접 고른 다른 스킨은 유지됩니다. 되돌리려면 **F12**에서 화면별로 `[beatoraja] Soluthm Default …`를 고르세요.
- 선곡 화면의 F7은 이제 아무 동작도 하지 않습니다. 리플레이 중 F7~F10 배속은 그대로입니다.
- 테스트 곡 폴더는 라이브러리에 한 번만 등록됩니다. 곡 라이브러리 설정에서 해제하면 다시 추가되지 않습니다.

## 설치 및 업데이트

- 설치 파일은 `SoluthmSetup-0.5.11-beta.exe`, ZIP 배포본은 `Soluthm-0.5.11-beta.zip`입니다.

SHA-256:

```
3a6d9128bda1e6afe115070d7e119dfd50cb13ca9a5d1ae1e72e4e0b7062561b  SoluthmSetup-0.5.11-beta.exe
46624f1748bb370bcf7c158ddad442618b36c273dc7d58d71b6bda2d937875e9  Soluthm-0.5.11-beta.zip
```

**Full Changelog**: https://github.com/melon1q/Soluthm/compare/v0.5.10.1-beta...v0.5.11-beta
