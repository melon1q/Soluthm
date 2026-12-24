# 기본 스킨 (beatoraja 형식)

작성일: 2026-12-09. 생성기: `tools/GenerateBeatorajaDefaultSkin.py`, 결과: `Assets/Skins/DefaultSkin/beatoraja/`.

Soluthm이 동봉하는 기존 beatoraja 스킨이며, Meridian을 제공하지 않는 화면의 기본 스킨으로 사용한다. beatoraja JSON 형식으로 만들었고, 필수 기능만 담았다. 그림은 모두 스크립트가 직접 그리며 다른 스킨의 파일을 복사하지 않는다. 문자는 시스템 글꼴을 쓰므로 한글·일본어 곡명도 그대로 나온다.

## 화면별 파일

| 파일 | type | 화면 | 담은 것 |
| --- | --- | --- | --- |
| `play7.json` | 0 | 7KEY 플레이 | 레인·노트(일반·롱·지뢰·마디선), 건반·키빔·폭발·홀드 광원, 판정·콤보, 게이지(36노드), BGA, 곡 진행 슬라이더, EX 점수·최대 콤보·판정 수·BPM·배속·남은 시간, 시작·클리어·실패 페이드 |
| `play5.json` | 1 | 5KEY 플레이 | 위와 같음 |
| `play14.json` | 2 | 14KEY(DP) 플레이 | 1P·2P 레인, 좌우 스크래치 |
| `play10.json` | 3 | 10KEY 플레이 | 〃 |
| `play9.json` | 4 | 9KEY(PMS) 플레이 | 9버튼 |
| `select.json` | 5 | 선곡 | 11칸 곡 목록(곡·폴더·표·코스 프레임, 램프, 난이도 색 숫자), 스테이지 이미지, 제목·아티스트, BPM·노트 수·EX 점수·배속, 노트 분포, 검색창, 목록 슬라이더, 키 모드·난이도·정렬·게이지·랜덤 버튼(현재 값 표시), 플레이·오토·연습·키 설정·스킨·IR 버튼, 옵션 창 3종, 리플레이 4칸 |
| `decide.json` | 6 | 곡 시작 | 스테이지 이미지, 제목, 페이드 (글자는 제목 하나뿐) (`scene` 3000ms, `input` 500ms) |
| `result.json` | 7 | 결과 | 랭크, 클리어·실패, EX 점수·정확도·최대 콤보·미스·총 노트·최고 기록, 판정 수, 게이지 그래프, 판정 분포 |
| `courseresult.json` | 15 | 코스 결과 | 결과와 같은 값(코스 합계), 그래프는 없음 |
| `skinselect.json` | 9 | 스킨 선택 | 화면 종류 탭, 스킨 이름·변경, 옵션 6행(이름·값·좌우 변경), 옵션 목록 슬라이더 |

키 설정(type 8)은 만들지 않았다. beatoraja 스킨이 지정돼도 게임이 자체 키 설정 화면을 연다.

해상도는 1920×1080이다. 다른 화면 크기와 가로세로 비는 게임의 해상도 배율이 맞춘다([SoluthmSkinFormat-v1.md](SoluthmSkinFormat-v1.md)의 "해상도 독립 배치").

## 선곡 옵션 화면
START(키보드 Q), SELECT(W)를 누르고 있는 동안, 또는 둘을 함께 누르고 있는 동안 열리고 떼면 닫힌다. 왼쪽 위의 OPTION·ASSIST·REPLAY 버튼은 누를 때마다 열고 닫으며, 창의 CLOSE로도 닫는다. 호스트가 패널 번호 1~3을 열면(op 21~23, 타이머 21~23) 스킨이 1920x1080 전체를 덮는 화면을 그리고 120ms 동안 페이드인한다. 화면의 빈 곳을 누르면 닫히며 아래의 곡 목록은 눌리지 않는다. 아래쪽에는 선택한 곡의 제목을 보여 준다.

| 패널 | 열기 | 내용 |
|---|---|---|
| 1 PLAY OPTION | START | 1P·2P 배치, DP 옵션, 게이지, HS FIX, BGA, 레인 커버·리프트·히든 |
| 2 GAUGE ASSIST | SELECT | 게이지 자동 전환, 전환 하한, 자동 판정 조정, 정확도 제한 |
| 3 SUB OPTION | START + SELECT (숫자 5 키) | 패널 1·2의 모든 항목과 판정 타이밍(ms, 음수 표시) |

리플레이 4칸(최고 점수·최근·최소 미스·최대 콤보)은 창이 아니라 선곡 화면 왼쪽 아래에 항상 표시된다. 저장된 칸은 눌러 볼 수 있고, 없는 칸은 흐리게, 다음에 볼 칸은 강조해서 보여 준다.

값 버튼은 왼쪽 클릭이 다음 값, 오른쪽 클릭이 이전 값이다.

호스트가 주는 값과 칸 순서가 맞아야 하는 버튼(2026-12-24, 기준 커밋 6511f44, 근거 `src/Lr2SelectHost.inl`의 `captureBeatorajaSelectOptions`. 소스로 확인했고 게임 화면에서는 확인하지 않았다):

| 버튼 | ref | 칸 |
|---|---|---|
| 정렬 | 12 | 0 TITLE(폴더순도 이 칸), 1 ARTIST, 2 BPM, 3 LENGTH, 4 LEVEL, 5 LAMP, 6 SCORE, 7 MISS |
| BGA | 72 | 0 ON, 1 AUTOPLAY, 2 OFF. LR2 스킨의 순서(OFF, ON, AUTOPLAY ONLY)와 다르다 |
| AUTO JUDGE | 75 | 0 OFF, 1 ON. 제안(SUGGEST)과 실시간(REALTIME)은 모두 ON이다. 다시 켜면 이번 실행에서 마지막으로 쓴 방식으로 돌아가고, 없으면 실시간이다 |

정확도 제한 버튼과 플레이 화면의 `ACCURACY LIMIT` 표시(제한이 걸리는 플레이에서만)는 `soluthm` 블록에 있다([SoluthmSkinExtension-v1-draft.md](SoluthmSkinExtension-v1-draft.md)). 원본 beatoraja에는 나타나지 않는다.

## 적용 방식

- 첫 실행 및 기본 스킨 초기화는 [Meridian](MeridianSkin.md)을 우선 배정한다. 5KEY·14KEY·10KEY·9KEY 플레이, 스킨 선택, 코스 결과는 현재 이 문서의 스킨을 기본으로 사용한다. 동봉 beatoraja 파일이 있는 화면에서는 번들 LR2 스킨보다 우선한다.
- 이전 설치본에서 동봉 기본 스킨을 사용하던 Meridian 지원 화면만 한 번 자동 전환한다. 직접 선택한 다른 스킨은 유지하며, 언제든 화면별 스킨 선택에서 `[beatoraja] Soluthm Default …`로 돌아갈 수 있다.
- 빌드는 `Assets/Skins/DefaultSkin/` 폴더 전체를 실행 파일 옆으로 복사하므로 따로 설정할 것이 없다. `tools/Package.ps1`도 같은 폴더를 배포 대상으로 삼는다.

## 다시 만들기

```powershell
python -I tools/GenerateBeatorajaDefaultSkin.py
```

`beatoraja/` 폴더를 지우고 JSON과 `img/*.png`를 새로 쓴다. 손으로 JSON을 고치지 말고 스크립트를 고친다. 로드 확인은 아래처럼 한다.

```powershell
cmake --build Build-Release --config Release --target SoluthmBeatorajaSkinTests
Build-Release\Release\Test\SoluthmBeatorajaSkinTests.exe --real Assets\Skins\DefaultSkin\beatoraja\play7.json
Build-Release\Release\Test\SoluthmBeatorajaSkinTests.exe --real Assets\Skins\DefaultSkin\beatoraja\select.json select
```

`--real <파일> [result|select|decide]`가 변환 결과와 건너뛴 항목(`note:`)을 출력한다. 현재 10개 파일 모두 건너뛴 항목이 없다.

## 알려진 한계

- 실제 창에 그린 모양은 확인하지 못했다. 변환기 통과와 그림 파일 점검까지만 했고, 배치·색·애니메이션은 직접 실행해서 확인해야 한다.
- 게이지 노드(36개)의 칸별 의미(보더 위·아래, 켜짐·꺼짐)는 변환기의 `gaugeSlots` 표를 근거로 추정했다. 색이 반대로 보이면 스크립트의 `GAUGE_TILES` 배치를 바꾼다.
- 선곡의 곡 난이도 변형 목록, 라이벌, IR 순위 표, 롱노트 HCN 전용 이미지, 판정 타이밍 시각화(`timingvisualizer`)는 넣지 않았다. 필요하면 스크립트에 추가한다.
- 스킨 선택의 옵션 행은 항목이 없어도 빈 틀로 남는다(beatoraja 스킨에는 "항목이 있을 때만 표시"할 조건이 없다).
