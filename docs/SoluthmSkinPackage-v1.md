# Soluthm 스킨 패키지 `.soluthmskin` v1

**상태: 1차 구현.** beatoraja 스킨 폴더를 ZIP 하나로 묶어 배포하는 Soluthm 전용 형식이다. 본문은 beatoraja JSON/Lua 스킨이고,
Soluthm 독자 기능은 루트의 `soluthm` 블록에 이름으로 적는다([SoluthmSkinExtension-v1-draft.md](SoluthmSkinExtension-v1-draft.md)).
지금 독자 기능은 판정 제한뿐이며, 기능이 늘어도 이 패키지 형식은 그대로 두고 `soluthm` 블록의 `version`만 올린다.

## 1. 구성

| 위치 | 내용 |
| --- | --- |
| `soluthmskin.json` | 필수. 패키지 선언 |
| 그 밖의 파일 | beatoraja 스킨 폴더 그대로(JSON, `.luaskin`, Lua, 이미지, 글꼴, 영상 등). 하위 폴더 허용 |

```json
{ "format": 1, "entry": "skin.json" }
```

| 키 | 의미 |
| --- | --- |
| `format` | 필수. 패키지 형식 버전. 이 빌드는 `1`까지 읽고, 더 크면 열지 않는다 |
| `entry` | 필수. 스킨 본문 파일(`.json` 또는 `.luaskin`)의 패키지 안 상대 경로 |

본문에 쓰는 이미지·글꼴·`include` 경로는 beatoraja와 같이 본문 파일 기준 상대 경로다.
스킨 종류(`type`), 이름(`name`), 작성자, `property`·`filepath`·`offset` 사용자 설정은 본문 파일의 것을 쓴다.

## 2. 동작

- 확장자 `.soluthmskin`을 선곡·설정의 스킨 선택, 파일 선택 창, `Assets/Skins`·`Theme` 목록 검색이 beatoraja 스킨처럼 받는다. 목록에는 `[soluthm]` 접두사가 붙는다.
- 처음 열 때 `%APPDATA%\BmsPlayer\SkinCache\<패키지이름>-<해시>\`에 한 번 푼 뒤, 그 폴더를 평범한 beatoraja 스킨 폴더로 읽는다.
  해시는 경로·크기·수정 시각으로 만들어서, 패키지를 바꾸면 새로 풀린다. 같은 이름의 이전 풀이는 삭제한다(패키지당 하나만 남는다).
  환경 변수 `SOLUTHM_SKIN_CACHE`가 있으면 그 폴더를 대신 쓴다(테스트·휴대용).
- 사용자 설정(`.options.json`)은 캐시가 아니라 **패키지 파일 옆**(`<패키지>.soluthmskin.options.json`)에 저장한다. 캐시를 지워도 설정이 남는다.

## 3. 안전 규칙

기존 `.semaskin` ZIP 검사(경로 정규화·`..` 거부, 심볼릭·재파싱 항목 거부, 대소문자 중복, 암호화·ZIP64 거부, CRC·크기·압축비 한도, 엔트리 1024개,
64 MiB 압축 / 128 MiB 해제 한도)를 그대로 적용한다. 다른 점은 허용 확장자뿐이다.

허용: `.json .luaskin .lua .txt .csv .png .jpg .jpeg .bmp .gif .ttf .otf .fnt .wav .ogg .mp3 .mpg .mpeg .mp4 .avi .wmv`. 그 밖의 항목(실행 파일·DLL·스크립트 등)이 하나라도 있으면 패키지 전체를 거부한다.
스킨 Lua의 샌드박스 규칙은 그대로다([AGENTS.md](../AGENTS.md) §5).

## 4. 호환

- `soluthm` 블록이 없는 패키지도 열린다. 평범한 beatoraja 스킨을 패키지로 묶은 것과 같다.
- `.soluthmskin`을 모르는 구버전 구동기는 패키지를 목록에 올리지 않는다.
- 독자 기능 버전은 패키지 `format`과 별개다. 새 기능은 `soluthm.version`을 올려 구분한다.

## 5. 만드는 법

스킨 폴더를 ZIP으로 묶고 확장자를 바꾼다. 폴더가 아니라 **폴더 안의 내용**이 ZIP 루트에 와야 한다.

```powershell
Compress-Archive -Path .\MySkin\* -DestinationPath .\MySkin.zip
Rename-Item .\MySkin.zip MySkin.soluthmskin
```

## 6. 남은 일

- 게임 화면에서 패키지 스킨을 골라 실제로 그려 본 확인은 하지 않았다(테스트는 변환·검사·설정 저장까지).
- 패키지 만들기·검사용 도구는 없다.
- 캐시는 패키지 이름별로 한 벌만 두지만, 삭제한 패키지의 풀이는 자동으로 지워지지 않는다.
