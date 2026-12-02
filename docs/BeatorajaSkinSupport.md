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
| `filepath` + `source` 경로의 `*` | `def` 이름과 같은 파일, 없으면 정렬 후 첫 파일 |
| `source` | PNG/JPEG만. 그 외 형식은 건너뜀 |
| `image` (x,y,w,h,divx,divy) | Image, 스프라이트는 **첫 프레임만** |
| `value` (ref) | Number. 숫자 이미지 대신 **시스템 폰트**로 표시 |
| `text` (ref, constantText) | Text (시스템 폰트) |
| `destination.dst` | 첫 키프레임 = 위치/크기/색/투명도/각도. 좌하단 원점 → 좌상단으로 y 반전 |
| 여러 키프레임 | x, y, opacity 애니메이션 트랙 (`screen.enter`), `loop >= 0`이면 반복 |
| `op` 900~999 | 선택된 사용자 옵션으로 판정. 그 외 게임 상태 op는 무시(참) |
| `timer` 0, 41 | 화면 진입 시 재생. 그 밖의 타이머(판정·키 입력 등)를 쓰는 요소는 건너뜀 |

### ref 매핑
- 숫자: 100/101/71 → `play.score`, 104/75 → `play.combo`, 107 → `play.gauge`, 90/91/160 → `song.bpm`
- 텍스트: 10/12 → `song.title`, 11 → `song.subtitle`, 13 → `song.genre`, 14 → `song.artist`

## 미지원 (엔진이 계속 그리거나 생략)
- Lua 스킨(`.luaskin`), 선곡/결과/결정 화면
- 노트·레인·판정·게이지·BGA·그래프 등 특수 객체(엔진 기본 그리기)
- 숫자 이미지, 스프라이트 프레임 애니메이션, 크기 애니메이션, 블렌드 모드, 이벤트 타이머, 게임 상태 op, 커스텀 폰트, `include`
- 건너뛴 항목은 스킨 경고 로그(`beatoraja: ...`)에 남는다.
