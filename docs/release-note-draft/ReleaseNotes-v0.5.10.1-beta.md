# Soluthm v0.5.10.1-beta

Since v0.5.10-beta: a play history analysis window, play options saved per chart, library check and duplicate tools, an in-game guide, and wider beatoraja / BMZ support on the music select and result screens.

## New features

### Play history analysis
- **Play → Play History Analysis** lists your latest plays (up to 1000) from every chart. Search by title or artist, or hide plays you quit.
- Open a play to see its EX score, accuracy, mean timing and standard deviation, judgement counts, gauge over time, timing histogram and trend, and accuracy for each lane.
- It works from saved replays, so **plays made before this update can be analysed too**. If the replay is gone or the chart has changed, only the saved totals are shown, with the reason.

### Play options per chart
- **Chart → Save / Load / Reset Play Options** keeps one set for each chart: gauge, lane options, scroll speed, lane cover, LN mode, play tools and more.
- Saved options apply only when you load them, and stay in use until you change them.

### Library tools
- **Tools → BMS Integrity Check** finds charts that cannot be played, missing sounds and images, and chart errors.
- **Tools → Duplicate Charts** finds identical chart files and moves the ones you select to the Recycle Bin. Sounds and folders stay, and at least one copy is always kept.

### Help
- The new **Help** menu has a short user guide and an About window with the version and licenses.

## Improvements

- **4K / 6K / 8K default keys** are now on the home row: `D F J K`, `S D F J K L` and `A S D F J K L ;`.
- **beatoraja / BMZ result skins**: the timing distribution graph, record, target and rank conditions, stage images, replay save and favourite buttons, and ranking scrolling now work. Skins that lay themselves out from the play result, such as mz-select, WMII and Luxez-Flat, are supported.
- **beatoraja / BMZ select skins**: rival scores (a local profile chosen in F7), judgement rates, level graphs, course limits, ranking scrolling, and buttons to rescan or open a song's folder.
- Skins with a `soluthm` block can show the selected song's memo and use named image sets.

## Fixes

- FAST and SLOW were swapped in the mean timing shown by some beatoraja result skins.
- An error in one part of a Lua skin, such as opening the SCORE window in Luxez-Flat, no longer turns off all of the skin's Lua until restart.
- Signed numbers in beatoraja skins no longer show extra zeros (`-0000669`).
- IR ranking rows in Luxez-Flat's SCORE window now appear after you sign in, with the correct score difference.
- Gauge graphs and timing displays were missing in some skins built with Lua.

## Good to know

- The new 4K, 6K and 8K default keys apply **if your keys for that mode were never saved**. Saved keys stay as they are; you can change them in the key settings.
- The play history analysis window and many of the skin changes have been checked by build and automated tests, **not yet by hand in the game**. Please report problems.
- Analysing a long chart can pause the window for a moment.
- Skins laid out from the play result can open the result screen slightly later (about 0.2–0.4 s in our test).

## Install and update

- Installer: `SoluthmSetup-0.5.10.1-beta.exe`. Portable package: `Soluthm-0.5.10.1-beta.zip`.

SHA-256:

```
b6c932510615081ebaa4cdc5fb6fdd5259f8c749fb68211ee0220a5fe919d46a  SoluthmSetup-0.5.10.1-beta.exe
98006c75cc2e1201e27a835e12da2eafe9f4788424470b270c8e67429c9ed813  Soluthm-0.5.10.1-beta.zip
```

---

# Soluthm v0.5.10.1-beta (한국어)

v0.5.10-beta 이후 플레이 기록 분석 창, 채보별 플레이 옵션 저장, 곡 라이브러리 점검 도구, 게임 안 사용 가이드를 추가하고 선곡·결과 화면의 beatoraja·BMZ 스킨 지원을 넓혔습니다.

## 새 기능

### 플레이 기록 분석
- **플레이 → 플레이 기록 분석**에서 모든 채보의 최근 플레이를 최대 1000건까지 봅니다. 곡명이나 아티스트로 검색하고, 중단한 플레이는 숨길 수 있습니다.
- 기록을 열면 EX SCORE, 정확도, 평균 타이밍과 표준 편차, 판정 수, 시간별 게이지 변화, 판정 히스토그램, 타이밍 추이, 레인별 정확도가 나옵니다.
- 저장된 리플레이로 분석하므로 **업데이트 전에 한 플레이도 볼 수 있습니다.** 리플레이가 지워졌거나 채보가 바뀌었으면 저장된 요약과 사유만 표시합니다.

### 채보별 플레이 옵션
- **채보 → 플레이 옵션 저장 / 불러오기 / 초기화**로 게이지, 배치, 배속, 레인 커버, LN 방식, 플레이 도구 등을 채보마다 한 벌씩 저장합니다.
- 저장한 옵션은 불러올 때만 적용되며, 다시 바꾸기 전까지 유지됩니다.

### 라이브러리 도구
- **도구 → BMS 무결성 검사**: 재생할 수 없는 채보, 누락된 소리와 그림, 채보 오류를 찾습니다.
- **도구 → 중복 채보 관리**: 내용이 같은 채보 파일을 찾아, 고른 것만 휴지통으로 옮깁니다. 음원과 폴더는 남고, 같은 채보 중 하나는 반드시 남깁니다.

### 도움말
- 상단에 **도움말** 메뉴를 추가했습니다. 간단한 사용 가이드와 버전·라이선스 정보를 볼 수 있습니다.

## 개선

- **4K·6K·8K 기본 키**를 손을 올려 두는 줄로 옮겼습니다: `D F J K`, `S D F J K L`, `A S D F J K L ;`.
- **beatoraja·BMZ 결과 스킨**: 타이밍 분포 그래프, 기록·타깃·랭크 조건, 스테이지 그림, 리플레이 저장·즐겨찾기 버튼, 순위 스크롤이 동작합니다. mz-select, WMII, Luxez-Flat처럼 플레이 결과에 따라 화면을 구성하는 스킨도 지원합니다.
- **beatoraja·BMZ 선곡 스킨**: 라이벌 점수(F7에서 고른 로컬 프로필), 판정 비율, 레벨 그래프, 코스 제약, 순위 스크롤, 곡 폴더 다시 읽기·열기 버튼을 연결했습니다.
- `soluthm` 블록을 쓰는 스킨에서 선택한 곡의 메모를 표시하고, 이름으로 이미지 묶음을 지정할 수 있습니다.

## 수정

- 일부 beatoraja 결과 스킨에서 평균 타이밍의 FAST와 SLOW가 반대로 표시되던 문제를 고쳤습니다.
- Luxez-Flat의 SCORE 창을 열 때처럼 Lua 스킨 일부에서 오류가 나면, 다시 시작할 때까지 스킨의 Lua 전체가 꺼지던 문제를 고쳤습니다.
- beatoraja 스킨에서 부호 있는 숫자 앞에 불필요한 0이 붙던 문제(`-0000669`)를 고쳤습니다.
- IR에 로그인하면 Luxez-Flat의 SCORE 창에 순위가 나오고, 점수 차이도 바르게 표시됩니다.
- Lua로 만든 일부 스킨에서 게이지 그래프와 타이밍 표시가 빠지던 문제를 고쳤습니다.

## 알아 둘 점

- 4K·6K·8K의 새 기본 키는 **해당 모드의 키를 저장한 적이 없을 때** 적용됩니다. 저장된 키는 그대로이며 키 설정에서 바꿀 수 있습니다.
- 플레이 기록 분석 창과 스킨 변경의 상당 부분은 빌드와 자동 테스트로 확인했고, **게임에서 직접 확인하지는 않았습니다.** 문제가 있으면 알려 주세요.
- 긴 채보의 기록을 열면 분석하는 동안 창이 잠시 멈출 수 있습니다.
- 플레이 결과에 따라 화면을 구성하는 스킨은 결과 화면이 조금 늦게 열릴 수 있습니다(테스트 환경에서 약 0.2~0.4초).

## 설치 및 업데이트

- 설치 파일은 `SoluthmSetup-0.5.10.1-beta.exe`, ZIP 배포본은 `Soluthm-0.5.10.1-beta.zip`입니다.

SHA-256:

```
b6c932510615081ebaa4cdc5fb6fdd5259f8c749fb68211ee0220a5fe919d46a  SoluthmSetup-0.5.10.1-beta.exe
98006c75cc2e1201e27a835e12da2eafe9f4788424470b270c8e67429c9ed813  Soluthm-0.5.10.1-beta.zip
```

**Full Changelog**: https://github.com/melon1q/Soluthm/compare/v0.5.10-beta...v0.5.10.1-beta
