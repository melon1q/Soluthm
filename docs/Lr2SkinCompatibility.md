# LR2 스킨 호환 현황

기준: 2026-11-16, `codex/lr2-skin-phase2`. 파서 규칙은 [Lr2SkinPhase1.md](Lr2SkinPhase1.md)에 있다.
이 문서는 "지금 무엇이 그려지고 무엇이 빠지는가"를 기록하며, 단계가 끝날 때마다 갱신한다.

## 범위

- 불러올 수 있는 화면: 7KEY 플레이(type 0), 선곡(5), 결정(6), 결과(7). 다른 type은 파서가 거부한다.
- 스킨은 게임 설정의 "스킨" 페이지에서 화면별로 고른다(아래 "설정 화면"). 명령줄 인자
  `--lr2-play-skin`, `--lr2-select-skin`, `--lr2-decide-skin`, `--lr2-result-skin`은 그 실행에만 적용되고
  저장되지 않는다. `--lr2-preview`는 플레이 스킨 전용 단독 미리보기다.
- GPU(컴포지션) 경로가 필요하다. 준비에 실패하면 SevenMania 스킨으로 되돌아간다.
- `CUSTOMOPTION`·`CUSTOMFILE`·`CUSTOMOFFSET`은 스킨별 선택값 파일에서 읽는다(아래 "스킨별 선택값").
  선택값이 없으면 첫 선택지, 기본 파일명, 오프셋 0을 쓴다. 옵션과 파일은 설정 화면에서 고르고,
  오프셋은 아직 파일을 직접 고쳐야 한다.

## 화면별 지원

| 화면 | 그리는 것 | 상태 연결 |
|---|---|---|
| 공통 | `IMAGE`(PNG/JPG/BMP/TGA/DDS), `TRANSCOLOR`, `SRC/DST_IMAGE`(이동·크기·색·회전·가속·루프, 블렌드 0~2), 단색 110/111 | 타이머 0·1·40·41 |
| 플레이 | `NOTE`/`LN_*`/`MINE`, `JUDGELINE`, `LINE`, `NOWJUDGE_1P`, `NOWCOMBO_1P`, `GROOVEGAUGE`, `NUMBER`, `BGA` | 타이머 42·44·46·446, 50~57(폭발), 70~77(홀드), 100~107/120~127(키) |
| 선곡 | `BAR_BODY`, `BAR_LAMP`, `BAR_CENTER`, `BAR_AVAILABLE`, 배너(102), `TEXT` 10~16, `NUMBER`, `BUTTON`, `SLIDER` | 타이머 11(선택 변경), 21~26/31~36(패널) |
| 결정 | `IMAGE`, `TEXT` 10~16, 스테이지 이미지(100), `SCENETIME` | 옵션 52/53, 150~155, 190/191 |
| 결과 | `IMAGE`, `TEXT`, `NUMBER` | 옵션 90/91(클리어·실패), 300번대(랭크) |

선곡 화면에서 동작하는 조작: 버튼 1~6(패널 열기·닫기), 11(키 모드 필터), 12(정렬), 15(곡 시작),
슬라이더 1(목록 위치), 17~19(마스터·키음·BGM 볼륨). 바 제목·레벨은 스킨 폰트가 아니라 DirectWrite로 그린다.

## 기본 테마 기준 누락 (경고 집계)

`SevenManiaLr2PreviewTests.exe --report <파일.lr2skin>`의 출력이다. 호스트와 같은 대표 상태(곡 선택됨,
스테이지 이미지 있음, 클리어)를 가정하므로 실제 게임 중 상태에 따라 수치가 조금 달라진다.

| 화면 | 레이어 | 경고 | 가장 큰 누락 |
|---|---|---|---|
| `Play/play_7.lr2skin` | 97 | 52 | 타이머 3(실패)·2(페이드아웃)·140(리듬), 옵션 200~207·220~222(랭크), 숫자 108·151, `BARGRAPH`, `SLIDER`, `AUTO_*` 노트 |
| `Select/select.lr2skin` | 70 | 423 | 조건 166건(624/625가 57건), 숫자 99건, 버튼 71건, 타이머 17(12건)·101~117, 슬라이더 14건, 블렌드 10 |
| `Decide/decide.lr2skin` | 13 | 39 | 옵션 151~155가 로드 시점에 확정되지 않아 난이도별 레이어 25건이 빠짐 |
| `Result/result.lr2skin` | 59 | 104 | 타이머 151(49건)·152(20건), 숫자 120~134·170~180, `GAUGECHART` |

모든 화면에서 아직 다루지 않는 명령: `FONT`/`LR2FONT`, `STARTINPUT`, `FADEOUT`, `LOADSTART`/`LOADEND`,
`PLAYSTART`, `CLOSE`, `SKIP`, `SCRATCHSIDE`.
선곡 전용: `BAR_TITLE`, `BAR_LEVEL`, `BAR_FLASH`, `BAR_RANK`, `BAR_MY_LAMP`, `BAR_RIVAL*`, `ONMOUSE`,
`MOUSECURSOR`, `README`, `HELPFILE`, `RELOADBANNER`.

## 알려진 구조적 한계

- `IF`는 LR2처럼 중첩되지 않는다. 안쪽 `IF`가 바깥 `IF`를 대체하고 첫 `ENDIF`가 전체를 닫는다.
  짝이 맞지 않는 조건문은 경고만 남긴다. 다만 `INCLUDE`된 파일의 조건 상태는 바깥 파일과 분리되어
  있어, 상태를 공유하는 참조 구현과 다르다.
- `INCLUDE`/`IMAGE` 와일드카드는 파일명의 `*` 하나만 지원한다. `CUSTOMFILE` 기본값이 우선이고,
  없으면 이름순 첫 파일을 쓴다(LR2의 무작위 선택과 다름). `a|b` 제외 문법은 지원하지 않는다.
- `DST_*`의 오프셋 ID는 스킨이 `CUSTOMOFFSET`으로 선언한 것만 적용한다. 턴테이블 회전(1/2)처럼
  게임 상태로 움직이는 내장 오프셋은 경고만 남긴다. 노트(`DST_NOTE`)와 선곡 바 위치에는 적용하지 않는다.
- 조건(옵션) 대부분은 로드 시점에 한 번 평가한다. 프레임마다 바뀌는 것은 플레이의
  `PlayFrame::option` 목록과 선곡의 1/2, 21~26, 150~155, 192/193뿐이다.
- 선곡·결정·결과 화면은 로드 진단을 어디에도 남기지 않는다(플레이만 디버그 출력).

## 스킨별 선택값

`%APPDATA%\BmsPlayer\lr2-skins.txt`(설정 파일과 같은 폴더, UTF-8)에 스킨 파일마다 한 구역으로 저장한다.
구분자는 탭이다. 이름은 스킨 헤더에 적힌 그대로이며 `--report`가 목록을 출력한다.

```
[c:/games/lr2files/theme/x/play_7.lr2skin]
option	Scratch Side	Right
file	LANE COVER	black
offset	Judge Position	0,-20,0,0,0,0
```

- `option`: 선택지 이름. 고르면 그 옵션 묶음의 모든 ID가 참/거짓으로 확정되며 호스트 기본값보다 우선한다.
- `file`: 패턴의 `*` 자리에 들어갈 파일명. 그 파일이 없으면 스킨 기본값, 그것도 없으면 이름순 첫 파일.
- `offset`: x, y, w, h, 회전, 알파. 스킨이 허용하지 않은 성분은 0으로 처리한다. 값은 해당 오브젝트의
  모든 키프레임에 더해진다.
- 스킨에 없는 이름이나 선택지는 무시한다. 읽기·쓰기는 `src/skin/lr2/Lr2SkinConfig.h`가 맡는다.
  설정 화면이 `option`과 `file` 줄을 쓰고, `offset` 줄은 직접 적은 것을 그대로 보존한다.

## 설정 화면

게임 설정(RmlUi)의 "스킨" 페이지에 있다. 코드는 `src/Lr2SkinSettings.inl`, 폴더 검색은
`src/skin/lr2/Lr2SkinLibrary.h`다.

- **스킨 폴더**: `LR2files` 폴더나 스킨이 든 임의의 폴더. 그 아래(8단계 깊이까지)의 `.lr2skin` 헤더만 읽어
  화면 종류별로 나눈다.
- **화면별 스킨**: 선곡, 곡 시작, 7KEY 플레이, 결과. "사용 안 함"이면 그 화면은 SevenMania 스킨을 쓴다.
  저장된 파일이 사라졌으면 그 화면만 SevenMania 스킨으로 돌아간다.
- **스킨 옵션**: 지정한 스킨 하나를 골라 `CUSTOMOPTION` 선택지와 `CUSTOMFILE` 파일을 바꾼다.
- 선택은 설정 파일의 `[LR2Skin]` 구역(`Root`, `Select`, `Decide`, `Play7`, `Result`)에 저장된다.
  선곡 스킨은 설정을 닫을 때, 나머지는 다음 곡 시작부터 반영된다.
- 플레이·로딩·결과 화면 중에는 바꿀 수 없고, 명령줄로 스킨을 지정한 실행에서는 표시만 한다.
- 스킨을 지정하면 GPU 없이 한 번 불러 보고, 그릴 수 없으면 화면 이름과 사유(예: 찾지 못한 INCLUDE)를
  페이지 아래에 표시한다. 그 화면은 SevenMania 스킨으로 나온다.
- 네이티브(RmlUi 없는) 설정 화면에는 이 항목이 없다. 그 빌드에서는 저장된 값만 적용된다.

## 진단 도구

- `--report`: 위 표의 형식으로 종류별 경고 수와 ID 목록을 출력한다. 종료 코드는 씬 로드 성공 여부다.
- `--lr2-preview` 창의 F1: 같은 요약을 먼저 보여 주고 이어서 앞쪽 경고 30줄을 보여 준다.
- 집계 규칙은 `src/skin/lr2/Lr2Diagnostics.h`에 있다. 끝의 숫자나 `: ` 뒤의 이름을 떼어 종류별로 묶는다.
