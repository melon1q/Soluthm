# 연습 모드 — beatoraja 방식 (2026-12-07)

연습 모드를 beatoraja의 `PracticeConfiguration` / `PracticeModifier` 동작에 맞춰 바꿨다. 코드는 `src/PracticeMode.h`(규칙)와 `src/PracticeSetup.inl`(플레이 화면의 설정과 판 진행)이다. 이식한 규칙은 GPL-3.0이며 라이선스는 `docs/licenses/beatoraja-GPL-3.0.txt`에 있다.

## 흐름

1. 곡에서 3번 건반(또는 연습 버튼)을 누르면 평소처럼 곡을 불러와 **플레이 화면**으로 들어간다.
2. 플레이 화면의 **BGA 자리**에 설정 항목이 나오고, 연습하는 동안 계속 남는다. 기어·게이지·스킨은 그대로 보이고, 노트는 START 위치에서 멈춰 있다.
3. 1번 건반이나 Enter로 시작한다. 구간 시작 1초 전부터 재생하고, 구간 끝 1초 뒤에 끝난다.
4. 구간이 끝나거나, 게이지가 다 떨어지거나, 중단(Esc, START+SELECT 1초)하면 **결과 화면 없이** 같은 화면의 설정으로 돌아온다. 곡을 다시 불러오지 않는다.
5. 설정 상태에서 Esc나 START+SELECT 1초로 선곡에 돌아간다.

기록·리플레이·IR은 이전처럼 남기지 않는다.

### 채보 미리보기에서 시작

선곡 화면의 **채보 → 채보 미리보기**에서 레인 위를 드래그해 마디를 고른다. 스크롤한 뒤 Shift를 누르고 다른 마디를 클릭하면 범위를 늘릴 수 있다. **이 구간 연습**이나 Enter를 누르면 미리보기와 같은 RANDOM/SWITCH 분기의 선택 구간을 바로 플레이한다. 구간이 끝나면 같은 범위가 설정 화면에 남으므로 1번 건반으로 다시 시작할 수 있다. 미리보기에서 고른 범위는 저장된 연습 시작·종료 시간을 덮어쓰지 않는다.

## ROOT의 연습·목표 폴더

- **KEY PRACTICE / SCRATCH PRACTICE**는 ALL SONGS에서 가져온 채보 중 스크래치 비율이 각각 5% 이하, 15% 이상인 채보를 모은다. 롱노트는 머리만 한 개로 세며, 아직 플레이하지 않은 채보도 들어간다.
- **HARD ALMOST / EX-HARD ALMOST**는 해당 게이지로 실패한 로컬 플레이 중 채보의 95% 이상을 판정한 이력이 있고 목표 램프를 아직 얻지 못한 채보를 모은다. 직접 중단한 플레이는 제외한다.
- **A / AA / AAA ALMOST**는 LR2 DJ 랭크 경계까지 최대 EX 점수의 3% 이내인 채보를 모은다. **MAX ALMOST**는 EX 98% 이상이며 아직 MAX에 도달하지 못한 채보를 모은다.
- **FC ALMOST**는 풀콤보까지 최대 콤보가 전체 노트의 2%(최소 1노트) 이내로 모자라거나, 최소 BP가 2와 전체 노트의 0.5% 중 큰 값 이하인 채보를 모은다. 풀콤보를 달성한 채보는 제외한다.

ROOT에는 후보가 있는 폴더가 표시된다. 목록을 열면 기존 키 모드·난이도·검색 필터도 적용된다.

## 연습 모드 설정

| 항목 | 범위 (한 번 / 4번 건반을 누른 채) | 기본값 |
|---|---|---|
| START TIME | 0 ~ 곡 길이 −2초 (0.1초 / 2.5초). 올리면 END를 밀어낸다 | 0 |
| END TIME | START+1초 ~ 곡 길이 +1초 (0.1초 / 2.5초) | 곡 끝 +1초 |
| GAUGE TYPE | ASSIST EASY, EASY, NORMAL, HARD, EX-HARD, HAZARD, GRADE, EX GRADE, EXHARD GRADE | NORMAL |
| GAUGE CATEGORY | FIVEKEYS, SEVENKEYS, PMS, LR2. 바꾸면 GAUGE VALUE를 초기화 | 채보의 키 모드 |
| GAUGE VALUE | 시작 게이지 1 ~ 100 (1 / 10) | 20 |
| JUDGERANK | 1 ~ 400 % (1 / 25) | 채보 값 |
| TOTAL | 10 ~ 5000 (5 / 25) | 채보 값 |
| FREQUENCY | 50 ~ 200 % (5 / 25). 속도와 음높이가 함께 바뀐다 | 100 |
| SONG SPEED (Soluthm 전용) | 0.5 ~ 2.0 (0.1 / 0.5). 음높이를 유지하고 속도만 바뀐다 | 1.0 |
| GRAPHTYPE | NOTETYPE, JUDGE, EARLYLATE | NOTETYPE |
| OPTION-1P | NORMAL, MIRROR, RANDOM, R-RANDOM, S-RANDOM, SPIRAL, H-RANDOM, ALL-SCR, RANDOM-EX, S-RANDOM-EX (PMS는 앞의 7개) | NORMAL |
| OPTION-2P | 위와 같음 (10K/14K만) | NORMAL |
| OPTION-DP | NORMAL, FLIP (10K/14K만) | NORMAL |

설정은 채보마다 설정 파일의 `Practice_<채보>` 구역에 저장한다. JUDGERANK와 TOTAL은 채보 값과 다를 때만 저장한다. 연습의 랜덤 옵션은 일반 플레이의 레인 옵션을 바꾸지 않는다.

## 채보에 적용하는 규칙

- 구간 `[START, END)` 밖의 노트는 치지 않지만 키음은 BGM으로 울린다.
- 롱노트는 머리나 꼬리 중 하나라도 밖이면 통째로 BGM이 된다(이전에는 구간에 맞춰 잘랐다).
- 구간 밖의 지뢰는 없앤다. 숨은 노트는 그대로 둔다.
- 게이지가 ASSIST EASY·EASY·NORMAL이면 TOTAL을 `남은 노트 / 전체 노트`로 줄인다.
- JUDGERANK는 `설정값 / 채보 값`을 판정 폭에 곱한다. 채보 값 그대로면 판정은 일반 플레이와 같다.
- FLIP으로 좌우를 바꾼 뒤 2P·1P 랜덤을 적용한다.
- 재생 속도는 FREQUENCY × SONG SPEED이고 판정 폭도 그 속도를 따른다. 음높이는 FREQUENCY만 따른다(beatoraja의 기본 오디오 설정과 같음).

## 설정 표시

- 위치: beatoraja 스킨은 연습용 BGA 영역(`STATE_PRACTICE` 목적지, 없으면 일반 BGA 영역)에 스킨보다 위에 그리고, LR2 스킨은 스킨의 BGA 영역, 별도 BGA 영역이 없는 화면은 레인 옆의 넓은 쪽이다. 스킨의 `STATE_PRACTICE` 조건은 beatoraja처럼 설정 중에만 참이다.
- beatoraja처럼 연습 모드에서는 BGA를 보여 주지 않는다. 설정은 연습 플레이 중에도 같은 자리에 계속 표시되며, 값은 설정 상태에서만 바뀐다. BGA 밝기·어둡기 설정은 설정 표시에 적용하지 않는다.
- 모양은 beatoraja의 `SkinPractice`를 따른다. 왼쪽 위에 설정 줄(하늘색, 선택 줄 노랑, 4번 건반을 누르면 주황, 2번 건반을 누르면 나머지 줄 회색), 그 옆에 판정 수, 아래 1/4에 그래프를 그린다.
- 판정 수는 `합계 FAST SLOW`이며 플레이 중 실시간으로 바뀌고, 설정으로 돌아오면 다음 시작까지 남는다.
- 그래프는 초 단위 칸에 노트 하나를 블록 하나로 쌓는다. NOTETYPE은 건반·스크래치·롱·지뢰, JUDGE와 EARLYLATE는 판정 분포(치지 않은 노트는 회색)다. 초록·빨강 선은 START·END, 흰 선은 재생 위치다.
- 마우스는 휠로 선택한 항목의 값을 바꾼다. 클릭 조작은 없다.
- 구간 미리듣기는 없앴다(beatoraja에 없고, 불러온 곡을 한 번 더 디코딩해야 했다).
- 설정 중에는 하이스피드·레인 커버를 바꾸지 않는다. 플레이 중에 바꾼다.

## beatoraja와 다른 점 · 한계

- 설정 항목은 Soluthm이 직접 그린다. 스킨이 정의한 연습 화면 꾸밈은 쓰지 않는다.
- `KPOOR` 줄은 [空POOR](EmptyPoor-2026-12-07.md)의 수다.
- 조작 안내 줄은 표시하지 않는다. 조작은 `↑↓`·스크래치로 선택, `←→`·2번+스크래치로 변경, 4번을 누르면 크게, Esc로 나가기다.
- beatoraja 스킨에서는 설정을 맨 위에 그리므로, 연습 플레이 중 BGA 영역에 겹치는 스킨 연출은 가려진다.
- LR2 스킨이 `#NOBGA`이거나 BGA 영역이 없으면 설정이 보이지 않는다(조작은 된다).
- FREQUENCY나 SONG SPEED를 바꾸고 시작하면 키음을 다시 만드느라 큰 곡에서는 잠깐 멈춘다. 느리게 할수록 메모리를 더 쓰며, 한도를 넘으면 알리고 설정에 머문다.
- 24KEY가 없어 KEYBOARD 게이지 분류는 없다.
- PMS 게이지는 beatoraja의 최대 120 대신 100까지다(기존 게이지 구현과 같음).
- 클래스(GRADE) 게이지는 스킨에서 하드 게이지 모양으로 보인다.
- 구간이 끝나거나 게이지가 떨어지면 연출 없이 바로 설정 화면으로 돌아온다.
- 실제 창에서 설정 표시와 연습 플레이를 눌러 보는 확인은 하지 않았다(2026-12-07 기준 Release 빌드와 `BmsPracticeTests`, `BmsGrooveGaugeTests`, `BmsAudioTests`만).
