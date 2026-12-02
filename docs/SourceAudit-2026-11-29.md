# 소스 허점 분석 보고서 (2026-11-29)

- 대상: `codex/skin-select-screen` 브랜치 `ba28c49f`
- 검토: Claude와 Codex가 각각 따로 검토한 결과를 합치고, 각 지적을 실제 코드에서 다시 확인함
- 방식: 코드를 읽고 판단함(정적 검토). 실행해서 재현한 항목은 없음
- 코드 수정: 없음

## 요약

| # | 우선순위 | 분류 | 발견 사항 | 출처 |
|---|---|---|---|---|
| 1 | 높음 | 강제 종료 | 연습 미리보기 스레드에서 예외가 나면 `std::terminate`가 호출됨 | Codex |
| 2 | 높음 | 로직 | LR2 스킨 설정 저장이 실패해도 성공으로 보고됨 | Codex |
| 3 | 높음 | 동작 차이 | Release(Rust) 빌드에서 잘못된 UTF-16 문자열 하나 때문에 곡 목록 전체가 비워짐 | Claude |
| 4 | 높음 | 스레드 | 로딩 워커가 UI 스레드 소유의 `gAudio`를 멈추고 다시 씀 | Claude |
| 5 | 높음 | 메모리 | 키음 변환·슬라이스·합성·배속 사본이 채보 디코딩 한도 밖에서 할당됨 | Claude, Codex |
| 6 | 중간 | 메모리 안전성 | `loadEffect()`에 재생 중 교체를 막는 장치가 없음(날 포인터 voice) | Claude |
| 7 | 중간 | 메모리 누수 | OGG 디코딩 버퍼가 할당 예외 경로에서 누수됨 | Codex |
| 8 | 중간 | 응답 정지 | 난이도표 갱신 중 창을 닫으면 WinHTTP 타임아웃 동안 종료가 멈춤 | Codex |
| 9 | 중간 | 오디오 | WASAPI 배타 모드에서 대기 시간 초과를 장치 끊김으로 잘못 판단할 수 있음 | Claude |
| 10 | 중간 | 종료 순서 | 일부 워커가 `MFShutdown`/`CoUninitialize` 뒤 정적 소멸자에서 정리됨 | Claude |
| 11 | 중간 | 메모리 | 미리듣기 워밍업 큐가 차트의 노트 데이터를 통째로 보관함 | Claude |
| 12 | 중간 | 스레드 | 스킨 미리보기 렌더 요청이 사라질 수 있음 | Claude |
| 13 | 낮음~중간 | 리소스 | MF 버퍼 `Lock()`, GDI+ `LockBits()` 뒤 예외가 나면 잠금이 해제되지 않음 | Codex |
| 14 | 낮음 | 리소스 누수 | `startOutput()`의 조기 반환에서 `deviceFormat`이 해제되지 않음 | Claude |
| 15 | 낮음 | 성능 | `AudioEngine::decodedBytes()`가 O(n²) | Claude |
| 16 | 낮음 | 기능 | DP 준비 화면 미리보기가 2P 레인을 무시함 | Codex |
| 17 | 낮음 | UI 정지·표시 | BGA 영상 `frame(wait=true)`의 UI 대기, 폰트 재생성 순서 | Claude |

---

## 상세

### 1. 연습 미리보기 스레드 예외 → 프로그램 강제 종료 (높음)
- 위치: [PracticePreview.h:30](../src/PracticePreview.h), 같은 파일의 `rateWorker_` 람다(56행 부근)
- 내용: 두 스레드 람다 모두 `try/catch`가 없습니다. 노트를 `bgm`에 복사하거나, `AudioEngine::prepare()`/`preparePlaybackRate()`를 실행하다 `bad_alloc` 같은 예외가 스레드 밖으로 나가면 `std::terminate`가 호출됩니다.
- 비교: 다른 워커(`PlaybackLoadWorker`, `SongPreview`, `AsyncVideoBga`, `BgaVideoLayers`)는 모두 `catch(...)`로 감싸져 있습니다.
- 제안: 람다 본문을 `try/catch(...)`로 감싸 `error_`를 기록하고, `ready_`/`rateDone_`는 반드시 설정합니다.

### 2. LR2 스킨 설정 저장 실패를 성공으로 보고 (높음)
- 위치: [Lr2SkinConfig.h:108-111](../src/skin/lr2/Lr2SkinConfig.h), 호출부 [Lr2SkinSettings.inl:396](../src/Lr2SkinSettings.inl)
- 내용: `rename(temporary, store, error)`가 실패한 뒤 `remove(temporary, error)`가 같은 `error`에 결과를 덮어씁니다. 삭제가 성공하면 `error`가 지워져 `return !error`가 `true`를 반환합니다.
- 영향: 메모리가 부족하지 않아도 생깁니다(예: 대상 파일이 잠겼거나 권한이 없을 때). 설정이 저장되지 않았는데도 사용자에게 실패가 표시되지 않습니다.
- 제안: `remove`에는 별도의 `error_code`를 쓰고, `rename`이 실패했으면 `false`를 반환합니다.

### 3. Release 빌드에서 곡 목록 전체가 비워짐 (높음)
- 위치: [SongSelectionRust.cpp:26-40, 148-156](../src/SongSelectionRust.cpp)
- 내용: `wideToUtf8`가 `WC_ERR_INVALID_CHARS`를 씁니다. 짝이 맞지 않는 UTF-16 서로게이트가 든 경로나 제목이 하나라도 있으면 `rebuild()`가 `clear()`하고 끝납니다. NTFS는 이런 파일 이름을 허용합니다.
- 영향: 차트 하나 때문에 Release 빌드의 선곡 목록 전체가 비워집니다. Debug 빌드(C++ 구현)에서는 정상으로 보여 "두 구현의 동작을 같게 유지한다"는 규칙과도 어긋납니다.
- 제안: 해당 차트만 건너뛰거나, U+FFFD로 대체해 변환합니다.

### 4. 로딩 워커와 `gAudio`의 스레드 경계 (높음)
- 위치: [Main.cpp:2599-2620](../src/Main.cpp), [PlaybackLoadWorker.inl:29](../src/PlaybackLoadWorker.inl), [AudioEngine.cpp:182-187, 463-484](../src/AudioEngine.cpp)
- 내용: 곡을 고를 때 UI 효과음 출력(`startEffectsOnly`)이 켜진 상태에서 로딩 워커가 시작됩니다. 워커의 `gAudio.prepare()`가 `releaseSong()`→`stop()`으로 이어져, WASAPI 객체(날 포인터 `audioClient_`, `renderClient_`, `audioClock_`)와 이벤트 핸들을 워커 스레드에서 해제하고 `samples_`를 다시 씁니다. 같은 시간에 UI 스레드도 `triggerEffect`, `isRunning` 등으로 같은 객체에 접근합니다. `AudioEngine`에는 소유 스레드 규칙도 락도 없습니다.
- 현재 상태: 로딩 중 UI 쪽 호출이 대부분 atomic 값과 락으로 보호된 큐만 만져서 겉으로 드러나지 않습니다. 로딩 중에 `positionSeconds()`나 `startUiEffects()`, `stop()`이 끼어드는 경로가 하나만 생겨도 해제된 메모리를 쓰게 됩니다(use-after-free).
- 제안: `beginPlaybackLoadWorker` 전에 UI 스레드에서 `gAudio.stop()`을 호출합니다. 또는 워커는 별도 `AudioEngine`에 디코딩하고, UI 스레드에서 결과를 넘겨받게 합니다.

### 5. 채보 디코딩 한도 우회 (높음)
- 위치: [AudioEngine.cpp:192-268, 274-305](../src/AudioEngine.cpp)
- 내용: `kChartDecodeLimitBytes`(x64 2GB)는 원본 디코딩 결과에만 적용됩니다. 그 뒤의 할당은 한도에 들어가지 않습니다.
  - `#WAVCMD` 피치(0~127로 clamp)는 길이를 최대 32배까지 늘립니다. 여러 ID가 같은 파일을 써도 ID마다 따로 복사됩니다.
  - 변환하는 동안 원본도 남아 있습니다.
  - bmson 슬라이스 복사와 샘플 그룹 합성도 한도 밖입니다.
  - 배속 사본에는 1GB 한도가 따로 있습니다.
- 영향: 이상한 차트 하나로 수~수십 GB 할당을 시도할 수 있습니다. `bad_alloc`은 잡히지만, 그 전에 시스템 전체가 스왑으로 느려질 수 있습니다.
- 제안: 변환·슬라이스·합성 결과를 같은 `decodedBytes` 예산에 더하고, 변환 전에 예상 크기를 검사합니다. 같은 원본과 같은 효과 조합이면 결과를 공유합니다.

### 6. `loadEffect()`에 재생 중 교체를 막는 장치가 없음 (중간)
- 위치: [AudioEngine.cpp:163-180, 650](../src/AudioEngine.cpp), [AudioEngine.h:37](../src/AudioEngine.h)
- 내용: `unloadEffect`는 `running_`일 때 아무것도 하지 않지만, `loadEffect`/`loadDiagnosticBeep`에는 그런 확인이 없습니다. 재생 중인 효과음 voice는 `effects_` 항목의 날 포인터를 들고 있어서, 출력 중에 교체하면 해제된 PCM을 읽습니다.
- 현재 상태: 호출부 [Main.cpp:1435](../src/Main.cpp)(`reloadSystemSounds`)가 재생·로딩 중에는 거부하고 `stop()`을 먼저 호출해 막고 있습니다. API 자체는 안전하지 않습니다.
- 제안: `loadEffect`에도 `if (running_) return false;`를 추가하거나, voice가 `shared_ptr`를 들게 합니다.

### 7. OGG 디코딩 버퍼 누수 (중간)
- 위치: [AudioEngine.cpp:48-79](../src/AudioEngine.cpp)
- 내용: `stb_vorbis_decode_memory`가 `malloc`한 `decoded`를 `free`하기 전에 `pcm.resize()`(65행)가 실행됩니다. 여기서 할당 예외가 나면 `free`를 건너뜁니다.
- 영향: 메모리가 이미 부족할 때만 생기지만, 그 상황에서 메모리를 더 잃게 됩니다.
- 제안: `std::unique_ptr<short, decltype(&free)>`로 감쌉니다.

### 8. 난이도표 갱신 중 창 종료가 멈춤 (중간)
- 위치: [PlayerWindow.inl:742](../src/PlayerWindow.inl), [DifficultyTableHost.inl:92](../src/DifficultyTableHost.inl), [DifficultyTableFetch.h:31-41](../src/DifficultyTableFetch.h)
- 내용: `WinHttpSetTimeouts(10s, 10s, 15s, 30s)`로 설정되어 있는데, 취소 플래그는 본문 수신 루프 안에서만 확인합니다. `WinHttpSendRequest`/`WinHttpReceiveResponse` 같은 동기 호출이 블록된 동안에는 UI 스레드의 `join()`이 기다립니다. URL이 여러 개면 대기 시간이 더 길어질 수 있습니다.
- 제안: 취소할 때 다른 스레드에서 요청 핸들을 `WinHttpCloseHandle`로 닫아 블록을 풀거나, 비동기 WinHTTP를 사용합니다.

### 9. WASAPI 배타 모드 타임아웃을 장치 끊김으로 오판 (중간)
- 위치: [AudioEngine.cpp:566-601, 702-725](../src/AudioEngine.cpp)
- 내용: `WaitForMultipleObjects`가 100ms 만에 `WAIT_TIMEOUT`으로 돌아와도 `renderAvailable()`을 호출합니다. 배타 모드에서는 이때 항상 버퍼 전체를 `GetBuffer`합니다. 장치가 아직 그 버퍼를 소비하지 않았다면 실패하고, 이것이 `deviceLost_`로 처리됩니다.
- 영향: 플레이가 "오디오 장치가 끊겼습니다"로 일시정지될 수 있습니다.
- 제안: 배타 모드에서는 타임아웃 때 렌더하지 않습니다. 또는 `AUDCLNT_E_BUFFER_TOO_LARGE`를 장치 끊김과 구분합니다.

### 10. 종료 순서 (중간)
- 위치: [PlayerWindow.inl:742-813](../src/PlayerWindow.inl), [PlayerStartup.inl:187](../src/PlayerStartup.inl)
- 내용: `WM_DESTROY`에서 `gPracticePreview`, `SelectedBgaMetadata`, 스킨 미리보기 렌더 워커를 멈추지 않습니다. 이들은 `MFShutdown()`/`CoUninitialize()` 뒤 정적 소멸자에서 join하거나 COM 객체를 Release합니다.
- 영향: 연습 창을 연 채 종료하면 MF가 종료된 뒤에도 디코딩이 돌 수 있습니다. `SelectedBgaMetadata`는 취소할 수 없는 BMS 파싱을 하므로 종료가 잠시 멈출 수 있습니다.
- 제안: `WM_DESTROY`에서 위 객체들을 명시적으로 reset/stop하고, 메타데이터 파싱에 취소 플래그를 추가합니다.

### 11. 미리듣기 워밍업 큐의 메모리 (중간)
- 위치: [PlayerWindow.inl:219-227](../src/PlayerWindow.inl), [SongPreview.h](../src/SongPreview.h) `prewarm`
- 내용: 그룹마다 `bms::Chart` 사본을 큐에 넣습니다. bitmaps, bga, bgaClips, tempos는 비우지만 `notes`, `samples`, `bgm`은 그대로 둡니다. 라이브러리가 크면 메모리를 많이 차지하고, 라이브러리 전체의 미리듣기를 차례로 디코딩해 디스크와 CPU 부하가 오래 이어집니다.
- 제안: 미리듣기에 필요한 필드만 담는 가벼운 구조를 큐에 넣고, 노트 데이터는 워커가 필요할 때 다시 파싱합니다(`catalogOnly` 경로가 이미 있음).

### 12. 스킨 미리보기 요청이 사라짐 (중간)
- 위치: [SkinSelectScreen.inl:33-55](../src/SkinSelectScreen.inl)
- 내용: 워커가 `pending`이 빈 것을 보고 루프를 빠져나온 순간부터 `running = false`로 바뀌기 전까지 짧은 틈이 있습니다. 이 틈에 들어온 `start()`는 `if (running) return;`에 걸려 처리되지 않습니다. 워커가 전역 `gSkinSelectWindow`를 락 없이 읽는 것도 같은 문제입니다.
- 제안: `running` 확인과 `pending` 설정을 같은 mutex 안에서 처리하거나, 조건 변수를 쓰는 상주 워커로 바꿉니다.

### 13. Lock/LockBits 뒤 예외 시 잠금 해제 누락 (낮음~중간)
- 위치: [AudioEngine.cpp:131-140](../src/AudioEngine.cpp)(`data.pcm.insert`), [SkinRasterImage.h:14-21](../src/SkinRasterImage.h)(`std::vector` 생성)
- 내용: 할당 예외가 나면 `Unlock()`/`UnlockBits()`를 건너뜁니다. 객체가 해제될 때 리소스가 정리되는지는 확인하지 못했습니다.
- 제안: 할당을 Lock 이전으로 옮기거나, RAII 가드로 감쌉니다.

### 14. `deviceFormat` 누수 (낮음)
- 위치: [AudioEngine.cpp:368, 417, 429](../src/AudioEngine.cpp)
- 내용: 배타 모드 대체 경로에서 장치를 다시 열다 실패하면 `return false`가 `CoTaskMemFree(deviceFormat)`보다 먼저 실행됩니다. `GetMixFormat`의 HRESULT도 확인하지 않습니다(null 처리는 되어 있음).

### 15. `decodedBytes()`가 O(n²) (낮음)
- 위치: [AudioEngine.h:71-80](../src/AudioEngine.h), 호출부 `SongPreview::store()`
- 내용: 이미 센 버퍼를 `std::vector` + `std::find`로 확인합니다. `store()`는 저장할 때마다 캐시 64개 전부에 대해 이 함수를 부릅니다.
- 제안: `unordered_set`을 쓰거나, 준비가 끝날 때 바이트 수를 미리 계산해 둡니다.

### 16. DP 준비 화면 미리보기가 2P 레인을 무시 (낮음)
- 위치: [PlayPreview.h:5-10](../src/PlayPreview.h), [PlayPreviewRender.inl:25-28](../src/PlayPreviewRender.inl)
- 내용: `group`이 `std::array<bool,8>`이고, `extract`와 그리기 코드가 모두 `lane < 8`만 처리합니다. 2P 쪽 첫 노트가 더 이르면 미리보기가 뒤의 1P 노트부터 표시됩니다.

### 17. 기타 (낮음)
- `BgaVideoLayers::frame(..., wait=true)`([BgaVideoLayers.h](../src/BgaVideoLayers.h))는 새 영상의 첫 open과 준비가 끝날 때까지 UI 스레드를 막을 수 있습니다.
- `createScaledFonts()`([Main.cpp:4183](../src/Main.cpp))는 이전 HFONT를 지운 뒤에 `WM_SETFONT`를 보냅니다. 그 사이에 버튼이 이미 지운 폰트로 그려질 수 있습니다(화면만 잠깐 잘못 그려지는 정도).

---

## 점검했고 문제가 없어 보이는 부분
- DDS/TGA 디코더의 경계·크기 검사([Lr2Preview.cpp:67-170](../src/skin/lr2/Lr2Preview.cpp))
- 영상 프레임 stride·길이 검사([VideoBga.h:56-90](../src/VideoBga.h))
- BMS 파서의 채널·ID 검증, BPM/STOP 정의 검사([BmsParser.cpp](../src/BmsParser.cpp))
- 리플레이·기록 파일 크기 제한과 임시 파일 교체 방식의 저장(`Replay.h`, `PlayRecordStore.h`)
- Rust FFI의 `catch_unwind` 경계와 핸들 해제(`rust/song_selection`, `rust/bms_backend`)
- `AsyncVideoBga` 프레임 풀의 `use_count` 재사용 판단
- `gLoadWorker`를 다시 할당하기 전 join, `PlaybackLoadJob`의 세대 번호 확인
- 폰트 재생성 시 이전 폰트 삭제와 텍스트 캐시 초기화

## 권장 수정 순서
1. 2번(저장 결과 오판): 고치기 가장 쉽고, 평소에도 생길 수 있습니다.
2. 1번(연습 미리보기 `try/catch`): 프로그램 강제 종료를 막습니다.
3. 3번(Rust 곡 목록이 비는 문제): 동작을 Debug 빌드와 맞춥니다.
4. 4번과 6번(AudioEngine 소유 스레드 정리): 구조를 고쳐야 하므로 묶어서 진행합니다.
5. 5번, 7번, 13번, 14번(메모리·리소스 예외 경로): 묶어서 진행합니다.
6. 나머지
