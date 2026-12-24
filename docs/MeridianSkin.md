# Meridian 스킨 (BMZ·Soluthm 확장)

작성일: 2026-12-24. 생성기: `tools/GenerateMeridianSkin.py`, 결과: `Assets/Skins/Meridian/`.

아케이드 리듬 게임의 선곡 화면 구성(왼쪽 곡 정보, 오른쪽 곡 목록, 아래쪽 옵션 바)을 따른 독자 디자인 스킨이다. beatoraja JSON 형식이며 Lua는 쓰지 않는다. **지금은 선곡 화면(type 5)만 있다.** 나머지 화면은 각 슬롯에 지정된 스킨을 그대로 쓴다.

그림은 모두 생성기가 그리고, 구워 넣은 영문 라벨은 `Assets/Fonts`의 Oxanium·Michroma(OFL)를 쓴다. 곡명·메모처럼 한글·일본어가 나올 수 있는 글자는 시스템 글꼴로 그린다.

## 적용

스킨 선택 화면의 **선곡** 슬롯에서 `[BMZ] Soluthm Meridian Select`를 고른다. 첫 실행 설정은 이 스킨을 자동으로 배정하지 않는다. `BmsPlayer`를 빌드하면 실행 파일 옆 `Assets/Skins/Meridian/`에 복사되지만 `tools/Package.ps1`의 배포 목록에는 넣지 않았다.

## 사용한 확장

| 구분 | 요소 | 번호·이름 |
|---|---|---|
| BMZ | 1P·2P 배치 표시 | `ref` 344·345 (클릭은 beatoraja `act` 42·43) |
| BMZ | 키 모드 필터 | `ref` 19250 (클릭은 `act` 11) |
| BMZ | 오늘 통계, 최근 곡, 초기화 | 숫자 1930·1931·1939·1940·1942, 글자 1943·1950~1952, `act` -10100 |
| BMZ | FLOATING 목표 | 옵션 1901, 숫자 1902 |
| BMZ | 채보 키 모드 표, FORCE LN 표시 | 옵션 1905~1912·20500, 19168 |
| BMZ | EX NOTE, EX LONG NOTE | 350, 353 |
| BMZ | 단색 판, 옵션 창 바깥 클릭 영역 | `panel` |
| Soluthm | 곡 메모 | `select.memo`, `select.memoCount`, `select.hasMemo` |
| Soluthm | 정확도 제한 | `imageset`의 `ref: "select.accuracyLimit"`, `act: "accuracyLimit"` |

본 화면의 `soluthm` 요소에는 `after`를 붙인다. 없으면 맨 위에 그려져 옵션 창을 뚫고 나오고 클릭도 가로챈다.

## 화면 구성

- **곡**: 제목·장르·아티스트·난이도표 레벨, 즐겨찾기, 스테이지 이미지, 난이도 칸, 키 모드·판정 랭크·LN·BPM 변화·STOP 표시, BPM·길이·노트 수·롱노트·TOTAL·최고 밀도, 노트 분포와 BPM 그래프, 랭크·램프·EX 점수·타깃·판정 수, IR 순위(로그인 시), 리플레이 4칸.
- **폴더**: 채보 수, 난이도별 수, 클리어 램프 분포. **코스**: 스테이지 이름(6곡까지)과 제약. 난이도표가 같은 칸의 제약을 둘 적었으면 하나만 표시한다(판정 제한은 게임과 같이 NO GREAT 우선).
- **목록**: 13칸. 곡·폴더·난이도표·코스·메뉴의 바 그림이 다르고, 폴더 바에는 램프 분포가 나온다. 바 클릭, 목록 슬라이더, 검색을 지원한다.
- **옵션 창**: START 플레이 옵션, SELECT 어시스트 옵션, START+SELECT 상세 옵션. 왼쪽 클릭은 다음 값, 오른쪽 클릭은 이전 값이다. 창 바깥이나 CLOSE를 누르면 닫힌다.

### 곡 목록 램프

채보 바는 위쪽이 검고 아래로 갈수록 옅은 회색이 드러난다. 목록 램프는 바의 왼쪽 가장자리를 위아래까지 채운다. FULL COMBO·PERFECT·MAX 상태에서는 1초 주기로 밝아졌다 어두워진다. 이 세 상태에도 곡 상세 패널에는 고정된 램프 라벨이 표시된다.

## 제한

- 난이도 칸은 선택한 채보의 난이도만 켜진다. 같은 곡의 다른 난이도 레벨을 스킨에 주는 값이 없다.
- 상세 옵션의 GREEN NUMBER는 표시만 하며, 값은 START+SELECT를 누른 채 4·6 건반으로 바꾼다.
- 라이벌 점수와 IR 순위표는 넣지 않았다.

## 확인 상태 (2026-12-24)

기준 커밋 `e264357`에 더한 변경이며 엔진 코드는 바꾸지 않았다.

- `SoluthmBeatorajaSkinTests --real Assets/Skins/Meridian/select.json select`: 요소 896개, 건너뛴 항목 없음.
- `SoluthmBeatorajaSkinTests` 전체 1회 통과, `BmsPlayer` Release 빌드 성공.
- `SoluthmSkinRenderTests --beatoraja-select`로 화면 밖 렌더를 확인했다. BMZ·Soluthm 값과 옵션 창 3개, 폴더·코스 상태는 견본 값을 임시로 넣어 확인했고 그 변경은 저장소에 남기지 않았다.
- 실제 게임 창에서의 클릭, 스크롤, 실제 기록 값 표시는 확인하지 않았다.

### 곡 목록 램프 변경 확인 (2026-12-24)

기준 커밋 `6ffb880` 위에서 생성기와 `select.json`을 수정했다. Release 빌드와 배치된 스킨의 로딩 검증을 통과했다(요소 896개, 건너뛴 항목 없음). 실제 선곡 창의 깜빡임은 확인하지 않았다.

### 채보 바 외형 변경 확인 (2026-12-24)

기준 커밋 `26302c6` 위에서 생성기와 스킨 자산을 수정했다. Release 빌드와 배치된 스킨의 로딩이 성공했다. `SoluthmSkinRenderTests --beatoraja-select`의 화면 밖 렌더에서 램프의 높이와 채보 바의 아래쪽 그라데이션을 확인했다.
