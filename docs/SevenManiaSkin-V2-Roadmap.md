# `.semaskin` v2 구현 로드맵

상태: L1의 7KEY 플레이 스킨을 번들로 제공하며, 새 설정 파일을 만들 때 7KEY 슬롯의 기본값으로 적용한다.
이 문서의 "확인 필요" 항목은 코드를 직접 읽어 확인하지 못한 가정이다.

## 1. 한 줄 요약

`.semaskin` v2는 **LR2 스킨 문법(`.lr2skin`)의 상위집합**이다. 기존 LR2 파서·렌더러를 그대로 재활용하고, ZIP 컨테이너(v1의 `SkinZip`)에 담아 배포하며, SevenMania 전용 기능은 **이름 있는 확장 명령**으로 더한다. v1(JSON)은 한동안 병행 지원한 뒤 정리한다.

### 우선순위 변경 (2026-11-24)

**첫 번째 목표는 `.lr2skin`을 SevenMania의 기본 스킨 규격으로 승격하는 것이다(L1).** 컨테이너(ZIP)·v2 포맷·확장 명령은 그 뒤로 미룬다. 순서는 `M0 → L1 → L2 → M1 → M2 → M3 → M4 → M5 → M6 → M7`이며, 새 단계 L1·L2는 §5에서 정의한다. 이 순서에서 semaskin v1은 **신규 기능 없이 동결**한다(버그 수정만).

## 2. 목표와 비목표

목표
- 제작자가 만든 LR2 스킨을 **수정 없이** SevenMania에서 쓴다(지금도 가능, 계속 유지).
- LR2 스킨을 `.semaskin`으로 포팅할 때 배워야 할 것을 최소화한다(추가 명령만 배우면 됨).
- FHD·QHD 등 고해상도 스킨과 UTF-8, 안전한 ZIP 배포를 기본 지원한다.
- 파서·렌더러·설정 UI를 한 벌로 유지해 유지보수 비용을 줄인다.

비목표
- LR2 문법의 의미를 바꾸는 것(타이머·옵션 번호, `DST` 키프레임, 블렌드 모드 의미는 그대로).
- 엔진에 없는 기능(IR, 랭킹, 이펙터 등)을 스킨 포맷 차원에서 해결하는 것(`Lr2SkinCompatibility.md`의 "엔진에 없는 기능" 참고).
- beatoraja JSON/Lua 스킨 읽기(별도 검토, 이 로드맵 밖).
- 스크립트 실행(Lua 등). 확장은 선언적 데이터로만 한다.

## 3. 현황 (근거)

| 영역 | 현재 | 위치 |
|---|---|---|
| LR2 파서 | 파일 시스템 경로 기반. CP932 엄격 디코딩. `IF`/`INCLUDE`/`CUSTOM*`, 한도(파일 4MiB·명령 10만 개). 헤더에 `width/height`가 있고 생략하면 SD | `src/skin/lr2/Lr2Parser.{h,cpp}`, `docs/Lr2SkinPhase1.md` |
| LR2 렌더·상태 | 선곡·결정·플레이(5/7/9/10/14키)·결과 | `Lr2Preview.cpp`(약 2k줄), `Lr2ScreenState.h`, `Lr2PlayTimeline.h`, `docs/Lr2SkinCompatibility.md` |
| LR2 스킨 목록·설정 | `.lr2skin` 폴더 탐색, 화면별 선택, 스킨별 선택값 | `Lr2SkinLibrary.h`, `Lr2SkinConfig.h`, `src/Lr2SkinSettings.inl` |
| semaskin v1 | ZIP+JSON. 요소 Image/Text/Number/Sprite/Box. 화면 6종(Select, Play, Result, SongInformation, SongIntro, SettingsSummary) | `src/skin/SkinPackage.h`, `docs/SevenManiaSkinFormat-v1.md` |
| v1 부가 기능 | 바인딩 레지스트리, 키프레임 애니메이션, HUD 이미지(판정·콤보), 기어 모드, 에디터 | `SkinData.h`, `SkinAnimation.h`, `SkinHudImages.h`, `GearMode.h`, `src/editor/` |
| 컨테이너 | ZIP32(Stored/Deflate), 메모리 전용 해제, 경로·크기·압축비 검증 | `SkinZip.cpp`, `SkinLoader.cpp` |

기본 스킨 현황(2026-11-24 확인):
- 저장소에 추적되는 `.lr2skin`은 **0개**다. `Theme/`(LR2 테마 사본)는 untracked이므로 배포물에 포함되지 않는다. 기본 스킨은 `Assets/Skins/DefaultSkin/DefaultReference.semaskin`이다(`src/LauncherSkinSettings.inl:58,95`, `src/SkinApplicationHost.inl:80`).
- LR2 스킨은 화면별 슬롯에서 사용자가 고를 때만 쓰이고, 슬롯이 비어 있으면 SevenMania 스킨으로 돌아간다(`Lr2SkinCompatibility.md`). LR2 경로는 GPU(컴포지션)가 필요하다.

핵심 관찰 두 가지.
1. LR2 파서는 `std::filesystem` 경로를 직접 열기 때문에 ZIP 메모리 안의 파일을 읽지 못한다. **가상 파일 계층**이 v2의 첫 기반 작업이다.
2. v1은 LR2에 없는 SevenMania 고유 기능(위 "v1 부가 기능"과 추가 화면 3종)을 가지고 있다. v2의 확장 명령은 이를 **모두 표현할 수 있어야** v1을 정리할 수 있다.

## 4. 설계 원칙

1. **엄격한 상위집합.** LR2 의미를 바꾸지 않는다. 확장은 추가와 완화(UTF-8, 해상도 등)만 한다.
2. **파서는 하나.** 방언 플래그(`Dialect::Lr2` / `Dialect::SevenMania`)로 분기한다. `.lr2skin`은 지금과 동일하게 읽는다.
3. **확장은 이름으로.** 숫자 타이머·옵션 ID를 새로 점유하지 않는다. 확장 명령은 `#SM_` 접두사, 파일 헤더에 `#SM_VERSION`으로 버전을 선언한다.
4. **원본 LR2가 모르는 줄은 무시되게.** 같은 본문을 원본 LR2에서도 열 수 있으려면 이 성질이 필요하다(확인 필요: 원본 LR2의 미지 명령 처리). 단, 컨테이너(ZIP)는 원본 LR2가 읽지 못하므로 이 호환은 `.lr2skin` 폴더 배포에만 의미가 있다.
5. **안전한 컨테이너.** v1의 ZIP 검증·한도를 그대로 재사용한다. 디스크 추출 없음.
6. **단계마다 회귀 기준선.** 기존 LR2 테스트(`SevenManiaLr2ParserTests`, `SevenManiaLr2PreviewTests`)의 출력이 변하면 그 단계는 실패다.

## 5. 단계별 계획

크기: S(며칠 미만), M(1~2주), L(2주 이상). 사람 일정이 아니라 상대적 규모다.

### M0 — 설계 확정 (S)
- 이 문서의 "미결정 사항"(§7)을 결정한다.
- `docs/SevenManiaSkinFormat-v2.md` 초안: 매니페스트, 본문 파일 규칙, 확장 명령 목록 골격.
- **회귀 기준선 확보:** 현재 `Theme/LR2/**`(기본 테마)로 파서 출력(명령 목록·진단)과 `Lr2PreviewTests`의 프레임 캡처를 기록한다. 이후 모든 단계의 "LR2 출력 불변" 기준이 된다.
- 산출물: 설계 문서, 기준선 데이터. 코드 변경 없음.

### L1 — `.lr2skin`을 기본 규격으로 승격 (M) — 최우선

첫 구현인 **SevenMania 7KEY HD**는 Release 빌드에서 `Theme/SevenMania/Play/`에 배치된다.
설정의 LR2 스킨 목록에서 7KEY 플레이 슬롯에 지정할 수 있다.
같은 파일을 `BmsPlayer.exe --lr2-preview "Theme/SevenMania/Play/play.lr2skin"`으로 단독 미리 볼 수 있다.
게임 또는 런처가 새 설정 파일을 만들 때 7KEY 슬롯에만 자동 적용한다. 기존 설정 파일은 현재 선택값을 유지한다.
M0 직후에 한다. 포맷 변경 없이 "기본값과 기준 문서"만 바꾸므로 가장 위험이 낮고 가치가 가장 크다.
- **재배포 가능한 기본 LR2 스킨 확보.** 지금 저장소에는 번들 `.lr2skin`이 없다. 선택지:
  (a) SevenMania용으로 직접 만든 LR2 형식 기본 스킨(권장: 라이선스 문제 없음, 엔진이 지원하는 기능만 쓴다),
  (b) 기존 LR2 테마를 번들(라이선스 확인 전에는 하지 않는다. `Theme/`는 지금 git 추적 대상이 아니다).
  이 결정이 L1의 최대 선행 조건이다(§7 1번).
- **기본 스킨 제작 (결정: 직접 제작).** 아래는 제안이며 첫 조각을 시작할 때 확정한다.
  - 위치: `Assets/Skins/Lr2Default/{Play,Select,Decide,Result}/*.lr2skin`과 같은 폴더의 이미지. 저장소에 추적한다.
  - 해상도: 1280×720(HD). 기존 LR2 경로가 SD/HD를 이미 지원한다. FHD 이상은 M3 이후(확인 필요).
  - 범위: 엔진이 지원하는 명령만 쓴다(`Lr2SkinCompatibility.md`의 "화면별 지원" 표). "엔진에 없는 기능"에 해당하는 요소는 넣지 않는다.
  - 에셋: 외부 이미지·폰트를 가져오지 않는다. 직접 그리거나 스크립트로 생성한 PNG만 쓰고, 폰트는 시스템 글꼴 또는 라이선스가 확인된 것만 쓴다.
  - 조각 순서(각 조각이 독립적으로 쓸 수 있어야 한다):
    1. 7KEY 플레이(레인, 노트, 판정선, 판정·콤보, 게이지, BGA, 진행도). 가장 자주 보는 화면이다.
    2. 결과.
    3. 선곡(바, 레벨·램프·랭크, 옵션 패널). 가장 복잡하다.
    4. 결정.
    5. 5·14·10·9키 플레이(7KEY에서 파생).
  - 검증: `--lr2-preview` 미리보기, `SevenManiaLr2PreviewTests`, 파서 진단에 경고·오류 0.
  - 한 조각이 끝나면 그 화면의 슬롯 기본값만 먼저 전환할 수 있다(미결정 0-1).
- **기본값 전환.** 화면별 슬롯(7·5·14·10·9키 플레이, 선곡, 결정, 결과)의 기본값을 번들 LR2 스킨으로 한다. 지금은 빈 슬롯이 SevenMania 스킨을 뜻한다(`src/Lr2SkinSettings.inl`, `src/LauncherSkinSettings.inl`). 기존 사용자 설정(이미 고른 스킨, "사용 안 함")은 존중한다. 처음 실행하는 설정에만 새 기본값을 적용한다.
- **폴백 유지.** GPU 컴포지션을 쓸 수 없거나 스킨이 사라지거나 로드에 실패하면 지금처럼 SevenMania 스킨으로 돌아간다(`Lr2SkinCompatibility.md`의 범위 항목). 폴백이 동작하는지 테스트로 고정한다.
- **LR2에 없는 화면.** SongInformation·SongIntro·SettingsSummary와 HUD·기어 모드 등은 semaskin v1/네이티브 구현을 그대로 쓴다. 이 부분은 M4에서 확장 명령으로 옮긴다.
- **규격 선언.** `Lr2SkinCompatibility.md`를 스킨 규격의 기준 문서로, `SevenManiaSkinFormat-v1.md`를 "기존 확장 포맷(동결)"로 상태 표기를 바꾼다. 프로젝트 가이드(`SevenMania-Project-Guide.md`)와 설정·스킨 선택 화면의 문구도 LR2를 먼저 보이게 한다.
- 검증: 설정 파일이 없는 상태에서 처음 실행해 모든 화면이 기본 LR2 스킨으로 나오는지 확인, GPU 불가·스킨 삭제 폴백, 기존 설정 보존, `SevenManiaLr2SkinSettingsTests`와 기존 스킨 테스트 전체 통과.
- 위험: 첫 인상이 LR2 스킨 품질에 좌우된다. LR2 경로의 GPU 요구가 낮은 사양에서 폴백 빈도를 높일 수 있다.

### L2 — 기본 스킨이 요구하는 호환 갭 메우기 (M)
- L1에서 번들한 기본 스킨과 대표 LR2 스킨이 쓰는 기능 중 `Lr2SkinCompatibility.md`에서 "없음"/"고정"으로 남은 것을 우선순위로 정리하고, 엔진 쪽 지원이 쉬운 것부터 채운다(확인 필요: 우선순위는 실제 스킨 사용 빈도로 정한다).
- 지원할 수 없는 항목은 문서에 명시하고 스킨 제작 가이드에 "SevenMania에서 쓰지 말 것" 목록으로 둔다.
- 진단: 로드 시 미지원 명령 경고를 사용자가 볼 수 있게(기존 `Lr2Diagnostics.h` 활용).

### M1 — 파서 기반 작업 (M)
- **가상 파일 계층(VFS).** `parse()`가 파일 경로 대신 `FileSource`(열기·읽기·존재 확인·와일드카드 목록)를 받도록 한다. 구현체 둘: 파일 시스템(기존 동작), 메모리 ZIP(`SkinZip`).
  - 기존 경로 격리 규칙(`LR2files` 상위 탐색, `..` 차단, 와일드카드 규칙)을 VFS 쪽으로 옮기되 동작은 동일하게 유지.
- **인코딩 정책.** 본문 디코딩을 주입식으로: `.lr2skin`은 CP932 엄격(현행), v2는 UTF-8(BOM 허용)이 기본이며 헤더 선언으로 CP932도 허용할지는 M0에서 결정.
- **방언 플래그.** `Options.dialect`. v2 방언에서만 `#SM_*` 명령을 구조화한다. LR2 방언에서는 지금처럼 미지원 명령으로 경고.
- 검증: `SevenManiaLr2ParserTests` 전부 통과, M0 기준선과 바이트 단위 동일. VFS용 단위 테스트(ZIP 경로 이탈, 순환 INCLUDE, 와일드카드 정렬).
- 위험: 파서 경로 해석 코드가 파일 시스템에 깊이 묶여 있으면 M. 아니면 S.

### M2 — v2 컨테이너와 로딩 경로 통합 (M)
- `manifest.json`의 `formatVersion: 2` 도입. 필드는 v1 매니페스트를 유지하되 `entries`(화면 → 본문 파일), `resolution`을 추가한다. `formatVersion`으로 v1/v2를 구분하며 같은 `.semaskin` 확장자를 쓴다.
- `SkinLoader`가 v2를 만나면 ZIP을 VFS로 열어 LR2 파서에 넘긴다. v1은 기존 경로 그대로.
- `Lr2SkinLibrary::findSkins`가 `.semaskin`(v2)도 헤더만 읽어 열거한다. 설정 화면·스킨 선택 화면에서 `.lr2skin`과 같은 목록에 보이고, 포맷 종류를 표시한다.
- `CUSTOMOPTION`/`CUSTOMFILE`/`CUSTOMOFFSET`의 사용자 선택값 저장이 v2 패키지에서도 동작해야 한다(스킨 ID 키).
- 검증: `SevenManiaSkinTests`(v1 로더) 불변, v2 로드 테스트 추가(정상·손상 ZIP·한도 초과), `SevenManiaLr2SkinSettingsTests`에 v2 스킨 선택 케이스 추가.
- 의존: M1.

### M3 — 현대화(고해상도 등) (M)
- **임의 해상도 선언.** `RESOLUTION`의 SD/HD 외 값(FHD, QHD, 4K, 임의 종횡비)을 허용하고, 렌더러가 확대 필터 없이 1:1로 그리는 경로를 정리한다(확인 필요: `Lr2FrameScale.h`, 확대 필터가 SD/HD를 가정하는 부분).
- **와이드·종횡비 처리.** 여백·채움 정책(`Lr2SkinCompatibility.md`의 화면 비율 설정과 일치).
- **이름 있는 리소스.** 숫자 인덱스 대신 `#SM_IMAGE name path` 형태의 이름 참조를 허용(기존 `IMAGE` 줄과 공존).
- **이미지 한도.** v1 한도(한 변 8192, 총 256MiB)를 적용. DDS는 v2 기본에서 제외할지 M0에서 결정(v1은 PNG/JPEG만).
- **폰트 임베딩.** v1의 `AddFontMemResourceEx` 방식을 LR2 폰트 명령과 연결.
- 검증: 고해상도 샘플 스킨(FHD 선곡·플레이)으로 `Lr2PreviewTests` 스타일의 캡처 비교, 1080p/1440p 프레임 시간 기록(`CLAUDE.md`의 성능 측정 규칙: 같은 바이너리·채보·설정, P99 기준).
- 의존: M2. 렌더러 변경이 있으므로 이 단계가 가장 위험하다.

### M4 — SevenMania 확장 명령 1차 (L)
v1이 가진 기능을 v2 명령으로 옮기는 단계. v1 → v2 대응표를 먼저 만든다.

| v1 기능 | v2 확장 후보 | 비고 |
|---|---|---|
| Box 요소(`cornerRadius`, `boxMode`) | `#SM_BOX` | `SkinDisplayBoxes.md` |
| Text/Number 바인딩 | `#SM_TEXT`, `#SM_NUMBER` + 바인딩 이름 | `SkinBindingRegistry`의 이름 재사용 |
| 키프레임 애니메이션(트리거·이징·종료 정책) | `#SM_ANIM`, 또는 LR2 `DST` 키프레임 확장 | LR2 `DST`와 겹치는 부분을 먼저 정리 |
| HUD 판정·콤보 이미지 | `#SM_HUD_IMAGES` | `SkinHudImages.h` |
| 기어 모드 | `#SM_GEAR` | `GearMode.h`, `LiveSkinGear.md` |
| 추가 화면 3종(SongInformation, SongIntro, SettingsSummary) | v2 화면 타입 확장 | LR2 type 번호 밖. `#INFORMATION`의 type을 확장하거나 별도 화면 선언 |
| 스킨 선택 화면 슬롯 | `SelectionSlotLayout.h` 대응 | 호스트 쪽 |

- 규칙: 명령 하나를 추가할 때마다 (a) 문서 (b) 파서 단위 테스트 (c) LR2 방언에서 무시됨을 확인하는 테스트를 같이 넣는다.
- 우선순위는 "기본 스킨(`DefaultReference.semaskin`)이 쓰는 기능"부터. 기본 스킨 이전(M5)의 선행 조건이다.
- 의존: M2(M3과는 병렬 가능). 가장 크기 때문에 명령 묶음 단위로 나눠 병합한다.

### M5 — v1 이전과 정리 (L)
- **v1 → v2 변환 도구**(`tools/`): v1 패키지를 읽어 v2 패키지를 만든다. 대응이 없는 항목은 목록으로 보고한다.
- **기본 스킨 이전:** `Assets/Skins/DefaultReference.semaskin`, `DefaultSkin/`, `RecoveredDefault-2026-10-30.semaskin`을 v2로 옮기고 시각 회귀 비교.
- **에디터:** `src/editor/`(v1 전용)를 어떻게 할지 M0에서 정한다. 후보: (a) v2 읽기/쓰기로 이전 (b) v1 전용으로 동결하고 "변환 후 편집" 안내 (c) 폐기. 비용은 (a) > (b) > (c).
- **v1 지원 종료 계획:** 로드 시 deprecation 경고, 지원 종료 시점을 문서에 명시. 종료 전까지 v1 로더와 `SevenManiaSkin*Tests`는 유지한다.
- 의존: M4.

### M6 — 제작자 도구와 문서 (M)
- **포팅 도구:** `.lr2skin` 폴더 → v2 `.semaskin` 패키저. CP932 → UTF-8 변환, 경로 정리, `INCLUDE` 평탄화 옵션, 누락 파일 보고, 매니페스트 생성.
- **포팅 가이드:** "LR2 스킨을 semaskin으로"(최소 단계), "확장 명령 레퍼런스", 예제 스킨 2종(LR2 그대로 포팅, 확장 사용).
- M3·M4와 병렬로 진행할 수 있으나, 마무리는 명령 목록이 확정된 뒤.

### M7 — 안정화 (M)
- **스킨 코퍼스 회귀:** 실제 LR2 스킨 여러 종을 `.lr2skin`과 변환한 v2 패키지로 양쪽 모두 로드해 결과가 같은지 비교.
- **보안:** ZIP 손상·한도·경로 이탈 퍼징(v1 검증기 재사용), 새 파서 경로(VFS)의 순환·깊이·크기 한도 확인.
- **성능:** 스킨 로드 시간, 메모리, 프레임 P99. LR2 방언 기준 M0 기준선과 비교해 퇴보가 없어야 한다.
- 릴리스: 문서 최종본, `SevenMania-Project-Guide.md`에 링크 추가.

## 6. 의존 관계

```text
M0 ─ L1 ─ L2 ─ M1 ─ M2 ─┬─ M3 ──────────┐
                         ├─ M4 ─ M5      ├─ M7
                         └─ M6 (M4와 병렬)┘
```

L1은 M0의 기준선만 필요하고 포맷 작업과 독립이다. L2는 L1과 일부 병행할 수 있다.
M1·M2가 끝나면 "LR2 스킨을 ZIP으로 배포"라는 최소 가치가 먼저 나온다. M3(고해상도)와 M4(확장 명령)는 순서를 바꿔도 되며, 사용자가 먼저 필요로 하는 쪽을 먼저 한다.

## 7. 미결정 사항 (M0에서 결정)

0. ~~(L1 선행) 번들 기본 LR2 스킨 확보 방법~~ → **결정(2026-11-24): 직접 제작.** 기존 LR2 테마는 번들하지 않는다. 제작 계획은 L1의 "기본 스킨 제작" 항목.
0-1. **(L1) 기본값 전환 범위:** 모든 화면 한꺼번에 / 플레이부터 단계적으로. 기존 사용자 설정을 건드리지 않는 처음 실행 기준이라는 전제를 유지할지.
1. 확장 명령 접두사와 헤더 이름(`#SM_`, `#SM_VERSION` 안).
2. v2 본문 인코딩: UTF-8 강제인지, CP932 선언 허용인지.
3. 에디터의 운명(위 M5의 a/b/c).
4. v1 지원 기간.
5. 추가 화면 3종을 LR2 `type` 번호 확장으로 표현할지 별도 선언으로 둘지.
6. DDS·BMP·TGA를 v2 패키지에서 허용할지(LR2 스킨은 BMP/TGA/DDS를 쓰는 경우가 있음. 변환 도구가 PNG로 바꿔줄지).
7. 같은 `.semaskin` 확장자를 쓰는 데서 오는 혼동을 UI에서 어떻게 보여줄지(포맷 버전 표시).

## 8. 위험

| 위험 | 영향 | 대응 |
|---|---|---|
| 파서의 파일 시스템 의존이 깊음 | M1 지연 | M0에서 의존 지점을 먼저 조사. 안 되면 임시로 메모리 ZIP을 임시 폴더에 풀지 않고 VFS 어댑터로 해결 |
| 렌더러가 SD/HD 외 해상도를 가정 | M3 지연·회귀 | LR2 경로의 확대 필터 코드부터 점검. SD/HD 출력 불변을 회귀 기준으로 |
| `Lr2Preview.cpp`(약 2k줄)에 변경이 집중 | 회귀·충돌 | 변경을 작은 PR로 쪼갬. 해상도·파일 접근 로직만 추출 |
| v1 기능을 v2 명령으로 옮길 때 의미 차이 | 기본 스킨 시각 변화 | 시각 회귀 비교. 대응 없는 항목은 명시적으로 기록 |
| 기본 LR2 스킨의 라이선스 | 배포 불가 | 직접 제작 또는 사용 허락 확인 후 번들. `Theme/`는 확인 전까지 추적하지 않는다 |
| LR2 기본화로 GPU 필요 경로가 기본이 됨 | 저사양에서 폴백 빈도 증가 | 폴백 테스트 고정, 폴백 사유를 사용자에게 표시 |
| 확장 명령이 LR2 의미와 충돌 | "LR2 그대로 쓰기" 약속 파손 | `#SM_` 접두사 + LR2 방언 불변 테스트 |
| 에디터 처리 지연 | 제작 경험 저하 | M0에서 방향을 정하고 문서화 |
| 실제 LR2 스킨 다양성 | 호환 구멍 | M7 코퍼스 회귀. 지원 못 하는 항목은 `Lr2SkinCompatibility.md`에 기록 |

## 9. 완료 기준

- 처음 실행한 설치에서 모든 LR2 지원 화면이 번들 기본 LR2 스킨으로 나온다(L1).
- 기존 `.lr2skin` 스킨의 동작·화면이 M0 기준선과 같다.
- v2 `.semaskin`이 `.lr2skin`과 같은 설정·선택 UI로 선택되고, 같은 화면을 그린다.
- 고해상도(FHD 이상) 스킨이 확대 없이 1:1로 그려진다.
- 기본 스킨이 v2로 이전됐고 v1 대비 시각 회귀가 없다.
- v1→v2 변환 도구와 LR2→v2 포팅 도구가 있고 문서화됐다.
- 위 모든 단계의 테스트가 `ctest`에서 통과한다.
