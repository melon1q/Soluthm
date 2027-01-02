# Soluthm v0.5.13-beta

Since v0.5.12-beta: a lane option that arranges charts around your weaknesses, chart recommendations, a key viewer or webcam in the BGA area, auto play for single lanes, and shorter freezes between screens.

## New features

### ADAPTIVE RANDOM
- A new lane option that builds the key arrangement from the weaknesses found in your plays. Choose it in **F1 → Play → Lane Options**.
- **PERFORMANCE** reduces the patterns you are weak at, **BALANCED** does so while staying close to the original chart, and **TRAINING** adds more of them. You can also set the strength and the patterns to consider.
- It uses the plays analyzed in the **Skill Profile**. Open the profile's tab for each key mode you want to use. Without analyzed plays, a neutral standard is used.
- These plays do **not** count for records, play history or internet ranking. To keep a replay, save it on the result screen with **Ctrl+1 to 4**.

### Chart recommendations
- The **Skill Profile** now recommends up to 15 charts you have not cleared, based on your skill and weak patterns. Click one to play it.
- It needs at least 3 analyzed charts in that key mode.

### BGA output modes
- **F1 → Graphics → BGA Output Mode** chooses what the BGA area shows during play:
  - **Universal BGA**: your own image or looping video for every song.
  - **Key Viewer**: the keys and scratch you press, with a count for each. Counts can be kept between songs until you close the game.
  - **Webcam**: your camera, only while you are playing manually. The game does not record or send the video, and does not use the microphone.

### Lane Auto Play
- **F1 → Play → Lane Auto Play** lets the game play the lanes you check. The notes of those lanes can also be hidden.
- Plays with an auto played lane save no record, replay or ranking score.

## Improvements

- Less freezing when going from song select to the decide screen, from there to play, and from play to the result. The result screen is now prepared while the screen is black.

## Fixes

- The option change sound no longer plays on the result screen when the game saves a screenshot of a new record. Pressing F6 still makes the sound.

## Good to know

- ADAPTIVE RANDOM does not apply to courses. It has not been verified that it raises scores.
- ADAPTIVE RANDOM replays cannot be played in older versions.
- If the key viewer or webcam does not appear with an LR2 skin, the skin may have no BGA area.
- The webcam mode was checked by automated tests, not with a real camera. A screenshot taken during play can include the camera picture.

## Install and update

- Installer: `SoluthmSetup-0.5.13-beta.exe`. Portable package: `Soluthm-0.5.13-beta.zip`.

SHA-256:

```
386f343cf1adcd7b1ec854624ee2a6f86c4f785d9f546ab944b44d2b60834760  SoluthmSetup-0.5.13-beta.exe
c2cb61c8e7f3015643331406570f06f1441ec353eb91641e06b7f091ce998d47  Soluthm-0.5.13-beta.zip
```

---

# Soluthm v0.5.13-beta (한국어)

v0.5.12-beta 이후 내 약점에 맞춰 배치를 만드는 레인 옵션, 맞춤 채보 추천, BGA 자리에 표시하는 키 뷰어와 웹캠, 레인별 오토 플레이를 추가했습니다. 화면이 바뀔 때 멈추는 시간도 줄였습니다.

## 새 기능

### ADAPTIVE RANDOM
- 플레이 기록에서 찾은 약점에 맞춰 건반 배치를 만드는 레인 옵션입니다. **F1 → 플레이 → 레인 옵션**에서 고릅니다.
- **PERFORMANCE**는 약한 패턴을 줄이고, **BALANCED**는 원본 배치를 되도록 유지하며 줄이고, **TRAINING**은 약한 패턴을 늘립니다. 강도와 고려할 패턴도 정할 수 있습니다.
- **실력 프로필**에서 분석한 플레이를 씁니다. 사용할 키 모드의 탭을 열어 분석해 주세요. 분석한 플레이가 없으면 중립 기준으로 배치합니다.
- 이 옵션을 쓴 플레이는 기록·플레이 이력·인터넷 랭킹에 **반영되지 않습니다.** 리플레이를 남기려면 결과 화면에서 **Ctrl+1~4**로 저장하세요.

### 맞춤 채보 추천
- **실력 프로필**에서 실력과 약한 패턴에 맞는 미클리어 채보를 최대 15개 추천합니다. 누르면 바로 플레이합니다.
- 해당 키 모드에서 분석된 채보가 3개 이상 필요합니다.

### BGA 출력 유형
- **F1 → 그래픽 → BGA 출력 유형**에서 플레이 중 BGA 자리에 표시할 내용을 고릅니다.
  - **범용 BGA**: 직접 고른 이미지나 반복 영상을 모든 곡에서 표시합니다.
  - **키 뷰어**: 누르는 건반·스크래치와 누른 횟수를 표시합니다. 게임을 끌 때까지 횟수를 이어서 셀 수도 있습니다.
  - **웹캠**: 직접 플레이하는 동안에만 카메라 영상을 표시합니다. 게임은 영상을 녹화하거나 전송하지 않으며 마이크를 쓰지 않습니다.

### 레인 오토 플레이
- **F1 → 플레이 → 레인 오토 플레이**에서 체크한 레인을 게임이 대신 연주합니다. 그 레인의 노트를 숨길 수도 있습니다.
- 자동으로 연주한 레인이 있는 플레이는 기록·리플레이·랭킹 점수를 저장하지 않습니다.

## 개선

- 선곡에서 결정 화면, 결정 화면에서 플레이, 플레이에서 결과로 넘어갈 때 화면이 멈추는 시간을 줄였습니다. 결과 화면은 이제 화면이 검은 동안 준비합니다.

## 수정

- 기록을 갱신해 결과 화면이 자동으로 스크린샷에 저장될 때 옵션 변경 효과음이 나던 문제를 고쳤습니다. F6으로 직접 찍을 때는 그대로 소리가 납니다.

## 알아 둘 점

- ADAPTIVE RANDOM은 코스에 적용되지 않습니다. 실제로 점수가 오르는지는 검증하지 않았습니다.
- ADAPTIVE RANDOM 리플레이는 이전 버전에서 재생할 수 없습니다.
- LR2 스킨에서 키 뷰어나 웹캠이 보이지 않으면 스킨에 BGA 자리가 없는 것일 수 있습니다.
- 웹캠은 자동 테스트로만 확인했고 실제 카메라로는 확인하지 않았습니다. 플레이 중 찍은 스크린샷에는 카메라 영상이 들어갈 수 있습니다.

## 설치 및 업데이트

- 설치 파일은 `SoluthmSetup-0.5.13-beta.exe`, ZIP 배포본은 `Soluthm-0.5.13-beta.zip`입니다.

SHA-256:

```
386f343cf1adcd7b1ec854624ee2a6f86c4f785d9f546ab944b44d2b60834760  SoluthmSetup-0.5.13-beta.exe
c2cb61c8e7f3015643331406570f06f1441ec353eb91641e06b7f091ce998d47  Soluthm-0.5.13-beta.zip
```

**Full Changelog**: https://github.com/melon1q/Soluthm/compare/v0.5.12-beta...v0.5.13-beta
