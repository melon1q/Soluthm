# 전체 소스 점검 보고서 (2026-12-25)

- 기준: `30f03ed` (v0.5.11-beta). 보고서를 쓴 시점의 `main`이다. 줄 번호는 모두 이 커밋을 가리킨다
- 점검 순서: 전체 점검은 `510edd7`에서 했다. 그 사이 올라온 커밋 5개(번역 4개, LR2 스킨의 큰 그림 1개)는 바뀐 부분을 따로 읽어 반영했다. 재현과 퍼징도 `510edd7`에서 했으며, 문제가 난 코드와 시험한 파서는 그 뒤로 바뀌지 않았다
- 방식: 소스를 모두 읽고 호출 경로를 따라갔다. 정적 분석 도구(clang-tidy, cppcheck)를 함께 쓰고, 의심스러운 항목은 저장소 밖 임시 프로그램으로 재현했다. 외부 파일을 읽는 코드에는 무작위로 바꾼 입력을 넣어 보았다(퍼징)
- 코드 수정: **없음**. 이 문서를 추가하고, 이전 보고서에 이 문서로 가는 안내 한 줄을 넣었다
- 하지 않은 것: MSVC 빌드, Windows에서의 실행, `ctest`, 성능 측정. 작업 환경이 Linux라 할 수 없었다. 재현은 Wine과 Linux에서 했다
- 이전 보고서: [SourceAudit-2026-12-24.md](SourceAudit-2026-12-24.md). 이 문서는 그 ID와 작업 번호를 이어서 쓴다

## 수정 현황 (2026-12-25)

아래 본문은 점검 시점의 기록이다. 이후 1절의 "먼저 고칠 것" 7개를 고쳤다. 각 작업의 나머지 항목은 그대로 남아 있다.

| 작업 | 고친 내용 | 남은 점 |
|---|---|---|
| W19 일부 (AUD-5), `795c36d` | stb_vorbis가 파일에 적힌 길이와 개수를 남은 파일 크기와 비교한다. 할당 크기, 서브맵 배열, 코드북 색인도 검사한다 | 공개 패치를 구하지 못해 CVE 설명을 보고 직접 고쳤다. 손상된 파일을 거부할 때 디코더가 메모리를 일부 놓치는 경우가 있다(퍼징에서 한 번에 최대 10MB). UI-1과 VID-1은 고치지 않았다 |
| W10 일부 (CFG-2), `c311f9a` | 읽지 못한 즐겨찾기·숨김 목록은 저장하지 않는다. 바꾸기 전에 다시 읽고, 안 되면 알린다. 임시 파일에 쓴 뒤 교체한다 | CFG-3, CFG-5 |
| W5 (INP-1, INP-3), `1aa2a1c` | Alt 없이 누른 F10을 일반 키로 처리한다. F10과 Alt가 창 메뉴를 열지 않는다 | 플레이 중이 아닐 때 Shift+F10은 입력칸의 메뉴 키로 남겼다 |
| W20 (PER-5), `e3fcb8a` | 제목의 앞부분을 표에서 찾는다. 무작위 제목 2만 묶음에서 옛 결과와 같았다 | 게임은 여전히 같은 계산을 두 번 한다. 한 번이 짧아져 그대로 두었다 |
| W7 일부 (PAR-7, PAR-8), `f1d9071` | 쉼표만 있는 줄은 키 모드를 정하지 않는다. 롱노트 안의 노트는 빼고 소리만 남긴다. 곡 정보 캐시의 버전을 올렸다 | LR2와 beatoraja의 결과는 비교하지 못했다. 해석이 달라진 채보의 예전 리플레이는 쓸 수 없다. PAR-1, 3~6, 9 |
| W6 일부 (SKN-2, SKN-5), `fd00782` | 시간을 넘긴 프레임만 빈 값으로 둔다. 30프레임 연속이거나, 연속된 프레임에서 합계 0.5초 넘게 늦으면 중단한다. 깨진 글자는 그 값만 비운다 | SKN-4, SKN-6, SKN-10 |
| W9 일부 (ERR-2), `4c3f5bf` | 라이벌 조회만 실패하면 받은 순위표를 그대로 쓰고 다시 묻지 않는다 | 서버에 연결해 시험하지 않았다. ERR-3 |

MSVC 빌드와 Windows 실행은 하지 못했다. MinGW와 Wine에서 관련 테스트를 실행했다.

## 1. 요약

새로 찾은 문제는 40개다(높음 1, 중간 6, 낮음 33). 이전 보고서의 지적 37개 가운데 12개는 고쳐졌고 25개는 남아 있다. 먼저 고칠 것은 다음과 같다.

1. **AUD-5 (새로 찾음):** 손상되거나 조작된 OGG 파일 하나로 게임이 종료되거나 메모리가 깨진다. 미리듣기가 기본으로 켜져 있어 그런 곡을 고르는 것만으로 일어난다.
2. **CFG-2 (남아 있음, 이번에 재현):** 즐겨찾기 파일을 처음 읽는 순간 다른 프로그램이 잠그고 있으면, 그 뒤 F8을 한 번 누를 때 즐겨찾기 전체가 지워진다. 300줄이 1줄로 줄었다.
3. **INP-1 (남아 있음), INP-3 (새로 찾음):** F10을 쓰는 기능 세 가지가 동작하지 않는다. 창 모드에서는 F10이나 Alt만 눌러도 다음 입력이 올 때까지 화면과 입력 처리가 멈춘다.
4. **PER-5 (새로 찾음):** `Songs` 폴더 아래 한 팩에 채보가 많으면 곡 목록을 만들 때 화면이 오래 멈춘다. 채보 8,000개에서 계산 한 번에 8초가 걸렸고, 게임은 같은 계산을 두 번 한다.
5. **PAR-7, PAR-8 (새로 찾음):** 내용이 빈 채널 줄 때문에 7키 채보가 14키로 바뀐다. 롱노트 안에 있는 일반 노트는 칠 수 없는 노트로 남는다.
6. **SKN-2 (남아 있음), SKN-5 (새로 찾음):** Lua 스킨은 처리 시간이 한 번만 2ms를 넘거나 깨진 글자를 한 번만 돌려줘도, 스킨을 다시 불러올 때까지 Lua로 만든 숫자와 움직임이 모두 멈춘다.
7. **ERR-2 (남아 있음):** 온라인 타깃의 라이벌 조회가 실패하면 0.2초마다 서버에 다시 요청한다.

메모리 누수와 데드락은 확인된 것이 없다. 이 프로젝트가 직접 만든 파서(채보, bmson, LR2 스킨, `.semaskin`, 리플레이, 난이도표)는 무작위 입력 시험에서 한 번도 종료되지 않았다. 그 시험에서 문제가 나온 것은 외부 라이브러리 pl_mpeg 하나다(VID-1).

**소스는 모두 읽었지만, 테스트 코드와 외부 라이브러리는 일부만 읽었다.** 자세한 범위는 6절에 있다.

### 판정 등급

| 표시 | 뜻 | 구분 |
|---|---|---|
| **재현** | 현재 소스나 그 라이브러리를 넣은 임시 프로그램에서 실제로 일어났다 | 직접 문제 |
| **정적 확인** | 코드에서 원인과 도달 경로를 끝까지 추적했다. 실행하지는 않았다 | 직접 문제 |
| **추정** | 코드로 보면 가능성이 있지만, 실제로 일어나는지 확인하지 못했다 | 잠재 문제 |

| 심각도 | 기준 |
|---|---|
| 높음 | 사용자 데이터 손실, 곡 누락, 판정 기준이 어긋남, 재시작 전까지 플레이 불가, 흔히 받는 파일 하나로 메모리가 깨짐 |
| 중간 | 문서에 있는 기능이 동작하지 않음, 특정 입력에서 곡·스킨이 멈추거나 잘못 읽힘 |
| 낮음 | 드문 조건, 피해가 작음, 되돌릴 수 있음, 개발·배포 도구에만 해당 |

### 새로 찾은 문제

| ID | 심각도 | 판정 | 내용 | 작업 |
|---|---|---|---|---|
| AUD-5 | 높음 | 재현 | 손상·조작된 OGG로 게임이 종료되거나 메모리가 깨짐 | W19 |
| UI-1 | 중간 | 재현 | 배너 TGA로 게임이 종료되거나 메모리가 깨짐(엔진이 곡 목록을 그릴 때만) | W19 |
| INP-3 | 중간 | 재현 | 창 모드에서 F10이나 Alt를 누르면 다음 입력까지 화면이 멈춤 | W5 |
| PER-5 | 중간 | 재현 | 한 팩에 채보가 많으면 곡 목록을 만들 때 화면이 오래 멈춤 | W20 |
| PAR-7 | 중간 | 재현 | 내용이 빈 채널 줄 때문에 키 모드가 바뀜 | W7 |
| PAR-8 | 중간 | 재현 | 롱노트 안의 일반 노트가 칠 수 없는 노트로 남음 | W7 |
| SKN-5 | 중간 | 재현 | Lua 콜백이 깨진 글자를 한 번 돌려주면 스킨의 Lua 전체가 멈춤 | W6 |
| SKN-6 | 낮음 | 재현 | 제한 안의 문자열 패턴 하나가 몇 초씩 걸려 게임이 멈춤 | W6 |
| SKN-7 | 낮음 | 재현 | 서로 다른 레인 그림이 512장을 넘으면 배열 밖에 씀 | W22 |
| SKN-8 | 낮음 | 정적 확인 | beatoraja JSON 스킨이 스킨 폴더 밖의 파일을 읽음 | W22 |
| SKN-9 | 낮음 | 정적 확인 | 글자가 아주 크면 스킨 화면 전체가 표시되지 않음 | W22 |
| SKN-10 | 낮음 | 재현 | Lua 메모리 한도 가까이에서 로딩을 마치면 게임이 종료됨 | W6 |
| SKN-11 | 낮음 | 정적 확인 | `.semaskin`의 BGA 배열이 짧으면 범위 밖을 읽음 | W22 |
| SKN-12 | 낮음 | 정적 확인 | 깨진 결과 스킨을 곡마다 다시 읽음 | W23 |
| SKN-13 | 낮음 | 정적 확인 | 스킨 미리보기 그림이 상한 없이 쌓임 | W23 |
| SKN-14 | 낮음 | 재현 | LR2 글꼴의 그림 파일 이름이 일본어면 그 글꼴을 쓰지 못함 | W22 |
| PAR-9 | 낮음 | 정적 확인 | 음원 이름마다 64KB를 비우고 실행 파일 경로를 다시 구함 | W7 |
| LIB-1 | 낮음 | 재현 | 채보 하나 때문에 시작용 목록이 저장되지 않고 임시 파일이 남음 | W21 |
| THR-2 | 낮음 | 정적 확인 | 코스 확인창이 떠 있는 사이 난이도표가 바뀌면 해제된 메모리를 읽음 | W24 |
| UI-2 | 낮음 | 재현 | 게임 창과 시작 안내 창에 아이콘이 없음 | W26 |
| AUD-6 | 낮음 | 정적 확인 | 버퍼가 비지 않았는데도 소리를 조금씩 건너뜀 | W27 |
| VID-1 | 낮음 | 재현 | 손상된 MPEG-1 영상에서 할당 밖을 읽음 | W19 |
| CFG-6 | 낮음 | 정적 확인 | 휴지통을 쓸 수 없으면 프로필이 경고 없이 완전히 지워짐 | W25 |
| CFG-7 | 낮음 | 정적 확인 | 새 프로필을 만들다 실패하면 남아 있던 옛 기록까지 지워질 수 있음 | W25 |
| CFG-8 | 낮음 | 정적 확인 | 이펙터의 "기본값 복원"이 반대로 동작함 | W25 |
| CFG-9 | 낮음 | 정적 확인 | 무제한이나 VSync에서 Custom FPS를 조절하면 1~10 FPS가 됨 | W25 |
| EDT-1 | 낮음 | 정적 확인 | 에디터에서 클릭만 해도 다시 실행 기록이 지워짐 | W28 |
| EDT-2 | 낮음 | 정적 확인 | 에디터의 폴더 저장이 전체 백업을 계속 남기고, 한 번 실패하면 이후 저장을 거부함 | W28 |
| EDT-3 | 낮음 | 정적 확인 | 기어 위치를 바꾸면 요소에 따라다니기 설정이 붙어 남음 | W28 |
| EDT-4 | 낮음 | 정적 확인 | 이름에 점이 든 속성은 칸을 비워도 지워지지 않음 | W28 |
| EDT-5 | 낮음 | 정적 확인 | 그래픽 장치를 잃으면 에디터 화면이 빈 채로 남음 | W28 |
| INS-1 | 낮음 | 정적 확인 | 제거한 폴더에 다시 설치하면 하위 폴더에 설치됨 | W29 |
| TOOL-1 | 낮음 | 정적 확인 | 기본 스킨 도구와 테스트가 배포하지 않는 옛 파일을 다룸 | W29 |
| TOOL-2 | 낮음 | 정적 확인 | 배포 스크립트가 git에 없는 파일까지 담을 수 있음 | W29 |
| TOOL-3 | 낮음 | 정적 확인 | 셰이더 컴파일러가 없으면 FSR이 빠진 채 배포될 수 있음 | W29 |
| TOOL-4 | 낮음 | 정적 확인 | 측정 도구가 옛 빌드 폴더와 특정 곡에 고정됨 | W29 |
| TOOL-5 | 낮음 | 정적 확인 | 기본 스킨 생성기가 새 파일을 만들기 전에 폴더를 지움 | W29 |
| IR-1 | 낮음 | 정적 확인 | 다른 사람이 특정 계정의 로그인을 막을 수 있음 | W30 |
| IR-2 | 낮음 | 정적 확인 | IR 서버가 오류의 원인을 남기지 않음 | W30 |
| TEST-1 | 낮음 | 정적 확인 | 테스트 네 개가 인자로 받은 폴더를 확인 없이 지움 | W29 |

이전 보고서에서 남은 25개는 3절에, 조건이 드물거나 아직 확인하지 못한 문제는 4절에 있다. 고치는 순서와 먼저 정할 것은 7절에 있다.

## 2. 새로 찾은 문제의 상세

### 2.1 외부 파일 때문에 종료되거나 메모리가 깨지는 문제

#### AUD-5. 손상되거나 조작된 OGG 파일로 메모리가 깨짐 (높음, 재현)
- **위치:** [stb_vorbis.c:3652-3676](../third_party/stb_vorbis.c), 부르는 곳 [AudioEngine.cpp:57](../src/AudioEngine.cpp)
- **조건:** 곡 폴더의 OGG 파일에 적힌 제작사 이름 길이나 주석 개수가 잘못돼 있다. 전송 중 깨진 파일이나 일부러 만든 파일이 해당한다.
- **도달 경로:** 선곡 화면의 미리듣기, 플레이 로딩, 연습 미리듣기가 모두 이 함수를 쓴다. 미리듣기는 기본값이 켜짐이다([Main.cpp:1709](../src/Main.cpp)).
- **원인:** 동봉한 stb_vorbis 1.22가 파일에 적힌 길이를 남은 파일 크기와 비교하지 않고 메모리를 잡는다. 주석 개수에 8을 곱한 값이 32비트에서 넘치면, 작은 메모리를 잡고 큰 배열처럼 쓴다.
- **재현 결과:** 게임이 부르는 함수(`stb_vorbis_decode_memory`)에 작은 파일 세 개를 넣었다.

| 파일 | 메모리 검사 도구(ASan)의 보고 | 검사 없는 빌드 | 해당 취약점 |
|---|---|---|---|
| 146바이트, 주석 개수 `0x20000001` | 할당 밖에 8바이트 쓰기 | 종료 | [CVE-2023-45681](https://nvd.nist.gov/vuln/detail/CVE-2023-45681) |
| 102바이트, 주석 개수 `0x10000000` | 널 포인터 읽기 | 종료 | [CVE-2023-45680](https://launchpad.net/bugs/cve/CVE-2023-45680) |
| 106바이트, 주석 길이 `0xFFFFFFFE` | 초기화하지 않은 포인터 해제 | 이번에는 실패만 돌려줌 | CVE-2023-45679 |

  같은 버전에 [CVE-2023-45675](https://nvd.nist.gov/vuln/detail/CVE-2023-45675), CVE-2023-45676, [CVE-2023-45677](https://nvd.nist.gov/vuln/detail/CVE-2023-45677), CVE-2023-45682도 공개돼 있다. 취약점 문서는 할당 밖 쓰기가 코드 실행으로 이어질 수 있다고 적고 있다.
- **수정:** 공개된 패치를 `third_party/stb_vorbis.c`에 적용하고, 바꾼 줄과 출처를 파일에 적는다. 참고할 패치로 [sezero/stb](https://www.github.com/sezero/stb/commit/65cae52dda8a00129310e8a1ce6578121003e2b3)와 [libxmp](https://www.github.com/libxmp/libxmp/pull/706)가 있다. `decodeOggFile`에서 헤더의 길이만 먼저 검사하는 방법은 더 작지만, 음성 데이터를 해석하다 생기는 CVE-2023-45682까지 막지는 못한다.
- **검증:** 위와 같은 파일 세 개를 `BmsAudioTests`에 넣어 오류로 끝나는지 본다. 정상 OGG의 출력이 수정 전과 같은지도 비교한다.
- **영향:** 정상 파일에는 없다. 앨범 그림처럼 주석이 큰 파일이 거부되지 않아야 한다.

#### UI-1. 배너 TGA 파일로 메모리가 깨짐 (중간, 재현)
- **위치:** RmlUi 예제 백엔드 `third_party/RmlUi/Backends/RmlUi_Renderer_DX11.cpp:1435-1512`(서브모듈), 부르는 곳 [RmlUiRuntime.cpp:71-74](../src/RmlUiRuntime.cpp), 배너 경로 [BmsParser.cpp:519](../src/BmsParser.cpp), [Main.cpp:6281](../src/Main.cpp)
- **조건:** 채보의 `#BANNER`가 GDI+로 열 수 없는 TGA 파일이고, 곡 목록을 엔진이 직접 그린다. LR2나 beatoraja 선곡 스킨(기본 스킨 Meridian 포함)이 화면을 그릴 때는 이 목록을 그리지 않으므로 해당하지 않는다. 그래서 심각도를 중간으로 두었다.
- **원인:** 예제 백엔드의 TGA 읽기 함수가 색상 깊이의 상한과 파일 길이를 확인하지 않는다.
- **재현 결과:** 그 함수를 그대로 옮긴 프로그램에서, 색상 깊이를 120비트로 적은 15KB 파일은 할당 밖에 쓰고 종료됐다. 크기를 4000×4000으로 적은 34바이트 파일은 할당 밖을 읽고 종료됐다. 위쪽 줄부터 저장된 정상 24비트 TGA도 줄 간격이 어긋나 그림이 깨진다.
- **수정:** GDI+가 실패하면 백엔드로 넘기지 않고 빈 그림을 쓴다. TGA 배너를 지원하려면 길이를 확인하는 기존 디코더([Lr2Preview.cpp:169](../src/skin/lr2/Lr2Preview.cpp))를 쓴다. 서브모듈은 고치지 않는다.
- **검증:** 같은 파일 두 개를 `BmsRmlSongListTests`에 넣는다.
- **영향:** 지금 보이는 TGA 배너가 있다면 빈 그림이 될 수 있다.

#### VID-1. 손상된 MPEG-1 영상에서 할당 밖을 읽음 (낮음, 재현)
- **위치:** [pl_mpeg.h:3345-3385](../third_party/pl_mpeg/pl_mpeg.h), 부르는 곳 [Mpeg1Video.cpp:57](../src/Mpeg1Video.cpp)
- **조건:** 손상되거나 조작된 MPEG-1 영상이 BGA로 재생된다.
- **원인:** 복사할 블록의 위치를 정수 픽셀로만 검사한다. 반 픽셀 보간이 한 줄과 한 픽셀을 더 읽는 것은 계산에 넣지 않는다.
- **재현 결과:** 무작위 입력을 45초 동안 넣으니 8번, 모두 같은 함수에서 할당 밖 1바이트 읽기가 나왔다. 가장 작은 파일은 374바이트였다. 할당 밖 쓰기는 없었다. 검사 도구가 없는 실제 실행에서는 대개 색이 틀린 픽셀 몇 개로 끝나고 드물게 종료될 수 있다(추정).
- **수정:** 보간할 때는 검사 범위를 한 줄과 한 픽셀만큼 줄인다.
- **검증:** 같은 조건의 영상을 만들어 `BmsVideoTests`에 넣는다.
- **영향:** 정상 영상의 그림은 같아야 한다.

### 2.2 입력

#### INP-3. F10이나 Alt를 누르면 게임이 멈춤 (중간, 재현)
- **위치:** [PlayerWindow.inl:450-455](../src/PlayerWindow.inl). `src`에는 `WM_SYSCOMMAND`를 처리하는 코드가 없다
- **조건:** 창 모드에서 F10이나 Alt를 눌렀다 뗀다. 창 모드가 기본값이다([SharedStartupSettings.h:179, 185](../src/SharedStartupSettings.h)). 플레이 중에도 같다.
- **원인:** 키 설정 중이 아니면 두 키를 Windows 기본 처리로 넘긴다. 그러면 Windows가 창 메뉴를 고르는 상태로 들어가고, 다음 키나 클릭이 올 때까지 게임의 메시지 반복문으로 돌아오지 않는다.
- **재현 결과:** 게임과 같은 모양의 시험 창에서 두 키를 각각 누르고 1.5초 뒤에 다음 키를 보냈다. 그동안 화면이 한 번도 갱신되지 않았다.

| 키 | 가장 긴 프레임 간격 | 메뉴 명령을 무시했을 때 |
|---|---|---|
| F10 | 1,503ms | 7ms |
| Alt | 1,504ms | 8ms |

  Wine이 창을 직접 관리하도록 설정했을 때의 결과다. Windows에서 직접 확인하지는 않았다.
- **수정:** `WM_SYSCOMMAND`의 `SC_KEYMENU` 가운데 `lParam`이 0인 것만 무시한다. F10과 Alt 단독은 0이고 Alt+Space는 0이 아님을 시험으로 확인했다. 그래서 창 메뉴를 여는 Alt+Space는 그대로 남는다. INP-1과 함께 고친다.
- **검증:** 창 모드로 플레이하며 F10과 Alt를 눌러 화면이 계속 움직이는지 본다.
- **영향:** 키 하나로 메뉴에 들어가는 동작만 없어진다. 테두리 없는 창과 전체 화면은 시험하지 않았다.

### 2.3 채보 해석과 곡 목록

#### PAR-7. 내용이 빈 채널 줄 때문에 키 모드가 바뀜 (중간, 재현)
- **위치:** [BmsParser.cpp:373](../src/BmsParser.cpp), 키 모드 판정 174-189행
- **조건:** 2P 채널이나 18·19 채널에 `00`만 적은 줄이 있다. 실제 채보에서 얼마나 흔한지는 조사하지 않았다.
- **원인:** 그 줄에 노트가 있는지 보기 전에 채널을 "쓰는 채널"로 등록한다. 키 모드는 등록된 채널만 보고 정한다.
- **재현 결과:**

| 채보 | 판정된 키 모드 |
|---|---|
| 7키 채보 + `#00121:00` | 14키 |
| 5키 채보 + `#00118:0000` | 7키 |
| 5키 채보 + `#00121:0000` | 10키 |

- **수정:** `00`이 아닌 값이 하나라도 있는 채널만 등록한다.
- **검증:** 위 세 채보를 `BmsCoreTests`에 넣는다.
- **영향:** 해당 채보의 키 모드가 바뀐다. 잘못된 모드로 저장한 리플레이는 레인이 맞지 않으므로, 열 때 거부되는지 함께 확인한다. LR2와 beatoraja가 이런 줄을 어떻게 읽는지는 확인하지 못했다. 고치기 전에 비교한다.

#### PAR-8. 롱노트 안의 일반 노트가 남음 (중간, 재현)
- **위치:** [BmsParser.cpp:746-753](../src/BmsParser.cpp)
- **조건:** 롱노트 채널로 만든 롱노트의 시작과 끝 사이에, 같은 레인의 일반 노트가 있다.
- **원인:** 이런 노트를 배경음으로 옮기면서 원래 노트를 지우지 않는다. 지우는 조건이 시작 시각과 끝 시각뿐이다.
- **재현 결과:** 2.0~3.75초 롱노트 안에 2.5초 노트를 두니, 그 노트가 배경음과 노트 목록에 모두 남았다. 소리가 두 번 난다. 롱노트를 누르고 있는 동안에는 그 노트를 칠 수 없어 미스가 된다.
- **수정:** 구간 안의 노트를 모두 지운다. 배경음으로 옮기는 조건은 그대로 둔다.
- **검증:** 위 채보를 `BmsCompatibilityTests`에 넣어 노트 수와 배경음 수를 확인한다.
- **영향:** 해당 채보의 노트 수와 최대 점수가 줄어든다. 기존 기록의 점수 비율이 달라질 수 있다.

#### PAR-9. 음원 이름마다 실행 파일 경로를 다시 구함 (낮음, 정적 확인)
- **위치:** [BmsParser.cpp:771-773](../src/BmsParser.cpp), 부르는 곳 847·921행
- **원인:** 음원과 그림 이름마다 64KB 버퍼를 0으로 채우고 실행 파일 경로를 묻는다. 채보 하나에 음원이 천 개면 64MB를 채우는 셈이다. 시간은 재지 않았다.
- **수정:** 실행 파일 폴더를 한 번만 구해 둔다.
- **검증:** `BmsCompatibilityTests`가 그대로 통과하는지 본다.
- **영향:** 없음.

#### PER-5. 한 팩에 채보가 많으면 곡 목록을 만들 때 멈춤 (중간, 재현)
- **위치:** [SongGrouping.h:100-141](../src/SongGrouping.h) `songCollectionIdentity`, `canonicalSongTitles`, 부르는 곳 [Main.cpp:3630-3633](../src/Main.cpp)
- **조건:** 이름이 `Songs`인 폴더(게임 옆의 기본 폴더 포함) 바로 아래 한 폴더에 채보가 많다. 여러 곡을 묶은 팩을 통째로 넣으면 이렇게 된다.
- **원인:** `Songs` 바로 아래 폴더를 한 묶음으로 보고, 묶음 안의 모든 채보를 서로 비교한다. 비교할 때마다 제목을 소문자로 바꾼 새 문자열도 만든다. 같은 계산을 `rebuild()` 안에서 한 번, 바로 뒤에서 또 한 번 한다. 모두 UI 스레드에서 한다.
- **재현 결과** (계산 한 번):

| 채보 수 | `C:\Soluthm\Songs\PACK\곡` | `D:\BMS\PACK\곡` |
|---|---|---|
| 1,000 | 167ms | 11ms |
| 2,000 | 627ms | 15ms |
| 4,000 | 2,083ms | 45ms |
| 8,000 | 8,185ms | 62ms |
| 16,000 | 37,504ms | 187ms |

  실제 게임 빌드와 Windows에서는 값이 다를 수 있다. 채보가 두 배면 시간이 네 배가 되는 점은 같다.
- **수정:** 제목을 소문자로 한 번만 바꿔 해시 표에 넣고, 각 제목을 공백에서 자른 앞부분만 표에서 찾는다. 계산 결과는 한 번만 구해 함께 쓴다.
- **검증:** `BmsSongGroupingTests`와 `BmsSongSelectionTests`로 결과가 같은지 보고, 채보 8,000개의 합성 목록으로 시간을 잰다.
- **영향:** 곡 묶음과 제목은 지금과 같아야 한다.

#### LIB-1. 채보 하나 때문에 시작용 목록이 저장되지 않음 (낮음, 재현)
- **위치:** [SongMetadataCache.h:26, 94-95, 127-148, 158-162](../src/SongMetadataCache.h)
- **조건:** 곡 폴더에 `#BPM inf`처럼 값이 유효하지 않거나 32,768자가 넘는 문자열이 든 채보가 하나라도 있다.
- **원인:** 저장하다 값 검사에서 예외가 나면, 만들던 임시 파일을 지우지 않는다. 시작용 목록(`startup.snapshot`)은 채보 하나만 실패해도 전체 저장을 포기한다.
- **재현 결과:** 정상 채보 하나와 `#BPM inf` 채보 하나를 검색하니 시작용 목록이 만들어지지 않고 `.tmp` 파일이 남았다. 그 채보를 지우고 다시 검색해도 `.tmp`는 남았다.
- **결과:** 게임을 켤 때마다 느린 경로로 목록을 읽는다. 임시 파일 이름에 프로세스 번호가 들어가므로 실행할 때마다 하나씩 늘 수 있다.
- **수정:** 예외가 나면 임시 파일을 지운다. 시작용 목록에서는 저장할 수 없는 채보만 뺀다. 오래된 `.tmp`는 캐시를 정리할 때 함께 지운다.
- **검증:** `BmsLibraryTests`에 같은 두 채보를 넣는다.
- **영향:** 캐시 형식은 그대로다.

### 2.4 스킨

동봉한 스킨에는 Lua 파일이 없다. SKN-5, SKN-6, SKN-10은 외부에서 받은 Lua 스킨에만 해당한다.

#### SKN-5. 깨진 글자 한 번으로 스킨의 Lua 전체가 멈춤 (중간, 재현)
- **위치:** [LuaExecution.cpp:126-135](../src/skin/beatoraja/LuaExecution.cpp)
- **조건:** Lua 콜백이 UTF-8로 읽을 수 없는 문자열을 한 번 돌려준다. 곡 제목을 `string.sub`로 자르면 한글이나 일본어 글자 중간이 끊겨 쉽게 생긴다.
- **원인:** 잘못된 문자열을 예외로 처리하고, 그 예외를 받은 곳이 Lua 전체를 끈다. 일반 Lua 오류는 그 콜백만 비운다. 오류는 한 프레임만 비우고 한도를 넘을 때만 끈다는 [LuaExecution.h:61-62](../src/skin/beatoraja/LuaExecution.h)의 설명과도 다르다.
- **재현 결과:** 콜백 하나가 `string.sub('가나다', 1, 4)`를 돌려준 다음 프레임부터, 관계없는 다른 콜백까지 모두 빈 값을 줬다.
- **수정:** 그 콜백만 그 프레임에 빈 값으로 둔다. 깨진 글자를 대체 문자로 바꿔 보여 주는 방법도 있다.
- **검증:** `SoluthmBeatorajaSkinTests`에 위 상황을 넣는다.
- **영향:** 정상 문자열의 표시는 같다.

#### SKN-6. 제한 안의 문자열 패턴이 몇 초씩 걸림 (낮음, 재현)
- **위치:** [LuaExecution.cpp:480-493](../src/skin/beatoraja/LuaExecution.cpp)
- **조건:** 스킨이 `string.find` 같은 함수에 `.-`를 여러 번 넣은 패턴을 쓴다.
- **원인:** 대상 길이, 패턴 길이, 반복 기호 수만 제한한다. 찾는 동안에는 시간도 명령 수도 세지 않는다.
- **재현 결과:** 패턴 `.-.-.-.-b`로 `b`가 없는 글자열을 찾았다. 제한은 8,192자다.

| 글자 수 | 40 | 60 | 80 | 100 | 120 |
|---|---|---|---|---|---|
| 시간 | 12ms | 74ms | 313ms | 1,389ms | 3,238ms |

- **수정:** 반복 기호가 둘 이상이면 대상 길이를 훨씬 짧게 제한한다. 또는 찾는 동안 시간을 확인하는 구현으로 바꾼다. 이전 보고서의 SKN-4와 같은 작업에서 고친다.
- **검증:** 위 패턴이 0.1초 안에 오류로 끝나는지 확인한다.
- **영향:** 제한을 낮추면 긴 글자열에 복잡한 패턴을 쓰는 스킨이 영향을 받는다. [BeatorajaSkinSupport.md:28](BeatorajaSkinSupport.md)의 제한값도 함께 고친다.

#### SKN-7. 레인 그림이 많으면 배열 밖에 씀 (낮음, 재현)
- **위치:** [NoteImages.h:543, 552, 592-593](../src/skin/NoteImages.h)
- **조건:** 한 스킨의 레인 그림이 서로 다른 512장을 넘는다. 24키 스킨이 오토 플레이용 그림까지 레인마다 따로 두면 728장이 된다. 14키 이하는 448장을 넘지 않는다.
- **원인:** 모으는 배열은 512칸인데, 레인 그림 표는 832칸이다.
- **재현 결과:** 실제 헤더를 넣은 프로그램에서 364장은 정상이었고, 728장은 배열 밖에 쓰고 종료됐다.
- **수정:** 배열 크기를 그림 표의 크기에서 계산하거나 `std::vector`로 바꾼다.
- **검증:** `SoluthmNoteImageTests`에 그림 728장을 넣는다.
- **영향:** 없음.

#### SKN-8. JSON 스킨이 스킨 폴더 밖의 파일을 읽음 (낮음, 정적 확인)
- **위치:** [BeatorajaSkin.cpp:23-27, 159, 685-690, 1272](../src/skin/beatoraja/BeatorajaSkin.cpp)
- **조건:** JSON 스킨의 `include`나 그림 경로가 절대 경로, 여러 단계의 `..`, 네트워크 경로다.
- **원인:** Lua 스킨은 읽을 수 있는 폴더를 검사하지만 JSON 스킨은 경로를 그대로 이어 붙인다. 그림은 크기를 확인하지 않고 모두 메모리로 읽는다. 비트맵 글꼴의 그림 이름도 `\폴더\x.png` 꼴이면 검사를 통과한다.
- **결과:** 스킨 폴더 안에서만 읽는다는 `AGENTS.md` 5절, 스킨 세트 폴더까지 허용한다는 [BeatorajaSkinSupport.md:19](BeatorajaSkinSupport.md)와 어긋난다. 네트워크 경로면 스킨을 불러오는 것만으로 외부 서버에 접속할 수 있다(추정).
- **수정:** Lua 쪽의 폴더 검사를 함께 쓰고, 그림 파일에도 글꼴처럼 크기 상한을 둔다.
- **검증:** `SoluthmBeatorajaSkinTests`에 절대 경로, `..`, 네트워크 경로를 넣는다.
- **영향:** 다른 스킨의 파일을 가져다 쓰는 스킨은 그 그림이 빠질 수 있다. 허용 범위를 먼저 정한다(7절).

#### SKN-9. 글자가 아주 크면 스킨 화면 전체가 표시되지 않음 (낮음, 정적 확인)
- **위치:** [TextRasterCache.h:103](../src/TextRasterCache.h), [SkinRenderer.cpp:1157-1158, 1169-1170](../src/skin/SkinRenderer.cpp)
- **조건:** 화면 배율을 곱한 글자 높이가 496픽셀을 넘는다. 4K 화면에서는 스킨의 글자 크기 187~200부터다.
- **원인:** 높이 상한을 넘은 글자만 빼지 않고 오류를 던져 화면 전체가 실패한다. 너비는 미리 잘라 두므로 문제가 없다.
- **결과:** 1080p에서 보이던 스킨이 4K에서는 표시되지 않을 수 있다.
- **수정:** 상한 안의 크기로 그린 뒤 확대한다. 적어도 그 글자만 빼고 경고를 남긴다.
- **검증:** 큰 글자가 있는 스킨을 3840×2160으로 그린다(`SoluthmSkinRenderTests`).
- **영향:** 상한을 넘지 않는 글자는 같다.

#### SKN-10. Lua 메모리 한도 가까이에서 게임이 종료됨 (낮음, 재현)
- **위치:** [LuaExecution.cpp:1033-1057](../src/skin/beatoraja/LuaExecution.cpp) `bindCustomTimers`
- **조건:** 스킨이 로딩을 마칠 때 Lua 메모리를 한도(16MiB) 가까이 쓰고 있고, 사용자 타이머를 쓰는 요소가 많다.
- **원인:** 타이머를 잇는 코드가 오류를 받아 주는 호출(`lua_pcall`) 밖에서 메모리를 할당한다. 이때 한도를 넘으면 Lua가 프로그램을 종료시킨다.
- **재현 결과:** 전역에 15,760KB를 남기고 타이머 3,000개를 둔 스킨에서 종료됐다. 15,700KB 이하에서는 정상이었다.
- **수정:** 이 부분도 `lua_pcall` 안에서 실행하고, 실패하면 스킨 오류로 처리한다.
- **검증:** `SoluthmBeatorajaSkinTests`에 같은 스킨을 넣어 오류로 끝나는지 본다.
- **영향:** 없음.

#### SKN-11. `.semaskin`의 짧은 BGA 배열 (낮음, 정적 확인)
- **위치:** [PlayBgaViewport.inl:19-30](../src/PlayBgaViewport.inl), 로더 [SkinLoader.cpp:232-250](../src/skin/SkinLoader.cpp)
- **조건:** `.semaskin`의 `bgaFrames` 항목에 숫자가 5개보다 적다. 변환한 beatoraja 스킨은 항상 6개를 만들어 해당하지 않는다.
- **원인:** 항목의 길이를 확인하지 않고 다섯 번째 값까지 읽는다. 로더도 확인하지 않는다.
- **결과:** 범위 밖을 읽어 BGA 위치가 엉뚱해지거나 종료될 수 있다.
- **수정:** 로더에서 길이가 모자란 항목을 거부한다.
- **검증:** `SoluthmSkinTests`에 짧은 항목을 넣는다.
- **영향:** 정상 스킨에는 없다.

#### SKN-12. 깨진 결과 스킨을 곡마다 다시 읽음 (낮음, 정적 확인)
- **위치:** [SkinApplicationHost.inl:302-303, 310-327](../src/SkinApplicationHost.inl)
- **조건:** 결과나 코스 결과 칸에 고른 beatoraja 스킨을 불러올 수 없다.
- **원인:** 실패를 기억하지 않아, 칸을 확인할 때마다 UI 스레드에서 스킨 전체를 다시 불러온다. 플레이 칸은 실패를 기억한다.
- **수정:** 플레이 칸처럼 파일이 바뀌었을 때만 다시 읽는다.
- **검증:** `SoluthmSkinApplicationTests`에 깨진 결과 스킨을 넣고 불러온 횟수를 센다.
- **영향:** 정상 스킨에는 없다.

#### SKN-13. 스킨 미리보기 그림이 계속 쌓임 (낮음, 정적 확인)
- **위치:** [SkinSelectScreen.inl:27-29, 89](../src/SkinSelectScreen.inl), [Lr2Thumbnail.cpp:308](../src/skin/lr2/Lr2Thumbnail.cpp)
- **원인:** 스킨, 고른 옵션, 플레이어 이름의 조합마다 PNG를 하나씩 만들고 지우지 않는다. 새 캐시에 상한과 해제 시점을 두라는 `AGENTS.md` 6절과 어긋난다.
- **수정:** 개수나 용량에 상한을 두고 오래된 것부터 지운다.
- **검증:** 상한보다 많은 조합을 만든 뒤 폴더의 파일 수를 센다.
- **영향:** 지운 그림은 다시 만들 때 잠깐 늦게 보인다.

#### SKN-14. LR2 글꼴의 그림 파일 이름이 일본어면 쓰지 못함 (낮음, 재현)
- **위치:** [Lr2Font.h:148](../src/skin/lr2/Lr2Font.h), [Lr2Preview.cpp:342](../src/skin/lr2/Lr2Preview.cpp) `fontSheet`
- **조건:** LR2 비트맵 글꼴이 그림 파일 이름을 Shift_JIS로 적었다.
- **원인:** 이름을 UTF-8로 보고 변환하다 예외가 나고, 부르는 쪽이 이를 알리지 않고 넘긴다.
- **재현 결과:** 실제 헤더를 넣은 프로그램에서 영문 이름은 읽혔고, 일본어 이름은 변환 예외가 났다. 이전 보고서에 추정으로 적었던 항목이다.
- **결과:** 아무 안내 없이 시스템 글꼴로 그린다.
- **수정:** 다른 LR2 파일처럼 코드 페이지 932로 변환한다. 실패하면 진단을 남긴다.
- **검증:** `SoluthmLr2PreviewTests`에 일본어 이름의 글꼴을 넣는다.
- **영향:** 영문 이름은 같다.

### 2.5 소리, 화면, 코스

#### AUD-6. 버퍼가 비지 않았는데도 소리를 건너뜀 (낮음, 정적 확인)
- **위치:** [AudioEngine.cpp:1077-1083](../src/AudioEngine.cpp)
- **조건:** 출력 장치의 시계가 PC 시계보다 조금 느리거나, 오디오 스레드가 몇 ms 늦게 깨어난다.
- **원인:** PC 시계로 계산한 위치가 앞서면 그 차이만큼 소리를 건너뛴다. 실제로 끊겼는지, 곧 버퍼가 비었는지는 보지 않는다.
- **계산 결과:** 같은 식을 옮긴 모형으로 10분을 계산했다. 장치가 0.005% 느리면 238번에 걸쳐 1,230프레임(25.6ms)을 버렸다. 버퍼가 빈 적은 없었다. 장치가 0.005% 빠르면 한 번도 버리지 않았다.
- **결과:** 아주 짧은 잡음으로 들릴 수 있다(추정). 건너뛴 만큼 위치에 더하므로 판정은 어긋나지 않는다.
- **수정:** 버퍼가 비었을 때만 건너뛴다. 독점 모드는 항상 빈 버퍼로 계산하므로 따로 판단한다.
- **검증:** 실제 장치에서 `skippedFrames_`가 늘어나는지 먼저 잰다.
- **영향:** 끊긴 뒤 소리와 판정을 다시 맞추는 동작(AUD-1의 수정)은 유지해야 한다.

#### UI-2. 게임 창에 아이콘이 없음 (낮음, 재현)
- **위치:** [app.rc:6](../src/app.rc), [Main.cpp:257](../src/Main.cpp), [PlayerStartup.inl:158-159](../src/PlayerStartup.inl), [WelcomeWindow.inl:30](../src/WelcomeWindow.inl)
- **원인:** 리소스 파일은 아이콘을 `IDI_APP_ICON`이라는 이름으로 등록하는데, 코드는 번호 1로 찾는다.
- **재현 결과:** 같은 리소스를 넣은 프로그램에서 번호로는 찾지 못했고 이름으로는 찾았다. 정보 창([HelpHost.inl:367](../src/HelpHost.inl))은 이름으로 찾아 정상이다.
- **결과:** 게임 창의 제목 표시줄에 기본 아이콘이 나오고, 시작 안내 창의 아이콘이 빠진다. 실제 화면은 보지 못했다.
- **수정:** 이름으로 찾는다.
- **검증:** 게임을 켜서 제목 표시줄과 작업 표시줄을 본다.
- **영향:** 없음.

#### THR-2. 코스 확인창이 떠 있는 사이 표가 바뀜 (낮음, 정적 확인)
- **위치:** [CourseHost.inl:142-161](../src/CourseHost.inl), [DifficultyTableHost.inl:180-190](../src/DifficultyTableHost.inl), [PlayerWindow.inl:160](../src/PlayerWindow.inl)
- **조건:** 난이도표를 새로 받는 동안 지원하지 않는 조건의 코스를 시작하고, 확인창에서 "예"를 누른다.
- **원인:** 코스를 표 안의 주소로 들고 있다. 확인창이 떠 있어도 메시지는 처리되므로, 그 사이 표가 새 내용으로 바뀌면 그 주소의 메모리는 해제된다. 이후 해제된 코스로 시작한다.
- **수정:** 코스를 복사해 두고 쓴다. 창이 닫힌 뒤 곡 번호도 다시 찾는다.
- **검증:** `BmsCourseTests`에 표를 바꾼 뒤 시작하는 순서를 넣는다.
- **영향:** 없음.

### 2.6 설정과 프로필

#### CFG-6. 프로필이 경고 없이 완전히 지워질 수 있음 (낮음, 정적 확인)
- **위치:** [PlayerSettings.inl:176-191](../src/PlayerSettings.inl) `deleteProfile`
- **조건:** 휴지통을 끈 PC이거나, 폴더가 휴지통에 들어가지 않을 만큼 크다.
- **원인:** 안내에는 휴지통으로 옮긴다고 적혀 있다. 하지만 Windows가 휴지통을 쓸 수 없을 때 미리 묻게 하는 옵션(`FOF_WANTNUKEWARNING`)이 빠져 있어 바로 지워진다. 곡을 지우는 화면은 이 옵션을 쓴다.
- **수정:** 같은 옵션을 넣는다.
- **검증:** 휴지통을 끄고 시험용 프로필을 지운다.
- **영향:** 휴지통을 쓰는 PC에서는 같다.

#### CFG-7. 새 프로필을 만들다 옛 기록을 지울 수 있음 (낮음, 정적 확인)
- **위치:** [PlayerSettings.inl:83, 130-142](../src/PlayerSettings.inl)
- **조건:** 옛 프로필 폴더에서 설정 파일만 없어졌고, 새 프로필을 만드는 중에 설정 복사가 실패한다. 둘이 겹쳐야 한다.
- **원인:** 설정 파일이 있는 폴더만 프로필로 센다. 그래서 설정 파일이 없는 옛 폴더의 번호를 새 프로필에 다시 쓴다. 실패하면 폴더를 통째로 지워 남아 있던 기록과 리플레이도 사라진다. 실패하지 않아도 새 프로필이 옛 기록을 이어받는다.
- **수정:** 폴더가 이미 있으면 다음 번호를 쓴다. 실패했을 때는 새로 만든 파일만 지운다.
- **검증:** 설정 파일을 지운 프로필 폴더를 두고 새 프로필을 만든다.
- **영향:** 없음.

#### CFG-8. 이펙터의 "기본값 복원"이 반대로 동작함 (낮음, 정적 확인)
- **위치:** [SettingsSearch.inl:4-21](../src/SettingsSearch.inl), 실제 기본값 [Main.cpp:1757](../src/Main.cpp)
- **원인:** 이펙터의 기본값은 켜짐인데, 설정 검색 창의 기본값 표에 없어 꺼짐으로 본다. 표의 다른 항목은 실제 기본값과 모두 맞았다.
- **결과:** "기본값 복원"을 누르면 이펙터가 꺼진다.
- **수정:** 기본값이 1인 목록에 `ID_EFFECTOR`를 넣는다.
- **검증:** 기본값 표와 설정을 읽는 코드의 기본값을 비교하는 확인을 `BmsSettingsControllerTests`에 넣는다.
- **영향:** 없음.

#### CFG-9. Custom FPS를 조절하면 1~10 FPS가 됨 (낮음, 정적 확인)
- **위치:** [SettingsFolderHost.inl:73, 197](../src/SettingsFolderHost.inl)
- **조건:** 목표 프레임이 무제한이나 VSync일 때, 곡 목록의 SETTINGS 폴더에서 Custom FPS 행을 ←나 →로 조절한다.
- **원인:** 무제한은 0, VSync는 -1로 저장한다. 이 값을 프레임 수로 보고 10을 더하거나 뺀다.
- **결과:** ←는 1 FPS, →는 10 FPS(VSync에서는 9 FPS)가 된다.
- **수정:** 두 값이면 240에서 시작한다.
- **검증:** 두 상태에서 ←와 →를 눌러 본다.
- **영향:** 숫자를 정해 둔 사용자에게는 없다.

### 2.7 스킨 에디터, 설치기, 도구, IR 서버, 테스트

모두 낮음, 정적 확인이다. 게임 플레이에는 영향이 없다.

| ID | 위치 | 문제 | 수정 |
|---|---|---|---|
| EDT-1 | [SkinEditor.cpp:105-109](../src/editor/SkinEditor.cpp) | 요소를 클릭만 해도 실행 취소 기록이 쌓이고, 다시 실행 기록이 지워지며, 수정된 것으로 표시된다 | 위치나 크기가 실제로 바뀐 때만 기록한다 |
| EDT-2 | [EditorDocument.h:70, 73](../src/editor/EditorDocument.h) | 폴더로 저장하면 기존 폴더를 묻지 않고 백업 이름으로 바꾸고, 저장할 때마다 전체 사본을 하나씩 남긴다. 중간에 실패하면 `.editor-pending` 폴더가 남아 이후 저장을 계속 거부한다 | 백업은 최근 것만 남기고, 실패하면 임시 폴더를 지운다 |
| EDT-3 | [GearLayouts.h:63](../src/editor/GearLayouts.h) | 기어 위치를 바꿀 때 기어 영역 안에 있던 요소에 `followGear`가 붙고, 요소를 밖으로 옮겨도 남는다 | 사용자가 정한 요소에만 붙인다 |
| EDT-4 | [SkinEditor.cpp:91](../src/editor/SkinEditor.cpp) | `numberFormat.grouping`처럼 이름에 점이 든 속성은 칸을 비워도 지워지지 않는다 | 점 앞뒤로 나눠 안쪽 값을 지운다 |
| EDT-5 | [SkinEditor.cpp:114](../src/editor/SkinEditor.cpp) | `EndDraw()`의 결과를 보지 않아, 그래픽 장치를 잃으면 화면이 빈 채로 남는다 | 실패하면 그리기 대상을 다시 만든다 |
| INS-1 | [InstallerCore.h:66-85](../src/installer/InstallerCore.h), [Soluthm.nsi:268-272](../src/installer/Soluthm.nsi) | 제거한 뒤 `screenshot` 폴더나 배경 사본이 남아 있으면 빈 폴더로 보지 않는다. 같은 곳에 다시 설치하면 하위 폴더 `Soluthm\Soluthm`에 설치하겠다고 묻는다. 새 위치의 게임은 원래 자리의 `Theme` 폴더를 찾지 못한다 | 게임이 만드는 폴더도 남아 있어도 되는 목록에 넣는다 |
| TOOL-1 | [CreateDefaultSkinTemplate.py:96, 101](../tools/CreateDefaultSkinTemplate.py), [UpdateDefaultHudImages.py:112](../tools/UpdateDefaultHudImages.py), [CMakeLists.txt:526](../CMakeLists.txt) | 옛 파일 `Assets/Skins/DefaultReference.semaskin`을 고치고 시험한다. 배포하는 것은 `Assets/Skins/DefaultSkin/`의 파일이고 두 파일은 내용이 다르다 | 경로를 배포 파일로 바꾸고 옛 파일을 정리한다 |
| TOOL-2 | [Package.ps1:43-44](../tools/Package.ps1) | 주석에는 git에 등록된 파일만 담는다고 적었지만 폴더를 그대로 복사한다. 개발 PC에 남은 스킨 옵션이나 실험 파일이 배포본에 들어갈 수 있다 | `git ls-files`로 목록을 만든다 |
| TOOL-3 | [CMakeLists.txt:26-46](../CMakeLists.txt) | 셰이더 컴파일러(`fxc`)를 못 찾으면 경고만 하고 FSR 확대가 빠진 채 빌드한다. 배포 스크립트도 이를 확인하지 않는다 | 배포 빌드에서는 오류로 처리한다 |
| TOOL-4 | [Run-MemoryTransitions.ps1:20-22](../tools/Run-MemoryTransitions.ps1), [Run-HudFrameStudy.py:28](../tools/Run-HudFrameStudy.py) | 옛 빌드 폴더(`build-rmlui-song-list`)의 경로가 고정돼 있고, 채보를 지정하지 않으면 특정 곡 파일을 찾는다. 지금 구조에서는 그대로 실행되지 않는다 | 빌드 폴더와 채보를 인자로 받는다 |
| TOOL-5 | [GenerateBeatorajaDefaultSkin.py:975-976](../tools/GenerateBeatorajaDefaultSkin.py) | 새 파일을 만들기 전에 결과 폴더를 통째로 지운다. 도중에 실패하면 스킨 폴더가 빈다 | 임시 폴더에 만든 뒤 바꾼다 |
| IR-1 | [worker.mjs:61](../tools/ir/cloudflare/worker.mjs) | 로그인 시도를 계정 이름마다 1분에 6번으로 제한한다. 비밀번호를 모르는 사람도 그 이름으로 계속 시도하면 본인의 로그인을 막을 수 있다. 제한 자체는 README에 적힌 의도다 | 이름 제한은 실패한 시도만 세거나 접속 주소와 묶는다 |
| IR-2 | [worker.mjs:374-378](../tools/ir/cloudflare/worker.mjs) | 모든 예외를 503으로 바꾸고 원인을 남기지 않아 운영 중 문제를 찾기 어렵다 | 비밀번호와 본문을 뺀 오류 내용을 서버 로그에 남긴다 |
| TEST-1 | [DifficultyTableTests.cpp:77](../tests/DifficultyTableTests.cpp), [Lr2SkinSettingsTests.cpp:47](../tests/Lr2SkinSettingsTests.cpp), [Lr2TransitionTests.cpp:371](../tests/Lr2TransitionTests.cpp), [ReplayPlaybackTests.cpp:466](../tests/ReplayPlaybackTests.cpp) | 인자로 받은 폴더를 확인 없이 통째로 지운다. `ctest`로 돌리면 안전하지만, 손으로 다른 폴더를 넘기면 그 폴더가 지워진다 | 받은 폴더 안에 하위 폴더를 만들어 쓴다 |

## 3. 이전 보고서(2026-12-24)의 지적 상태

### 3.1 고쳐진 것 (12개)

CFG-1, ERR-1, AUD-1, AUD-2, AUD-4, SKN-1, SKN-3, MEM-1, INP-2, JDG-2, L10N-1, L10N-2. 현재 코드에서 고친 부분을 확인했다(정적 확인).

- **ERR-1:** 뒤쪽 곡이 빠지는 문제만 고쳤다. 260자가 넘는 폴더 안의 곡은 여전히 읽지 못할 수 있다.
- **L10N-1, L10N-2:** 점검하는 동안 올라온 번역 커밋 4개로 고쳐졌다. 게임 코드의 한국어 문자열, RML 문서, 설치기의 문구를 번역표와 스크립트로 대조했고, 화면에 나오는데 번역이 없는 문구는 찾지 못했다. 스킨 에디터, 런처, `--catalog` 출력, 로그와 오류 보고서 본문은 [PlayOptions.md](PlayOptions.md)에 적힌 대로 한국어만 나온다.

### 3.2 남은 것 (25개)

위치는 현재 커밋의 줄 번호다. 원인과 수정 방법은 이전 보고서에 있다.

| ID | 심각도 | 현재 위치 | 이번에 확인한 것 | 작업 |
|---|---|---|---|---|
| CFG-2 | **높음** (중간에서 올림) | [FavoriteHost.inl:12-15, 25-28](../src/FavoriteHost.inl), [Favorites.h:36-54](../src/Favorites.h) | 재현 (3.3) | W10 |
| INP-1 | 중간 | [PlayerLoop.inl:207, 212](../src/PlayerLoop.inl), [LibraryShortcuts.inl:51, 82](../src/LibraryShortcuts.inl) | 그대로. INP-3의 멈춤도 함께 일어남 | W5 |
| SKN-2 | 중간 | [LuaExecution.cpp:34, 108, 137, 1016](../src/skin/beatoraja/LuaExecution.cpp) | 다시 재현 (3.3) | W6 |
| PAR-1 | 중간 | [BmsParser.cpp:129-135](../src/BmsParser.cpp) | 다시 재현, 영향이 더 넓음 (3.3) | W7 |
| PAR-2 | 중간 | [BmsText.h:52-57, 111](../src/BmsText.h), [BmsParser.cpp:279-288](../src/BmsParser.cpp) | 그대로 | W8 |
| ERR-2 | 중간 | [InternetRankingHost.inl:193, 203, 278, 310](../src/InternetRankingHost.inl) | 그대로 | W9 |
| PAR-3 | 낮음 | [BmsParser.cpp:74-83](../src/BmsParser.cpp) | 그대로 | W7 |
| PAR-4 | 낮음 | [BmsParser.cpp:519, 783](../src/BmsParser.cpp), [BmsonParser.h:37-44](../src/BmsonParser.h) | 다시 재현. 배너 경로도 같은 방식임 | W7 |
| PAR-5 | 낮음 | [BmsParser.cpp:111-127](../src/BmsParser.cpp) | 재현. `#0011A:01`과 `#0010F:01`이 노트로 읽힘 | W7 |
| PAR-6 | 낮음 | [BmsParser.cpp:741-756](../src/BmsParser.cpp) | 그대로 | W7 |
| JDG-1 | 낮음 | [PlaybackFrame.inl:18-22](../src/PlaybackFrame.inl), [Lr2SelectHost.inl:795](../src/Lr2SelectHost.inl) | 그대로 | W13 |
| JDG-3 | 낮음 | [PlaybackFrame.inl:212](../src/PlaybackFrame.inl) | 그대로 | W14 |
| JDG-4 | 낮음 | [PlaybackFrame.inl:25-38](../src/PlaybackFrame.inl) | 그대로 | W15 |
| AUD-3 | 낮음 | [GameplayInput.inl:29](../src/GameplayInput.inl) | 그대로. 바꾸지 않기를 권한 항목 | 보류 |
| SKN-4 | 낮음 | [LuaExecution.cpp:174-200](../src/skin/beatoraja/LuaExecution.cpp) | 다시 재현 (3.3) | W6 |
| CFG-3 | 낮음 | [Lr2SkinConfig.h:16, 28-32, 78-80](../src/skin/lr2/Lr2SkinConfig.h) | 재현 (3.3) | W10 |
| CFG-4 | 낮음 | [PlayerWindow.inl:139, 148](../src/PlayerWindow.inl), [Main.cpp:3668, 3686, 3694](../src/Main.cpp) | 그대로 | W17 |
| CFG-5 | 낮음 | [Replay.h:343-346](../src/Replay.h) | 그대로 | W10 |
| ERR-3 | 낮음 | [InternetRankingHost.inl:262-275](../src/InternetRankingHost.inl), [HistoryHost.inl:37-55, 238](../src/HistoryHost.inl) | 그대로 | W9 |
| ERR-4 | 낮음 | [SongSelectionRust.cpp](../src/SongSelectionRust.cpp), [lib.rs](../rust/song_selection/src/lib.rs) | 그대로. 게임에서는 도달하지 않음 | W18 |
| THR-1 | 낮음 | [AsioOutput.h:320-338](../src/AsioOutput.h) | 그대로 (추정) | W16 |
| PER-1~4 | 낮음 | 이전 보고서 2.7절 | 측정하지 않음 (추정) | 보류 |

### 3.3 이번에 새로 확인한 내용

- **CFG-2:** 실제 `Favorites.h`로 300줄 파일을 잠근 채 읽고, 하나를 추가해 저장하니 1줄만 남았다. 저장은 성공으로 보고됐다. 기록 파일(CFG-1)과 같은 방식의 데이터 손실이므로 심각도를 높음으로 올렸다. 제외 목록(`ignored.txt`)도 같다.
- **CFG-3:** 스킨 430개의 설정이 든 1,120,900바이트 파일이 저장 한 번 뒤 스킨 1개, 36바이트로 줄었다. 파일이 1MiB를 넘으면 읽지 않고 빈 목록으로 보기 때문이다.
- **SKN-2:** 한 프레임에서 3.56ms가 걸린 뒤로 모든 콜백이 멈췄다.
- **SKN-4:** `string.rep("", 16억)`이 2.8초 걸렸다. 로딩 제한 0.25초를 넘어도 멈추지 않는다.
- **PAR-1:** 유효하지 않은 BPM의 영향이 이전 보고서보다 넓다.
  - LIB-1의 원인이 된다(재현).
  - BPM이 10의 61제곱쯤을 넘으면, 곡 정보 창이 숫자를 64글자 버퍼에 쓰다가 게임이 종료될 수 있다([Main.cpp:1399-1403, 5412](../src/Main.cpp)). Microsoft 문서에 적힌 함수 동작을 근거로 한 정적 확인이며, Wine에서는 재현되지 않았다.
  - 박자 값이 아주 크면 채보 미리보기의 반복문이 끝나지 않을 수 있다([ChartPreviewWindow.inl:364](../src/ChartPreviewWindow.inl), 추정). 그런 채보로 창을 열어 보지는 않았다.
  - BPM에 현실적인 상한을 두면 세 가지가 함께 해결된다.

## 4. 그 밖의 잠재 문제

급하지 않지만 알아 둘 것들이다. 모두 낮음이다. "정적 확인"은 코드가 그렇게 동작하는 것은 맞지만 조건이 드물거나 피해가 작은 항목이고, "추정"은 실제로 일어나는지 확인하지 못한 항목이다.

| 위치 | 내용 | 판정 |
|---|---|---|
| [SongIndexWorker.h:16](../src/SongIndexWorker.h), [PlaybackLoadWorker.inl:26](../src/PlaybackLoadWorker.inl), [HistoryHost.inl:62](../src/HistoryHost.inl), [SkinSelectScreen.inl:43](../src/SkinSelectScreen.inl), [SongPreview.h:233, 265](../src/SongPreview.h), [DifficultyTableHost.inl:157](../src/DifficultyTableHost.inl), [AudioEngine.cpp:902](../src/AudioEngine.cpp) | 스레드를 만들지 못할 때의 예외를 처리하지 않는다. 시스템 자원이 부족할 때만 해당한다 | 정적 확인 |
| [SettingsRmlPage.inl:8-15](../src/SettingsRmlPage.inl) | 설정을 바꿀 때마다 등록한 곡 폴더를 모두 UI 스레드에서 확인한다. 끊긴 네트워크 드라이브가 있으면 그때마다 멈출 수 있다 | 정적 확인 |
| [SettingsController.h:78-84](../src/SettingsController.h) | 값 하나가 바뀔 때마다 설정 파일 전체를 저장한다. 슬라이더를 끌면 저장이 반복된다 | 정적 확인 |
| [PlaybackTransitions.inl:450-453](../src/PlaybackTransitions.inl) | 다시 시작할 때 영상 준비를 UI 스레드에서 제한 시간 없이 기다린다. 디코더가 멈추면 게임도 멈춘다 | 정적 확인 |
| [PlayToolsHost.inl:24](../src/PlayToolsHost.inl) | 파일로 바로 실행한 채보를 UI 스레드에서 해석한다. 큰 채보에서는 잠시 멈춘다 | 정적 확인 |
| [SongIntroHost.inl:77](../src/SongIntroHost.inl), [Main.cpp:4124](../src/Main.cpp), [Lr2Preview.cpp:102-109, 1867-1874](../src/skin/lr2/Lr2Preview.cpp) | LR2 스킨은 결정·플레이·결과 화면을 열 때마다 UI 스레드에서 그림을 모두 다시 푼다. GPU에 올린 뒤에도 메모리의 사본을 지우지 않아, 플레이를 준비하는 동안 선곡·결정·플레이 화면의 그림이 함께 남는다. 12월 25일에 화면당 상한이 256MiB에서 512MiB로 커졌다. 코드 주석대로 화면당 약 300MiB를 쓰는 테마라면 사본만 900MiB쯤 된다. 멈추는 시간은 재지 않았다 | 정적 확인 |
| [RmlUiRuntime.cpp:76](../src/RmlUiRuntime.cpp), [SongIntroOverlay.h:21](../src/SongIntroOverlay.h) | 8192×8192까지의 배너와 크기 제한이 없는 타이틀 그림을 UI 스레드에서 읽는다 | 정적 확인 |
| [RmlSongListRenderer.cpp:388-391](../src/RmlSongListRenderer.cpp) | 엔진 곡 목록에서 그리기 오류가 한 번 나면 게임을 다시 켤 때까지 단순한 목록으로 바뀐다 | 정적 확인 |
| [DropImport.h:295](../src/DropImport.h) | 채보 파일 하나만 끌어 놓아도 그 폴더 전체를 묻지 않고 복사한다(최대 4GiB) | 정적 확인 |
| [DropImport.h:305](../src/DropImport.h), [SongLibrary.cpp:109](../src/SongLibrary.cpp) | 복사하는 중에 강제 종료되면 `.importing-`으로 시작하는 폴더가 남는다. 나중에 지우는 코드가 없다 | 정적 확인 |
| [PracticeSetup.inl:28](../src/PracticeSetup.inl) | 연습 설정이 채보마다 한 구역씩 설정 파일에 쌓이고 지워지지 않는다 | 정적 확인 |
| [Main.cpp:4682](../src/Main.cpp), [CrashReporter.h:29](../src/CrashReporter.h), [ScoreImport.inl:51](../src/ScoreImport.inl) | 표시 진단 CSV, 충돌 기록 폴더, 점수를 가져올 때의 백업에 개수나 크기 상한이 없다 | 정적 확인 |
| [DifficultyTable.h:181-189](../src/DifficultyTable.h) | 레벨 이름이 `nan`이면 정렬 비교의 규칙이 깨져 레벨 순서가 달라질 수 있다 | 정적 확인 |
| [DifficultyTable.h:198-203](../src/DifficultyTable.h) | 캐시 파일을 닫을 때의 쓰기 실패를 확인하지 않고 이전 파일과 바꾼다 | 정적 확인 |
| [CourseHost.inl:50-55](../src/CourseHost.inl) | 코스 목록의 줄마다 기록 파일을 다시 읽는다. 코스가 많으면 목록이 늦게 열린다 | 정적 확인 |
| [ChartUiText.inl:68-69, 98](../src/ChartUiText.inl) | 번역표에 같은 한국어가 두 번 있으면 앞의 번역만 쓰인다. `플레이`, `최대 콤보`, `배치`의 뒤쪽 번역은 쓰이지 않는다. 영어 곡 정보 창의 플레이 횟수가 `Plays`가 아니라 `Play`로 나온다 | 정적 확인 |
| [Release.ps1:42-48, 69](../tools/Release.ps1) | `-Force`는 배포 폴더에 `Songs`와 `Theme`의 파일이 있는지만 보고 폴더를 지운다. 그 폴더에서 게임을 시험했다면 스크린샷과 `Assets/Skins`에 넣은 스킨은 묻지 않고 지워진다 | 정적 확인 |
| [SkinBindingTests.cpp:220](../tests/SkinBindingTests.cpp), [ReplayPlaybackTests.cpp:434](../tests/ReplayPlaybackTests.cpp) | 화면의 한국어 문구를 그대로 비교하면서 언어를 정해 두지 않는다. 12월 25일의 번역 뒤로 이 문구도 Windows 표시 언어를 따르므로, 표시 언어가 한국어가 아니면 두 테스트가 실패한다. 게임의 결함은 아니다 | 정적 확인 |
| [CMakeLists.txt](../CMakeLists.txt) | 컴파일러의 제어 흐름 보호(`/guard:cf`)와 그림자 스택(`/CETCOMPAT`) 옵션을 쓰지 않는다. AUD-5 같은 결함의 피해를 줄이는 방어 수단이다 | 정적 확인 |
| [AudioPositionClock.h](../src/AudioPositionClock.h), [GaugeCompatibility.h](../src/GaugeCompatibility.h), [GaugeAutoShift.h](../src/GaugeAutoShift.h), [SongLibrary.h](../src/SongLibrary.h)의 `importSongFolder`·`importSongSources`·`libraryCacheStartAllowed` | 테스트에서만 쓴다. [ScreenRender.inl](../src/ScreenRender.inl)의 11~110행과 231~297행은 배포 빌드에서 실행되지 않는다. 여기를 고쳐도 게임에는 반영되지 않는다 | 정적 확인 |
| [SongLibrarySources.h:18-32](../src/SongLibrarySources.h) | 네트워크 드라이브(`Z:\`)의 경로를 `\\서버\공유`로 바꿔 저장한다. 엔진 곡 목록에서는 그 경로의 배너가 보이지 않을 수 있다 | 추정 |
| [Lr2Preview.cpp:262, 376-378](../src/skin/lr2/Lr2Preview.cpp) | 글꼴 그림이 96장이나 32MiB를 넘으면 버리고 다시 읽기를 프레임마다 반복할 수 있다 | 추정 |
| [LuaExecution.cpp:68](../src/skin/beatoraja/LuaExecution.cpp) | 로딩 제한 0.25초가 실제 경과 시간이다. 느린 디스크에서는 정상 스킨도 거부될 수 있다 | 추정 |
| [VideoBga.h:90](../src/VideoBga.h) | 재생 중에 영상 형식이 바뀌는 신호를 처리하지 않는다. 그런 영상은 화면이 깨질 수 있다 | 추정 |
| [CrashReporter.h:29-30, 90](../src/CrashReporter.h) | 경로가 260자를 넘으면 충돌 기록을 남기지 못할 수 있다 | 추정 |
| [DiscordPresence.h:111](../src/DiscordPresence.h) | 곡 제목이 한 글자면 Discord가 표시를 거부할 수 있다 | 추정 |

업데이트 파일은 GitHub가 알려 주는 SHA-256으로만 확인하고, 실행 파일에 코드 서명이 없다. 코드의 결함은 아니지만 배포할 때 알아 둘 한계다.

## 5. 자동화 테스트가 부족한 영역

이전 보고서의 표에 더해, 이번 발견을 잡을 시험은 다음과 같다. 저장소에 CI 설정은 여전히 없고, `BmsAudioTests`는 만들어지지만 `ctest`에 등록돼 있지 않다([CMakeLists.txt:155](../CMakeLists.txt)). 이번에 찾은 잘못된 동작을 정답으로 고정한 테스트는 없었다.

| 영역 | 추가할 시험 | 관련 |
|---|---|---|
| 외부 디코더 | 길이가 조작된 OGG, TGA, MPEG-1 | AUD-5, UI-1, VID-1 |
| 목록 파일을 못 읽은 경우 | 잠긴 즐겨찾기·제외 목록, 1MiB를 넘는 LR2 스킨 설정 | CFG-2, CFG-3 |
| 시스템 키 | F10과 Alt 뒤에도 메시지 반복문이 도는지 | INP-1, INP-3 |
| 채보 | 내용이 빈 채널 줄, 롱노트 안의 일반 노트 | PAR-7, PAR-8 |
| 큰 라이브러리 | 한 팩에 채보 8,000개일 때의 묶기 시간 | PER-5 |
| 라이브러리 캐시 | 저장할 수 없는 채보가 섞인 목록 | LIB-1 |
| Lua 스킨 | 깨진 글자, 한 번의 시간 초과 뒤 회복, 오래 걸리는 패턴, 메모리 한도 | SKN-2, 5, 6, 10 |
| 설정 | 화면의 기본값 표와 실제 기본값의 비교 | CFG-8, CFG-9 |
| 리소스 | 창 아이콘을 찾는지 | UI-2 |

## 6. 점검 범위와 방법

| 영역 | 범위 |
|---|---|
| `src/`, `rust/`, `cmake/`, `tools/`, `skins/`, `Assets/UI/`, `CMakeLists.txt` | 텍스트 파일 380개를 모두 읽음. `Assets/UI/`의 문서 3개와 번역표의 행 1,539개는 스크립트로 대조함. 설명서인 `skins/README-NeonPulse.md`는 제외 |
| `tests/` | 코드 101개 전체를 검색으로 점검함(사용자 폴더 접근, 절대 경로, 폴더 삭제, 시간 의존, 실패 보고 방식, `ctest` 등록). 본문을 읽은 것은 일부 |
| 외부 라이브러리 | stb_vorbis의 헤더 읽기, RmlUi의 DX11 그림 읽기, pl_mpeg의 블록 복사만 읽음. Lua, RmlUi 본체, FreeType, NVAPI, ASIO SDK, Signalsmith는 읽지 않음 |
| 그림·소리·채보 등 에셋 | 보지 않음 |

문제를 찾지 못한 주요 부분은 다음과 같다. 레인 배치와 오토 플레이, 연습 모드의 계산, 곡 메모, 외부 점수 변환, 이력 DB의 읽기와 쓰기, 배속과 타이밍 보정 계산, 오디오 효과와 이퀄라이저, 영상 변환·합성, 프레임 속도 제어, NVIDIA Reflex 연동, 키 프로필, 스킨 ZIP과 그림의 크기 검사, IR 비밀번호 저장(Windows 계정 암호화), 난이도표 다운로드 상한, 실험용 Rust 백엔드, 업데이트의 해시 검사와 실패 시 되돌리기.

### 무작위 입력 시험(퍼징)

메모리 검사 도구(ASan, UBSan)를 켜고 대상마다 30초에서 2분까지 짧게 돌렸다. 결함이 없다는 증명은 아니다.

| 대상 | 실행 횟수 | 결과 |
|---|---|---|
| 채보 파서와 노트 변형 옵션 | 76,578 | 종료 없음 |
| bmson | 204,678 | 종료 없음 |
| LR2 스킨 파서 | 25,477 | 종료 없음 |
| LR2 글꼴과 DXA 압축 | 1,353,430 | 종료 없음 |
| 리플레이 | 1,617,668 | 종료 없음 |
| 난이도표(JSON, HTML, 주소) | 261,644 | 종료 없음 |
| `.semaskin`(ZIP과 JSON) | 398,856 | 종료 없음 |
| pl_mpeg 영상 디코더 | 세지 않음 | 8건, 모두 VID-1 |

### 재현 환경

- Ubuntu 24.04 컨테이너, MinGW-w64 GCC 13, Wine 9.0, clang 18.1.3, GCC 13.3, cppcheck 2.13
- 시간은 Wine에서 잰 값이다. Windows의 실제 빌드와 다를 수 있다
- `src`의 번역 단위 27개는 MinGW 문법 검사를 통과했다. 새 커밋의 영향을 받는 5개는 `30f03ed`에서 다시 검사했다. MSVC 빌드를 대신하지는 못한다
- 새 설치 스크립트는 `makensis` 3.09에서 경고 없이 컴파일됐다. 이 환경은 32비트 프로그램을 실행하지 못해, 64비트로 컴파일하고 설치 도우미를 대역으로 바꿔 Wine에서 화면 없이 설치하고 제거해 보았다. 바로가기와 제거 항목이 제대로 만들어지고 지워졌다. 설치 화면은 확인하지 않았다
- 임시 프로그램과 시험 파일은 저장소에 넣지 않았다

## 7. 작업 단위

W1~W18은 이전 보고서의 번호다. W5, W6, W7, W10은 이번 발견을 더해 범위를 넓혔다. 각 단위는 따로 커밋하고 되돌릴 수 있다. 공통 완료 기준은 `BmsPlayer` Release 빌드 성공, 표에 적은 테스트 통과, 관련 문서 갱신이다.

### 1차: 먼저 권장

요약에 적은 일곱 가지가 모두 들어 있다.

| 작업 | 발견 | 바꿀 파일 | 위험도 | 실행할 테스트 | 바뀌면 안 되는 것 |
|---|---|---|---|---|---|
| **W19** 외부 디코더 보호 | AUD-5, UI-1, VID-1 | `third_party/stb_vorbis.c`, `RmlUiRuntime.cpp`, `third_party/pl_mpeg/pl_mpeg.h` | 중간 | `BmsAudioTests`(직접 실행), `BmsRmlSongListTests`, `BmsVideoTests` | 정상 OGG의 소리, 정상 영상의 그림 |
| **W10** 목록 파일 보호 | CFG-2, CFG-3, CFG-5 | `Favorites.h`, `FavoriteHost.inl`, `Lr2SkinConfig.h`, `Replay.h` | 낮음 | `BmsFavoritesTests`, `SoluthmLr2ParserTests`, `BmsReplayTests` | 파일 형식 |
| **W5** F10과 Alt | INP-1, INP-3 | `PlayerWindow.inl`, `PlayerLoop.inl`, `LibraryShortcuts.inl` | 낮음 | `BmsReplayPlaybackTests`, 창 모드에서 직접 확인 | Alt+F4, Alt+Space 등 Alt 조합 |
| **W20** 곡 묶기 속도 | PER-5 | `SongGrouping.h`, `Main.cpp`, `SongSelection.cpp`, `SongSelectionRust.cpp` | 중간 | `BmsSongGroupingTests`, `BmsSongSelectionTests` | 곡 묶음, 제목, 순서 |
| **W7** 채보 해석 | PAR-1, 3, 4, 5, 6, 7, 8, 9 | `BmsParser.cpp`, `BmsonParser.h`, `Main.cpp`의 `number()` | 중간 | `BmsCoreTests`, `BmsCompatibilityTests` | 정상 채보의 노트와 해시 |
| **W6** Lua 한도 | SKN-2, 4, 5, 6, 10 | `LuaExecution.cpp`, `LuaExecution.h` | 중간 | `SoluthmBeatorajaSkinTests` | 메모리·명령 수 한도, 파일 접근 제한 |
| **W9** IR 오류 처리 | ERR-2, ERR-3 | `InternetRankingHost.inl`, `HistoryHost.inl` | 낮음 | 기존 시험 없음 | 제출 자격 규칙 |

### 2차: 이어서 진행

| 작업 | 발견 | 바꿀 파일 | 위험도 | 실행할 테스트 | 바뀌면 안 되는 것 |
|---|---|---|---|---|---|
| **W8** 인코딩 복구 | PAR-2 | `BmsText.h`, `BmsParser.cpp`의 경고 | 중간 | `BmsCompatibilityTests` | 지금 읽히는 채보의 글자 |
| **W21** 라이브러리 캐시 | LIB-1 | `SongMetadataCache.h` | 낮음 | `BmsLibraryTests` | 캐시 형식 |
| **W24** 코스 시작 | THR-2 | `CourseHost.inl` | 낮음 | `BmsCourseTests` | 코스 기록 |
| **W25** 설정과 프로필 | CFG-6, 7, 8, 9 | `PlayerSettings.inl`, `SettingsSearch.inl`, `SettingsFolderHost.inl` | 낮음 | `BmsSettingsControllerTests` | 저장 형식 |
| **W26** 창 아이콘 | UI-2 | `PlayerStartup.inl`, `WelcomeWindow.inl` | 낮음 | 직접 확인 | 없음 |

### 3차: 결정이 필요하거나 급하지 않음

| 작업 | 발견 | 바꿀 파일 | 위험도 | 실행할 테스트 | 바뀌면 안 되는 것 |
|---|---|---|---|---|---|
| **W22** 스킨 입력 검사 | SKN-7, 8, 9, 11, 14 | `NoteImages.h`, `BeatorajaSkin.cpp`, `SkinRenderer.cpp`, `SkinLoader.cpp`, `Lr2Font.h` | 중간 | `SoluthmNoteImageTests`, `SoluthmBeatorajaSkinTests`, `SoluthmSkinRenderTests` | 정상 스킨의 그림 |
| **W23** 스킨 재시도와 미리보기 | SKN-12, SKN-13 | `SkinApplicationHost.inl`, `SkinSelectScreen.inl` | 낮음 | `SoluthmSkinApplicationTests` | 정상 스킨의 적용 시점 |
| **W27** 오디오 건너뛰기 | AUD-6 | `AudioEngine.cpp` | 높음 | `BmsAudioTests`(직접 실행), 실제 장치 측정 | 끊긴 뒤 소리와 판정이 다시 맞는 동작 |
| **W28** 스킨 에디터 | EDT-1~5 | `src/editor/` | 낮음 | `SoluthmSkinEditorSmoke`, `SoluthmGearModeTests` | 저장 형식 |
| **W29** 설치기·도구·테스트 | INS-1, TOOL-1~5, TEST-1 | `InstallerCore.h`, `tools/`, `CMakeLists.txt`, 테스트 4개 | 낮음 | `SoluthmInstallerTests`, `SoluthmDefaultHudImageTests` | 배포본의 파일 목록 |
| **W30** IR 서버 | IR-1, IR-2 | `worker.mjs` | 낮음 | `test_api.py` | 비밀번호 추측을 막는 제한 |
| W13~W18 | 이전 보고서의 남은 항목 | 이전 보고서 5절 | | | |

### 순서와 충돌
- **W5는 바로 해도 된다.** 이전 보고서는 2배속의 어긋남(AUD-2)을 먼저 고치라고 했고, 그 수정은 끝났다.
- **W7 다음에 W8과 W21**을 한다. W7과 W8은 `BmsParser.cpp`와 같은 테스트를 고친다. W7에서 BPM을 검사하면 LIB-1의 입력 대부분이 사라지지만, 캐시 쪽 처리도 따로 필요하다.
- **W20을 W18보다 먼저** 한다. 둘 다 곡 묶기 코드를 고친다.
- **W9와 W17**에서 새 안내 문구를 넣을 때는 번역표에도 함께 넣는다.
- 그 밖의 작업은 순서와 관계없이 진행할 수 있다.

### 먼저 정할 것
1. **AUD-5:** stb_vorbis를 고쳐 쓸 것인가, 다른 디코더로 바꿀 것인가? 권장안은 공개된 패치를 적용하는 것이다. 바뀌는 코드가 가장 적다.
2. **PAR-7:** 내용이 빈 채널 줄을 무시해도 되는가? 권장안은 무시하는 것이다. LR2와 beatoraja의 결과를 먼저 비교한다.
3. **SKN-8:** JSON 스킨이 어디까지 읽게 할 것인가? 권장안은 문서대로 스킨 세트 폴더까지만 허용하고, 절대 경로와 네트워크 경로는 막는 것이다.
