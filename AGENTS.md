# AGENTS.md — Soluthm 공통 작업 지침

이 문서는 이 저장소에서 일하는 모든 에이전트(Codex, Claude Code 등)의 **공통 지침의 단일 기준**이다. `CLAUDE.md`는 이 문서를 참조만 하며, 두 문서가 다르면 이 문서가 우선한다. 상세 기술 사양·측정 결과·단계별 보고서는 `docs/`에서 관리하고 여기에는 규칙과 지도만 둔다(입구: `docs/Soluthm-Project-Guide.md`).

## 1. 프로젝트 개요

- Windows 전용 C++20 BMS 플레이어. 제품명 **Soluthm**, CMake 프로젝트 `BmsPlayerCpp`, 메인 타깃 `BmsPlayer`(출력 `Soluthm.exe`). 버전의 단일 출처는 `src/AppVersion.h`.
- 툴체인: MSVC(`/W4 /permissive-`), Win32, Direct3D 11/DirectComposition, WASAPI, Media Foundation, Rust(`rust-toolchain.toml`에 고정, `x86_64-pc-windows-msvc`).
- 문서·커밋 요약·보고는 한국어로 쓴다.

## 2. 사용자 지정 규칙 (유지)

### 보고·커밋
- 변경한 부분을 요약해 설명한다.
- 작은 수정 또한 커밋을 한다.
- 기능 추가, 구조 변경, 여러 파일에 걸친 수정처럼 중간 규모 이상인 작업은 구현과 검증을 마친 뒤 관련 변경만 Git에 커밋한다.
- 커밋 전에 `git status`와 staged diff를 확인하고, 빌드 산출물·배포 ZIP·개인 곡 폴더(`Songs/`)·임시 테스트 출력은 커밋에 포함하지 않는다.
- 커밋 메시지는 변경 목적을 드러내도록 작성한다.

### AI Contribution Attribution

- AI 에이전트가 코드 작성 또는 수정에 기여한 경우, 커밋 메시지 하단에 `Co-authored-by: <AI Tool Name> <email address>` 형식의 트레일러를 추가한다.
- 커밋 메시지 본문과 트레일러 사이에는 빈 줄을 삽입한다.
- 여러 AI 에이전트가 기여한 경우 각각 별도의 트레일러를 작성한다.
- AI 도구의 공식 이메일 주소가 확인되지 않은 경우 임의로 생성하지 않는다.
- 실제로 기여하지 않은 AI 에이전트는 기재하지 않는다.
- 기존 공동 작성자 정보는 임의로 삭제하거나 변경하지 않는다.

### 빌드 산출물 배치
- 기본 빌드 폴더는 `Build-Release/`다. `BmsPlayer` 타깃을 Release로 빌드하면 `Build-Release/Release/Soluthm.exe`와(빌드 의존성으로) `SoluthmLauncher.exe`를 갱신한다.
- 라이브러리와 링크 디버그 심볼은 `BuildArtifacts/`, 테스트 실행 파일은 `Test/`, 스킨 에디터·유지보수 도구는 `Tools/`, 리소스와 라이선스는 `Assets/`에 둔다(경로는 `CMakeLists.txt`가 `<빌드폴더>/<구성>/` 아래로 지정). 별도 요청이나 불가피한 사유가 없으면 기능별 이름의 실행 파일을 추가로 만들지 않는다.
- 실행 중인 기본 실행 파일이 잠겨 교체할 수 없으면 기존 프로세스를 임의로 종료하거나 다른 이름의 배포 파일을 만들지 말고, 종료가 필요한 상황을 사용자에게 알린다. 검증용 임시 빌드 폴더와 테스트 실행 파일은 이 제한의 대상이 아니다.

### 테스트 및 검증 최소화 (2026-12-15 개정, 다른 모든 검증 지침보다 우선)

#### 1. 기본 원칙
- 테스트의 목적은 변경 사항의 정상 작동과 기존 기능의 안정성을 확인하는 것이며, 불필요한 테스트를 수행하지 않는다.
- 기본 검증 기준은 배포 대상 `BmsPlayer`의 Release 빌드 성공이다.
- Release 빌드 성공 후 배포 실행 파일을 갱신하고, 필요한 추가 테스트를 수행한다.
- 빌드 성공을 기능의 정상 작동에 대한 완전한 검증으로 간주하지 않는다.

#### 2. 일반적인 변경
- 변경된 코드를 직접 검증하는 기존 테스트를 1~2개 선정하여 각각 한 번 실행한다.
- 적절한 테스트가 존재하지 않으면 무리하게 새로운 테스트를 제작하지 않고 그 사실을 보고한다.
- 문서, 주석 등 프로그램의 동작에 영향을 주지 않는 변경은 빌드 및 테스트를 생략할 수 있다.

#### 3. 위험도가 높은 변경
- 기존 기능의 안정성이나 프로그램의 실행에 영향을 줄 가능성이 있는 변경은 사용자의 별도 요청 없이도 필요한 검증을 수행한다.
- 다음 변경 사항은 특히 주의하여 검증한다.
  - 프로그램 실행 구조 및 초기화 순서 변경
  - 렌더링 경로 및 GPU 최적화
  - 오디오 엔진 및 입력 처리 변경
  - 판정, 게이지, 점수 및 리플레이 로직 변경
  - 메모리 관리 및 리소스 수명 변경
  - 멀티스레딩 및 비동기 처리 변경
  - 데이터베이스, 사용자 기록 및 파일 입출력 구조 변경
  - 외부 스킨 및 채보 호환성 변경
- 위험도가 높은 변경에는 일반적인 테스트 개수 제한을 적용하지 않는다. 단, 변경의 영향 범위에 필요한 테스트만 수행한다.

#### 4. GUI 테스트 및 검사 도구
- 실제 창을 띄우는 GUI 테스트와 새로운 검사·검증 도구의 제작은 원칙적으로 사용자가 명시적으로 요청한 경우에만 수행한다.
- 단, 위험도가 높은 변경에 대해 기존 테스트만으로 충분한 검증이 불가능하다면 필요한 최소 범위에서 이를 허용한다.
- 새로운 검사 도구를 제작하기 전에 기존 테스트 및 검증 도구를 우선 활용한다.
- 임시 검사 도구 및 테스트 결과물은 불필요하게 프로젝트에 남기거나 커밋하지 않는다.

#### 5. 불필요한 검증 금지
- 사용자 요청 또는 명확한 기술적 필요성이 없는 한 다음 작업을 수행하지 않는다.
  - 전체 `ctest` 실행
  - 코드 변경 없이 동일한 테스트 반복 실행
  - 수정 사항을 되돌린 상태에서의 비교 테스트
  - 현재 변경 사항과 무관한 오류의 조사 및 수정
  - 검증만을 목적으로 하는 과도한 코드 작성
- 테스트를 추가로 수행해야 하는 경우 명확한 기술적 근거가 있어야 한다.

#### 6. 테스트 실패 및 오류 대응
- 현재 변경 사항과 직접 관련된 실패는 원인을 분석하고 수정한 뒤 필요한 테스트만 재실행한다.
- 변경 사항과 무관한 것으로 판단되는 실패는 임의로 수정하지 않고 보고한다.
- 원인이 불분명하거나 조사가 작업 범위를 크게 벗어나는 경우 추가 조사를 중단하고 사용자의 판단을 받는다.
- 테스트 실패가 해결되지 않았다면 해당 기능이 정상적으로 검증되었다고 보고하지 않는다.

#### 7. 검증 결과 보고
- 작업 완료 시 다음 사항을 간결하게 보고한다.
  - Release 빌드 성공 여부
  - 배포 실행 파일 갱신 여부
  - 수행한 테스트 및 결과
  - 생략한 테스트와 그 이유
  - 발견된 문제 및 검증하지 못한 사항
- 실제로 수행하지 않은 검증을 수행했다고 보고해서는 안 된다.

### 마무리·머지 보고
- 모든 개발 작업이 끝나면 위 최소 테스트 규칙에 따라 확인하고 현재 작업 브랜치에 커밋한다.
- 그다음 원본 저장소의 `main` 브랜치와 차이를 확인하고 머지 가능 여부를 보고한다. 충돌이 있으면 해결 방안을 제시한다.
- 별도 승인 없이 원본 브랜치에 머지하거나 기존 작업을 덮어쓰지 않는다.
- 최종 보고 마지막에 **[머지 필요함]** 또는 **[머지 완료]** 상태를 반드시 표시한다.

### 배포 대상
- 배포·업로드·푸시·릴리스의 대상 GitHub 저장소는 https://github.com/melon1q/Soluthm 하나뿐이다. 다른 저장소(예: 옛 `BMS-Emulator`)에는 올리지 않는다. 푸시 전 `git remote -v`로 대상 URL을 확인한다.

## 3. 빌드 환경

```powershell
git submodule update --init --recursive      # third_party/RmlUi, third_party/freetype (기본 빌드에 필요)
cmake -S . -B Build-Release -G "Visual Studio 18 2026" -A x64
cmake --build Build-Release --config Release --target BmsPlayer --parallel 4
ctest --test-dir Build-Release -C Release -R <테스트이름> --output-on-failure
```

- 서브모듈은 RmlUi와 freetype 둘뿐이다. 그 밖의 `third_party/`(lua, fsr1, nvapi, pl_mpeg, signalsmith-stretch, stb_vorbis.c)는 저장소에 포함돼 있다. 플레이 기록 DB는 Windows 내장 `winsqlite3`를 쓴다.
- 테스트는 각각 독립 실행 파일(`Bms*Tests`, `Soluthm*Tests`)이며 `CMakeLists.txt`와 `cmake/*.cmake`에 정의된다. `--target BmsPlayer`만으로는 테스트가 빌드되지 않으므로 필요한 테스트 타깃을 따로 빌드한다.
- `EXCLUDE_FROM_ALL` 타깃(`BmsPlayerTest`, `BmsPlayerProfile`, `BmsRenderTests`, `BmsSongCompatibilityTests`, `BmsPerformanceExperiment`, `BmsGameplayProfile`, `BmsOutputCadenceProfile` 등)은 진단·프로파일링용이며 명시적으로 빌드한다.
- 린터는 없다. 경고 수준은 `/W4 /permissive-`.
- CMake 옵션(소스 기본값):

| 옵션 | 기본 | 의미 |
|---|---|---|
| `BMS_ENABLE_RUST_SONG_SELECTION` | ON | Release에서 Rust 선곡 모델 정적 라이브러리 사용. Debug는 CRT 차이로 C++ 구현 사용 → 두 구현의 동작이 같아야 한다 |
| `BMS_USE_RUST_BACKEND` | OFF | `rust/bms_backend` 실험 helper(Release 전용). 기본 파서가 아니다 |
| `BMS_ENABLE_RMLUI` / `_SONG_LIST` / `_SETTINGS` | ON | RmlUi 런타임·곡 목록·설정(네이티브 fallback 유지) |
| `BMS_ENABLE_SONG_LIST_DIAGNOSTICS` | OFF | 곡 목록 단계별 시간 출력 |
| `BMS_HYBRID_RENDERER` | ON | GPU 배경 유지 + CPU 영역만 업로드 |
| `BMS_ENABLE_NVIDIA_REFLEX` | ON | 선택적 Reflex 연동 |
| `BMS_USE_TRACY` / `_MIMALLOC` / `_ONETBB` | OFF | 실험용 계측·할당기·스캔 스케줄러 |

- 루트의 여러 `build-*` 폴더는 옛 실험 캐시이며 옵션이 소스 기본값과 다를 수 있다. 신뢰하기 전에 `CMakeCache.txt`를 확인한다.
- 배포 패키지는 `tools/Package.ps1`, 설치기는 `src/installer/`(NSIS `Soluthm.nsi`, `SoluthmMaintenance`)와 `cmake/Installer.cmake`가 담당한다. 0.5.5-beta부터 배포본에는 런처가 들어가지 않고 설정은 게임 안의 설정 창에서 한다. `SoluthmLauncher` 타깃은 아직 빌드된다.

## 4. 소스 구조

흐름: 곡 폴더 → `SongIndexWorker`/`SongCatalog`/`SongLibrary`(인덱스·메타데이터 캐시) → `BmsParser`/`BmsonParser` → 공통 `Chart` → `SongSelection`(그룹·정렬·난이도 변형) → Win32 선곡 호스트 + RmlUi 행 → `PlaybackLoadState` 단계적 비동기 로딩 → `AudioEngine` + BGA 레이어 + 판정·게이지 → `CompositionPresenter`(D3D11) 또는 GDI fallback → 결과(기록·이력·리플레이) → 선곡 복귀.

| 경로 | 내용 |
|---|---|
| `src/Main.cpp` | Win32 메시지 루프와 선곡/준비/플레이/일시정지/결과 상태 기계를 가진 호스트. 다수의 `.inl`(`Playback*.inl`, `Player*.inl`, `Settings*.inl`, `Lr2*.inl`, `*Host.inl`, `GameplayInput.inl`, `GameplayRender.inl` 등)이 텍스트로 포함되며 별도 번역 단위가 아니다. 범위 밖 리팩터링을 피한다 |
| `src/*.h` | 대부분 헤더 전용 서브시스템(`Judgement.h`, `GrooveGauge.h`, `IndependentGauge*.h`, `LongNoteHold.h`, `BgaTimeline.h`, `FramePacer.h`, `Replay.h`, `PlayHistory.h`, `Course.h`, `DifficultyTable*.h`, `PlayTools.h`, `ScoreImport.h` 등). 테스트가 필요한 것만 컴파일하도록 한 설계다 |
| `src/*.cpp` | 컴파일 단위: `Main`, `AudioEngine`, `SystemResources`, `BmsParser`, `Launcher`, `SongCatalog`, `SongLibrary`, `SongSelection`, `SongSelectionRust`, `Rml*`, `RustBackend`, `Mpeg1Video`, `ExperimentalAllocator` |
| `src/skin/` | `.semaskin` 로더·바인딩·레이아웃·애니메이션·`SkinRenderer`; `beatoraja/`(JSON·Lua 스킨 변환, Lua 실행), `lr2/`(LR2 CSV 스킨 파서·미리보기·폰트·설정) |
| `src/editor/` | 스킨 에디터(`Soluthm Skin Editor.exe`) |
| `src/installer/` | 설치기·유지보수·업데이트 확인 |
| `rust/song_selection` | 선곡 모델의 고정 폭 C ABI(`include/BmsSongSelectionAbi.h`, UTF-8 포인터+길이, 불투명 핸들, 호출자 소유 출력 버퍼). 어댑터 `src/SongSelectionRust.cpp`. Win32가 입력·포커스·스크롤의 권위를 가진다 |
| `rust/bms_backend` | 선택적 실험 helper |
| `Assets/UI/` | RmlUi 문서(`song-list`, `settings`, `keyconfig`, `skinselect`). RmlUi는 표시 전용이며 선택 상태·입력을 소유하지 않는다 |
| `Assets/Skins/` | `Meridian/`(선곡·7KEY 플레이·결정·결과 기본 스킨), `DefaultSkin/`(내장 `.semaskin` + `beatoraja/` 보완 스킨), `Lr2Default/`(동봉 LR2 스킨) |
| `tests/`, `samples/` | 테스트 소스와 작은 합성 샘플 |
| `tools/` | 측정·분석·에셋 생성·패키징 스크립트(PowerShell/Python), `tools/ir/` IR 관련 |

작업 시 유의점:
- **플레이 로딩**은 세대 번호가 붙은 취소 가능 단계 파이프라인(`PlaybackLoadState/Job/Worker`)이다. 취소·세대 검사와 자원 소유권을 지킨다. 라이브러리용 메타데이터 차트는 플레이 전에 전체 재파싱될 수 있다.
- **용어 구분:** update FPS ≠ draw FPS ≠ Present 제출 간격 ≠ 실제 출력 FPS. DirectComposition 토글 ≠ `BMS_HYBRID_RENDERER`. "GPU 렌더링"을 켜도 BGA 확대·레이어, HUD, 백버퍼 업로드는 CPU에 남는다.
- 설정은 `%APPDATA%\BmsPlayer\keybindings.ini`, 개인 곡은 실행 파일 옆 `Songs/`에 둔다(커밋 금지).

## 5. 스킨 호환 및 독자 확장 정책

- **지원 형식:** Soluthm `.semaskin`(`docs/SoluthmSkinFormat-v1.md`), beatoraja JSON/`.luaskin`(`docs/BeatorajaSkinSupport.md`), LR2 CSV 스킨(`docs/Lr2SkinCompatibility.md`). 스킨은 일부 화면만 대체할 수 있으며 나머지는 엔진이 그린다.
- **호환 우선:** 외부 형식 스킨은 원 실행기에서의 의미를 기준으로 해석한다. 지원하지 않는 기능은 조용히 다르게 동작시키지 말고 건너뛰거나 진단으로 남기며, 지원 범위의 변화는 해당 `docs/` 문서에 기록한다.
- **기존 동작 불변:** 확장을 추가해도 확장을 쓰지 않는 기존 beatoraja·LR2 스킨의 동작은 바뀌지 않아야 한다.
- **독자 확장은 beatoraja 형식의 `soluthm` 블록으로만 한다**(`docs/SoluthmSkinExtension-v1-draft.md`). 새 `ref`·`op`·`act` **번호**를 만들지 않고 **이름**으로 참조하며, 이름은 블록 안에서만 해석한다. 구버전 구동기가 블록을 무시해 전용 요소를 그리지 않게 하기 위함이다. 원본 beatoraja에서 열리는지는 요구 사항이 아니다. LR2 문법 상위집합 방향(`docs/SoluthmSkin-V2-Roadmap.md`)은 이 방향으로 대체 중이다.
- **샌드박스:** 스킨 Lua는 제한된 표준 라이브러리만 쓰며 OS·파일 쓰기·네트워크·네이티브 모듈·게임 상태 변경 API를 열지 않는다. VM 메모리·명령 수 한도와 오류 시 콜백 중단 후 정적 레이어 유지 동작을 유지한다. 파일 읽기는 스킨 폴더 범위로 제한한다.
- **동봉 스킨:** 기본 `Meridian`은 `tools/GenerateMeridianSkin.py`로, 미지원 화면에 적용하는 기존 beatoraja 스킨 및 `Lr2Default`는 `tools/GenerateBeatorajaDefaultSkin.py`, `tools/GenerateLr2DefaultSkin.py`로 생성하며 다른 스킨의 파일을 복사하지 않는다. 세 스킨 모두 배포 대상에 포함한다. 생성 결과를 고칠 때는 생성기도 함께 고친다.

## 6. 성능 및 메모리 관리 정책

### 측정
- 비교는 같은 바이너리·채보·시드·설정·입력 리플레이로, 교대 순서로 반복해 수행하고 평균 FPS가 아닌 P99/P99.9/1% Low로 판단한다.
- 중첩된 부모·자식 scope를 합산하지 않고, CPU API 소요시간을 "GPU 시간"이라 부르지 않는다.
- 과거 측정에서 입력·판정·오디오 락 비용은 무시할 수준이었고, 텍스트 캐시 미스와 BGA 프레임 복사·업로드가 더 강한 병목 후보였다(`docs/frame_bottleneck_analysis.md`, `docs/HybridUploadOptimization-2026-11-02.md`). 날짜가 붙은 보고서는 그 시점의 커밋·실행 파일 기준이다.
- 측정 스크립트는 `tools/`, 출력은 `Validation/`·`PerformanceSamples/`(산출물이며 소스가 아님).

### 실시간 경로
- 플레이 중 렌더·입력·오디오 스레드에서 파일 I/O, 큰 할당·해제, 디코딩, 동기 대기를 새로 만들지 않는다. 무거운 작업은 로딩 단계나 worker로 보낸다(예: 영상 프레임 버퍼는 decoder worker에서 재사용).
- 프레임 상한(`FrameRateSettings.h`, 무제한 시 1500)과 프레임 페이싱 정책을 우회하지 않는다.

### 메모리·입력 크기 상한
- 외부 입력(채보, 스킨, 리플레이, 다운로드, 기록 DB)은 크기·개수 상한을 두고 읽는다. 현재 상한 예: 리플레이 이벤트 50만·파일 32 MiB(`Replay.h`), 난이도표 다운로드 64 MiB(`DifficultyTableFetch.h`), BGA 확대 캐시 256 MiB(`BgaRaster.h`), IR 차트 등록 256 KiB(`ChartRegistration.h`), LR2 폰트·스킨 설정 한도(`src/skin/lr2/`), 스킨 Lua VM 16 MiB, 플레이 이력 리플레이 보관 전체 2000개(`PlayHistory.h`).
- 새 캐시·풀·보관소를 추가하면 상한과 해제 시점(화면 전환, 곡 변경, 종료)을 함께 정한다. 무제한으로 자라는 캐시를 만들지 않는다.
- 자원은 RAII(`unique_ptr` + 해제 함수 등)로 소유하고, 비동기 로딩의 취소·세대 교체 시 해제를 보장한다.
- 메모리 누수 판단은 단일 최고치가 아닌 반복 전환 후 예열 기준과의 비교로 한다(`docs/MemoryTransitionReport-2026-10-31.md`, `tools/Run-MemoryTransitions.ps1`).

## 7. 문서 관리
- 상세 사양·측정·단계 보고서는 `docs/`에 둔다. 이 문서에는 규칙과 지도만 남긴다.
- 기능 현황 보고서(`docs/Feature-Gap-Status-*.md`)와 단계 기록(`docs/Phase*-*.md`)은 조사 출발점이며 현재 구현의 확정 근거가 아니다.

### 현재 구현 확인 및 문서 동기화 (필수)
- **실제 구현을 문서보다 우선한다.** 현재 작업 트리의 소스, 호출 경로, 빌드 옵션, 설정 및 패키징 구성을 확인한다. 문서와 코드가 다르면 불일치를 보고하고, 사용자가 요구한 사양과도 충돌하면 임의로 동작을 바꾸지 않는다. 이 원칙은 구현 상태 판단에 적용하며 사용자 지정 작업 규칙을 무효화하지 않는다.
- 기능 추가·수정 전에 기존 구현, 유사 기능, 공통 모듈 및 테스트를 검색한다. 선언이나 UI 항목만으로 지원 여부를 판단하지 말고 실제 실행 경로와 활성화 조건을 확인한다. 이미 구현된 기능을 중복 구현하지 않는다.
- 기능 추가·변경·삭제 시 영향받는 현행 지원표, 호환성 표, 사용자 안내 및 구조 설명을 같은 작업에서 갱신한다. 특히 지원 상태, 제한 사항, 기본값, 단축키, 설정 경로를 실제 코드와 일치시킨다. 관련 문서가 없으면 필요한 범위에서 추가한다.
- 날짜가 붙은 구현 보고서, 실험 결과, 설계 초안은 당시의 기록으로 취급한다. 과거 측정값이나 미구현 목록을 현재 사실로 단정하지 않는다. 역사적 기록을 소급 수정하지 말고 필요하면 최신 문서로 연결하는 안내를 추가한다.
- 지원 상태는 구현 완료 / 부분 구현 / 미구현 / 확인 불가로 구분하고, 구현 확인과 검증 수준(정적 소스 확인, 빌드, 테스트, 실기 확인)을 별도로 기록한다. 빌드 성공만으로 완전한 호환성이나 정상 동작을 보장하지 않는다.
- 현행 지원표를 갱신할 때 확인 날짜, 기준 커밋 및 주요 근거 파일을 기록한다. 미커밋 변경을 확인했다면 기준 HEAD와 작업 트리 변경을 구분한다. 확인하지 않은 항목까지 최신으로 검증했다고 표시하지 않는다.
- 문서 전체를 매 작업마다 재조사할 필요는 없다. 변경 영향 범위의 문서를 우선 확인하고, 범위 밖 불일치는 별도로 보고한다. 검증은 제2절의 최소 테스트 규칙을 따른다.
- 작업 완료 보고에는 갱신한 문서와 남은 불일치, 검증하지 못한 사항을 포함한다.
- 작업 트리는 진행 중인 변경과 추적되지 않는 산출물(`Validation/`, `PerformanceSamples/`, `GitHub-Upload/`, `.vs/`, `dist-trial/`, `build-*`)로 자주 더럽다. 체크아웃된 파일이 HEAD나 배포 실행 파일과 같다고 가정하지 않는다.
