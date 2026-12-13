# CLAUDE.md

Claude Code용 진입 문서. **공통 지침의 단일 기준은 [`AGENTS.md`](AGENTS.md)이며, 작업 전에 반드시 읽고 따른다.** 이 파일은 AGENTS.md의 내용을 반복하지 않고 Claude Code에 필요한 보충만 담는다. 두 문서가 다르면 AGENTS.md가 우선한다.

@AGENTS.md

## 빠른 참조 (규칙 본문은 AGENTS.md)

- 프로젝트: Windows 전용 C++20 BMS 플레이어 Soluthm, 메인 타깃 `BmsPlayer` → `Build-Release/Release/Soluthm.exe`.
- 검증: 테스트 최소화 규칙(AGENTS.md §2)이 모든 검증 지침보다 우선한다. 기본 확인은 `BmsPlayer` Release 빌드, 그 외 관련 테스트 1~2개를 한 번씩.
- 스킨 독자 확장은 beatoraja 형식의 `soluthm` 블록에서 이름으로만(AGENTS.md §5).
- 성능 비교·메모리 상한 규칙은 AGENTS.md §6.
- 상세 사양은 `docs/`(입구 `docs/Soluthm-Project-Guide.md`).

## Claude Code 보충

- 응답·요약·커밋 설명은 한국어로 쓰고, 설명은 요약부터 시작한다.
- 이 클라우드 환경은 Linux 컨테이너라 MSVC 빌드와 Windows 테스트를 실행할 수 없다. 그 경우 실행하지 못한 검증을 그대로 보고한다.
- 최종 보고 끝에 `[머지 필요함]` 또는 `[머지 완료]`를 표시한다(AGENTS.md §2).
