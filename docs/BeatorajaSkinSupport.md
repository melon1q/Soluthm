# beatoraja JSON 스킨 부분 지원 (플레이 화면)

작성일: 2026-12-02. 코드: `src/skin/beatoraja/BeatorajaSkin.{h,cpp}`, 테스트: `tests/BeatorajaSkinTests.cpp` (`SoluthmBeatorajaSkinTests`).

## 사용법
런처의 스킨 파일 선택에서 beatoraja 플레이 스킨의 `.json` 파일을 고른다. `SkinApplication::load`가 `.json`이고 `destination` 배열이 있으면 변환기를 거쳐 기존 `SkinPackage`(Play 화면만)로 만들고 `SkinLoader::prepare`로 검증한다. 선곡·결과 화면은 엔진/기존 화면이 그대로 그린다. 경로 저장은 기존 `[Skin] PackagePath`와 같다.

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
- Lua 스킨(`.luaskin`), 선곡/결과/결정 화면
- 7KEY 이외의 노트·레인, HCN 전용 이미지, 처리된 노트, 레인 마커, 판정·게이지·그래프 등 특수 객체
- 숫자 이미지, 노트 스프라이트 애니메이션, `len`·`ref`에 따른 이미지 변형 선택, BGA 위치 애니메이션, 크기 애니메이션, 블렌드 모드, 추가 이벤트 타이머, 게임 상태 op, 커스텀 폰트
- 건너뛴 항목은 스킨 경고 로그(`beatoraja: ...`)에 남는다.
