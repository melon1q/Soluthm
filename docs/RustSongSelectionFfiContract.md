# Rust 곡 선택 FFI 계약 v1

## 범위

이 계약은 C++ `Chart` 목록에서 필요한 요약 값만 복사해 Rust 소유의 불변 스냅샷으로 전달하는 경계를 정의한다. 현재 API는 차트 그룹화, 정렬, 선택 상태, BMS 해석, UI를 구현하지 않는다. Rust는 C++의 `Chart`, `std::wstring`, `std::filesystem::path` 또는 그 내부 주소를 보관하지 않는다.

헤더는 `rust/song_selection/include/BmsSongSelectionAbi.h`이고, Rust 구현은 같은 crate의 `src/lib.rs`에 있다. ABI는 Windows x64 MSVC와 `x86_64-pc-windows-msvc` Rust 타깃을 대상으로 한다. 구조체는 C 레이아웃이며 길이와 식별자에 고정 폭 정수만 쓴다.

## 카탈로그 스냅샷 입력

`BmsSongChartSummaryInput`은 차트 하나의 값 스냅샷이다.

| 필드 | C ABI 형식 | 의미 |
| --- | --- | --- |
| `chart_id` | `uint64_t` | 스냅샷 안에서 0이 아니고 유일한 호출자 식별자 |
| `path` | `BmsSongSelectionUtf8Slice` | 차트 파일 경로 |
| `title` | `BmsSongSelectionUtf8Slice` | 차트 제목 |
| `subtitle` | `BmsSongSelectionUtf8Slice` | 난이도/부제 |
| `artist` | `BmsSongSelectionUtf8Slice` | 작곡자 |
| `play_level` | `BmsSongSelectionUtf8Slice` | 원본 `#PLAYLEVEL` 텍스트 |
| `directory` | `BmsSongSelectionUtf8Slice` | 그룹 정체성 계산에 사용할 정규화된 차트 폴더 |
| `mode` | `uint32_t` | `Unknown=0`, `FiveKey=1`, `SevenKey=2`, `TenKey=3`, `FourteenKey=4`, `PopnNine=5`, `Other=6` |
| `playable` | `uint32_t` | `0` 또는 `1`; C/C++ `bool`을 ABI에 사용하지 않음 |

그룹 ID는 현재 전달하지 않는다. 3단계에서 그룹을 Rust가 계산하게 될 때 그룹 ID는 해당 모델 스냅샷의 별도 결과 계약으로 정한다. 현재 `chart_id`는 차트 결과를 원본 C++ 차트와 대응시키는 키이며, Rust가 정렬 또는 그룹 순서를 만들어내지 않는다.

`BmsSongSelectionUtf8Slice`의 포인터는 UTF-8 바이트를 가리키며 `length_bytes`가 정확한 바이트 길이다. NUL 종료는 요구하지 않는다. 길이가 0이면 포인터는 무시되며 null이어도 된다. 길이가 양수이면 포인터가 해당 호출 동안 읽기 가능하고 수정되지 않아야 하며, 차트 배열 포인터는 `BmsSongChartSummaryInput` 정렬 조건을 만족해야 한다. 출력 포인터는 타입별 정렬과 쓰기 가능 크기를 만족해야 한다. 포인터의 실제 유효성은 C ABI에서 판별할 수 없기 때문에 호출자 책임이다. 출력 저장 공간은 각기 분리되어 있어야 하며, 읽는 입력 배열/문자열 또는 Rust 핸들 내부 저장 공간과 겹치면 안 된다. Rust는 각 필드를 UTF-8로 검증하고 자체 `String`으로 복사하므로 입력 버퍼는 함수가 반환한 뒤 즉시 재사용/해제할 수 있다.

## API 및 수명

1. C++는 카탈로그를 재구성할 때마다 0이 아닌 `generation`을 증가시킨다. 같은 generation을 재사용하지 말고, 이전 generation의 인덱스/결과를 새 카탈로그에서 사용하지 않는다. Rust는 generation을 그대로 보관해 반환하며 증가 순서 자체는 검증하지 않는다.
2. `snapshot_create`는 빈 목록(count 0, charts null 허용)도 유효한 Rust 불투명 핸들로 만든다. count가 양수이면 배열 포인터가 count개 입력을 가리켜야 한다. 각 `chart_id`는 0이 아니고 스냅샷 안에서 중복될 수 없다.
3. 성공한 핸들은 `snapshot_destroy`로 정확히 한 번 파기한다. null 파기는 no-op이다. 성공하지 않은 생성은 출력 핸들을 null로 남긴다. 핸들 내부 메모리와 문자열은 Rust가 해제하며 C++는 내용을 직접 해제하거나 보관한 Rust 내부 포인터를 역참조하지 않는다.
4. `snapshot_get_metadata`와 `snapshot_get_chart`는 값만 반환한다. 배열 인덱스는 0부터 시작하며 해당 핸들 및 generation에만 유효하다.
5. `snapshot_copy_text`는 Rust 문자열의 UTF-8 바이트를 호출자 버퍼로 복사한다. `out_required_bytes`에는 종단 NUL을 제외한 바이트 길이를 기록한다. 버퍼가 짧으면 `BUFFER_TOO_SMALL`을 반환하고 출력 버퍼를 전혀 수정하지 않는다. 용량 0은 크기 조회이며, 빈 문자열은 null/용량 0으로 성공한다. 출력에는 NUL 종단이 없으므로 C++가 필요하면 직접 추가 공간을 확보한다.

한 핸들의 호출, 파기, 재구성은 같은 소유 스레드에서 직렬로 수행한다. 핸들을 동시에 읽거나 읽는 중에 파기하지 않는다. `snapshot_get_metadata`의 두 출력은 서로 분리되어야 한다. 콜백, 비동기 호출, 스레드 간 공유는 이 계약에 포함하지 않는다.

## 상태 코드

| 값 | 이름 | 의미 |
| ---: | --- | --- |
| 0 | `OK` | 성공 |
| 1 | `INVALID_ARGUMENT` | null 필수 포인터, generation 0, ID 0, 지원하지 않는 mode 또는 `playable` 값 |
| 2 | `INVALID_UTF8` | 입력 문자열이 유효한 UTF-8이 아님 |
| 3 | `DUPLICATE_CHART_ID` | 한 스냅샷 내 `chart_id` 중복 |
| 4 | `INDEX_OUT_OF_RANGE` | 스냅샷 범위를 벗어난 차트 인덱스 |
| 5 | `BUFFER_TOO_SMALL` | 출력 용량이 부족함. 필요한 바이트 수는 출력 매개변수에 기록 |
| 6 | `LENGTH_OVERFLOW` | Rust 값의 길이가 ABI의 `uint32_t` 표현 범위를 초과 |
| 255 | `PANIC` | Rust panic이 복구 가능한 unwind로 발생함 |

Rust의 `extern "C"` 진입점은 unwind panic을 `PANIC`으로 바꾸며 panic을 ABI 밖으로 내보내지 않는다. 프로세스 abort나 할당 실패로 인한 abort는 복구 대상이 아니다. C++ 쪽에서도 이 API를 호출하는 동안 C++ 예외를 Rust로 넘기지 않는다. 상태 코드로 실패를 전달한다.

## 검증 기준

`BmsRustSongSelectionAbiTests`는 Release에서 실제 MSVC C++와 Rust 정적 라이브러리를 연결해 정상/빈 스냅샷, UTF-8 왕복, generation/count, 인덱스 범위, 중복 ID, 잘못된 UTF-8, 잘못된 입력 값, 짧은 출력 버퍼의 무부분쓰기, null 인자와 파기를 확인한다. Rust 구조체와 C 헤더의 x64 크기 계약도 양쪽에서 검사한다.

이번 단계에서는 이 ABI를 기존 `SongSelectionModel`이나 `Main.cpp`에서 호출하지 않는다. 다음 단계는 이 입력 계약을 사용해 Rust shadow 모델을 만들고 기존 C++ 결과와 테스트에서 비교하는 것이다.
