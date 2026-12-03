# Beatoraja 플레이 스킨 부분 지원

작성일: 2026-12-02. 코드: `src/skin/beatoraja/BeatorajaSkin.{h,cpp}`, 테스트: `tests/BeatorajaSkinTests.cpp` (`SoluthmBeatorajaSkinTests`).

## 사용법
런처의 스킨 파일 선택에서 Beatoraja 플레이 스킨의 `.json`이나 선언형 `.luaskin` 파일을 고른다. 변환기는 두 형식을 같은 `SkinPackage`로 만들고 `SkinLoader::prepare`로 검증한다. 경로 저장은 기존 `[Skin] PackagePath`와 같다.

## Lua 지원 로드맵

1. **정적 테이블 읽기 (구현됨).** UTF-8 파일에서 `return { ... }` 또는 `local skin = { ... }; return skin` 형태를 읽는다. 이름으로 지정한 필드와 순서형 배열, 문자열·숫자·불리언·`nil`, 주석을 지원한다. 기존 JSON 변환기의 플레이 객체와 레인 지원을 그대로 사용할 수 있다. 지원 범위를 벗어난 구문은 파일 이름과 위치를 표시한다.
2. **선언형 모듈과 기본 설정 (구현됨).** `require("parts.layout")`는 진입 파일 폴더의 `parts/layout.lua`, `parts/layout/init.lua` 순서로 찾는다. 각 모듈의 이미지 경로는 값을 선언한 파일 기준이다. `skin_config.option`과 `enabled_options`는 `property` 기본 선택을 제공한다. `file_path`는 `filepath`의 기본 파일을 제공하며, 파일명 와일드카드는 일치하는 기본값을 우선한다. `offset`의 각 좌표·크기·회전·투명도 보정값은 0이다. 모듈과 이미지는 스킨 폴더 내부에서 읽으며 파일 수·바이트·확장 깊이에 한도가 있다.
3. **제한된 Lua 실행.** 실제 스킨에서 필요한 로드 시 계산과 읽기 전용 `main_state` 콜백을 별도 실행 환경에서 지원한다. 로드와 프레임 콜백 모두 시간·메모리 한도를 두고, 타임아웃 시 스킨을 비활성화한다. 파일 쓰기·프로세스·네트워크·네이티브 모듈 기능을 제공하지 않는다. 입력이나 게임 설정을 바꾸는 액션은 읽기 전용 콜백이 검증된 뒤에 검토한다.
4. **실제 스킨으로 호환 범위 확대.** 대표 7KEY Lua 스킨에서 옵션·경로·판정 타이머와 콜백을 확인한 뒤, 공통 변환기가 지원하는 화면에 Lua 입력을 추가한다.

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
- 실행 코드나 콜백을 요구하는 Lua 스킨, 선곡/결과/결정 화면
- 7KEY 이외의 노트·레인, HCN 전용 이미지, 처리된 노트, 레인 마커, 판정·게이지·그래프 등 특수 객체
- 숫자 이미지, 노트 스프라이트 애니메이션, `len`·`ref`에 따른 이미지 변형 선택, BGA 위치 애니메이션, 크기 애니메이션, 블렌드 모드, 추가 이벤트 타이머, 게임 상태 op, 커스텀 폰트
- 건너뛴 항목은 스킨 경고 로그(`beatoraja: ...`)에 남는다.
