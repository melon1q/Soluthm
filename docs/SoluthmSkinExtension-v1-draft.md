# Soluthm 전용 스킨 규격 초안 (beatoraja 확장)

**상태: 1차 구현(판정 제한).** `soluthm` 블록의 `image`·`value`·`text`·`destination`, `value`·`text`의 이름 `ref`, 이름 `op`, 6절의 바인딩과 동작이 들어갔다.
`imageset`과 이름 `ref`, 곡 메모 바인딩(6.1절)은 2026-12-22에 추가했고 게임 화면에서는 확인하지 않았다. 실행 중 표시 전환과 버튼 클릭은 게임 화면에서 확인하지 않았다.
작성일: 2026-12-10. beatoraja 스킨 전반의 지원 범위는 [BeatorajaSkinSupport.md](BeatorajaSkinSupport.md)를 본다.

## 1. 방향

- 본문 문법은 beatoraja JSON 스킨이다. 기존 변환기(`src/skin/beatoraja/`)를 그대로 쓴다.
- Soluthm 전용 기능은 루트의 `soluthm` 블록에 **이름**으로 적는다. 새 `ref`·`op`·`act` 번호는 만들지 않는다.
- 원본 beatoraja에서 열리는지는 요구 사항이 아니다.
- 블록이 없는 beatoraja 스킨의 동작은 바뀌지 않는다.

이 방향은 LR2 문법의 상위집합을 정했던 [`.semaskin` v2 로드맵](SoluthmSkin-V2-Roadmap.md)을 대체하려는 것이다.

## 2. 블록이 필요한 이유

원본 beatoraja 호환이 필요 없어도, 이미 배포된 **구버전 구동기**가 새 스킨을 열 수 있다.
표준 필드에 이름을 바로 쓰면 구버전에서 필드마다 다르게 실패한다.

| 표준 위치에 이름을 쓴 경우 | 구버전 결과 (`BeatorajaSkin.cpp`의 `integer()`) |
| --- | --- |
| 숫자·글자의 `ref` | -1로 읽는다. 값 연결이 사라지고 대개 요소가 빠진다 |
| `act` | 0으로 읽는다. 버튼이 아니다 |
| `op` | 0으로 읽어 **조건을 건너뛴다. 요소가 항상 보인다** |

따라서 **이름은 `soluthm` 블록 안에서만 허용한다.** 구버전은 블록을 읽지 않으므로 전용 요소를 아예 그리지 않는다.
블록 밖의 이름은 해석하지 않는다. 블록 없는 기존 스킨의 동작을 바꾸지 않기 위해, 위 표의 처리를 그대로 둔다.

## 3. 블록 구조

```json
{
  "type": 0,
  "w": 1920,
  "h": 1080,
  "font": [ { "id": 0, "path": "font.ttf" } ],
  "destination": [ { "id": "bg", "dst": [ { "x": 0, "y": 0, "w": 1920, "h": 1080 } ] } ],

  "soluthm": {
    "version": 1,
    "text": [ { "id": "sm-limit", "font": 0, "size": 24, "ref": "play.accuracyLimitText" } ],
    "destination": [
      { "id": "sm-limit", "op": [ "play.accuracyLimitActive" ],
        "dst": [ { "x": 40, "y": 900, "w": 300, "h": 28 } ] }
    ]
  }
}
```

| 키 | 의미 |
| --- | --- |
| `version` | 필수 정수. 초안은 `1`. 없거나 지원 범위보다 크면 경고를 남기고 블록 전체를 무시한다 |
| `image`, `imageset`, `value`, `text` | beatoraja와 같은 정의. `source`·`font`는 루트의 것을 쓴다. `id`는 루트 정의와 겹치면 안 된다 |
| `destination` | beatoraja와 같은 배치. `after`(루트 배치 id)가 있으면 그 id의 마지막 배치 바로 위에, 없으면 맨 위에 그린다. 노트·BGA는 놓을 수 없다 |

루트 요소의 표시 조건을 블록에서 바꾸는 기능은 넣지 않는다. 구버전과 화면이 달라지기 때문이다.

## 4. 이름 참조

이름은 `SkinBindingRegistry`(`src/skin/SkinData.cpp`)의 바인딩 이름이다. 목록은 이 문서에 복사하지 않는다.
화면별 사용 가능 여부는 레지스트리의 `screens` 마스크를 따른다.

| 위치 | 허용 자료형 | 비고 |
| --- | --- | --- |
| `value.ref` | Integer, Real | |
| `text.ref` | String | |
| `imageset.ref` | Integer, Boolean | 값이 `images`의 순번(Boolean은 0/1) |
| `destination.op` | Boolean | 앞에 `!`를 붙이면 부정. 배열의 조건은 모두 참이어야 한다. 표준 번호와 섞어 쓸 수 있다 |
| `image.act`, `imageset.act` | 5절의 동작 이름 | 선곡 화면만 |

**모르는 이름, 화면에 맞지 않는 이름, 자료형이 틀린 이름의 `op`는 거짓이다.** 진단을 남긴다.
지원 목록 밖의 번호 `op`를 참으로 보는 현재 규칙과 반대다. 번호 `op`의 규칙은 바꾸지 않는다.

Lua `main_state.number()`·`text()`는 지금도 바인딩 이름을 받는다. 레지스트리에 이름을 추가하면 Lua에서도 조회할 수 있다.
Lua 스킨이 반환한 표의 `soluthm` 키도 같은 규칙으로 읽는다. 함수나 반복문으로 본문을 만드는 실행형 Lua 스킨은 2026-12-23부터 읽는다.

## 5. 동작(`act`)

- 정해진 이름만 받는다. 임의의 설정 ID나 파일 경로는 받지 않는다.
- 설정 화면과 같은 `postSetting` 경로를 거쳐 범위 검사와 저장을 한다(`Lr2SelectHost.inl`의 `pressLr2OptionButton`과 같은 방식).
- 방향은 beatoraja의 `click` 값을 따른다.

## 6. 첫 기능: 판정 제한(정확도 제한)

기준 미만 판정이 나오면 곡을 자동으로 다시 시작하는 설정이다(`src/AccuracyLimit.h`).

| 이름 | 자료형 | 화면 | 값 |
| --- | --- | --- | --- |
| `play.accuracyLimit` | Integer | 플레이 | 0 없음, 1 PGREAT 미만, 2 GREAT 미만, 3 GOOD 미만, 4 BAD 미만 |
| `play.accuracyLimitText` | String | 플레이 | `accuracyLimitLabels`의 문구 |
| `play.accuracyLimitActive` | Boolean | 플레이 | 이번 플레이에서 실제로 발동할 수 있으면 참 |
| `select.accuracyLimit` | Integer | 선곡 | 설정값 |
| `select.accuracyLimitText` | String | 선곡 | 설정 문구 |
| `act: "accuracyLimit"` | 동작 | 선곡 | 다음·이전 값 |

`play.accuracyLimitActive`는 `Main.cpp`의 `requestAccuracyRestart`와 같은 조건을 써야 한다.
설정이 `없음`이 아니고, 리플레이·코스·무입력 벤치마크가 아닐 때 참이다. 일시 정지·로딩처럼 잠깐 막는 상태는 넣지 않는다.
空POOR는 이 제한을 발동하지 않는다([EmptyPoor-2026-12-07.md](EmptyPoor-2026-12-07.md)).

선곡 버튼 예:

```json
"soluthm": {
  "version": 1,
  "image": [ { "id": "sm-limit-button", "src": 0, "x": 0, "y": 0, "w": 200, "h": 48, "act": "accuracyLimit" } ],
  "destination": [ { "id": "sm-limit-button", "dst": [ { "x": 40, "y": 40, "w": 200, "h": 48 } ] } ]
}
```

### 6.1 곡 메모 (선곡 화면)

선택한 곡(모든 난이도 채보)의 메모다. 읽기만 하며 `act`는 없다.

| 이름 | 자료형 | 값 |
| --- | --- | --- |
| `select.memo` | String | 가장 새 메모. 줄바꿈은 공백으로 바꾼다. 없으면 빈 문자열 |
| `select.hasMemo` | Boolean | 메모가 하나라도 있으면 참 |
| `select.memoCount` | Integer | 메모 수 |

## 7. 배포 형태

초안에서는 지금의 beatoraja 스킨처럼 **폴더 그대로** 배포한다. 선언은 JSON을 기준으로 한다.
ZIP(`.semaskin`) 묶음은 Lua `require`·`dofile`과 그림 읽기가 압축 안을 읽는 파일 계층을 먼저 만들어야 한다.

## 8. 결정이 남은 것

1. **재시작 직전 연출:** 지금은 기준 미만 판정이 나오면 바로 재시작을 요청한다. "FAILED" 연출을 넣으려면 재시작을 늦춰야 하므로 게임 규칙 변경이다. v1 초안에는 넣지 않았다.
2. **ZIP 배포:** 필요한지, 언제 할지.
3. **semaskin v1과 `src/editor/`:** 유지, 이전, 폐기. 에디터는 v1 전용이다.
4. **곡 정보·곡 진입·설정 요약 화면:** beatoraja에 대응하는 `type`이 없다. 번호를 정할지, 블록에서 선언할지.
