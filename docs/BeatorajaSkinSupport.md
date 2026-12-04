# Beatoraja 플레이 스킨 부분 지원

작성일: 2026-12-02. 코드: `src/skin/beatoraja/BeatorajaSkin.{h,cpp}`, 테스트: `tests/BeatorajaSkinTests.cpp` (`SoluthmBeatorajaSkinTests`).

## 사용법
런처의 스킨 파일 선택에서 Beatoraja 플레이 스킨의 `.json` 또는 `.luaskin` 파일을 고른다. 두 형식 모두 `SkinPackage`로 변환한 뒤 검증한다. 경로 저장은 기존 `[Skin] PackagePath`와 같다.

## Lua 로더

- **선언형 스킨**은 기존 정적 파서를 사용한다. `require("parts.layout")`는 스킨 폴더의 `parts/layout.lua`와 `parts/layout/init.lua`를 순서대로 확인한다. 선언형 모듈의 이미지 경로는 값을 선언한 파일 기준이다.
- **실행형 스킨**은 첫 평가에서 `skin_config == nil`인 상태로 헤더를 읽고, 두 번째 평가에서 `skin_config`를 받아 함수·반복문·계산식으로 본문을 만들 수 있다. 실행형 스킨의 이미지 경로는 진입 파일 폴더 기준이다. 로딩 중에는 스킨 폴더의 Lua 모듈만 읽을 수 있다.
- **사용자 설정**은 스킨 옆의 `파일명.luaskin.options.json`에서 지정할 수 있다. 아래 예시의 옵션·파일·오프셋 이름은 스킨 헤더의 `property`, `filepath`, `offset` 이름과 일치해야 한다. 옵션 값은 항목 이름 또는 `op` 번호이고, 파일 값은 헤더 와일드카드와 일치하는 파일명이다. 오프셋은 헤더에서 허용한 항목만 적용한다. 생략한 설정에는 헤더 기본값을 사용한다.
- **런타임 콜백**은 `value.value`, `text.value`, `destination.draw`, `destination.op` 배열의 함수, `destination.timer`, `image.timer`에서 사용할 수 있다. `require("main_state")`는 지원되는 숫자·텍스트 ref, Soluthm 바인딩 이름, 사용자 옵션 번호(900~999), 타이머 0·40·41·46과 장면 경과 시간을 조회한다. `timer_util`은 `timer_function`, `timer_observe_boolean`, `is_timer_on`, `is_timer_off`, `now_timer`를 제공한다. 타이머 콜백은 마이크로초 단위 시작 시각 또는 `main_state.timer_off_value`를 반환한다.
- **Lua 실행 환경**은 표준 연산과 제한된 표준 라이브러리를 제공한다. OS·파일 쓰기·네트워크·네이티브 모듈·게임 상태 변경 API는 제공하지 않는다. VM당 16 MiB, 헤더·본문 각각 200만 명령, 렌더 업데이트당 10만 명령으로 제한한다. 시간 한도 또는 런타임 오류가 발생하면 해당 스킨의 Lua 콜백을 중단하고 정적 레이어와 기존 바인딩을 유지한다.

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
| `value` (ref) | Number. 숫자 이미지 대신 **시스템 폰트**로 표시 |
| `text` (ref, constantText) | Text (시스템 폰트) |
| `destination.dst` | 첫 키프레임 = 위치/크기/색/투명도/각도. 좌하단 원점 → 좌상단으로 y 반전 |
| 여러 키프레임 | x, y, opacity 애니메이션 트랙 (`screen.enter`), `loop >= 0`이면 반복 |
| `op` 900~999 | 선택된 사용자 옵션으로 판정. 그 외 게임 상태 op는 무시(참) |
| `timer` 0, 40, 41, 46 | 화면 진입, 재생 준비 완료, 실제 재생 시작, 판정 시 각각 작동한다. 이벤트 타이머 요소는 시작 전 숨겨지며, 판정 타이머는 새 판정마다 다시 시작한다. |
| `note` (7KEY) | `destination`에서 참조한 8레인의 위치·폭, 플레이필드 높이, 판정선, 노트 높이를 사용한다. 일반 노트, 롱노트 머리·몸통·꼬리와 홀드 몸통, 지뢰 이미지를 레인별로 적용한다. |
| `destination` 순서 (7KEY) | `note` 앞의 요소는 노트 아래에, 뒤의 요소는 노트 위에 그린다. |
| `bga` | 첫 배치 사각형을 게임의 BGA 출력 영역으로 사용한다. BGA는 배경으로 그려진다. |

### ref 매핑
- 점수: 100 → 키 모드별 Beatoraja 포인트, 71/101 → 플레이 EX 점수
- 콤보·게이지: 104 → 현재 콤보, 75/105 → 최대 콤보, 107 → 게이지 정수부
- BPM: 90 → 최대, 91 → 최소, 160 → 현재
- 텍스트: 10 → 제목, 11 → 부제목, 12 → 전체 제목, 13 → 장르, 14 → 아티스트

## 미지원 (엔진이 계속 그리거나 생략)
- 선곡/결과/결정 화면, Lua 액션과 커스텀 이벤트·타이머 등록, 지원 목록 밖의 상태 API
- 7KEY 이외의 노트·레인, HCN 전용 이미지, 처리된 노트, 레인 마커, 판정·게이지·그래프 등 특수 객체
- 숫자 이미지, 노트 스프라이트 애니메이션, `len`·`ref`에 따른 이미지 변형 선택, BGA 위치 애니메이션, 크기 애니메이션, 블렌드 모드, 추가 이벤트 타이머, 게임 상태 op, 커스텀 폰트
- 건너뛴 항목은 스킨 경고 로그(`beatoraja: ...`)에 남는다.
