# 연습 모드 — beatoraja 방식 (2026-12-07)

연습 모드를 beatoraja의 `PracticeConfiguration` / `PracticeModifier` 동작에 맞춰 바꿨다. 코드는 `src/PracticeMode.h`(규칙)와 `src/PracticeSetup.inl`(설정 화면)이다. 이식한 규칙은 GPL-3.0이며 라이선스는 `docs/licenses/beatoraja-GPL-3.0.txt`에 있다.

## 흐름

1. 곡에서 3번 건반(또는 연습 버튼)을 누르면 게임 창 전체를 덮는 설정 화면이 열린다.
2. 1번 건반이나 Enter로 시작한다. 구간 시작 1초 전부터 재생하고, 구간 끝 1초 뒤에 끝난다.
3. 구간이 끝나거나, 게이지가 다 떨어지거나, 중단(Esc, START+SELECT)하면 **결과 화면 없이** 설정 화면으로 돌아온다.
4. 설정 화면에서 Esc나 START+SELECT 1초로 선곡에 돌아간다.

기록·리플레이·IR은 이전처럼 남기지 않는다.

## 설정 항목

| 항목 | 범위 (한 번 / 4번 건반을 누른 채) | 기본값 |
|---|---|---|
| START TIME | 0 ~ 곡 길이 −2초 (0.1초 / 2.5초). 올리면 END를 밀어낸다 | 0 |
| END TIME | START+1초 ~ 곡 길이 +1초 (0.1초 / 2.5초) | 곡 끝 +1초 |
| GAUGE TYPE | ASSIST EASY, EASY, NORMAL, HARD, EX-HARD, HAZARD, GRADE, EX GRADE, EXHARD GRADE | NORMAL |
| GAUGE CATEGORY | FIVEKEYS, SEVENKEYS, PMS, LR2. 바꾸면 GAUGE VALUE를 초기화 | 채보의 키 모드 |
| GAUGE VALUE | 시작 게이지 1 ~ 100 (1 / 10) | 20 |
| JUDGERANK | 1 ~ 400 % (1 / 25) | 채보 값 |
| TOTAL | 10 ~ 5000 (5 / 25) | 채보 값 |
| FREQUENCY | 50 ~ 200 % (5 / 25) | 100 |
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

## 설정 화면

- NOTETYPE 그래프는 초 단위 노트 분포(건반·스크래치·롱·지뢰)다. JUDGE와 EARLYLATE는 직전 연습 플레이의 판정 분포이며 한 번 플레이해야 나온다.
- START·END·FREQUENCY 행에서는 구간 미리듣기가 나온다(beatoraja에는 없는 Soluthm 기능).
- 마우스: 행의 값 왼쪽/오른쪽 절반 클릭, 휠로 값 변경.

## beatoraja와 다른 점 · 한계

- 설정 화면은 Soluthm이 직접 그린다. beatoraja·LR2 스킨의 연습 화면은 지원하지 않는다.
- 24KEY가 없어 KEYBOARD 게이지 분류는 없다.
- PMS 게이지는 beatoraja의 최대 120 대신 100까지다(기존 게이지 구현과 같음).
- 클래스(GRADE) 게이지는 스킨에서 하드 게이지 모양으로 보인다.
- 구간이 끝나거나 게이지가 떨어지면 연출 없이 바로 설정 화면으로 돌아온다.
- 플레이 중 다시 시작(F5)한 경우 JUDGE·EARLYLATE 그래프에는 다시 시작 전 판정도 합쳐진다.
- 실제 창에서 설정 화면과 연습 플레이를 눌러 보는 확인은 하지 않았다(2026-12-07 기준 Release 빌드와 `BmsPracticeTests`, `BmsGrooveGaugeTests`만).
