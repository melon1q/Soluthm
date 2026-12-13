# BMZ 스킨 확장 호환 (1단계)

BMZ Player는 별도의 스킨 형식 없이 beatoraja JSON/Lua 스킨에 BMZ 전용 ID·속성·Lua API를 더하는 방식을 쓴다. Soluthm은 이 확장 중 일부를 beatoraja 스킨 로더에서 처리한다. 구현은 BMZ 공개 문서(`docs/skin.md`, `docs/skin-compatibility.md`)와 참고 스킨(WMII FHD 플레이·결과)의 동작을 기준으로 했다. BMZ 소스 코드(GPL-3.0)는 사용하지 않았다.

## 감지

스킨은 Lua 전역 `bmz` 테이블이 있는지로 BMZ를 감지하고 BMZ 전용 분기로 들어간다. Soluthm은 **플레이 스킨(7·5·14·10·9키, 배틀, 24키)과 결과·코스 결과 스킨**에만 이 테이블을 제공한다. 선곡 스킨(예: mz-select의 일일 통계) 같은 다른 화면은 BMZ 분기에 필요한 데이터가 없으므로 제공하지 않는다.
- `bmz.option(name, default)`와 `bmz.get_option(name, default)`는 항상 `default`를 돌려준다. Soluthm에는 BMZ 플레이어 설정이 없기 때문이다.
- 2026-12-13 기준으로 기본 설치 스킨(`Assets/Skins`, `Theme`) 중 `bmz`를 참조하는 스킨은 없다. 사용자가 따로 설치한 BMZ 대응 플레이·결과 스킨은 이제 BMZ 분기로 동작하며, 미지원 항목은 아래 표와 같다.
- `bmz`와 관계없이 모든 beatoraja Lua 스킨에 적용되는 변경이 세 가지 있다. 기본 설치 스킨 중 해당하는 것은 없다.
  - **문자열 `draw`**: 이전에는 무시되어 항상 표시했다. 이제 조건식으로 평가하고, 오류가 나면 숨긴다.
  - **이벤트 42/43**: 플레이·결과 화면에서도 레인 옵션 값을 보고한다.
  - **`float_number(113)`**: 이전에는 BAD 수를 돌려줬다. 이제 최고 EX 점수 비율을 돌려준다.

## 지원

| 확장 | 내용 |
|---|---|
| `main_state.float` | `float_number`의 별칭 |
| float 113 | 최고 EX 점수 비율(0~1). 최고 기록이 있으면 0보다 큼 |
| 숫자 1978 | EX 점수 − 다음 등급 경계(전체 노트 기준, E 2/9 … AAA 8/9, MAX). MAX에 도달하면 0. 플레이·결과 화면 |
| 이벤트·이미지셋 344 / 345 | 1P/2P 배치 옵션. 0~9는 beatoraja와 같은 순서 |
| 이벤트 42 / 43 | 이전에는 선곡 화면에서만 값이 있었다. 이제 플레이·결과 화면에서도 이번 플레이의 레인 옵션을 보여준다(리플레이는 저장된 옵션) |
| 옵션 1921 | SELECT(E2) 버튼을 누르고 있는 동안 참. 플레이·결과 화면 |
| 옵션 1988 / 1989 / 1990 | 판정 규칙: beatoraja / LR2oraja / DX. Soluthm은 LR2 판정을 쓰므로 1989가 켜지고, LR2 판정 이전에 저장된 리플레이는 1988이 켜진다 |
| 문자열 `draw` | `"number(1901)==1 && !option(32)"`처럼 문자열로 된 조건식. `&&` `||` `!=` `!`와 Lua 문법을 받는다. 사용할 수 있는 이름: `number`, `option`, `float_number`, `text`, `timer`, `timer_off`, `nearest_rank(등급, plus/minus)`, `nearest_rank_sign(plus/minus)`, `wmii_next_rank_stage(n)`, 등급 이름 `MAX AAA AA A B C D E F`. 결과는 Lua의 참·거짓 규칙을 따른다(nil·false만 거짓). 오류가 난 식은 거짓으로 처리되고, 다른 Lua 콜백에는 영향을 주지 않는다 |

`nearest_rank`는 가장 가까운 등급 경계와, 점수가 그 경계 위(plus)인지 아래(minus)인지를 판정한다. `wmii_next_rank_stage`는 다음 목표 등급을 판정하며 7이 E, 1이 AAA, 0이 MAX다. 두 함수 모두 BMZ 문서에 정의가 없어서, WMII 스킨의 non-BMZ 경로 함수(`utils.lua`)와 같은 결과가 나오도록 맞췄다.

## WMII가 스킨 목록에 나오지 않던 문제

BMZ 확장과는 별개로, beatoraja Lua 호환성 문제 두 가지 때문에 스킨 헤더를 읽지 못해 목록에서 빠져 있었다.
- `require("lua/constants")`처럼 `/`로 구분한 모듈 이름을 거부했다. 이제 `lua.constants`와 같은 파일로 읽는다. 앞뒤 구분자와 `..`는 계속 거부한다.
- `main_state.offset(id)`가 없었다. 이제 `{x,y,w,h,r,a}`를 모두 0으로 돌려준다. Soluthm에는 플레이어별 오프셋 조정이 없다.

WMII 플레이 스킨 8종(7·5·14·10키, wide·ac)은 헤더 읽기와 본문 로드까지 확인했다. 결과·코스 결과 스킨은 헤더 읽기(종류 7, 15)까지만 확인했다.

## 미지원

| 확장 | 결과 |
|---|---|
| 배치 10 F-RANDOM, 11 MF-RANDOM | Soluthm에 없는 옵션이다 |
| FAST/SLOW 스크래치·건반 분리 (타이머 19010/19011, 옵션 19030/19031/19040/19041) | 스킨 옵션 "FAST / SLOW SEPARATION (BMZ ONLY)"을 SCRATCH / KEYS로 바꾸면 FAST/SLOW가 표시되지 않는다. 기본값(COMBINED)에서는 정상 표시 |
| BPM 변화 예고 (`bmzBpmChangePreview`, 19061~19068) | 스킨 옵션 "BPM CHANGE PREVIEW (BMZ ONLY)"을 켜도 표시되지 않는다. 기본값은 OFF |
| `note.auto` (AUTO SCRATCH 노트 이미지) | 읽기만 하고 사용하지 않는다. 일반 노트 이미지로 그린다 |
| 타이머 19075, 텍스트 20100~20105·20400~20411, `difficulty_tables()`, `bmzPlayFadein/Fadeout/ClearCompletion`, `songlist.banner`, 스킨 타입 21~24 | 구현하지 않았다. 참고 스킨에서 쓰지 않아 동작을 확인할 수 없다 |
| 숫자 1977·1979·1980, 옵션 1981~1985 | 구현하지 않았다 |

## 참고 스킨에서 달라지는 점

WMII FHD 플레이·결과 스킨은 BMZ로 감지되면 다음이 달라진다.
- 레인 옵션 표시가 12칸 이미지(344)로 바뀐다.
- 결과 화면에 판정 규칙 이미지(LR2oraja)가 표시된다.
- 결과 화면 상세 패널이 SELECT 키로 열리고 닫힌다.
- 그래프 영역의 다음 등급·근접 등급 표시가 문자열 `draw` 조건과 숫자 1978로 동작한다.
- 곡 정보의 표 레벨 텍스트(1002)는 정리 과정을 건너뛰지만, Soluthm은 이 텍스트를 제공하지 않아 어느 쪽이든 빈 칸이다.
- 연습 모드 표시(`property.isPractice`)를 설정하지 않는다.

## 확인 상태

- Release 빌드와 `SoluthmBeatorajaSkinTests` 통과. 새 테스트는 `bmz` 테이블, `main_state.float`, 문자열 조건식(등급 경계 계산, `&&` `||` `!=`, 정의되지 않은 함수)을 확인한다.
- **미검증**: 실제 WMII 스킨 로드와 화면 표시. 스킨 배포 규정에 따라 저장소와 테스트에는 WMII 파일을 넣지 않았다.
