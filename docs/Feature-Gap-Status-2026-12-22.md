# Soluthm 기능 격차 현황

**확인일 2026-12-22 · 기준 커밋 `26289e7` (v0.5.10-beta)**

[2026-12-13 현황](Feature-Gap-Status-2026-12-13.md)에서 🟡·❌였던 항목을 중심으로 다시 확인했다. 검증 수준은 **정적 확인**(소스·문서)뿐이며, 빌드·테스트·실기 확인은 하지 않았다.

| 표시 | 의미 |
|---|---|
| ✅ | 핵심 동작이 코드에 있음 |
| 🟡 | 일부만 있거나 제한이 큼 |
| ❌ | 미구현 |
| ❔ | 확인 불가(검색에서 찾지 못했으나 없다고 단정하지 않음) |

## 2026-12-13 이후 달라진 항목

| 항목 | 이전 | 현재 | 근거 · 남은 부분 |
|---|:---:|:---:|---|
| 플레이 이력 | ❌ | ✅ | `src/PlayHistory.h`, `src/HistoryHost.inl`. TODAY UPDATED·RECENT PLAYS 폴더, 채보별 플레이 기록 창, Ctrl+Shift+1~9로 최근 플레이의 리플레이 재생. 2026-12-23 추가: 상단 메뉴 `플레이 → 플레이 기록 분석`(`src/PlayAnalysisHost.inl`, [설명](PlayAnalysis.md)). Release 빌드와 관련 테스트 확인, 창은 실기 확인 안 함. 2026-12-27 추가: 첫 화면과 실력 프로필(`src/SkillProfile.h`, `src/SkillProfileHost.inl`) |
| 점수 변화 그래프 | ❌ | ❔ | |
| 타이밍 통계 | ❌ | 🟡 | 결과에 평균·편차·히스토그램·치우친 레인 표시(`src/TimingStats.h`). 키별 FAST/SLOW 전체 표는 플레이 기록 분석 창에 있다(2026-12-23) |
| 채보 패턴 레이더 | ❌ | 🟡 | 2026-12-25 추가: 플레이 기록 분석 창의 `패턴 분석` 탭(`src/PatternAnalysis.cpp`, `src/PatternAnalysisHost.inl`, [설명](PatternAnalysis.md)). Release 빌드와 관련 테스트 확인, 창 조작은 실기 확인 안 함. 7키 외의 기준값은 추정이고, 이 플레이의 패턴별 결과를 겹쳐 볼 수 있으나 여러 플레이를 모은 실력 레이더는 없다 |
| 리플레이 탐색 | 🟡 | ✅ | 5초·30초·마디 이동, Home(`src/PlayerLoop.inl`, `src/PlaybackFrame.inl`) |
| 리플레이 자동 저장 조건 | 🟡 | ✅ | 슬롯 1~4별 조건([PlayOptions](PlayOptions.md)) |
| 로컬 코스 생성·편집 | ❌ | ✅ | 10개, 코스당 32곡(`src/PlayEditorHost.inl`). beatoraja `course/*.json`·`.lr2crs` 가져오기는 없음 |
| FLOATING HI-SPEED | 🟡 | 🟡 | Shift로 녹색 숫자 1단위 조절 추가(`src/ControlHost.inl`). REVERSE는 커버 미반영 |
| 어시스트·EXTRA | 🟡 | ✅ | EXPAND JUDGE, JUDGE AREA, EX NOTE, EX LONG NOTE(`src/ExtraModes.h`, `src/GameplayRender.inl`) |
| 로컬 프로필 타깃·라이벌 폴더 | ❌ | ✅ | F7 `profile:<id>`, RIVAL AHEAD 폴더(`src/HistoryHost.inl`) |
| IR 라이벌 대전 | ❌ | 🟡 | G-BATTLE은 라이벌의 최종 EX SCORE와 겨룬다. 실제 노트 움직임은 재생하지 않음 |
| 고스트 배틀 | 🟡 | 🟡 | 내 최고 리플레이와 G-BATTLE(5K·7K, 배틀 스킨 필요) |
| 키 모드 4·6·8·24K | ❌ | ✅ | 실제 채보 플레이 확인 안 함. 48K는 ❌([4·6·8K](KeyModes4K6K8K.md), [24K](Keyboard24Mode.md)) |
| 압축 파일 | ❌ | 🟡 | 창에 끌어 놓으면 풀어서 가져옴(`src/DropImport.h`). 압축 상태로 직접 실행은 ❌ |
| 곡 문서 열람 | ❌ | ✅ | 상단 메뉴 `곡 README 열기`(`src/TopMenuBarHost.inl`) |
| 라이브러리 무결성 검사·중복 채보 관리 | ❌ | ✅ | 2026-12-22 추가. 상단 메뉴 `도구`(`src/LibraryTools.h`, `src/LibraryToolsHost.inl`). Release 빌드와 `BmsLibraryTests` 확인, 창은 실기 확인 안 함. 중복은 파일 내용이 같은 채보만 |
| 채보별 플레이 옵션 저장·불러오기·초기화 | ❌ | ✅ | 2026-12-22 추가. 상단 메뉴 `채보`(`src/ChartPlayOptions.h`, `src/ChartPlayOptionsHost.inl`). 게이지·배치·속도·커버·LN·F7 어시스트·트레이너를 채보당 1개 저장([PlayOptions](PlayOptions.md)). Release 빌드와 `BmsFavoritesTests` 확인, 메뉴는 실기 확인 안 함 |
| 게임 내 사용 가이드·프로그램 정보 | — | ✅ | 2026-12-22 추가. 상단 메뉴 `도움말`(`src/HelpHost.inl`). 가이드는 기본 키 배치 기준. Release 빌드만 확인, 창은 실기 확인 안 함 |
| ASIO·출력 장치 선택 | ✅ | ✅ | 장치 선택과 복구 추가 |
| Discord 연동 | ❌ | ✅ | 기본 꺼짐. OBS 연동은 ❌ |

## 남은 격차

| 항목 | 상태 | 비고 |
|---|:---:|---|
| beatoraja·LR2oraja·DX 판정 규칙 선택 | ❌ | 판정 프로파일(Basic~Hard) 선택은 규칙 선택이 아님(`src/Judgement.h`) |
| 2인 대전 | ❌ | [LR2 스킨 호환](Lr2SkinCompatibility.md) |
| MIDI 입력 | ❌ | [24K](Keyboard24Mode.md) |
| 마우스 스크래치 | ❔ | |
| 코스 IR 순위, 코스 리플레이, IR 리플레이 | ❌ | [코스](Courses-2026-12-02.md) |
| beatoraja 스킨의 라이벌 텍스트, 배틀 플레이 스킨 | ❌ | [스킨 지원](BeatorajaSkinSupport.md) |
| 난이도표 미보유 채보 다운로드 | ❌ | 레벨별 `보유/전체` 수만 표시(`src/DifficultyTableHost.inl`) |
| RANDOM MIX | ❔ | |
| 조건식 `table:` | ❌ | `src/PlayTools.h` |
| 최근 갱신순·라이벌 차이 정렬 | ❌ | 정렬 9종(`src/KeyModeFilter.h`) |
| 여러 즐겨찾기 목록, `.lr2folder` 가져오기 | ❌ | `src/Favorites.h` |
| 레인 커버 0.1% 단위 | ❌ | 플레이 중 1% 단위 |
| 명령행 `--practice`, `--replay`, `--viewer` | ❌ | `--autoplay`만 있음(`src/PlayerStartup.inl`) |
| BSS 역방향 판정, 음량 정규화 | 🟡 | 구현됨. 이번에 동작을 다시 확인하지 않음 |
| 선곡 단축키 재지정, 키 모드별 배속 프로필 | ❔ | |

이 표에 없는 2026-12-13 항목은 이번에 다시 확인하지 않았다.
