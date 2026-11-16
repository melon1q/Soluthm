# LR2 7KEY 스킨 파서: Phase 1

`sevenmania::skin::lr2::parse()`는 `.lr2skin` 헤더와 활성 INCLUDE 파일을 읽고
`Result`와 `Document`를 반환한다. 이 문서는 파서 규칙만 다룬다. 게임 화면 연결과
화면별 지원 범위는 [Lr2SkinCompatibility.md](Lr2SkinCompatibility.md)에 있다.
파일을 열거나 파싱하지 못하면 문서 대신 경로·줄 번호가 포함된 진단을 반환한다.

- 본문·INCLUDE는 Windows 코드 페이지 932로 엄격하게 디코딩한다. 명령 이름은
  대소문자를 구분하지 않으며, 각 명령의 필드에는 원래의 명령 이름과 마지막
  빈 필드를 포함한다. 문자열 필드는 UTF-8이다.
- 헤더는 `INFORMATION`(7KEY type 0), `RESOLUTION`, `CUSTOMOPTION`,
  `CUSTOMFILE`, `CUSTOMOFFSET`을 구조화한다. 해상도가 생략되면 SD다.
- `Document.commands`에는 원래 선언 순서, 파일, 줄, 필드와 분기 활성 상태가
  담긴다. 활성 INCLUDE는 그 위치에 확장하고 비활성 INCLUDE는 열지 않는다.
  `IF` 등 제어 명령도 보존한다. 읽지 않은 분기의 외부 파일은 수집하지 않는다.
- 옵션 그룹은 기본으로 첫 선택지를 사용한다. `Options.initialOptions`의
  명시된 값이 우선하고, 그룹 안에 참으로 지정된 선택지가 있으면 첫 선택지를
  추가하지 않는다. 선택되지 않은 ID의 거짓을 임의로 가정하지 않는다.
  `Options.condition`은 게임 상태 조건을 읽기 전용으로 제공할 수 있다.
  알 수 없는 조건은 거짓으로 처리하고 경고한다.
- `IF`, `ELSEIF`, `ELSE`, `ENDIF`, `SETOPTION`, `INCLUDE`를 처리한다.
  중첩 IF는 참조 구현의 동작을 보장할 수 없어 오류로 거부한다. 숫자 형식
  오류, 잘못된 분기, 누락 INCLUDE 역시 안전하게 오류를 반환한다.
- 경로는 입력의 `LR2files` 상위 폴더 또는 명시적으로 지정한 `Options.root`
  안에서만 해석한다. Windows 절대·드라이브 경로를 차단하고 정규화된 실제
  경로를 확인해 이탈을 막는다. 순환 및 깊이·파일 크기·총 크기·명령 수,
  행 길이·필드 수 제한이 있다. INCLUDE 파일만 읽으며 CUSTOMFILE 패턴은
  문자열로만 보존한다.
- 이미지, 노트, 판정, BGA, 숫자, 사용자 정의 파일 치환 및 렌더링 명령은
  실행하지 않는다. 활성 미지원 명령은 원본 필드를 보존하고 종류별로 경고한다.
  나중 단계에서 사용할 수 있도록 경고를 오류로 바꾸지 않는다.

참조한 행 분리·조건과 헤더 규칙은 각각 beatoraja의
[`LR2SkinLoader`](https://github.com/exch-bms2/beatoraja/blob/master/src/bms/player/beatoraja/skin/lr2/LR2SkinLoader.java),
[`LR2SkinHeaderLoader`](https://github.com/exch-bms2/beatoraja/blob/master/src/bms/player/beatoraja/skin/lr2/LR2SkinHeaderLoader.java),
[`LR2SkinCSVLoader`](https://github.com/exch-bms2/beatoraja/blob/master/src/bms/player/beatoraja/skin/lr2/LR2SkinCSVLoader.java)를
기준으로 한다. 안전을 위해 INCLUDE 순환·경로 이탈·중첩 IF·잘못된 문법은
명확한 오류로 처리한다. 모든 LR2 스킨과의 완전 호환을 의미하지 않는다.
