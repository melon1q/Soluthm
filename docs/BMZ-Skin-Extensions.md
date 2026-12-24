# BMZ 스킨 확장 호환

갱신: 2026-12-21 (코드 대조). beatoraja 스킨 전반의 지원 범위는 [BeatorajaSkinSupport.md](BeatorajaSkinSupport.md)를 본다.

## 연결 현황

2026-12-22에 `e475b96` 기준 작업 트리에서 `panel`의 색 앞에 붙는 `#` 처리를 추가했다. `src/skin/beatoraja/BeatorajaSkin.cpp`와 `SoluthmBeatorajaSkinTests`의 변환 결과를 확인했다. 실제 외부 스킨의 출력은 미확인이다.

| 화면 (beatoraja type) | beatoraja 스킨 | `bmz` 테이블 |
|---|---|---|
| 플레이 7·5·14·10·9키 (0~4) | 연결 | 제공 |
| 24KEY (16) | 연결. [24KEY 지원](Keyboard24Mode.md) | 제공 |
| 4KEYS·6KEYS·8KEYS (22·23·24) | 연결. [4K·6K·8K 지원](KeyModes4K6K8K.md) | 제공 |
| 24KEY DOUBLE (17) | 로더만 통과. 모드와 적용 슬롯이 없다 | 제공 |
| 배틀 플레이 (12·13) | 지원하지 않음. 배틀 화면은 [LR2 배틀 스킨](Lr2SkinCompatibility.md)만 쓴다 | 쓰이지 않음 |
| 선곡 (5) | 연결 | 제공 |
| 결정 (6) | 연결 | 제공 |
| 결과·코스 결과 (7·15) | 연결 | 제공 |
| 키 설정 (8) | 연결 (키 목록은 Soluthm이 스킨 위에 그린다) | 제공 |
| 스킨 선택 (9) | 연결 (미리보기 이미지 제외) | 제공 |

G-BATTLE(저장한 리플레이와의 대전)은 LR2 배틀 스킨 전용이다. beatoraja 선곡 화면의 DP 버튼(54)은 G-BATTLE을 뺀 네 값만 돌고, G-BATTLE이 선택돼 있으면 OFF로 보인다. BMZ 상대 정보 옵션 20200~20203도 연결하지 않았다.

## 개요

BMZ Player는 별도의 스킨 형식 없이 beatoraja JSON/Lua 스킨에 BMZ 전용 ID·속성·Lua API를 더하는 방식을 쓴다. Soluthm은 이 확장 중 일부를 beatoraja 스킨 로더에서 처리한다. 구현은 BMZ 공개 문서(`docs/skin.md`, `docs/skin-compatibility.md`)와 참고 스킨(WMII FHD 플레이·결과)의 동작을 기준으로 했다. BMZ 소스 코드(GPL-3.0)는 사용하지 않았다.

## 목록 표시

스킨 목록은 이름 앞에 형식을 적는다: LR2 스킨은 `[LR2]`, beatoraja 스킨은 `[beatoraja]`, 그중 BMZ 확장을 쓰는 것은 `[BMZ]`(`readHeader`의 `bmz`).
다음 중 하나면 `[BMZ]`다. 주석과 문자열 속의 "bmz"는 세지 않는다.

- 불러온 Lua 코드에 전역 `bmz`나 `bmzDetailMenu` 같은 이름, 또는 숫자 19061·19062·19170·19250이 있다.
- 스킨 데이터에 `bmz…` 필드, `act` -10100, 또는 BMZ 전용 `ref`(344·345·1902·1930~1959·1978과 위 숫자)가 있다.
- 4·6·8KEY 플레이 스킨(type 22~24)이다.

옵션 ID만 BMZ 것을 쓰는 스킨은 스킨 자체 옵션 번호와 구분할 수 없어 `[beatoraja]`로 나온다.

## 감지

스킨은 Lua 전역 `bmz` 테이블이 있는지로 BMZ를 감지하고 BMZ 전용 분기로 들어간다. Soluthm은 beatoraja 스킨을 받는 모든 화면에 이 테이블을 둔다(사운드셋 10·테마 11은 화면이 없어 제외). 테이블이 있다고 BMZ 전용 값이 모두 있는 것은 아니다. 선곡 화면의 값은 아래 "선곡 화면"에 적은 것만 있고, 결정·키 설정·스킨 선택 화면용 BMZ 값은 새로 연결하지 않았다. 따라서 BMZ 분기로 들어간 스킨의 해당 요소는 비거나 0으로 나올 수 있다.
- `bmz.option(name, default)`와 `bmz.get_option(name, default)`는 항상 `default`를 돌려준다. Soluthm에는 BMZ 플레이어 설정이 없기 때문이다.
- 저장소가 동봉하는 스킨(`Assets/Skins`, `skins`) 중 Lua 전역 `bmz`를 참조하는 것은 없다(2026-12-20 확인). `Assets/Skins/Meridian`(2026-12-24)은 JSON 스킨이라 이 테이블 없이 BMZ 번호와 `panel`만 쓴다([MeridianSkin.md](MeridianSkin.md)). 사용자가 따로 설치한 BMZ 대응 스킨은 BMZ 분기로 동작한다.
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
| 옵션 1988 / 1989 / 1990 | 판정 규칙: beatoraja / LR2oraja / DX. Soluthm은 LR2 판정을 쓰므로 1989가 켜지고, LR2 판정 이전에 저장된 리플레이는 1988이 켜진다. BMZ 공개 문서는 LR2 판정을 1991로 따로 정의하지만(2026-12-23 확인) Soluthm은 1991을 처리하지 않는다 |
| 문자열 `draw` | `"number(1901)==1 && !option(32)"`처럼 문자열로 된 조건식. `&&` `||` `!=` `!`와 Lua 문법을 받는다. 사용할 수 있는 이름: `number`, `option`, `float_number`, `text`, `timer`, `timer_off`, `nearest_rank(등급, plus/minus)`, `nearest_rank_sign(plus/minus)`, `wmii_next_rank_stage(n)`, 등급 이름 `MAX AAA AA A B C D E F`. 결과는 Lua의 참·거짓 규칙을 따른다(nil·false만 거짓). 오류가 난 식은 거짓으로 처리되고, 다른 Lua 콜백에는 영향을 주지 않는다 |

| 옵션 1901, 숫자 1902 | FLOATING(고정 녹색 숫자) 사용 여부와 목표 녹색 숫자(꺼져 있으면 0). 옵션은 선곡·플레이·결과, 숫자는 선곡·플레이 화면 |
| 숫자 450~459 / 460~469 | 1P / 2P 배치. 왼쪽부터 각 건반 자리에 온 원래 건반 번호(1부터)이고, 스크래치는 마지막 건반 다음 칸이다. S-RANDOM·SPIRAL처럼 배치가 고정되지 않는 옵션과 없는 쪽은 0. 플레이·결과 화면(코스 결과 제외) |
| 숫자 19170 | 지금 표시 중인 PGREAT의 방향: 1 FAST, 2 SLOW, 0 어긋남 없음(ms 반올림)·다른 판정·오토. 플레이 화면 |
| 숫자 1930~1942, 텍스트 1943·1950~1959, `act` -10100 | 선곡 화면의 오늘 통계. 아래 "오늘 통계" 참고 |
| `panel` | `RRGGBB`·`RRGGBBAA` 색 사각형. 앞의 `#`은 선택 사항이며 알파 00은 클릭만 받는 투명 영역 |
| `main_state.select_pressed()` | 옵션 1921과 같다 |

`nearest_rank`는 가장 가까운 등급 경계와, 점수가 그 경계 위(plus)인지 아래(minus)인지를 판정한다. `wmii_next_rank_stage`는 다음 목표 등급을 판정하며 7이 E, 1이 AAA, 0이 MAX다. 두 함수 모두 BMZ 문서에 정의가 없어서, WMII 스킨의 non-BMZ 경로 함수(`utils.lua`)와 같은 결과가 나오도록 맞췄다.

## WMII가 스킨 목록에 나오지 않던 문제

BMZ 확장과는 별개로, beatoraja Lua 호환성 문제 두 가지 때문에 스킨 헤더를 읽지 못해 목록에서 빠져 있었다.
- `require("lua/constants")`처럼 `/`로 구분한 모듈 이름을 거부했다. 이제 `lua.constants`와 같은 파일로 읽는다. 앞뒤 구분자와 `..`는 계속 거부한다.
- `main_state.offset(id)`가 없었다. 이제 `{x,y,w,h,r,a}`를 모두 0으로 돌려준다. Soluthm에는 플레이어별 오프셋 조정이 없다.

WMII 플레이 스킨 8종(7·5·14·10키, wide·ac)은 헤더 읽기와 본문 로드까지 확인했다. 결과·코스 결과 스킨은 2026-12-23에 `1c31e59` 기준 작업 트리에서 본문 변환까지 확인했다: 합성한 결과 값으로 불러오면 결과 571개, 코스 결과 211개 요소이며, 리플레이 저장·즐겨찾기 버튼과 랭킹 슬라이더(`irListSlider`)가 연결된다([결과 화면](BeatorajaSkinSupport.md)). 게임 화면은 확인하지 않았다.

## WMII 화면에서 동작하지 않던 부분 (beatoraja 호환)

| 증상 | 원인과 수정 |
|---|---|
| 점수 그래프(현재·최고·목표 막대)가 나오지 않음 | 첫 키프레임의 높이가 0이고 나중에 커지는 애니메이션을 크기 0으로 보고 버렸다. 이제 넓이가 생기는 키프레임이 하나라도 있으면 읽는다 |
| 턴테이블이 돌지 않음 | beatoraja 오프셋 1·2(스크래치 각도 1P·2P)를 처리하지 않았다. 이제 엔진이 계산한 턴테이블 각도만큼 회전한다(2P도 같은 각도) |
| 결과 화면의 FAST/SLOW·공POOR·콤보 브레이크·게이지·판정 평균·표준편차 숫자가 비어 있음 | 410~427, 107, 374~377, 96 번호가 플레이 화면에서만 연결되어 있었다. 이제 결과 화면에서도 이번 플레이 값을 보여준다. 판정 평균(374/375)은 2026-12-23부터 beatoraja와 같이 이른 쪽이 +이고 소수부에도 부호가 있다(그 전에는 늦은 쪽이 +였다) |

다음 항목은 이번에 고치지 않았다.
- 결과 화면 게이지 그래프(`gaugegraph`): 이후 지원했다. 실행형 Lua 스킨에서는 2026-12-23부터 읽는다
- 라이벌·타깃 이름 텍스트(텍스트 1): 플레이·결과는 이후 지원했다. 선곡은 2026-12-23에 연결했다(라이벌 프로필 이름)
- 결과 배경 이미지: 스킨 ZIP의 `parts/BG/*` 폴더가 비어 있어 사용자가 이미지를 넣어야 한다. beatoraja에서도 같다

## 선곡 스킨이 보이지 않던 회귀와 전체 스킨 로드 비교

0에서 커지는 요소를 받아들인 뒤, ModernChic 선곡 스킨(요소 2,500여 개)의 애니메이션 데이터가 확장 데이터 예산(1 MiB)을 넘었다. 이 때문에 스킨 전체를 읽지 못했다. 확장 데이터 예산을 JSON 예산의 4배로 따로 잡아 해결했다.

2026-12-13에 설치된 beatoraja 스킨 118개(`Assets/Skins`, `Theme`)를 헤더의 화면 종류대로 불러와 `main` 빌드와 비교했다.
- 읽다가 실패하게 바뀐 스킨은 없다.
- 달라진 점은 0에서 커지는 요소가 더해져 요소 수가 늘고 경고가 줄어든 것뿐이다. ModernChic 선곡 스킨은 요소 2,411개·경고 142개에서 2,518개·35개가 됐다.
- WMII 배틀 스킨 4개는 다른 배틀 스킨처럼 지원하지 않는 종류로 실패한다.
- 이 비교는 로더 수준에서만 했다. 새로 포함된 요소가 화면에 맞게 그려지는지는 확인하지 않았다.

## beatoraja 비트맵 폰트(.fnt)

beatoraja 스킨의 `font`에 `.fnt`(AngelCode BMFont 텍스트 형식)를 지정하면, 이제 그 글자 그림으로 텍스트를 그린다.
- 스킨을 불러올 때는 글자표만 읽는다. 페이지 그림(PNG/TGA)은 문자열에 필요한 장만 그릴 때 풀고, 쓰인 글자만 렌더러 캐시(최대 96 MB)에 남긴다. 페이지 하나는 2048×2048(약 16 MB)이고 폰트 하나에 수십 장이 있을 수 있기 때문이다.
- 글자 크기는 텍스트의 `size`를 폰트의 `info size`로 나눈 비율로 맞춘다. TTF처럼 dst 높이를 글자 크기로 쓰지 않는다. WMII 곡 제목은 `size = 26`, dst 높이 41이라 이 둘이 다르면 글자가 1.4배 커진다. `overflow` 1/2는 상자 폭에 맞게 줄인다.
- `type = 1`(거리장 폰트)은 알파값을 경계 0.5 기준으로 다시 날카롭게 만들어 그린다.
- 문자열에 폰트에 없는 글자가 하나라도 있으면(예: 일본어 폰트에 한글), 그 문자열 전체를 기존 시스템 폰트로 그린다.
- 처음 쓰는 페이지는 디코딩에 약 25–40 ms가 걸린다. 곡이 바뀔 때 한 번이면 되는 플레이·결과 화면에서는 문제가 없다. 다만 선곡 화면에서 비트맵 폰트를 쓰면 스크롤할 때 끊김이 생길 수 있다.

## 코스 스테이지 옵션

코스(`bms::course::Run`)를 진행하는 동안 플레이·결정·결과 화면에 현재 스테이지를 넘긴다.
- 마지막 스테이지는 289(STAGEFINAL)이다.
- 그 앞의 1–4번째 스테이지는 280–283(STAGE1–4)이다.
- 코스 중에는 290(COURSE)이 참이다.
- 코스가 끝난 직후의 결과 화면에서도 마지막 스테이지 값을 유지한다.

코스가 아니면 이 옵션들은 모두 거짓이다. 이전에는 모르는 옵션이라 조건에서 빠져서, WMII의 FIRST~FINAL STAGE 배너가 EXTRA STAGE 위에 전부 겹쳐 그려졌다.

## 선곡 화면 (Luxez-Flat 기준)

**Lua 실행 환경**
- `require("event_util")`: beatoraja 내장 모듈이다. 조건이 바뀔 때 동작을 호출하는 `event_observe_turn_true` / `turn_false` / `boolean` / `event_min_interval`을 제공한다.
- `io.open(path, "r")`: 스킨을 불러오는 동안 스킨 폴더 안의 텍스트 파일을 읽기 전용으로 연다.
  - beatoraja 실행 폴더 기준 경로(`skin/<폴더>/...`)는 스킨 폴더 기준으로 바꾼다. 스킨 폴더 이름이 원래 이름과 달라도 된다(예: `Luxe_Flat` → `Luxez-Flat`).
  - 읽을 수 없는 파일은 이전처럼 빈 파일로 열린다.
  - 쓰기(`"w"`)는 받기만 하고 버린다.
- `dofile`도 같은 경로 변환을 거친다.
- 스킨 커스텀 타이머(10000–19999, beatoraja 공통 기능):
  - `main_state.set_timer(id, time)`로 켜고, `main_state.timer_off_value`를 주면 끈다. 엔진 타이머(10000 미만)는 바꿀 수 없다.
  - `customTimers`에 `timer` 함수가 있으면 매 프레임 실행한다. 함수가 정수를 돌려주면 그 값이 타이머 시작 시각이 된다.
  - 정수 커스텀 타이머 번호를 쓰는 `destination`도 그린다. 이전에는 "event timer N is not supported"로 버렸다.
  - 선곡 화면에 다시 들어오면 모두 꺼진 상태로 시작한다. 스킨이 켤 수 있는 타이머는 4,096개까지다.
  - 이전에는 `set_timer`가 없어, 설정·도움말·점수 창 버튼을 누르면 Lua 오류가 나고 창이 열리지 않았다.

**BMZ 선곡 값**
- 20208: 선택한 차트의 키 수(7/5/14/10/9/24/4/6/8, 없으면 0). 1903·1904처럼 Lua의 `number()`만 지원한다
- 1903·1904(키 모드 수, 스크래치 포함 레인 수): Lua의 `number()`만 지원한다. JSON의 `ref`와 `event_index`로는 아직 읽을 수 없다.
- 1905~1912(4K 5K 6K 7K 8K 9K 10K 14K), 1913(스크래치 없음), 1914(싱글), 1915(더블), 20500(24K) 옵션. 20501(48K)은 항상 거짓이다.
- 19250: 선곡 키 필터 번호(0 ALL, 1 5K, 2 7K, 3 10K, 4 14K, 5 9K, 6 24K, 10 4K, 11 6K, 12 8K). `image`·`imageset`의 `ref`, 숫자, `event_index`로 읽는다. 이름 `bmz_select_mode_index`를 `value`에 쓰는 방식은 지원하지 않는다. `ref=11`은 4K·6K·8K·24K 필터에서 0(ALL)이다.
- 19168: LN 모드가 FORCE LN/CN/HCN인지 여부
- 20200–20203: G-BATTLE 상대 정보. Soluthm의 G-BATTLE은 LR2 배틀 스킨에만 연결돼 있어 거짓이다. 그래서 BMZ 배틀 정보 패널은 숨고 원래 패널이 보인다.
- `bmz_select_mode` 텍스트(ref 없음): 키 모드 필터 이름(ALL, 7KEYS, 5KEYS, 14KEYS, 10KEYS, 9KEYS, 4KEYS, 6KEYS, 8KEYS, 24KEYS)

**확인한 것**
- Luxez-Flat 선곡 스킨이 요소 1,747개로 로드된다. 이전에는 `event_util`이 없어 로드되지 않았다.
- Lua 콜백 667개를 세 프레임 동안 실행해도 꺼지지 않았다.
- 설치된 선곡 스킨 9개가 모두 로드된다.
- Luxez-Flat에서 SETTINGS를 누르면 설정 창이 열리고 닫기 버튼으로 닫힌다(오프스크린 렌더로 확인).
- Q·W·5 옵션 패널(PLAY / ASSIST / DETAIL OPTION)의 배경 이미지가 x=-1920에서 미끄러져 들어온다. 이전에는 화면 전체 크기 요소의 클립이 처음 위치(화면 밖)에 고정돼 있어 패널 이미지가 잘려 사라졌다. 지금은 클립이 애니메이션 이동을 따라간다.

**옵션 패널 (Q·W·5)**
- PLAY OPTION의 TARGET SCORE 목록: 텍스트 3이 현재 목표, 201~209가 그 위(가까운 것이 아래), 210~218이 그 아래다. Soluthm 목표 6가지(MY BEST, RANK AAA/AA/A, DEFAULT, OFF)를 버튼 77처럼 돌려 가며 채우고, 한 바퀴를 넘는 칸은 비운다.
- ASSIST OPTION(SELECT를 누른 채 건반 1~7, 또는 `act` 클릭)은 Soluthm 설정과 연결된다.
  - 302 REGUL SPEED → 하이스피드 고정 CONSTANT, 304 LEGACY NOTE → 플레이 도구의 LEGACY, 305 MARK NOTE → 처리한 노트 표시, 306 BPM GUIDE → BPM 가이드, 307 NO MINE → 플레이 도구의 지뢰 없음. 표시(OFF/ON)와 전환 모두 실제 설정을 쓰고 저장한다. LEGACY·NO MINE을 바꾸면 LN 모드를 바꿀 때처럼 기록 목록을 다시 읽는다.
  - 아래 네 옵션은 beatoraja·BMZ의 공개 동작을 바탕으로 새로 구현했다(`src/ExtraModes.h`). 설정은 `[PlayTools]`의 `ExpandJudge`, `JudgeArea`, `ExtraNote`(0~3), `ExtraLongNote`(0~5)에 저장한다. 코스 플레이에서는 꺼진다.
  - 301 EXPAND JUDGE(SELECT+1): beatoraja 기본 비율대로 PGREAT·GREAT 폭을 4배로 넓히되 BAD를 넘지 않게 하고, GOOD은 GREAT보다 좁아지지 않게 한다. BAD·POOR는 그대로다. 공식 키 판정, RANK 비례 판정, LR2 판정에 모두 적용한다. 켜면 기록되지 않는다. Soluthm은 LN 떼기 허용 폭을 GOOD 폭으로 잡으므로 이것도 함께 넓어진다(beatoraja는 기본 설정에서 LN 떼기 폭을 바꾸지 않는다).
  - 303 JUDGE AREA(SELECT+3): 플레이 중 레인마다 판정선에서 위쪽으로 이른 쪽 PGREAT(파랑)·GREAT(초록)·GOOD(노랑)·BAD(주황)·공POOR(빨강) 구간을 투명도 약 12.5%의 띠로 그린다. 그 시간만큼 떨어진 노트가 지금 그려지는 위치까지가 띠의 끝이라 하이스피드·BPM·SCROLL을 따른다. 노트와 레인 커버 아래에 그린다. 기록에는 영향이 없다. GDI 대체 렌더에서는 그리지 않는다.
  - 350 EX NOTE(클릭, OFF / ADD LEVEL 1~3): beatoraja EXTRA NOTE 방식. 같은 시각의 BGM 키음을 최대 레벨 개수만큼 그 시각에 빈 건반 레인(스크래치 제외)으로 옮겨 연주 노트로 만든다. 소리와 시각은 그대로다. 같은 소리는 전에 쓴 레인을 우선하고, 아니면 레인을 차례로 돈다. Soluthm은 같은 레인의 다른 노트·LN·지뢰와 50ms 이상 떨어진 경우만 빈 레인으로 본다. 같은 채보면 늘 같은 결과다. 실제로 옮긴 소리가 있으면 기록되지 않는다.
  - 353 EX LONG NOTE(클릭, OFF / REMOVE LN / ADD LN / ADD CN / ADD HCN / ADD ALL): beatoraja LongNoteModifier 방식. REMOVE는 모든 LN을 시작 위치의 일반 노트로 바꾸고 끝 소리를 없앤다. ADD는 일반 노트를 채보의 다음 시점(어느 레인의 노트, BGM, BPM 변화, STOP, 마디선)까지의 LN으로 바꾼다(그때 같은 레인이 비어 있을 때만). ADD ALL은 노트마다 LN/CN/HCN 중 하나를 채보의 옵션 시드로 고르므로 리플레이에서도 같다. beatoraja처럼 REMOVE나 CN·HCN이 실제로 생기면 기록되지 않고, ADD LN만은 평소처럼 기록된다.
  - 기록되지 않는 플레이는 화면에 "ASSIST · 기록되지 않음"이 표시된다. 리플레이의 `assists`에 4(EXPAND), 8×EX NOTE 레벨, 32×EX LONG NOTE 값을 함께 저장한다(1 NO MINE, 2 LEGACY는 기존 값). 선곡 화면의 노트 수 표시는 원래 채보 기준이다.
- DETAIL OPTION 건반(START+SELECT): 1 BGA, 2 GAS(새로 연결), 3 판정 자동 조정, 4/6 HI-SPEED ADJUST(새로 연결, FLOATING 녹색 목표 ∓1, FLOATING이 꺼져 있으면 안내만), 5/7 판정 타이밍.
- SELECT 단독 + 건반, START+SELECT + 2/4/6은 beatoraja 선곡 스킨에서만 동작한다. LR2 선곡 스킨에서는 이전처럼 아무 동작도 하지 않는다.
- DETAIL OPTION의 HI-SPEED ADJUST(312 표시 시간 ms, 313 녹색 숫자)는 FLOATING 녹색 목표값을 보여 준다. FLOATING이 꺼져 있으면 목표가 없어 이전처럼 0이다(하단 바의 HI-SPEED 칸도 같은 값을 쓴다). 판정 타이밍(12), GAS(78)·GAS 하한(341), BGA(72), 판정 자동 조정(75)은 기존처럼 실제 설정을 보여 준다.
- EX NOTE·EX LONG NOTE·GAS 하한 버튼이 비어 보이던 원인은 두 가지였다. 같은 시각의 키프레임 두 개(`a=0` 뒤 `a=255`) 중 처음 것을 써서 투명했고, `mouseRect` 강조 사각형이 늘 위에 그려졌다.

**정보·설정 창 숫자 (새로 연결)**
- 노트 밀도 360~365: 최고(360), 끝부분(362), 평균(364) 밀도와 각각의 소수 두 자리(361·363·365). 곡을 고르면 BPM 그래프와 같은 백그라운드 분석에서 계산한다(`src/NoteDensity.h`). beatoraja 곡 정보의 공개된 계산 방식을 따른다. 1초 단위로 노트 시작·CN/HCN 끝·LN을 누르고 있는 초를 세고 지뢰는 세지 않는다. 최고는 가장 많은 1초, 평균은 평균의 1/4 이상인 초들의 평균, 끝부분은 남은 노트로 게이지를 채울 수 있는 지점(TOTAL 기준) 이후 가장 바쁜 5초의 평균이다.
- 곡 상세 80~84(PGREAT~POOR): 110~114와 같은 최고 기록의 판정 수. 79는 그 곡의 실패 횟수(플레이 − 클리어).
- 플레이어 통계: 17~19 총 플레이 시간(시·분·초), 333 총 판정 수(모든 플레이의 PGREAT~POOR 합), 27~29 Soluthm 실행 후 지난 시간.
- 설정 창 볼륨: 숫자 57~59와 그래프 type 17~19(마스터·키음·BGM). beatoraja는 그래프와 슬라이더의 type을 한 표에서 읽으므로 그래프에서도 볼륨 type을 받는다.

**하단 옵션 바 클릭·검색창**
- BMZ `panel`(색 사각형): Luxez-Flat은 하단 옵션 바의 RANDOM·GAUGE·DP·HSFIX·2P RANDOM 위에 투명 `panel`(`color = "00000000"`)을 놓고 배치에 `act`(42·40·54·55·43)를 붙여 클릭 영역으로 쓴다. Soluthm은 Lua 스킨의 `panel` 표를 읽지 않아 클릭이 안 됐다. 이제 투명(알파 00) `panel`은 아무것도 그리지 않는 클릭 영역이 되고, 동작은 정의나 배치의 `act`를 쓴다. 색이 있는 `panel`(`RRGGBB`·`RRGGBBAA`)은 그 색으로 칠한다(2026-12-21). 색 형식이 아니면 건너뛰고 진단에 남긴다.
- 검색창 배경: 스킨이 387px 이미지에서 388px을 잘라 쓰라고 지정해 버려졌다. 이미지 끝을 2px 이하로 넘는 영역은 이미지 안쪽만 그린다. 그보다 많이 넘는 영역은 이전처럼 건너뛴다.

**오늘 통계 (mz-select `default_playerrank2` 기준, 2026-12-21)**
- 숫자: 1930 플레이 수, 1931 클리어 수, 1932~1936 PGREAT~POOR 수, 1937 空POOR 횟수, 1938 분모로 쓰는 노트 수(PGREAT+GREAT+GOOD+BAD. BMZ 일일 통계는 분모에서 POOR와 空POOR를 뺀다), 1939 완료 노트 수(PGREAT~POOR+空POOR), 1940 EX 점수, 1941 최대 EX(1938×2), 1942 EX 달성률(1940÷1941, 0~10000 정수, 10000이 100%).
- 텍스트: 1943 랭크(EX 비율을 9등분, F~AAA), 1950~1959 최근 플레이한 곡 제목(최신순, 같은 곡을 연달아 한 것은 한 번).
- 값은 플레이 이력 `history.sqlite`에서 오늘(지역 시각) 플레이만 더한다. 판정 규칙이나 LN 모드를 나누지 않는다. 자정이 지나면 0부터 다시 센다. 조회는 이력 worker가 하고, 선곡 화면은 메모리에 있는 합계만 읽는다.
- 空POOR 횟수는 `history.sqlite`의 `empty_poor` 열에 저장한다. 스키마 버전은 1 그대로여서 이전 버전도 같은 파일을 연다. 이 열이 없던 때의 플레이는 BP에서 역산하며, CN/HCN 채보에서는 플레이당 1회 적게 나올 수 있다.
- `act` -10100은 기준 시각을 설정 `[PlayTools] DailyStatsSince`에 적어 그 뒤의 플레이만 세게 한다. 플레이 이력과 기록은 지우지 않는다.

**미지원**
- BMZ 상세 옵션 메뉴(`bmz.get_option("bmz_detail_menu")`): BMZ 설정값이 없으므로 기본값 "0"으로 꺼진 채 둔다.
- BMZ 배틀 문구(텍스트 86, 20207), IR 순위 이름 slider type 0: Soluthm에 해당 데이터가 없어 그리지 않는다. 라이벌(숫자 271, 텍스트 1)은 2026-12-23부터 타깃(현재 설정(F1) → IR → 타깃)에서 고른 로컬 프로필의 값을 쓴다([선곡 화면](BeatorajaSkinSupport.md#선곡-화면-type-5), 실기 확인 전).
- `default_info_songs`·`default_info_random`: 스킨이 가리키는 `select_skinparts/default_info/parts.png`가 스킨 폴더에 없어 그리지 않는다.

## 플레이 화면 (Rmz-skin·WMII 기준)

- Rmz-skin 7키 플레이 스킨의 변환 진단이 29개에서 0개가 됐다.
- 폭발 이펙트(bomb·lnbomb 16개): 이펙트 이미지가 9600×450px로 한 변 상한 8192px을 넘어 통째로 버려졌다. 이미지 한 변 상한을 16384px로 올렸다(전체 픽셀 수 상한 1600만은 그대로). 그래픽 장치가 감당하지 못하는 크기면 오류 대신 그 이미지만 그리지 않는다.
- 숫자: 368 TOTAL, 20 FPS(측정된 화면 갱신 수), 27~29 Soluthm 실행 후 지난 시간(모든 화면).
- 타이머 348·349·350: EX 점수가 전체 노트 기준 A(6/9)·AA(7/9)·AAA(8/9)에 도달하면 켜진다(점수 그래프의 랭크 표시).
- FAST/SLOW 분리(스킨 옵션 "FAST / SLOW SEPARATION (BMZ ONLY)"): 스크래치 판정은 타이머 19010과 옵션 19030 FAST·19040 SLOW, 건반 판정은 타이머 19011과 옵션 19031 FAST·19041 SLOW로 나눠 켠다. 일반 FAST/SLOW(1242/1243)와 같은 조건(표시 설정, PGREAT 제외, 오토 제외)을 따른다. 빈 POOR도 해당 레인 쪽에 반영한다.
- BPM 변화 예고(스킨 옵션 "BPM CHANGE PREVIEW (BMZ ONLY)", mz-select antique 기준): 스킨이 `bmzBpmChangePreview = {leadMs = ...}`를 두면 다음 BPM 변화가 그 시간(1~60000ms, 값이 없으면 2000ms) 안에 들어왔을 때 숫자 19062(지금 BPM)·19061(바뀔 BPM, 반올림한 정수, 음수 가능), 옵션 19064(예고 중)·19065(빨라짐)·19066(느려짐)을 켜고 타이머 19068을 변화마다 다시 시작한다. 변화 시각이 지나면 끈다. 같은 BPM으로의 재지정은 변화로 보지 않고, 같은 시각의 여러 BPM 이벤트는 마지막 값을 쓴다. 채보의 BPM 이벤트를 앞으로만 따라가므로 프레임마다 검색·할당이 없다(`src/BpmChangePreview.h`). 이 블록이 없는 스킨은 계산하지 않는다. 19063·19067은 참고 스킨에서 쓰지 않아 구현하지 않았다.
- 이미지 -100(STAGEFILE)·-101(BACKBMP): 플레이 준비 중 한 번 읽어 채운다(Rmz-skin 로딩 화면). 없으면 비운다.
- WMII 플레이 스킨의 BGA: 주 BGA 배치에 `draw = bgaOn` 함수가 붙어 있다. 이전에는 BGA 배치에 `draw`나 `op` 함수가 있으면 배치 전체를 건너뛰어(`BGA destination timer or callback is not supported`) BGA 영역이 정해지지 않았고, BGA가 창 전체 뒤에 그려져 스킨 배경과 BGA 틀의 검은 바탕(-110)에 가려 검은 화면이 됐다. 이제 이런 배치도 BGA 영역으로 쓴다. 단, BGA 배치의 `draw` 함수는 평가하지 않고 BGA 표시 여부는 게임의 BGA 설정이 정한다(숫자 op와 같은 처리). 그래서 BGA 켜기/끄기 외의 이유로 숨기는 배치가 맨 처음에 있으면 그 사각형이 쓰인다. 진단은 `BGA draw condition is left to the engine's BGA setting`이다. `timer`가 붙은 BGA 배치는 이전처럼 건너뛴다.
- BGA 배치가 여러 개면 하나만 BGA 영역으로 쓴다. 더 불투명한(`a`가 큰) 배치가 나오면 그것으로 바꾸고, 투명도가 같으면 처음 것을 유지한다. mz-select antique는 a=64 사본 위의 선명한 배치, WMII는 주 BGA를 쓴다(뒤따르는 미니 BGA·DP 측면 사본·`draw = isPractice` 연습용 큰 상자는 쓰지 않는다). WMII DP(10/14) 레이아웃은 첫 측면 사본 하나에만 BGA를 그리고, `draw` 함수로 지정한 연습 상자는 연습 패널 위치로 인식하지 않는다.
- WMII에서 남은 진단은 스킨 쪽 문제다. `graph-now-final`은 정의 id(`graph-now-final-frame`)와 배치 id가 다르고, AC 레이아웃의 `loadprogress`는 1024px 이미지 밖(x 1226)을 가리킨다. 라이벌 이름(텍스트 1)은 2026-12-21부터 타깃 이름을 보여준다.
- `note.auto`(AUTO SCRATCH 노트 이미지): `note` 안의 `auto` 표에 `note`·`lnstart`·`lnend`·`lnbody`·`lnactive`·`hcn*` 목록을 `note.note`와 같은 레인 순서로 둔다(mz-select `play7main.lua`는 스크래치 칸에만 id를 넣고 건반 칸은 빈 문자열). AUTO SCRATCH가 대신 치는 레인(1P·2P 스크래치 설정별)의 노트는 그 레인의 `auto` 이미지로 그리고, 해당 부위의 `auto` 이미지가 없으면 일반 이미지로 그린다. 전체 오토플레이에는 적용하지 않는다. `auto`가 없는 스킨은 이전과 같다.

## 미지원

| 확장 | 결과 |
|---|---|
| 배치 10 F-RANDOM, 11 MF-RANDOM | Soluthm에 없는 옵션이다 |
| 타이머 19075, 텍스트 20100~20105·20400~20411, `difficulty_tables()`, `bmzPlayFadein/Fadeout/ClearCompletion`, `songlist.banner`, 스킨 타입 21 | 구현하지 않았다. 참고 스킨에서 쓰지 않아 동작을 확인할 수 없다 |
| 숫자 1977·1979·1980, 옵션 1981~1985 | 구현하지 않았다 |

## 참고 스킨에서 달라지는 점

WMII FHD 플레이·결과 스킨은 BMZ로 감지되면 다음이 달라진다.
- 레인 옵션 표시가 12칸 이미지(344)로 바뀐다.
- 결과 화면에 판정 규칙 이미지(LR2oraja)가 표시된다.
- 결과 화면 상세 패널이 SELECT 키로 열리고 닫힌다.
- 그래프 영역의 다음 등급·근접 등급 표시가 문자열 `draw` 조건과 숫자 1978로 동작한다.
- 곡 정보의 표 레벨 텍스트(1002)는 정리 과정을 건너뛴다. 2026-12-21부터 난이도표에 있는 곡이면 기호를 붙인 레벨이 나온다.
- 연습 모드 표시(`property.isPractice`)를 설정하지 않는다.

## 확인 상태

- `SoluthmBeatorajaSkinTests`가 `bmz` 테이블, `main_state.float`, 문자열 조건식(등급 경계 계산, `&&` `||` `!=`, 정의되지 않은 함수)을 확인한다.
- 실제 스킨은 위 각 절에 적은 범위까지 확인했다(WMII 플레이 8종 로드, Luxez-Flat 선곡 로드와 오프스크린 렌더 등). 모든 요소를 게임 화면에서 눈으로 대조한 기록은 없다.
- 2026-12-20에 결정·키 설정·스킨 선택에도 테이블을 제공하도록 바꿨다. Release 빌드와 `SoluthmBeatorajaSkinTests`(세 종류의 `bmz` 테이블 확인 추가)가 통과했다. 당시 설치돼 있던 세 화면의 스킨 중에는 `bmz`를 참조하는 것을 찾지 못해, 실제 BMZ 스킨의 화면 표시는 확인하지 않았다.
- 2026-12-20에 키 설정 스킨(type 8)을 그리도록 바꿨다. Release 빌드와 `SoluthmBeatorajaSkinTests`(빈 type 8 스킨 로드 확인 추가)가 통과했다. 빈 스킨 위의 목록은 화면 밖 렌더와 함수 호출(클릭·키 지정·되돌리기·닫기)로 확인했고, 게임 창에서의 조작과 실제 type 8 스킨은 확인하지 않았다.
- 2026-12-21에 위 표의 1901·1902, 450~469, 19170, 오늘 통계, 색 `panel`, `select_pressed`를 연결했다. 기준 커밋 `b42f89e`에 더한 변경이며, 근거는 `src/skin/SkinData.cpp`(`beatorajaHostNumberSlot`·`beatorajaHostTextSlot`), `src/Main.cpp`(`captureBeatorajaPlayRefs`·`captureBmzDailyStats`), `src/LaneOption.h`(`laneArrangement`), `src/PlayHistory.h`(`recentStats`)다. **정적 소스 확인만 했고 빌드·테스트·실기 확인은 하지 않았다.** 번호의 뜻은 참고 스킨이 쓰는 방식에서 맞춘 것이다.
- 2026-12-21에 사용자가 알려 준 정의로 1937·1939·1942를 연결했다(기준 커밋 `22f2972`). SQL 문장은 임시 DB에서 따로 실행해 확인했고, 빌드·테스트·실기 확인은 하지 않았다.
- 스킨 배포 규정에 따라 저장소와 테스트에는 WMII 파일을 넣지 않았다.
