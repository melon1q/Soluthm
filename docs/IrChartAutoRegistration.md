# Soluthm IR 채보 자동 등록 설계

상태: **설계안 (미구현, 미배포)**. 작성 2026-12-09.

## 1. 목적

지금은 운영자가 채보 파일을 모아 `Register-Charts.ps1`로 `ir_charts`에 해시와 노트 수를 올려야 플레이어가 점수를 제출할 수 있다. 이 일을 줄이기 위해, 미등록 채보를 제출하려 할 때 **서버가 BMS-IR의 공개 API로 노트 수를 확인하고 자동 등록**한다. 신뢰의 근거는 클라이언트가 아니라 서버가 직접 확인한 외부 값이다.

## 2. 지금 구조 (사실)

- 서버는 `ir_charts(chart_hash, notes, combo_limit)`에 등록된 채보만 받는다. 미등록 채보에 `POST`하면 `422 chart_not_registered`, 등록된 노트 수와 다르면 `400 invalid_notes`다 (`worker.mjs`의 `handle`). `GET`은 미등록 채보도 빈 순위로 응답한다.
- 점수 검증은 등록된 노트 수에 의존한다 (`validatePlay`: 판정 합계 ≤ `2 × 노트 수`, 램프 2 이상은 합계가 정확히 `2 × 노트 수`).
- 클라이언트의 노트 수는 `bms::judgementNoteCount`이고, 롱노트 중 LN 모드만 1, CN·HCN은 2로 센다 (`ChartRules.h`).
- 채보 키는 SHA-256이다. RANDOM 채보는 분기 선택을 섞은 별도 해시를 쓴다 (`bms::ir::chartKey`).
- 운영자 도구 `ChartCatalog.cpp`는 RANDOM 채보와 HCN 채보를 건너뛴다.

## 3. 외부 출처: BMS-IR

[BMS-IR 읽기 API 문서](https://bms-ir.org/new/wiki?id=27)와 [이용 약관](https://bms-ir.org/terms)에서 확인한 내용이다.

- `GET https://www.bms-ir.org/new/api/v1/public/chart.json?md5=<MD5>[,…]` (최대 50개). 인증 없음. 응답에 `found`, `notes`, `level`, `key_modes` 등이 있고, 모르는 채보는 `found: false`.
- **MD5로만 조회한다. SHA-256 조회는 문서에 없다.**
- 제한: IP당 분당 120회(초과 시 429), 동시 8건(초과 시 503), 응답 5분 캐시.
- 약관에 서버나 자동 이용에 대한 조항은 없고 "서버·네트워크에 과도한 부하"만 금지한다. 개인이 운영하는 비공식 베타라 예고 없이 바뀌거나 멈출 수 있다. `notes`의 정의(롱노트, 지뢰 등)는 문서에 없다.

### 노트 수 실측 (2026-12-09)

`Documents\BMS`에서 무작위로 고른 30곡(롱노트 채보 15, 일반 15)의 MD5를 조회해 `judgementNoteCount`와 비교했다.

| 결과 | 곡 수 |
| --- | --- |
| BMS-IR에 있고 노트 수 일치 (롱노트 13 포함) | 26 |
| BMS-IR에 있고 노트 수 불일치 | 0 |
| BMS-IR에 없음 | 4 |

표본이 작고 CN·HCN 채보는 비교하지 못했다. 일치 검사가 이 차이를 걸러 주므로 불일치는 자동 등록하지 않고 수동 등록으로 넘어간다.

## 4. 설계 결정

1. **서버가 직접 조회한다.** 클라이언트가 가져온 외부 데이터는 믿지 않는다.
2. **클라이언트가 채보 파일을 올리고, 서버가 SHA-256과 MD5를 직접 계산한다.** 서버는 두 해시가 같은 파일에서 나왔다는 것을 스스로 알게 된다. 파일은 해시만 계산하고 **저장하지 않고 버린다.**
3. **등록은 제출할 때 한다.** 플레이 직후가 아니라 `이번 결과 제출`이 `422`를 받은 때 시작한다. 실제로 제출하는 채보만 조회하므로 외부 사이트와 무료 플랜의 부담이 작다.
4. **BMS-IR만 쓴다.** BMS Search는 공개 API 문서를 찾지 못했다.
5. **운영자 등록이 우선이다.** 자동 등록은 `source='bms-ir'`로 구분하고, 운영자 등록 행은 덮어쓰지 않는다.

### 왜 파일을 올리나

클라이언트가 `sha256`과 `md5`를 따로 보내면 서버는 둘이 같은 파일의 해시인지 확인할 수 없다. 누군가 실존하는 곡 X의 SHA-256에 다른 곡 Y의 MD5와 Y의 노트 수를 붙여 보내면 X가 틀린 노트 수로 등록되고, X를 정상 플레이하는 모든 사람이 `invalid_notes`로 막힌다. MD5에 유일 인덱스를 걸면 Y의 정상 등록까지 막아 피해가 커진다. 파일을 서버에서 해시하면 이 공격이 성립하지 않는다.

## 5. 흐름

```
플레이어: 이번 결과 제출
 1. POST /v2/leaderboard/<sha256>/<notes>        → 422 chart_not_registered
 2. (클라이언트) 파일을 읽고 sha256이 키와 같은지 로컬 확인
 3. PUT /v2/charts/<sha256>/<notes>  본문 = 채보 파일 바이트
      서버: 해시 계산 → 이미 등록? → 음성 캐시? → 한도 → BMS-IR 조회 → 일치하면 INSERT
 4. 200이면 같은 attempt로 1번을 다시 보낸다
 5. 제출 완료
```

1번의 `422`는 점수를 넣기 전에 반환되고, 4번은 `ON CONFLICT(user_id, attempt)`로 멱등이라 재전송이 안전하다.

## 6. 서버 API

`PUT /v2/charts/<sha256 64자 hex>/<notes>`  — `Authorization: Bearer`, `Content-Type: application/octet-stream`, 본문은 채보 파일 그대로.

검사 순서와 응답:

| 순서 | 검사 | 실패 시 |
| --- | --- | --- |
| 1 | 세션, `WRITE_LIMIT`, 새 분당 한도 `LOOKUP_LIMIT` | 401, 429 |
| 2 | 경로 형식, 본문 크기 상한(`MAX_CHART_BYTES`) | 400 `invalid_chart`, 413 `chart_too_large` |
| 3 | 본문의 SHA-256이 경로와 같은지 (RANDOM 변형, 플레이 뒤 수정된 파일 거부) | 400 `file_mismatch` |
| 4 | 이미 등록됨: 같은 노트 수면 `200`(조회·한도 없음), 다르면 | 409 `notes_conflict` |
| 5 | 음성 캐시 적중 (`ir_chart_requests`, 요청 수만 증가) | 404 `chart_unknown`, 409 `notes_mismatch` |
| 6 | 하루 한도 (계정별, 전역) | 429 `quota_exceeded` |
| 7 | BMS-IR 조회 (MD5, 3초 제한, 리다이렉트 금지) | 아래 |
| 8 | `found: true`이고 `notes`가 경로와 같으면 `INSERT OR IGNORE` | 200 `{registered:true, source:"bms-ir"}` |

7번의 결과:

- `found: false` → 음성 캐시에 기록, `404 chart_unknown`.
- `notes`가 다름 → 음성 캐시에 기록, `409 notes_mismatch`.
- 429, 503, 시간 초과, 응답 형식 오류 → **캐시하지 않고** `503 retry_later`.
- 응답 검증: `schema_version`, `ok`, `charts`가 길이 1, 반환된 `md5`가 요청과 같음, `notes`가 1 이상 1,000,000 이하의 정수.

BMS-IR 주소는 환경 변수 `CHART_SOURCE_URL`로 두어, 테스트가 로컬 스텁을 가리키게 한다. User-Agent는 `Soluthm-IR/1.0`처럼 일반 이름만 쓴다.

## 7. D1 변경 (마이그레이션 0002)

```sql
ALTER TABLE ir_charts ADD COLUMN source TEXT NOT NULL DEFAULT 'operator' CHECK(source IN ('operator','bms-ir'));
ALTER TABLE ir_charts ADD COLUMN md5 TEXT;
ALTER TABLE ir_charts ADD COLUMN registered_at INTEGER;

-- 음성 캐시 겸 운영자의 등록 요청 목록
CREATE TABLE ir_chart_requests (
    chart_hash TEXT PRIMARY KEY NOT NULL CHECK(length(chart_hash) = 64 AND chart_hash NOT GLOB '*[^0-9a-f]*'),
    notes INTEGER NOT NULL,
    md5 TEXT NOT NULL,
    outcome TEXT NOT NULL CHECK(outcome IN ('not_found','notes_mismatch')),
    external_notes INTEGER,
    requests INTEGER NOT NULL DEFAULT 1,
    first_at INTEGER NOT NULL,
    checked_at INTEGER NOT NULL
) STRICT;

-- 하루 조회 한도. user_id 0은 전역 한도 행이다.
CREATE TABLE ir_chart_quota (
    user_id INTEGER NOT NULL,
    day INTEGER NOT NULL,
    lookups INTEGER NOT NULL,
    PRIMARY KEY(user_id, day)
) STRICT;
```

초기값 제안: 계정당 하루 30건, 전역 하루 2,000건, 분당 6건(Workers의 rate limit 바인딩은 10초 또는 60초 주기만 지원하므로 하루 한도는 D1에 둔다). 음성 캐시 유지는 `not_found` 24시간, `notes_mismatch` 7일.

운영자는 다음 쿼리로 자주 요청된 채보를 본다.

```sql
SELECT chart_hash, notes, outcome, external_notes, requests FROM ir_chart_requests ORDER BY requests DESC LIMIT 50;
```

## 8. 클라이언트 변경

- 자동 등록 가능 여부를 한 곳에 모은다. `ChartCatalog.cpp`와 클라이언트가 같은 함수를 쓴다: 확장자 `.bms .bme .bml .pms`(**bmson 제외**), 파서 오류 없음, RANDOM 선택 없음, **HCN 없음**, 파일 크기가 상한 이하.
- `bms::ir::registerChart(server, token, key, bytes)`를 추가한다. 등록 요청의 키는 **방금 실패한 제출과 같은 `ChartKey`**(결과 화면에서는 `gResultScore.noteCount()` 기준)를 그대로 쓴다. 노트 수가 다르면 등록은 되지만 재제출이 `400 invalid_notes`가 된다.
- 요청 전에 파일의 SHA-256을 로컬에서 계산해 키와 다르면 올리지 않고 "플레이 뒤 채보 파일이 바뀌었습니다"를 표시한다.
- F11 창에 한 줄 안내를 둔다: "미등록 채보를 제출하면 채보 파일을 서버로 보내 해시만 확인하고 저장하지 않습니다."
- 상태 문구: 등록 중 / 등록됨 / BMS-IR에 없어 운영자 등록이 필요함(404) / 노트 수 불일치(409) / 파일이 너무 큼(413) / 잠시 후 다시 시도(429, 503).
- 이전 서버(`PUT` 미지원)에는 기존 `422` 안내를 그대로 보인다.

## 9. 남용과 위험

| 위험 | 대응 |
| --- | --- |
| 가짜 노트 수로 등록 | BMS-IR의 값과 같아야만 등록 |
| 해시 짝 바꿔치기 | 서버가 파일에서 두 해시를 직접 계산 |
| BMS-IR 부하 | 곡당 조회 1회 + 음성 캐시 + 계정별·전역 하루 한도 + 분당 한도. BMS-IR의 분당 120회는 서버 IP 기준이며 Workers의 외부 IP는 다른 사용자와 공유될 수 있으므로 429는 `retry_later`로 처리 |
| 쓰레기 파일 업로드 | 로그인 필요, 크기 상한, 해시 불일치는 즉시 거부, 저장하지 않음 |
| 계정을 많이 만들어 한도 우회 | 전역 하루 한도, 가입은 기존 IP·계정별 제한 |
| BMS-IR 값 자체가 틀림 | BMS-IR도 사용자 제출 데이터라 공식 값은 아님. 운영자가 고칠 수 있음(아래) |
| CN·HCN | `judgementNoteCount`가 롱노트를 2로 세므로 BMS-IR와 대개 불일치해 자동 탈락. 우연히 일치하고 HCN이면 `combo_limit`이 노트 수로 잡혀 정상 풀콤보가 거부될 수 있다. 서버는 파일을 파싱하지 않으므로 **클라이언트의 HCN 제외가 유일한 방어**이며 남는 위험이다 |
| 채보 파일의 취급 | 서버는 해시만 계산하고 즉시 버린다. README에 명시한다 |

## 10. 운영자 절차

- 자동 등록 행은 `source='bms-ir'`다. 값이 틀렸다면 `UPDATE ir_charts SET notes=?, source='operator' WHERE chart_hash=?`로 고친다. `ir_plays`가 `ir_charts`를 참조하므로 점수가 있는 행은 지울 수 없다.
- `Register-Charts.ps1`은 `ON CONFLICT DO NOTHING`이라 틀린 자동 행을 고치지 못한다. `source='bms-ir'` 행만 덮어쓰는 옵션을 추가할지 결정이 필요하다.
- 요청 목록(7장)에서 요청이 많은 채보만 골라 기존 도구로 수동 등록한다.

## 11. 구현 전에 확인해야 할 것 (미검증)

1. **Worker의 MD5.** ✅ 확인됨(2026-12-09): `crypto.subtle.digest("MD5")`가 `wrangler dev` 4.171.1에서 `compatibility_flags` 없이 동작한다. 이때 `fetch`의 `redirect: "error"`는 `fetch_redirect_error` 플래그가 없어 예외가 나므로 `redirect: "manual"`을 쓰고 3xx는 `ok`가 아닌 응답으로 거부한다. 로컬 `wrangler dev`는 운영 엣지의 CPU 시간을 보증하지 않는다(2번).
2. **무료 플랜 CPU 10ms.** 업로드 한 건을 두 번 해시해도 들어가야 한다. 운영 배포 전에 측정한다(README의 PBKDF2 항목과 같은 방식).
3. **크기 상한.** 이 PC의 `Documents\BMS` 371개 파일 기준: 중앙값 83 KiB, 90% 141 KiB, 99% 2.6 MiB. 256 KiB를 넘는 파일이 7.0%, 1 MiB를 넘는 파일이 6.5%이고 분포가 두 덩어리다. **초기 상한은 256 KiB**(이 라이브러리의 약 93%)로 잡고, 측정 후 올린다. 넘는 채보는 수동 등록으로 넘어간다.
4. **표본 확대.** 노트 수 비교는 30곡이다. 구현 전후로 100곡 이상, 특히 CN·HCN이 섞인 곡을 확인한다.
5. **BMS-IR 이용.** 약관에 서버 이용 조항이 없으므로, 운영 전에 운영자에게 알릴지 결정한다.

## 12. 테스트 계획

`tools/ir/cloudflare/test_api.py`에 로컬 BMS-IR 스텁(`CHART_SOURCE_URL`)을 붙여 다음을 확인한다.

- 일치하는 채보 → 등록 후 점수 제출 성공, 재전송은 멱등
- `found: false`와 노트 수 불일치 → 404, 409, 음성 캐시로 두 번째 요청은 조회 없음
- 본문과 경로의 해시 불일치 → 400, 상한 초과 → 413
- 이미 등록된 채보 → 조회 없이 200, 노트 수가 다르면 409
- BMS-IR 429, 503, 시간 초과, 깨진 응답 → 503이고 캐시되지 않음
- 계정별·전역 하루 한도 → 429, 운영자 등록 행은 덮어쓰이지 않음
- 클라이언트는 빌드 확인과 등록 가능 여부 함수 점검만 한다 (GUI 테스트 제외).

## 13. 배포 순서 (운영자 승인 필요)

1. 구현과 로컬 테스트 (마이그레이션 0002를 로컬 D1에서 먼저 확인)
2. 운영 D1을 내보내 보관한 뒤 마이그레이션 0002 적용
3. 새 Worker 배포. 이전 클라이언트는 영향이 없다.
4. 클라이언트 배포. 새 클라이언트가 이전 서버를 만나면 기존 안내로 되돌아간다.

## 14. 결정이 필요한 항목

1. 채보 파일 업로드(해시 증명)를 쓴다 — 권장. 쓰지 않으면 해시 짝 바꿔치기 위험이 남는다.
2. 한도 값(계정 30건/일, 전역 2,000건/일, 음성 캐시 24시간·7일)과 초기 크기 상한 256 KiB.
3. F11 창의 안내 문구만 둘지, 설정으로 끌 수 있게 할지.
4. `Register-Charts.ps1`이 자동 등록 행을 덮어쓰게 할지.
5. BMS-IR 운영자에게 사전에 알릴지.

## 15. BMS Search 폴백 (2026-12-09 추가)

BMS-IR이 모르는 채보는 BMS Search에서 다시 찾는다. 4장의 "BMS Search 우선" 가정과 달리 순서는 **BMS-IR → BMS Search**다. BMS-IR은 MD5로만, BMS Search는 SHA-256으로 조회한다.

- 경로: `GET https://api.bmssearch.net/v1/patterns/sha256/<SHA-256>`. 있으면 `200`과 `totalNotes`, `file.hashSha256`, `file.hashMd5`, 모르면 `404 {"message":"Not Found"}`. 인증과 속도 제한 헤더는 없다. Heroku 위의 비공식 공개 API이고 문서는 찾지 못했다.
- 측정(`Documents\BMS` 무작위 60개, Soluthm 노트 수와 비교): BMS-IR 57개 발견·57개 일치, BMS Search 45개 발견·45개 일치, 둘 다 없는 채보 0개. BMS Search만 아는 채보가 3개(5%) 있어 폴백이 그만큼 더한다.
- 신뢰 조건: BMS Search 응답의 `file.hashSha256`과 `file.hashMd5`가 올라온 파일의 값과 같아야 한다. 아니면 "답 없음"으로 본다.
- 판정: BMS-IR이 찾으면 그 값으로 결정하고 BMS Search는 묻지 않는다. 둘 다 "모른다"고 답했을 때만 `chart_unknown`을 기억하고, 한쪽이 답하지 못하고 다른 쪽이 못 찾으면 `retry_later`(기억·차감 없음).
- 저장: `ir_charts.source`의 CHECK는 0002에서 고정돼 있어 `'bms-ir'`(서버 등록)을 유지하고, 확인한 서비스는 0003의 `verified_by`(`bms-ir`/`bms-search`)에 둔다.
- 위험: BMS Search는 약관·속도 제한이 공개돼 있지 않다. 계정·서버 일일 한도가 두 서비스의 호출 상한을 함께 제한한다(등록 1건당 최대 2회 호출).
