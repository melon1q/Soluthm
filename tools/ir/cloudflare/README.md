# Soluthm IR · Cloudflare Workers + D1

## 게임에서 사용

선곡 또는 결과 화면 오른쪽 위 **IR (F11)**을 클릭하거나 **F11**을 누릅니다. 서버의 HTTPS 주소와 계정 이름, 비밀번호를 입력해 회원가입하거나 로그인합니다. 이름은 영문 소문자·숫자·밑줄 3~24자, 비밀번호는 유니코드 15자 이상 및 UTF-8 256바이트 이하입니다. 세션은 발급 후 24시간 동안 유효하고, 로그아웃하면 해당 세션이 즉시 만료됩니다.

로그인이나 회원가입에 성공하면 beatoraja처럼 계정을 게임 설정(`keybindings.ini`의 `[InternetRanking]`)에 저장하고, **게임을 시작할 때마다 자동으로 로그인**합니다.

- 서버 주소와 계정 이름은 그대로, 비밀번호는 Windows DPAPI로 암호화해 저장합니다. 같은 PC의 같은 Windows 계정에서만 풀 수 있고, 파일의 서버 주소나 이름을 바꾸면 풀리지 않습니다. 같은 Windows 계정에서 실행되는 다른 프로그램까지 막지는 못합니다. 공용 PC에서는 사용 후 **로그아웃**하세요.
- 세션 토큰은 파일에 기록하지 않습니다. 실행 중에 세션이 만료되면 저장한 계정으로 다시 로그인합니다(5분에 한 번 이하).
- **로그아웃**하거나 다른 서버 주소로 요청하면 저장한 비밀번호를 지웁니다. 계정 이름은 다음 입력을 위해 남깁니다.
- 자동 로그인에 실패하면 로그아웃 상태로 실행하고 F11 창에 이유를 표시합니다. 비밀번호 칸을 비운 채 **로그인**을 누르면 저장한 비밀번호로 다시 시도합니다.

- **순위**는 채보별 상위 20명과 내 순위를 표시합니다. EX SCORE 동점은 공동 순위입니다. 같은 사람의 EX SCORE 동점 기록은 정확도 점수가 높은 것을 우선합니다.
- **이번 결과 제출**은 일반 플레이의 결과 화면에서 사용할 수 있습니다. EX SCORE, 클리어 램프, 최대 콤보의 최고 기록은 각각 독립적으로 갱신합니다.
- **제출 대상**은 NORMAL 판정 프로파일의 일반 플레이입니다. 판정 자동 조정은 **실시간(Realtime)**을 포함해 모두 제출할 수 있습니다. 연습·오토플레이·리플레이·코스·어시스트·배속 변경·중도 포기와 LN 모드 지정·지뢰 제거·LEGACY NOTE·트레이너를 쓴 플레이, BATTLE은 제출하지 않습니다.
- 결과에서 조회하거나 제출하면 **IR (F11)**에 내 채보 순위가 표시됩니다. 제출 성공 시에는 제출 상태도 표시됩니다. LR2와 Beatoraja 스킨은 선곡·결과 화면의 IR 번호에서, Soluthm 스킨은 `result.irRank`에서 같은 값을 읽습니다. 순위를 모를 때는 값이 비어 있습니다.
- 로그인 중에는 LR2/Beatoraja 선곡 화면에서 선택이 잠시 멈춘 채보와 결과 화면의 순위를 자동으로 조회합니다(채보 식별값과 노트 수만 보냅니다). 점수 제출은 **설정 › Player › 기록 자동 제출**(끔·항상·클리어 시·기록 갱신 시)을 켠 경우에만 자동이며, 제출 대상은 F11 제출과 같습니다. 지원 번호는 [LR2](../../../docs/Lr2SkinCompatibility.md)·[Beatoraja](../../../docs/BeatorajaSkinSupport.md) 문서의 "인터넷 랭킹"을 참고하세요.
- **내 기록**은 이 채보의 최근 플레이 20개를 UTC로 표시합니다.
- 라이벌 이름을 입력해 추가하거나 삭제하고, **라이벌 비교**에서 채보별 최고 기록을 확인합니다. 계정당 최대 20명을 등록할 수 있습니다.
- 기존 Python v1 서버를 계속 이용할 때는 계정 이름을 비우고 비밀번호 칸에 참가 토큰을 넣어 순위 조회나 결과 제출을 누릅니다. v1 서버의 운영 방법은 [기존 IR 문서](../../../docs/InternetRanking.md)를 참고하세요.

## 미등록 채보 자동 등록

운영자가 등록하지 않은 채보를 결과 화면에서 제출하면(`422 chart_not_registered`) 게임이 채보 파일을 서버에 보내 등록하고 같은 제출을 다시 보냅니다. 설계와 판단 근거는 [IrChartAutoRegistration.md](../../../docs/IrChartAutoRegistration.md)입니다.

- 서버는 올라온 바이트의 SHA-256이 경로의 해시와 같은지 확인하고, MD5를 계산해 BMS-IR 공개 API에 노트 수를 묻습니다. BMS-IR이 모르는 채보는 BMS Search(`api.bmssearch.net`, SHA-256 조회)에 다시 묻고, 응답의 파일 해시 두 개가 이 파일과 같아야 인정합니다. 서비스가 알려 준 노트 수가 클라이언트 값과 같을 때만 등록하며, 확인한 서비스는 `verified_by`(`bms-ir`/`bms-search`)에 남습니다. 한쪽이 답하지 못하고 다른 쪽이 못 찾았으면 `503`이고 기억하지 않습니다. 파일 바이트는 해시 계산 뒤 버리며 저장하지 않습니다.
- 대상은 `.bms/.bme/.bml/.pms`입니다. bmson, RANDOM 분기, HCN 채보와 256 KiB를 넘는 파일은 운영자가 등록합니다. 운영자가 등록한 행은 덮어쓰지 않습니다.
- BMS-IR에 없거나(24시간) 노트 수가 다른(7일) 채보는 `ir_chart_requests`에 기억해 다시 묻지 않고, 조회가 실패하면 기억하지 않고 쿼터도 돌려줍니다. 계정당 하루 30건, 서버 전체 하루 2,000건이 `ir_chart_quota`에 기록됩니다.
- `PUT /v2/charts/<hash>/<notes>`: `Content-Type: application/octet-stream` 본문. 성공 `200 {registered, source, notes}`, 오류 `404 chart_unknown`, `409 notes_mismatch|notes_conflict`, `413 chart_too_large`, `400 file_mismatch|invalid_chart`, `429 quota_exceeded|rate_limited`, `503 retry_later|auto_registration_unavailable`.
- 운영 설정: `wrangler.production.toml`에도 `LOOKUP_LIMIT` 레이트 리밋 바인딩(`wrangler.toml` 참고)을 추가해야 하며 없으면 `503`으로 닫힙니다. `0003_ir_chart_verified_by.sql`도 마이그레이션해야 합니다. 선택 변수는 `CHART_SOURCE_URL`, `SEARCH_SOURCE_URL`, `MAX_CHART_BYTES`, `QUOTA_USER`, `QUOTA_GLOBAL`입니다. `0002_ir_chart_auto_registration.sql`을 마이그레이션해야 합니다.
- 잘못 등록된 채보는 `UPDATE ir_charts SET notes=?, source='operator', verified_by=NULL WHERE chart_hash=?`로 고칩니다.

## 로컬 검증

Node.js, Wrangler 4.171.1, Python 3.10 이상이 필요합니다. 이 폴더에서 아래 명령을 실행합니다. `.wrangler/ir-test`는 전용 테스트 DB입니다. 로컬 pepper 예시는 이 테스트에서만 사용합니다.

```sh
npx --yes wrangler@4.171.1 d1 migrations apply DB --local --persist-to .wrangler/ir-test
npx --yes wrangler@4.171.1 d1 execute DB --local --persist-to .wrangler/ir-test --file test_fixture.sql
npx --yes wrangler@4.171.1 dev --ip 127.0.0.1 --port 8787 --persist-to .wrangler/ir-test --var PASSWORD_PEPPER:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef
```

자동 등록 테스트는 `dev` 명령에 `--var CHART_SOURCE_URL:http://127.0.0.1:8788/chart.json --var SEARCH_SOURCE_URL:http://127.0.0.1:8788/search --var MAX_CHART_BYTES:2048 --var QUOTA_USER:4`를 더해 실행해야 합니다(스텁 BMS-IR 서버는 테스트가 8788 포트에 띄웁니다). 다른 터미널에서 `python test_api.py --port 8787`을 실행합니다. 테스트 DB의 계정과 기록은 다음 실행 때도 남으므로 운영 데이터베이스에 이 테스트를 연결하지 마세요. 반복 실행할 때는 60초 제한 창이 지나도록 기다리거나 새 로컬 상태 경로를 사용하세요.

## 운영 DB 연결 순서

1. 기존 Worker와 D1의 바인딩, 스키마, 마이그레이션 이력을 확인하고 D1을 내보내 보관합니다. 운영 DB 복제본에서 먼저 적용합니다. `0001_ir_accounts.sql`은 `ir_*` 테이블, 인덱스, 트리거만 추가합니다. 같은 이름이 이미 있으면 실패하도록 구성했습니다. 기존 테이블의 레코드는 유지되며, 기존 점수나 토큰을 v2 계정으로 자동 연결하지 않습니다. 실제 스키마와 계정 소유권이 확인되면 데이터 이관을 별도 결정합니다.
2. `wrangler.toml`을 `wrangler.production.toml`로 복사해서 실제 D1 이름과 ID를 넣습니다. 기존 Worker에 덮어쓰기 전에 v1 호출자와의 호환성을 확인합니다. 새 Worker의 v2 API는 v1 라우트를 제공하지 않으므로 기존 URL이 필요하면 기존 Worker를 유지합니다.
3. 32바이트 난수를 64자리 소문자 hex로 만들어 Cloudflare Worker의 `PASSWORD_PEPPER` 시크릿에 보관합니다. 저장소나 클라이언트에 넣지 않습니다. 로그인 및 가입 해시에 필요하므로 복구 가능한 저장소에 보관합니다. 값을 교체하면 기존 비밀번호를 검증할 수 없습니다.
4. 운영자의 승인 후에만 `wrangler d1 migrations apply DB --remote --config wrangler.production.toml`을 적용합니다. 아래 규격으로 채보를 등록하고, 승인된 Worker 환경에서 `wrangler deploy --config wrangler.production.toml`을 사용합니다.

## 채보 키와 점수 검증

Windows에서 채보 폴더를 일괄 등록하려면 저장소 루트에서 도구를 먼저 빌드합니다. 파일 하나를 지정하거나 폴더와 그 하위 폴더를 함께 검색할 수 있습니다. 채보 파일은 PC에서 파싱하며, D1에는 해시와 판정 노트 수만 보냅니다. 이미 등록된 해시는 그대로 둡니다.

```powershell
cmake --build Build-Release --config Release --target SoluthmIRChartCatalog
.\tools\ir\cloudflare\Register-Charts.ps1 -Path 'C:\BMS\Song Folder'
.\tools\ir\cloudflare\Register-Charts.ps1 -Path 'C:\BMS\Song Folder' -Mode Remote
```

첫 등록 명령은 미리보기입니다. `-Mode Remote`는 `wrangler.production.toml`을 사용하므로 운영 변경을 승인받은 후 실행합니다. `-Mode Local`로 검증할 때는 먼저 이 폴더의 Wrangler에서 `d1 migrations apply DB --local --persist-to .wrangler/ir-import`를 실행합니다. 분기별 등록이 필요한 RANDOM 채보와 별도 콤보 상한이 필요한 HCN 채보는 파일 이름과 이유를 표시하고 건너뜁니다.

- 일반 채보의 키는 **원본 파일 바이트의 SHA-256 소문자 hex**입니다. MD5는 난이도표 등 다른 기능에서 쓰이며 IR 키에는 사용하지 않습니다.
- `RANDOM` 분기가 실행된 채보의 키는 `원본SHA256:선택값1:선택값2:…` ASCII 문자열을 다시 SHA-256으로 해싱한 값입니다. 원본 SHA-256의 바이너리 다이제스트 대신 64자리 소문자 문자열을 사용합니다.
- 운영자는 해당 분기의 Soluthm 판정 대상 노트 수를 확인해 `INSERT INTO ir_charts(chart_hash,notes) VALUES (...)`으로 등록합니다. HCN 몸통 틱으로 콤보가 노트 수를 초과할 수 있는 채보는 틱을 포함한 최대값을 `combo_limit`에 따로 설정합니다. 등록 여부와 노트 수를 서버가 검사합니다. 게이지 소진으로 실패한 일반 플레이는 미판정 노트가 있어도 제출할 수 있습니다.
- 일반 노트는 2단위, 롱노트 헤드·릴리스는 각각 1단위입니다. 서버는 PGREAT/GREAT/GOOD/BAD/POOR 단위 수로 EX SCORE와 정확도를 재계산해 요청값을 대조하고, 총량·램프·최대 콤보의 범위 및 풀콤보/퍼펙트 조건을 검사합니다. 한 플레이의 식별값은 계정 내에서 중복 등록을 막습니다. 충돌하는 제출값은 거부합니다.
- 램프 값은 FAIL=1, ASSIST EASY=2, EASY=3, NORMAL=4, HARD=5, EX HARD=6, FULL COMBO=7, PERFECT=8입니다. 램프별 게이지 진행이나 판정 시각은 재현하지 않습니다. 변조 클라이언트가 내부적으로 일관된 집계를 보내는 경우까지 검증하려면 리플레이 및 실제 채보를 사용한 서버 판정이 필요합니다.

## v2 요청

모든 보호 라우트는 `Authorization: Bearer <token>`을 사용합니다. JSON 요청의 `Content-Type`은 `application/json`입니다. 아래 `<chart>`는 `<hash>/<notes>`입니다.

| 요청 | 데이터 |
| --- | --- |
| `POST /v2/register`, `POST /v2/login` | `alias`, `password`를 받아 `token`, `expires_at`(UTC Unix 초)을 반환 |
| `POST /v2/logout` | 현재 토큰을 폐기 |
| `GET /v2/leaderboard/<chart>` | `top`, `own` 순위 |
| `POST /v2/leaderboard/<chart>` | `attempt`(32자리 소문자 hex), `ex_score`, `accuracy_score`, `lamp`, `combo`, `units` |
| `GET /v2/history/<chart>?before=<id>` | 내 기록 `plays`, 다음 페이지용 `next_before`. 첫 페이지는 `before` 생략 |
| `PUT /v2/rivals/<alias>`, `DELETE /v2/rivals/<alias>` | 라이벌 추가 및 삭제 |
| `GET /v2/rivals/<chart>` | 라이벌 목록과 해당 채보의 최고 기록, 내 최고 기록 |

## 무료 플랜 및 보안 한계

- 요청은 IP당 분당 120회, 인증은 IP 및 계정 이름별 분당 6회, 보호된 쓰기는 계정당 분당 12회 제한합니다. Workers의 제한 카운터는 위치별 근사값입니다. D1 매 요청 카운터 저장이 필요 없습니다. [Cloudflare Rate Limiting](https://developers.cloudflare.com/workers/runtime-apis/bindings/rate-limit/)
- 비밀번호는 서버 pepper로 HMAC 처리한 뒤 계정별 임의 salt를 사용하는 PBKDF2-HMAC-SHA256 100,000회로 해싱합니다. 세션에는 256비트 난수를 사용하며, D1에는 토큰의 SHA-256과 만료 시각만 저장합니다. SQL은 바인딩 매개변수를 사용합니다.
- Free 플랜의 HTTP CPU 예산은 10ms입니다. 로컬 Wrangler는 운영 엣지의 비밀번호 계산 CPU 예산을 입증하지 못합니다. 배포 승인 뒤 운영 전 테스트 환경에서 인증 경로를 측정해야 합니다. [Workers 한도](https://developers.cloudflare.com/workers/platform/limits/)
- 플레이 기록과 인덱스는 D1 무료 플랜의 일별 쓰기·읽기 및 DB 용량을 사용합니다. 특히 내 순위 계산은 더 높은 점수의 인덱스 항목을 읽습니다. 대규모 공개 운영에 필요한 기록 보존 정책, 관리 화면, 계정 복구, 다중 위치 전역 제한은 구현 범위에 포함되지 않습니다. [D1 한도](https://developers.cloudflare.com/d1/platform/limits/) · [D1 무료 요금](https://developers.cloudflare.com/workers/platform/pricing/#d1)
