# Soluthm v0.5.12-beta

Since v0.5.11-beta: a skill profile and chart pattern radar in the play history analysis window, automatic judge calibration for each lane, English and Japanese text in the remaining screens and the installer, and fixes for crashes, favourites and freezes.

## New features

### Skill profile
- **Play → Play History Analysis** now opens on two buttons: your play history, and the new **Skill Profile**.
- For each key mode it shows the levels you can clear in each difficulty table, your skill by pattern, and your strengths and weaknesses.
- It uses your latest plays (up to 1000) and their saved replays, so **plays from before this update count too**.

### Chart patterns
- A play's analysis has a second page, **Patterns**. A radar shows what the chart asks for: note density, peak, chords, jacks, anchors, stairs, complexity and scratch.
- Your result on each pattern is drawn on top and can be hidden. Pin a chart to compare it with another.

### Per-lane judge calibration
- **F1 → Play → Per-Lane Auto Calibration** corrects the judge timing of each lane from its own FAST/SLOW tendency. It is off by default.
- It follows the auto judge calibration setting: suggested after a song, or live during play. Offsets are kept per key mode and can be reset.

## Improvements

- **English and Japanese**: key config, skin select, the first-run screens, courses, internet ranking, controller setup and status messages now follow the language setting. The installer follows the language of Windows.
- **Smoother song list scrolling** with skins that use bitmap fonts. A title may stay blank for a moment until its font is ready.
- Song packs with thousands of charts are grouped faster when the song list is built.
- Video BGA takes less work to convert and is no longer uploaded twice for the same frame.
- Large LR2 skins enlarged to FHD now load their sheets.

## Fixes

- A damaged OGG file could close the game, even from the song preview.
- If the favourites or hidden songs file could not be read, for example because another program had it open, the next change erased the whole list.
- F10 did nothing (folder autoplay on the select screen, 2x replay speed, skip in continuous play), and pressing F10 or Alt in windowed mode froze the game until the next input.
- Some 7KEY charts were read as 14KEY because of an empty channel line.
- Normal notes placed inside a long note could not be hit. They are now removed and only their sound plays.
- A Lua skin stopped updating until it was reloaded after one slow frame or one broken character.
- When a rival's score could not be loaded, the game kept asking the ranking server again.

## Good to know

- Song information is read again once after updating, so the first start can take longer.
- Old replays of charts affected by the key mode and long note fixes can no longer be used.
- Replays of plays with lane offsets cannot be opened in older versions.
- In the skill profile, strengths and weaknesses compare you with your own usual accuracy, not with other players. Reference values for modes other than 7KEY are estimates.
- The skill profile and pattern pages were checked by automated tests and test renderings. Please report problems.

## Install and update

- Installer: `SoluthmSetup-0.5.12-beta.exe`. Portable package: `Soluthm-0.5.12-beta.zip`.

SHA-256:

```
d2c181a803a332d5b57fbd609c719b986e2e4a45b32e43bfb5984d460eb71627  SoluthmSetup-0.5.12-beta.exe
8afb863c23280eeda85d6ad5660455fdbb4aca5f3e2db9af54e4664128b5f0d6  Soluthm-0.5.12-beta.zip
```

---

# Soluthm v0.5.12-beta (한국어)

v0.5.11-beta 이후 플레이 기록 분석 창에 실력 프로필과 채보 패턴 레이더를, 설정에 레인별 판정 자동 보정을 추가했습니다. 남아 있던 화면과 설치 프로그램을 영어·일본어로 번역하고, 게임 종료·즐겨찾기 삭제·화면 멈춤 문제를 고쳤습니다.

## 새 기능

### 실력 프로필
- **플레이 → 플레이 기록 분석**을 열면 버튼 두 개가 나옵니다. 하나는 기존 플레이 기록, 다른 하나는 새로운 **실력 프로필**입니다.
- 키 모드마다 난이도표별로 클리어할 수 있는 레벨, 패턴별 실력, 강점과 약점을 보여 줍니다.
- 최근 플레이 최대 1000건과 저장된 리플레이를 쓰므로 **업데이트 전에 한 플레이도 반영됩니다.**

### 채보 패턴 분석
- 플레이 분석에 **패턴 분석** 탭이 생겼습니다. 노트 밀도, 순간 밀도, 동시치기, 연타, 축, 계단, 복합, 스크래치를 레이더로 보여 줍니다.
- 그 플레이에서 패턴별로 낸 결과를 겹쳐 보여 주며, 숨길 수 있습니다. 채보를 고정해 다른 채보와 비교할 수도 있습니다.

### 레인별 판정 자동 보정
- **F1 → 플레이 → 레인별 판정 자동 보정**에서 켜면 레인마다 FAST/SLOW 경향에 맞춰 판정 시점을 보정합니다. 처음에는 꺼져 있습니다.
- 자동 판정 보정 설정에 따라 곡이 끝난 뒤 제안하거나 곡 중에 실시간으로 조정합니다. 값은 키 모드마다 따로 저장되며 초기화할 수 있습니다.

## 개선

- **영어·일본어 지원 확대**: 키 설정, 스킨 선택, 첫 실행 화면, 코스, 인터넷 랭킹, 컨트롤러 설정, 상태 메시지가 언어 설정을 따릅니다. 설치 프로그램은 Windows 언어를 따릅니다.
- 비트맵 폰트를 쓰는 스킨에서 **곡 목록 스크롤이 덜 끊깁니다.** 폰트가 준비될 때까지 곡명이 잠깐 비어 보일 수 있습니다.
- 채보가 수천 개인 팩이 있을 때 곡 목록을 더 빨리 만듭니다.
- 영상 BGA의 변환 부담을 줄이고 같은 프레임을 두 번 업로드하지 않습니다.
- FHD로 확대한 LR2 스킨의 큰 이미지를 불러옵니다.

## 수정

- 손상된 OGG 파일이 있으면 미리듣기만으로도 게임이 종료될 수 있던 문제를 고쳤습니다.
- 다른 프로그램이 열고 있는 경우처럼 즐겨찾기·숨김 목록 파일을 읽지 못했을 때, 그다음 변경에서 목록 전체가 지워지던 문제를 고쳤습니다.
- F10(선곡 화면의 폴더 오토플레이, 리플레이 2배속, 연속 재생 건너뛰기)이 동작하지 않고, 창 모드에서 F10이나 Alt를 누르면 다음 입력까지 게임이 멈추던 문제를 고쳤습니다.
- 내용이 빈 채널 줄 때문에 일부 7KEY 채보를 14KEY로 읽던 문제를 고쳤습니다.
- 롱노트 안에 있는 일반 노트를 칠 수 없던 문제를 고쳤습니다. 이제 노트는 빼고 소리만 재생합니다.
- Lua 스킨이 한 번 늦거나 깨진 글자를 한 번 돌려주면 다시 불러올 때까지 멈춰 있던 문제를 고쳤습니다.
- 라이벌 점수를 불러오지 못하면 랭킹 서버에 계속 다시 요청하던 문제를 고쳤습니다.

## 알아 둘 점

- 업데이트 후 곡 정보를 한 번 다시 읽으므로 첫 실행이 오래 걸릴 수 있습니다.
- 키 모드와 롱노트 수정으로 해석이 달라진 채보의 예전 리플레이는 쓸 수 없습니다.
- 레인별 보정값을 적용한 플레이의 리플레이는 이전 버전에서 열리지 않습니다.
- 실력 프로필의 강점과 약점은 다른 플레이어가 아니라 본인의 평소 정확도와 비교한 값입니다. 7KEY 외의 기준값은 추정값입니다.
- 실력 프로필과 패턴 분석은 자동 테스트와 시험 렌더링으로 확인했습니다. 문제가 있으면 알려 주세요.

## 설치 및 업데이트

- 설치 파일은 `SoluthmSetup-0.5.12-beta.exe`, ZIP 배포본은 `Soluthm-0.5.12-beta.zip`입니다.

SHA-256:

```
d2c181a803a332d5b57fbd609c719b986e2e4a45b32e43bfb5984d460eb71627  SoluthmSetup-0.5.12-beta.exe
8afb863c23280eeda85d6ad5660455fdbb4aca5f3e2db9af54e4664128b5f0d6  Soluthm-0.5.12-beta.zip
```

**Full Changelog**: https://github.com/melon1q/Soluthm/compare/v0.5.11-beta...v0.5.12-beta
