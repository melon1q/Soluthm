# 24KEY (keyboard-24k) 지원

확인: 2026-12-21, 기준 커밋 `d6f1be6` + 24KEY 구현 커밋. 검증 수준: Release 빌드, 관련 자동 테스트(bmson 레인, 키 프로필, 리플레이, 스킨 변환)와 beatoraja `play24.json` 변환. **실제 플레이 화면과 입력은 확인하지 않음.**

24KEY는 beatoraja의 KEYBOARD_24K와 같은 모드다. 건반 24개(두 옥타브)와 휠 위·아래, 모두 26레인이다. BMS 채널에는 이 모드가 없어 bmson(`mode_hint: "keyboard-24k"`)만 해당한다.

## 레인
| 엔진 레인 | bmson `x` | beatoraja 스킨 `note.dst` 순서 | 화면 |
|---|---|---|---|
| 0~23 | 1~24 | 1~24번째 | 건반(12개마다 도레미… 흑백 배치) |
| 24 | 25 | 25번째 | 휠 위 |
| 25 | 26 | 26번째 | 휠 아래 |

휠은 스크래치로 세지 않으며, 랜덤 계열 옵션은 건반 24개만 섞고 휠은 옮기지 않는다.

## 기본 키
설정의 키 배치 "24키", 키 설정 화면의 24KEY에서 바꾼다. INI 섹션은 `[KeyBindings24]`이다. Q·W·숫자·Enter는 화면 조작 키라 쓸 수 없다.

- 1옥타브: Z S X D C V G B H N J M
- 2옥타브: E R T Y U I O P [ ] \ '
- 휠 위: 왼쪽 Shift, 휠 아래: 왼쪽 Ctrl

## 지원 상태
| 항목 | 상태 | 근거 |
|---|---|---|
| bmson 24KEY 읽기, 재생, 판정, 오토플레이, 리플레이 | 구현 완료 | `BmsonParser.h`, `GameplayInput.inl`, `Replay.h` |
| 키보드 입력과 키 설정 | 구현 완료 | `KeyProfiles.h`, `KeyLaneMap.h`, `KeyConfigScreen.inl` |
| 기본 레인 화면(스킨이 없을 때) | 구현 완료 | `LaneLayout.h` |
| beatoraja 24KEY 플레이 스킨(type 16) | 구현 완료 | 스킨 선택의 24KEY 슬롯(`[LR2Skin] Play24`), `BeatorajaSkin.cpp` |
| 게이지 | 부분 구현 | ASSIST EASY·EX-HARD·HAZARD와 게이지 시프트는 beatoraja KEYBOARD 표, NORMAL·EASY·HARD는 다른 모드와 같은 LR2 규칙 |
| 판정 폭 | 부분 구현 | 다른 모드와 같은 LR2 규칙. beatoraja의 KEYBOARD 전용 판정 폭은 쓰지 않는다 |
| 선곡 키 필터 | 구현 완료 | 24K 항목. 라이브러리에 24KEY 채보가 있을 때만 나온다 |
| MIDI 건반, 컨트롤러로 레인 입력 | 미구현 | beatoraja의 기본 입력은 MIDI다 |
| START/SELECT를 누른 채 건반으로 하는 배속·옵션 조작 | 미구현 | 24KEY 건반에는 논리 버튼이 없다. 방향키와 마우스 휠은 그대로 쓴다 |
| 24KEY DOUBLE(type 17), DP·BATTLE 옵션, G-BATTLE | 미구현 | |
| LR2 24KEY 스킨 | 미구현 | LR2에 이 화면이 없다 |

## 스킨 번호
건반 10번부터는 beatoraja의 확장 번호를 쓴다.

| 용도 | 1~9번 | 10~26번 |
|---|---|---|
| 폭발 타이머 | 51~59 | 1010~1026 |
| 홀드 타이머 | 71~79 | 1210~1226 |
| 누름 / 뗌 타이머 | 101~109 / 121~129 | 1410~1426 / 1610~1626 |
| HCN 활성 / 손실 타이머 | 251~259 / 271~279 | 1810~1826 / 2010~2026 |
| 마지막 판정 ref | 501~509 | 1510~1526 |

옵션 1160은 24KEY일 때 참, 1161(24KEY DOUBLE)은 항상 거짓이다. 20208은 24를 돌려준다.

## 이전 버전에서 넘어올 때
이전 버전은 24KEY bmson을 "읽을 수 없는 채보"로 곡 정보 캐시에 저장했다. 이제 읽지 못한 bmson의 캐시는 믿지 않고 다음 폴더 스캔 때 다시 읽으므로 캐시를 지울 필요가 없다. 끝내 읽지 못하는 bmson은 스캔마다 다시 읽는다.
