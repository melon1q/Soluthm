# Beatoraja 플레이 스킨 부분 지원

작성일: 2026-12-02. 코드: `src/skin/beatoraja/BeatorajaSkin.{h,cpp}`, 테스트: `tests/BeatorajaSkinTests.cpp` (`SoluthmBeatorajaSkinTests`).

## 사용법
런처의 스킨 파일 선택에서 Beatoraja 플레이 스킨의 `.json` 또는 `.luaskin` 파일을 고른다. 두 형식 모두 `SkinPackage`로 변환한 뒤 검증한다. 경로 저장은 기존 `[Skin] PackagePath`와 같다.

## 스킨 폴더에 넣어 적용하기
- Beatoraja 스킨 폴더를 통째로 게임 폴더의 `Assets\Skins\` 또는 `Theme\` 아래에 복사한다(예: `Assets\Skins\default\play\play7.luaskin`).
- 스킨 선택 화면(LR2 스킨과 같은 적용 화면)의 **7KEY·5KEY·14KEY(DP)·10KEY·9KEY 플레이**, **결과** 목록에 `[beatoraja] 이름`으로 나타난다. 고르면 바로 적용되고 LR2 슬롯 설정에 저장된다.
- 이렇게 고른 스킨은 런처의 스킨 패키지·Beatoraja 결과 스킨보다 우선한다. 런처 설정은 바꾸지 않으며, LR2 스킨이나 Soluthm 스킨을 다시 고르면 런처 설정으로 돌아간다.
- `../system.png`처럼 스킨 세트 폴더(`skin`·`Skins`·`Theme` 바로 아래 폴더)의 이미지와 글꼴을 쓸 수 있다. Lua 모듈은 진입 파일 폴더 안에서만 읽는다.

## Lua 로더

- **선언형 스킨**은 기존 정적 파서를 사용한다. `require("parts.layout")`는 스킨 폴더의 `parts/layout.lua`와 `parts/layout/init.lua`를 순서대로 확인한다. 선언형 모듈의 이미지 경로는 값을 선언한 파일 기준이다.
- **실행형 스킨**은 첫 평가에서 `skin_config == nil`인 상태로 헤더를 읽고, 두 번째 평가에서 `skin_config`를 받아 함수·반복문·계산식으로 본문을 만들 수 있다. 실행형 스킨의 이미지 경로는 진입 파일 폴더 기준이다. 로딩 중에는 스킨 폴더의 Lua 모듈만 읽을 수 있다.
- **사용자 설정**은 스킨 옆의 `파일명.luaskin.options.json` 또는 `파일명.json.options.json`에서 지정할 수 있다. 아래 예시의 옵션·파일·오프셋 이름은 스킨 헤더의 `property`, `filepath`, `offset` 이름과 일치해야 한다. 옵션 값은 항목 이름 또는 `op` 번호이고, 파일 값은 헤더 와일드카드와 일치하는 파일명이다. `destination.offset`과 `offsets`에는 헤더에서 허용한 축만 적용한다. 생략한 설정에는 헤더 기본값을 사용한다.
- **런타임 콜백**은 `value.value`, `floatvalue.value`, `text.value`, `imageset.value`, `destination.draw`, `destination.op` 배열의 함수, `destination.timer`, `image.timer`에서 사용할 수 있다. `require("main_state")`는 지원되는 숫자·텍스트 ref, Soluthm 바인딩 이름, 옵션·타이머와 장면 경과 시간을 조회한다. `timer_util`은 `timer_function`, `timer_observe_boolean`, `is_timer_on`, `is_timer_off`, `now_timer`를 제공한다. 타이머 콜백은 마이크로초 단위 시작 시각 또는 `main_state.timer_off_value`를 반환한다.
- **Lua 실행 환경**은 표준 연산과 제한된 표준 라이브러리를 제공한다. OS·파일 쓰기·네트워크·네이티브 모듈·게임 상태 변경 API는 제공하지 않는다.
- **LuaJ 호환**(ModernChic 등): `pcall`은 시간·명령 한도와 메모리 오류를 잡지 않는다. `dofile`은 스킨 폴더의 `.lua`만 실행하며, 보통 `skin_config.get_path(...)`로 얻은 경로를 받는다. `unpack`을 쓸 수 있다. 문자열 패턴 함수는 대상 8 KiB, 패턴 128자, 반복자 4개까지만 받는다. `os`는 `time`, `date`, `clock`만 있다. `io.open`은 실제 파일을 열지 않고, 쓰기는 버리며 읽기는 빈 파일처럼 동작한다(스킨의 기록·히스토리 파일 기능은 동작하지 않음). `require("luajava")`는 Java를 호출하지 않는 빈 객체를 돌려주고, 그 메서드 호출은 모두 `nil`을 반환한다. VM당 16 MiB, 헤더·본문 각각 200만 명령, 렌더 업데이트당 10만 명령으로 제한한다. 시간 한도 또는 런타임 오류가 발생하면 해당 스킨의 Lua 콜백을 중단하고 정적 레이어와 기존 바인딩을 유지한다.

```json
{
  "option": {"Panel": "On"},
  "file_path": {"Panel image": "frame-b.png"},
  "offset": {"Shift": {"x": 12}}
}
```

최소 정적 예시

```lua
return {
  type = 0, name = "Example", w = 1280, h = 720,
  text = { { id = "title", ref = 12 } },
  destination = { { id = "title", dst = { { x = 30, y = 625, w = 400, h = 40 } } } }
}
```

분할 예시에서 진입 파일은 `local layout = require("parts.layout")`를 선언하고
`return { type = 0, source = layout.source, image = layout.image, destination = layout.destination }`을 반환한다.
`parts/layout.lua`가 `source = { { id = 0, path = "panel.png" } }`를 제공하면
`panel.png`는 `parts` 폴더에 둔다. 문자열 키는 `skin_config.option["Panel style"]`처럼 조회한다.

## 변환 규칙
| beatoraja | Soluthm |
|---|---|
| `type` 0~4, 16, 17 (플레이) | 허용. 그 외(선곡 5, 결과 7 등)는 로드 실패 |
| `w`,`h` | manifest/screen 해상도 |
| `property` | 각 옵션의 `def` 항목(없으면 첫 항목)의 `op`를 선택 |
| `include`, `if` | 지원하는 정의와 배치의 객체·배열을 분할할 수 있다. 포함 경로는 선언한 파일 기준이며, 옵션 조건은 기본 선택값을 사용한다. |
| `filepath` + `source` 경로의 `*` | `def` 이름과 같은 파일, 없으면 정렬 후 첫 파일 |
| `source` | PNG/JPEG만. 그 외 형식은 건너뜀 |
| `image` (x,y,w,h,divx,divy,cycle,timer) | 일반 이미지와 아틀라스 프레임 애니메이션. `cycle`은 전체 프레임의 반복 시간(ms)이다. 0이면 첫 프레임을 사용한다. |
| `value`, `floatvalue` | 정수·소수 아틀라스와 지원 ref·Lua 값. 이미지가 없는 숫자는 시스템 폰트로 표시한다. |
| `text` | 지원 ref, 고정 텍스트 또는 Lua 값. `align` 1(가운데)·2(오른쪽)는 beatoraja처럼 dst x를 가운데·오른쪽 끝으로 본다. 스킨 폴더의 TTF/OTF를 개별 스킨용 글꼴로 사용할 수 있다. |
| `image.len/ref`, `imageset` | 지원되는 정수 ref 또는 Lua 콜백 값으로 이미지 변형을 선택한다. |
| `destination.dst` | 좌하단 원점을 좌상단으로 변환한다. 위치, 크기, RGB, 투명도, 회전과 중심점을 적용하며, 첫 키프레임과 부분 루프 시작점을 반영한다. 필터와 지원되는 블렌드 모드도 적용한다. |
| `op` | 사용자 옵션 900~999와 일부 플레이 상태 조건을 평가한다. BGA, 오토플레이, 키 모드, 난이도, 롱노트, 판정, 게이지와 커버 상태를 지원한다. 로딩 중/완료(80/81), 리플레이(82~84), BPM 변화(176/177), 판정 난이도(180~184), 현재 랭크(200~207, 220~227), 판정 발생(2241~2246), 연습 모드(1080)도 평가한다. 스테이지 파일·BACKBMP(190/191, 194/195)는 항상 '없음', 레인 커버 변경 중(270)·코스(290)·CONSTANT(400)는 항상 거짓이다. 지원 목록 밖의 op는 참으로 본다. |
| `timer` | 진입 0, 준비 40, 플레이 41, 게이지 상승·최대 42/44, 판정 46, 건반·스크래치 판정 240/243, 콤보 446. 1P 스크래치와 건반의 폭발 50~57, 홀드 70~77, 누름 100~107, 뗌 120~127, HCN 활성·손실 250~257/270~277도 지원한다. |
| `judge`, `gauge` | 1P 판정·콤보 이미지와 최대 게이지 판정 변형, 4·8·12·36 노드의 분할 게이지. |
| `hiddenCover`, `liftCover` | 커버 이미지와 표시 경계. Lift 위치는 Soluthm의 판정선 위치 설정으로 연결한다. |
| `note` (5/7/9/10/14KEY) | 키 모드별 레인(5K 6, 7K 8, 9K 9, 10K 12, 14K 16)의 위치와 노트 크기에 이미지가 적용된다. 일반 노트, 롱노트, 지뢰, HCN 몸통 변형과 마디·BPM·STOP·시간 마커를 지원한다. STOP 마커는 스크롤 위치가 연속해서 같은 구간을 사용한다. |
| `destination` 순서 (노트 있는 플레이) | `note` 앞의 요소는 노트 아래에, 뒤의 요소는 노트 위에 그린다. |
| `bga` | 첫 배치 사각형을 게임의 BGA 출력 영역으로 사용한다. BGA는 배경으로 그려진다. |

## 키 모드별 플레이 화면
- type 0 7KEY, 1 5KEY, 2 14KEY(DP), 3 10KEY, 4 9KEY의 노트 배치를 지원한다. 곡의 키 모드에 맞는 슬롯(예: 5KEY 곡은 **5KEY 플레이** 슬롯)의 beatoraja 스킨을 플레이 시작 때 적용한다. 슬롯이 LR2 스킨이거나 비어 있으면 기존 스킨을 쓴다.
- `note.dst` 순서는 beatoraja와 같다. 7KEY는 건반 1~7 다음 스크래치, DP는 1P 건반·스크래치 다음 2P 건반·스크래치, 9KEY는 버튼 1~9이다. 개수가 키 모드와 다르면 노트 배치를 건너뛰고 경고를 남긴다.
- 스킨 키 모드와 곡 키 모드가 다르면(예: 7KEY 스킨으로 5KEY 곡) 스킨 노트 배치 대신 엔진 기본 노트를 그린다.
- JSON 관용 처리: 주석, 끝 쉼표, 값 사이 쉼표 누락, 기본 `play5.json`의 `{{` 오타를 libGDX처럼 받아들인다.

## 결과 화면 (type 7)
- 런처 스킨 탭의 **Beatoraja 결과 스킨**에서 결과 스킨 `.json`/`.luaskin`을 따로 고른다. 설정은 `[Skin] BeatorajaResultPath`에 저장된다. 비우면 주 스킨의 결과 화면을 쓴다.
- 결과 스킨은 별도 인스턴스로 불러와 **결과 화면만** 대체한다. 불러오기에 실패하면 주 스킨은 그대로 두고 `skin-render.log`에 `beatoraja result:` 줄을 남긴다.
- 숫자 ref(플레이 중에도 110~114, 74/106 사용 가능): 110~114 → PGREAT/GREAT/GOOD/BAD/POOR 수, 71/101 → EX 점수, 100 → 포인트, 75/105 → 최대 콤보, 102/103 → 정확도 정수부/소수 둘째 자리까지, 106 → 총 노트 수, 90/91 → 최대/최소 BPM. 텍스트 ref는 플레이와 같다.
- op: 90 클리어, 91 실패, 300~307 랭크 AAA~F. 랭크는 EX 점수 비율을 9등분한다(AAA ≥ 8/9 … E ≥ 2/9, 그 밖은 F).
- 결과 그래프(게이지·타이밍 분포), 최고 기록 비교, IR, 코스 결과(type 15)는 지원하지 않는다.

### ref 매핑
- 점수: 100 → 키 모드별 Beatoraja 포인트, 71/101 → 플레이 EX 점수
- 콤보·게이지: 104 → 현재 콤보, 75/105 → 최대 콤보, 107 → 게이지 정수부
- BPM: 90 → 최대, 91 → 최소, 160 → 현재
- 텍스트: 10 → 제목, 11 → 부제목, 12 → 전체 제목, 13 → 장르, 14 → 아티스트

## 미지원 (엔진이 계속 그리거나 생략)
- 선곡/결정/코스 결과 화면, Lua 액션과 커스텀 이벤트·타이머 등록, 지원 목록 밖의 상태 API
- 24KEY(type 16/17)의 노트·레인, 그래프·세부 타이밍 시각화, 처리된 노트
- 노트·마커 자체의 스프라이트 애니메이션, BGA 배치 애니메이션, 비트맵 글꼴과 글꼴 폴백, 지원 목록 밖의 게임 상태·타이머
- 건너뛴 항목은 스킨 경고 로그(`beatoraja: ...`)에 남는다.
