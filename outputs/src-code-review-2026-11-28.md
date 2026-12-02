# SevenMania src 파일별 코드 리뷰

2026-11-28 작업 트리 기준 · 총 207개 · 파일별 동일 가중 평균 **8.22/10**

10점은 파일의 역할 안에서 정확성, 불필요한 연산·할당, 변경 용이성, 인터페이스와 헤더 의존성 모두에 지적할 부분이 없는 경우다. 9점대는 범위와 계약이 명확한 코드, 8점대는 국소적인 개선 여지가 있는 코드, 7점대는 변경 비용이나 반복 비용이 큰 코드, 6점대는 구체적인 동작 문제 또는 넓은 결합이 있는 코드로 평가했다. 점수는 리뷰 판단이며 성능 수치는 측정하지 않았다. 작은 파일과 핵심 엔진에 동일한 가중치를 주므로 평균은 파일 분포를 요약하는 값이다.

C++ 구현 27개, 헤더 147개, 인라인 구현 29개, C 및 HLSL 각 1개를 검토했다. 리소스 스크립트와 매니페스트 각 1개는 선언의 명확성과 범위로 평가했다. 인라인 구현은 실제 호스트에 포함되는 방식으로 평가했다.

## 검증한 사항

- **LR2 설정 저장** — 비어 있지 않은 임시 디렉터리를 저장 대상 경로로 지정해 교체 실패를 유도했다. 대상이 디렉터리로 남고 임시 파일이 삭제됐는데도 `saveSkinChoices`가 true를 반환했다. [저장 구현](../src/skin/lr2/Lr2SkinConfig.h)에서 rename과 정리에 같은 error_code를 사용하고, [설정 화면](../src/Lr2SkinSettings.inl)이 반환값을 저장 결과로 사용한다. 교체 실패 분기에서 정리 후 false를 반환하면 두 결과를 구분할 수 있다.
- **준비 화면의 DP 노트** — [PlayPreview.h](../src/PlayPreview.h)와 [PlayPreviewRender.inl](../src/PlayPreviewRender.inl)에서 추출과 출력 모두 0~7번 레인으로 제한된다. 두 번째 플레이어 쪽에만 첫 노트가 있으면 첫 화음이 비거나 나중의 1P 노트로 바뀔 수 있다. 코드 경로를 확인했으며 실제 화면 재생은 수행하지 않았다.
- **헤더 독립성** — 헤더 147개를 각각 별도의 번역 단위에서 첫 include로 놓고 MSVC x64, C++20, /Zs로 검사했다. 검사 구성에서 144개 통과, 3개 실패였다. PlayPreview.h는 표준 타입과 Chart 선언, SongIntroOverlay.h는 Windows·Direct2D·WRL 등 선행 선언, PlaybackLoadJob.h는 GetEnvironmentVariableW 선언에 의존한다. 이 검사는 한 구성에 대한 문법 검사이며 링크·전체 빌드·게임플레이 검증은 포함하지 않는다.
- **스킨 이미지 로딩** — [SkinRasterImage.h](../src/SkinRasterImage.h)는 LockBits 뒤에 벡터를 할당해 할당 예외 시 UnlockBits에 도달하지 않는다. 정상 경로에서도 행 복사 후 [TurntableImage.h](../src/TurntableImage.h)의 setPixels가 다시 복사한다. 잠금 해제를 수명에 묶고 완성 버퍼를 이동하면 두 지점을 함께 개선할 수 있다.

## src (166개)

| 파일 | 점수 / 10 | 평가 근거 |
|---|---:|---|
| [AccuracyLimit.h](../src/AccuracyLimit.h) | 9.5 | 경계에서 GREAT를 허용하는 규칙이 작은 판정 함수에 명시돼 있다. |
| [AsyncBgaRaster.h](../src/AsyncBgaRaster.h) | 8.5 | UI 표시 캐시와 디코딩 캐시의 소유자를 구분했다. 요청 교체와 작업 종료가 겹칠 때의 순서를 읽어야 한다. |
| [AsyncVideoBga.h](../src/AsyncVideoBga.h) | 8.5 | 디코딩과 프레임 통계의 스레드 경계가 분명하다. 공유 상태 전이가 여러 메서드에 걸친다. |
| [AudioEngine.cpp](../src/AudioEngine.cpp) | 7.0 | 디코더·출력 장치·믹서 작업 루프가 한 구현에 있다. 버퍼 문제를 추적할 때 장치 수명과 믹싱 상태를 함께 봐야 한다. |
| [AudioEngine.h](../src/AudioEngine.h) | 7.5 | 공개 인터페이스에서 재생 기능을 파악할 수 있으나 출력 및 작업 스레드의 구현 상태까지 헤더에 실려 있다. |
| [AudioPositionClock.h](../src/AudioPositionClock.h) | 9.5 | 보정 속도와 선행 한도를 제한하고 마지막 반환값으로 단조 증가를 보장한다. 탐색 후에는 호출자가 reset해야 한다. |
| [AutoPlay.h](../src/AutoPlay.h) | 9.0 | 이벤트 생성과 순차 소비 커서를 분리해 재생 시 이미 처리한 노트를 다시 찾을 필요가 없다. |
| [BgaChartSnapshot.h](../src/BgaChartSnapshot.h) | 9.5 | 작업자가 쓸 BGA 데이터만 복사하고 읽기 전용으로 전달한다. 대형 차트에서 음표 전체 복사를 피하는 구조다. |
| [BgaRaster.h](../src/BgaRaster.h) | 8.0 | 디코딩·크기 조정 결과를 재사용한다. 이미지 준비와 픽셀 합성 구현이 한 헤더에 모여 있다. |
| [BgaSourceImage.h](../src/BgaSourceImage.h) | 9.5 | 원본 해상도 이미지를 전달해 GPU 업로드량을 줄일 수 있다. 데이터 표현이 작고 용도가 분명하다. |
| [BgaSwitchState.h](../src/BgaSwitchState.h) | 9.0 | BGA 전환 상태를 독립적으로 다뤄 렌더러 없이도 전환 규칙을 읽을 수 있다. |
| [BgaTimeline.h](../src/BgaTimeline.h) | 8.0 | 영상 시작 시각의 우선순위가 잘 설명돼 있다. bgaTimelineSeconds를 반복 호출하면 시작 이벤트 탐색도 반복된다. |
| [BgaVideoLayers.h](../src/BgaVideoLayers.h) | 8.5 | 하나의 스케줄러가 리더를 소유한다. 레이어별 요청과 결과의 수명은 함께 추적해야 한다. |
| [BmsControlFlow.h](../src/BmsControlFlow.h) | 8.5 | 제어 지시문을 에셋 해석 전에 처리해 비활성 분기의 영향 범위를 줄였다. |
| [BmsParser.cpp](../src/BmsParser.cpp) | 7.0 | 원시 오브젝트를 구분하는 구조는 좋다. 지시문 해석부터 타이밍·노트 생성까지 결합돼 변경 영향이 넓다. |
| [BmsParser.h](../src/BmsParser.h) | 7.5 | 캐시와 Rust가 공유하는 모드 값의 계약을 기록했다. Chart와 파서 선언을 함께 둬 데이터만 필요한 호출자도 둘에 의존한다. |
| [BmsText.h](../src/BmsText.h) | 8.5 | 문자 인코딩 판별을 한곳에 모았다. Windows 문자 변환 경로가 헤더에 노출된다. |
| [BmsonParser.h](../src/BmsonParser.h) | 7.0 | BMSON 해석 구현을 헤더에 두고 여러 필드 변환을 밀집시켰다. 형식별 오류 처리를 따로 검토하기 어렵다. |
| [BrowseBackdrop.h](../src/BrowseBackdrop.h) | 8.0 | 배경 처리를 전용 객체로 묶었다. 비트맵 수명과 그리기 상태를 같이 점검해야 한다. |
| [ChartHash.h](../src/ChartHash.h) | 8.0 | 큰 입력을 BCrypt의 길이 한도에 맞춰 나눈다. 각 다이제스트 계산에서 공급자를 열고 닫는다. |
| [ChartOptions.h](../src/ChartOptions.h) | 8.0 | 옵션 해석과 노트 변환 규칙이 명시적이다. 시각 효과 수치와 차트 변경 로직이 같은 헤더에 있다. |
| [ChartOrdering.h](../src/ChartOrdering.h) | 7.5 | 플레이 레벨의 전체 문자열과 유한성을 검증한다. 비교 한 번마다 양쪽 문자열에 stod를 적용해 정렬에서 변환을 반복한다. |
| [ChartRules.h](../src/ChartRules.h) | 8.0 | 공통 차트 규칙을 재사용한다. 에셋 조회와 게이지·레인 규칙의 변경 이유가 서로 다르다. |
| [CompositionPresenter.h](../src/CompositionPresenter.h) | 7.0 | GPU 합성과 리소스를 한 객체가 소유한다. 장치 초기화·업로드·그리기의 큰 구현이 헤더에 있어 수정 영향이 넓다. |
| [ControllerDevice.h](../src/ControllerDevice.h) | 8.0 | 장치 조회와 입력 처리를 캡슐화했다. 플랫폼 API와 상태 변환이 헤더에 결합돼 있다. |
| [ControllerDialog.h](../src/ControllerDialog.h) | 7.5 | 컨트롤러 설정만 다루지만 창 메시지 처리와 설정 모델 변경이 함께 들어 있다. |
| [ControllerModel.h](../src/ControllerModel.h) | 9.0 | 레인 번호의 의미를 명시하고 장치와 독립적인 상태 표현을 제공한다. |
| [DifficultyTable.h](../src/DifficultyTable.h) | 8.0 | 테이블과 엔트리를 별도 타입으로 다룬다. 형식 해석과 조회 규칙이 같은 헤더에 있다. |
| [DifficultyTableFetch.h](../src/DifficultyTableFetch.h) | 7.5 | 네트워크 요청을 분리했으나 WinHTTP 처리와 테이블 해석이 이어져 실패 단계를 구별하는 비용이 있다. |
| [DifficultyTableHost.inl](../src/DifficultyTableHost.inl) | 7.5 | 표시 이름·레벨 변환 함수는 작다. 결과 반영은 선택 화면 상태와 결합돼 있다. |
| [DifficultyTableSettings.inl](../src/DifficultyTableSettings.inl) | 8.0 | 추가·삭제·갱신 명령이 한곳에 있다. 페이지 컨트롤을 포함한 호스트 문맥을 알아야 한다. |
| [DirtyRect.h](../src/DirtyRect.h) | 9.0 | 전송할 픽셀 영역을 경계 상자로 축소한다. 변경이 적어도 차이를 찾는 비교 비용은 남는다. |
| [ExperimentProfile.h](../src/ExperimentProfile.h) | 9.0 | Tracy가 꺼지면 추적 매크로가 무연산으로 바뀐다. 선택적 계측의 의존성과 비용이 분명하다. |
| [ExperimentalAllocator.cpp](../src/ExperimentalAllocator.cpp) | 9.0 | 교체 대상 할당 경계를 주석으로 명시하고 실행 파일당 한 번만 정의한다. |
| [FontPolicy.h](../src/FontPolicy.h) | 8.5 | 레거시 이름 정규화를 재사용한다. 문자 필터와 대소문자 변환을 한 줄에 담고 조회할 때마다 임시 문자열을 만든다. |
| [FramePacer.h](../src/FramePacer.h) | 8.5 | 소수 프레임 주기를 보존하는 대기 방식을 명시했다. 실제 정확도는 타이머와 운영체제 스케줄링에 좌우된다. |
| [FrameRateSettings.h](../src/FrameRateSettings.h) | 9.0 | 허용 FPS와 설정 인덱스 변환이 모여 있다. 무제한 모드의 의미도 명시적이다. |
| [FrameStatistics.h](../src/FrameStatistics.h) | 9.0 | 프레임 간격은 고정 배열에 기록하고 백분위 계산 빈도를 제한한다. 인스턴스마다 큰 작업 배열을 확보한다. |
| [GameplayInput.inl](../src/GameplayInput.inl) | 7.5 | 자동·수동 입력의 공통 판정 경로가 있다. 누름·해제 시 여러 플레이 상태를 함께 변경한다. |
| [GameplayModePolicy.h](../src/GameplayModePolicy.h) | 9.0 | 지원 여부와 차단 사유를 같은 정책에 두어 화면별 규칙 차이를 줄였다. |
| [GameplayRender.inl](../src/GameplayRender.inl) | 6.5 | drawGameScreen 한 함수에 다수의 렌더 단계가 집중돼 있다. 레이어 변경 시 그리기 순서와 공유 상태를 넓게 확인해야 한다. |
| [GaugeAutoShift.h](../src/GaugeAutoShift.h) | 9.0 | 전환 모드를 명시하고 자동 게이지 전환을 독립적으로 다룬다. |
| [GaugeCompatibility.h](../src/GaugeCompatibility.h) | 8.5 | 호환 프로필과 게이지 종류를 구분한다. 외부 게임 기준 수치의 의미를 함께 알아야 수정할 수 있다. |
| [GaugeTrialOptions.h](../src/GaugeTrialOptions.h) | 8.5 | 입력 옵션과 적용 결과를 분리해 진단 설정의 효과를 추적하기 쉽다. |
| [GrooveGauge.h](../src/GrooveGauge.h) | 8.0 | 저장되는 모드 번호 호환성을 문서화했다. 여러 게이지의 정책과 상태 계산이 한 헤더에 모여 있다. |
| [HiSpeedFix.h](../src/HiSpeedFix.h) | 8.5 | 기준 BPM과 스크롤 위치 계산을 분리했다. 기준 선택 과정에서 차트 데이터 접근 비용을 고려해야 한다. |
| [HudFrameProbe.h](../src/HudFrameProbe.h) | 9.0 | 측정 구간에서 파일 입출력과 컨테이너 증가를 피하도록 기록 경로를 구성했다. |
| [HudTextStyle.h](../src/HudTextStyle.h) | 8.5 | 외곽선 그리기를 캐시 준비 단계로 옮길 수 있게 분리했다. GDI와 텍스트 정책이 연결돼 있다. |
| [HybridFrame.h](../src/HybridFrame.h) | 8.0 | 오염 영역을 화면 크기로 제한한다. 최대 세 개의 RECT를 반환할 때마다 vector를 구성하며 플레이어 합성 경로에서 호출된다. |
| [IndependentGauge.h](../src/IndependentGauge.h) | 8.5 | 한 뱅크가 아홉 게이지를 소유해 플레이어 객체 없이 갱신할 수 있다. 프로필별 수치 검증량은 크다. |
| [IndependentGaugeShift.h](../src/IndependentGaugeShift.h) | 9.0 | 게이지 선택·전환을 게이지 값 계산과 분리했다. |
| [JsonValue.h](../src/JsonValue.h) | 7.0 | 재귀 깊이와 입력 끝을 검사한다. 문자열 이스케이프 및 숫자 문법 처리가 한 줄에 밀집해 경계 검토가 어렵다. |
| [Judgement.h](../src/Judgement.h) | 9.0 | 판정 종류·프로필·시간창의 개념을 작은 타입으로 분리했다. |
| [KeyBeams.h](../src/KeyBeams.h) | 8.5 | 키빔 상태를 독립적으로 관리해 입력과 그리기 사이의 책임이 좁다. |
| [KeyConfigScreen.inl](../src/KeyConfigScreen.inl) | 7.0 | 키 설정 화면 흐름은 모여 있으나 장치 슬롯 지정과 창 제어를 한 구현에서 다룬다. |
| [KeyDeck.h](../src/KeyDeck.h) | 8.0 | 직접 픽셀을 그려 컨트롤러 패널을 구성한다. 디스크 운동과 패널 래스터 코드가 같은 헤더에 있다. |
| [KeyLaneMap.h](../src/KeyLaneMap.h) | 8.5 | 모드별 키·슬롯 매핑을 중앙화했다. 지원 모드 확장 시 여러 매핑 함수의 일치를 확인해야 한다. |
| [KeyModeFilter.h](../src/KeyModeFilter.h) | 8.0 | 키 모드 필터가 명시적이다. 난이도 필터와 곡 정렬 비교까지 같은 헤더에 둔다. |
| [KeyProfiles.h](../src/KeyProfiles.h) | 8.5 | 입력 프로필을 묶어 관리한다. 다른 레인 매핑 코드와 슬롯 번호 규약을 공유한다. |
| [LaneLayout.h](../src/LaneLayout.h) | 9.0 | 레이아웃 계산이 독립적이어서 모드별 위치를 확인하기 쉽다. |
| [LaneOption.h](../src/LaneOption.h) | 8.5 | 레인 옵션을 차트 준비 시 적용한다. 무작위 배치와 롱노트 대응 규칙을 함께 유지해야 한다. |
| [LaneSeparator.inl](../src/LaneSeparator.inl) | 9.0 | 플레이와 준비 화면이 할당 없는 구분선 그리기를 공유한다. |
| [LatestEffectRequest.h](../src/LatestEffectRequest.h) | 9.5 | 마지막 효과 요청만 유지하는 정책이 명확하고 불필요한 대기열을 만들지 않는다. |
| [Launcher.cpp](../src/Launcher.cpp) | 7.0 | 설정 필드·페이지·프로세스 실행을 함께 처리하며 긴 문장이 많아 오류 경로를 읽기 어렵다. |
| [LauncherSkinSettings.inl](../src/LauncherSkinSettings.inl) | 7.5 | 스킨 선택과 파일명 표시 변환을 제공한다. 저장값 인코딩과 UI 갱신이 결합돼 있다. |
| [LongNoteHold.h](../src/LongNoteHold.h) | 9.0 | 헤드 소비와 꼬리까지의 유지 상태를 구분해 롱노트 생명주기가 명확하다. |
| [LowLatency.h](../src/LowLatency.h) | 8.0 | 모드·상태·장치를 구분했다. 드라이버 대응 경로까지 헤더에 포함한다. |
| [Lr2FrameScale.h](../src/Lr2FrameScale.h) | 9.0 | 출력 배율과 필터 선택을 작은 타입과 계산으로 분리했다. |
| [Lr2Hybrid.hlsl](../src/Lr2Hybrid.hlsl) | 8.5 | 업스케일 셰이더를 별도 소스로 관리한다. 필터 비용과 최종 화질은 GPU 실측 대상이다. |
| [Lr2HybridUpscale.h](../src/Lr2HybridUpscale.h) | 8.0 | 셰이더 실행을 캡슐화했다. 장치 리소스와 필터 설정의 생명주기를 함께 읽어야 한다. |
| [Lr2SelectHost.inl](../src/Lr2SelectHost.inl) | 7.0 | 네이티브 목록을 선택 모델로 재사용한다. 패널·입력·표시 상태가 호스트 전역에 걸쳐 있다. |
| [Lr2SkinSettings.inl](../src/Lr2SkinSettings.inl) | 7.0 | 옵션·파일·오프셋을 처리하지만 화면 상태, 사용자 선택, 디스크 저장의 결합도가 높다. |
| [Lr2StartupSetup.inl](../src/Lr2StartupSetup.inl) | 8.0 | 최초 설정을 전용 창에 모았다. 창의 수명과 설정 완료 처리가 연결돼 있다. |
| [Main.cpp](../src/Main.cpp) | 6.0 | 20개의 .inl을 직접 포함한다. 앱 상태와 입력·스킨·재생 구현이 한 번역 단위를 공유해 각 조각의 의존성을 선언부만으로 파악하기 어렵다. |
| [Mpeg1Video.cpp](../src/Mpeg1Video.cpp) | 8.5 | 디코더 내부를 Impl로 숨기고 리셋·되감기 동작을 좁은 메서드로 제공한다. |
| [Mpeg1Video.h](../src/Mpeg1Video.h) | 9.0 | 선택적 디코더를 작은 인터페이스로 노출해 호출자가 디코더 내부에 의존할 필요가 없다. |
| [NoteEffects.h](../src/NoteEffects.h) | 8.5 | 효과 스프라이트와 그리기 범위가 작다. 픽셀 버퍼 계약은 호출부와 맞춰야 한다. |
| [OfficialJudgement.h](../src/OfficialJudgement.h) | 9.5 | 판정창 밖을 별도 결과로 표현해 입력 처리와 노트 소비 정책을 구분한다. |
| [PerformanceTrace.h](../src/PerformanceTrace.h) | 9.0 | 배포·프로파일 경로를 분리해 계측 비용을 제어한다. 조건부 컴파일별 동작을 따로 확인해야 한다. |
| [PitchStretch.h](../src/PitchStretch.h) | 8.5 | 음정 보존 처리를 오프라인 준비 단계로 분리했다. 품질과 준비 시간은 입력 오디오에 따라 측정해야 한다. |
| [PlayBgaViewport.inl](../src/PlayBgaViewport.inl) | 7.5 | 기본 뷰포트 대체는 명확하다. 사용자 뷰포트에서는 호출할 때 요소를 검색하고 전체 요소의 앵커를 다시 계산한다. |
| [PlayFeedback.h](../src/PlayFeedback.h) | 8.5 | 미리 로드한 프레임을 히트 효과에 재사용한다. 효과 준비와 출력 구현은 같은 헤더에 있다. |
| [PlayOutcome.h](../src/PlayOutcome.h) | 9.0 | 기록 제외 조건과 결과 표시 정책을 명시적으로 표현한다. |
| [PlayPreview.h](../src/PlayPreview.h) | 6.0 | 첫 화음을 찾는 두 순회 모두 lane < 8을 적용한다. DP 2P 노트를 제외해 첫 시각도 달라질 수 있다. 단독 include에서 chrono·array 등도 누락됐다. |
| [PlayPreviewRender.inl](../src/PlayPreviewRender.inl) | 6.5 | 구분선은 실제 레인 수를 사용하지만 Ctrl 미리보기 노트는 lane < 8로 그려 DP 2P 레인을 생략한다. |
| [PlayRecordStore.h](../src/PlayRecordStore.h) | 7.0 | 기록 형식과 저장소가 한 대형 헤더에 있다. 영속 형식 변경이 판정·클리어 상태 변환에도 영향을 준다. |
| [PlaybackFrame.inl](../src/PlaybackFrame.inl) | 8.0 | 프레임당 갱신을 한 진입점으로 모았다. 실제 변경되는 상태가 호스트 여러 곳에 있다. |
| [PlaybackGauge.h](../src/PlaybackGauge.h) | 9.0 | 재시작과 최초 실행이 같은 게이지 설정을 사용해 규칙 차이를 줄였다. |
| [PlaybackLoadJob.h](../src/PlaybackLoadJob.h) | 7.0 | 동시 작업을 하나로 제한한다. 단독 include 검사에서 GetEnvironmentVariableW 선언을 찾지 못했다. |
| [PlaybackLoadRuntime.inl](../src/PlaybackLoadRuntime.inl) | 8.0 | UI 결과 게시와 디코딩을 분리했다. 진단·준비 화면도 같은 호스트에 결합된다. |
| [PlaybackLoadState.h](../src/PlaybackLoadState.h) | 9.0 | 단계와 소유 스레드를 명시해 완료 메시지 전후의 상태를 읽기 쉽다. |
| [PlaybackLoadWorker.inl](../src/PlaybackLoadWorker.inl) | 8.5 | 작업 시작 경로를 한곳에 모았다. 결과 통지와 수명은 외부 호스트 상태에 의존한다. |
| [PlaybackLoading.inl](../src/PlaybackLoading.inl) | 7.5 | 준비·시작·완료 단계를 나눴으나 단계 간 공유 플레이 상태에 의존한다. |
| [PlaybackTransitions.inl](../src/PlaybackTransitions.inl) | 7.0 | 종료 연출·결과 이동·일시정지 입력이 함께 있어 상태 전환 하나의 영향을 좁히기 어렵다. |
| [PlayerLoop.inl](../src/PlayerLoop.inl) | 8.0 | 입력 처리와 프레임 진행의 순서를 한곳에서 볼 수 있다. 여러 화면 모드의 타이밍이 루프에 연결된다. |
| [PlayerStartup.inl](../src/PlayerStartup.inl) | 7.5 | 초기화 순서를 확인하기 쉽지만 여러 하위 시스템의 시작과 정리가 호스트에 집중된다. |
| [PlayerWindow.inl](../src/PlayerWindow.inl) | 6.5 | 많은 Win32 메시지가 한 디스패치 경로로 들어와 입력·설정·수명 관련 분기를 함께 검토해야 한다. |
| [PracticeMode.h](../src/PracticeMode.h) | 9.0 | 연습 모드의 범위와 상태를 한 객체에 모아 일반 재생과 분리했다. |
| [PracticePreview.h](../src/PracticePreview.h) | 8.5 | 차트를 한 번 해석한 뒤 구간별로 재사용한다. 비동기 결과와 화면 수명은 함께 추적해야 한다. |
| [PresentationDiagnostics.h](../src/PresentationDiagnostics.h) | 8.0 | 진단 설정·측정값·출력 형식이 분명하다. 프레임 분류와 보고서 쓰기가 같은 헤더에 있다. |
| [PreviewTiming.h](../src/PreviewTiming.h) | 8.5 | 고정 100칸 히스토그램으로 자동 구간을 고른다. 그룹 인덱스의 유효성은 호출자가 보장해야 한다. |
| [ReflexBackend.h](../src/ReflexBackend.h) | 8.5 | 시스템 디렉터리의 드라이버를 런타임에 로드해 선택 기능을 격리했다. 동적 함수 계약 유지 비용이 있다. |
| [ResolutionScale.h](../src/ResolutionScale.h) | 9.0 | 기준 해상도와 앵커 규칙을 중앙화해 좌표 계산 중복을 줄인다. |
| [ResultFade.h](../src/ResultFade.h) | 9.5 | 결과 연출의 시계를 판정·오디오 시계와 분리해 책임 범위가 명확하다. |
| [ResultScore.h](../src/ResultScore.h) | 9.0 | 결과 점수 산출을 화면 코드와 분리해 규칙을 검토하기 쉽다. |
| [RmlSettingsHost.cpp](../src/RmlSettingsHost.cpp) | 8.0 | 사용 가능 여부와 설정값 처리를 감쌌다. 활성·비활성 빌드 양쪽 구현의 일치를 유지해야 한다. |
| [RmlSettingsHost.h](../src/RmlSettingsHost.h) | 8.5 | 설정 UI 호출을 호스트 인터페이스로 감쌌다. 컨트롤 식별자와 값의 대응은 구현도 봐야 한다. |
| [RmlSongListRenderer.cpp](../src/RmlSongListRenderer.cpp) | 8.0 | 문자열 변환·이스케이프를 모았다. 행 구성과 애니메이션 갱신이 한 렌더러에 있다. |
| [RmlSongListRenderer.h](../src/RmlSongListRenderer.h) | 9.0 | 값 중심 행 모델이 네이티브 목록 선택과 표시를 분리한다. |
| [RmlUiRuntime.cpp](../src/RmlUiRuntime.cpp) | 8.5 | UI 스레드 확인을 런타임 경계에서 수행한다. 컨텍스트 초기화·종료 순서를 함께 관리해야 한다. |
| [RmlUiRuntime.h](../src/RmlUiRuntime.h) | 9.0 | 문서와 컨텍스트의 소유 관계 및 스레드 계약이 인터페이스에 명시돼 있다. |
| [RustBackend.cpp](../src/RustBackend.cpp) | 8.5 | ABI 버전·버퍼 범위·소유권을 확인한다. 바이트 해석과 폴백 분기가 밀집돼 있다. |
| [RustBackend.h](../src/RustBackend.h) | 9.0 | 검증용 전환 시점을 명시하고 Rust 사용 경계를 작은 API로 제한한다. |
| [ScreenRender.inl](../src/ScreenRender.inl) | 7.0 | 곡 목록·로딩·결과·일시정지 그리기를 한 조각에서 관리해 독립적인 화면 수정 범위가 넓다. |
| [ScrollTimeline.h](../src/ScrollTimeline.h) | 9.0 | 시각 스크롤 위치를 오디오 시계와 분리해 BPM 변화의 역할이 분명하다. |
| [SelectFrameClock.h](../src/SelectFrameClock.h) | 9.0 | 선택 화면의 애니메이션 주기를 게임 플레이 프레임 제어와 분리했다. |
| [SelectedBgaMetadata.h](../src/SelectedBgaMetadata.h) | 7.5 | 요청 세대로 오래된 결과를 걸러낸다. 스냅샷 생성 직후 Chart를 다시 복사한다. |
| [SelectionAudio.h](../src/SelectionAudio.h) | 8.5 | 기존 디코더·믹서를 활용하고 UI 소유권을 명시했다. 실제 재생 수명은 오디오 엔진과 맞춰야 한다. |
| [SettingsActions.inl](../src/SettingsActions.inl) | 7.0 | 설정 읽기·쓰기·컨트롤 새로고침이 연결돼 있어 새 항목 추가 시 여러 경로를 맞춰야 한다. |
| [SettingsController.h](../src/SettingsController.h) | 8.5 | 네이티브·RML 공통 명령 ID를 유지한다. 숫자 ID 규약과 변경 결과를 함께 관리해야 한다. |
| [SettingsRmlBindings.inl](../src/SettingsRmlBindings.inl) | 8.5 | 바인딩 대응표로 UI 연결을 모았다. 식별자 변경 시 실제 페이지와의 일치는 별도 확인이 필요하다. |
| [SettingsRmlPage.inl](../src/SettingsRmlPage.inl) | 7.5 | 라이브러리·설정 상태를 페이지로 동기화한다. 페이지 생성과 컨트롤 갱신 책임이 함께 있다. |
| [SettingsWindow.inl](../src/SettingsWindow.inl) | 7.0 | 카테고리·스크롤·창 생성이 큰 구현에 모여 있어 페이지별 변경 영향을 검토하기 어렵다. |
| [SharedStartupSettings.h](../src/SharedStartupSettings.h) | 8.0 | UTF-16 BOM과 기존 ANSI 파일을 고려했다. 텍스트 병합과 모니터 배치 등 별개 책임이 함께 있다. |
| [SkinApplicationHost.inl](../src/SkinApplicationHost.inl) | 7.5 | 스킨 교체·효과·GPU 준비 상태가 호스트에 연결된다. 여러 캐시의 갱신 시점 조율이 필요하다. |
| [SkinHitEffectFiles.h](../src/SkinHitEffectFiles.h) | 8.5 | 번호가 붙은 이미지 규칙과 거절 사유를 제공한다. 파일 시스템 탐색과 이름 정책이 함께 있다. |
| [SkinNoteGroupFiles.h](../src/SkinNoteGroupFiles.h) | 8.5 | 노트 시트 이름 규약을 공유한다. 설정 문자열 인코딩과 파일 탐색을 함께 제공한다. |
| [SkinRasterImage.h](../src/SkinRasterImage.h) | 7.0 | 크기·stride를 검증·처리하지만 LockBits 이후 벡터 할당이 예외를 던지면 UnlockBits를 건너뛴다. 픽셀 복사도 두 번이다. |
| [SkinSelectScreen.inl](../src/SkinSelectScreen.inl) | 7.5 | 선택 행과 미리보기 개념은 분리돼 있으나 탐색·미리보기·호스트 입력 소유권이 연결돼 있다. |
| [SongCatalog.cpp](../src/SongCatalog.cpp) | 8.0 | UTF-8 변환과 카탈로그 직렬화를 분리했다. 명령 실행과 출력 계약을 같은 구현에서 관리한다. |
| [SongCatalog.h](../src/SongCatalog.h) | 9.0 | 버전이 있는 경량 교환 형식을 좁은 인터페이스로 제공한다. |
| [SongEntryPresentation.h](../src/SongEntryPresentation.h) | 9.5 | 곡 진입 종류를 독립 타입으로 표현해 숫자 값의 의미를 호출부에 숨긴다. |
| [SongFolderNavigation.h](../src/SongFolderNavigation.h) | 8.5 | 폴더 탐색 상태를 전용 모델에 둔다. 폴더 변경과 곡 선택의 일관성을 함께 유지해야 한다. |
| [SongGrouping.h](../src/SongGrouping.h) | 8.0 | 곡 제목 정리·디렉터리 식별을 공유한다. 문자열 정규화와 그룹 정책이 한 헤더에 있다. |
| [SongImportDialog.h](../src/SongImportDialog.h) | 8.0 | 파일·폴더 선택을 한 경계로 묶었다. Windows 대화상자 모드 전환에 결합돼 있다. |
| [SongIndexWorker.h](../src/SongIndexWorker.h) | 7.5 | 취소 후 join으로 수명을 정리한다. start도 이전 작업의 join을 기다리며 원자 상태의 직접 헤더 의존성이 드러나지 않는다. |
| [SongIntroHost.inl](../src/SongIntroHost.inl) | 7.5 | 결정 화면과 곡 진입 연출을 연결한다. 스킨 옵션·시계·렌더 상태를 함께 추적해야 한다. |
| [SongIntroOverlay.h](../src/SongIntroOverlay.h) | 6.5 | 미리 그린 카드로 반복 그리기를 줄인다. 단독 include 검사에서 Win32·Direct2D·ComPtr·chrono 선언을 찾지 못했다. |
| [SongLibrary.cpp](../src/SongLibrary.cpp) | 8.0 | 취소 확인과 소스 식별 헬퍼가 있다. 탐색·가져오기·캐시 정책이 한 구현에서 만난다. |
| [SongLibrary.h](../src/SongLibrary.h) | 8.5 | 가져오기 단위와 오류 모델이 공개돼 있다. 차트·폴더·진행 상태의 여러 계약을 함께 노출한다. |
| [SongLibrarySources.h](../src/SongLibrarySources.h) | 8.5 | 표시·파싱용 경로와 식별용 키를 구분해 경로 비교의 의도가 분명하다. |
| [SongMetadataCache.h](../src/SongMetadataCache.h) | 7.5 | 버전·시드·시간·수치 검증이 있다. transfer가 읽기와 쓰기를 플래그로 나눠 필드 확장 시 추적할 분기가 많다. |
| [SongPreview.h](../src/SongPreview.h) | 8.0 | 디코더 워커를 사전 읽기와 사용자 요청이 공유한다. 요청 우선순위와 취소 시점은 함께 검토해야 한다. |
| [SongResourceIdentity.h](../src/SongResourceIdentity.h) | 9.0 | 리소스 식별 계산을 작은 함수로 모아 캐시·그룹 호출자의 규칙 차이를 줄인다. |
| [SongScanner.h](../src/SongScanner.h) | 8.5 | 대상 폴더 갱신 시 다른 소스의 메타데이터를 보존한다. 중복 제거와 병합 규칙을 함께 관리한다. |
| [SongSelection.cpp](../src/SongSelection.cpp) | 8.5 | 그룹 인덱스를 유지해 반복 그룹 탐색을 줄인다. 정렬·선택 변경 시 인덱스도 일관되게 갱신해야 한다. |
| [SongSelection.h](../src/SongSelection.h) | 9.0 | 네이티브 목록과 독립적인 선택 모델의 소유권이 명확하다. |
| [SongSelectionRust.cpp](../src/SongSelectionRust.cpp) | 8.0 | Rust 선택 백엔드를 동일 모델에 연결한다. 문자열 변환과 그룹 인덱스 동기화 비용이 추가된다. |
| [SystemResources.cpp](../src/SystemResources.cpp) | 8.0 | 작업 객체 수명과 메모리 제한을 묶었다. 플랫폼 조회 실패와 제한 설정 실패를 따로 검토해야 한다. |
| [SystemResources.h](../src/SystemResources.h) | 8.5 | 스냅샷과 자원 제어 인터페이스를 구분했다. Windows 핸들의 수명 규약이 남는다. |
| [SystemSoundSet.h](../src/SystemSoundSet.h) | 8.0 | 시스템 효과음 규약을 중앙화했다. 이름 매핑과 사용자 폴더 설정 저장이 한 헤더에 있다. |
| [TargetScore.h](../src/TargetScore.h) | 9.0 | 목표 점수 계산을 선택·플레이 화면에서 독립시켜 공식 변경 범위가 좁다. |
| [TextMarquee.h](../src/TextMarquee.h) | 9.5 | 시작 대기·이동·끝 대기를 작은 위치 함수로 표현한다. |
| [TextMask.h](../src/TextMask.h) | 9.0 | 글리프 피복률 합성을 분리해 아웃라인과 본문 색 처리를 독립시켰다. |
| [TextPopAnimation.h](../src/TextPopAnimation.h) | 9.0 | 텍스트 팝 애니메이션만 다뤄 타이밍 변경의 영향 범위가 좁다. |
| [TextRasterCache.h](../src/TextRasterCache.h) | 8.0 | 스프라이트 수를 32개로 제한하고 작업 표면을 재사용한다. 캐시 키 검색·래스터 생성·합성이 하나의 draw 경로에 있다. |
| [TimingCalibration.h](../src/TimingCalibration.h) | 8.5 | 편향 추정과 자동 조정을 구분했다. 보정값의 체감 효과는 실제 입력 타이밍으로 검증해야 한다. |
| [TimingOffsets.h](../src/TimingOffsets.h) | 9.5 | 사용자 밀리초와 재생·표시 시간 변환의 경계가 작고 명시적이다. |
| [TurntableImage.h](../src/TurntableImage.h) | 8.5 | 내부 픽셀 소유권이 명확하다. setPixels는 이미 준비한 연속 버퍼도 복사해 가져간다. |
| [UserBackground.h](../src/UserBackground.h) | 7.5 | 이미지 크기와 복사 오류를 확인한다. absolute 호출은 예외형이라 일부 경로 오류가 bool·메시지 반환을 우회할 수 있다. |
| [VideoBga.h](../src/VideoBga.h) | 7.5 | 영상 리더를 캡슐화했다. 프레임 준비와 플랫폼 디코더 처리가 같은 헤더에 모여 있다. |
| [VideoComposite.h](../src/VideoComposite.h) | 8.5 | 사전 곱셈 알파와 공통 stride 전제를 명시했다. 버퍼 규약은 호출자가 맞춰야 한다. |
| [VideoFrameScaler.h](../src/VideoFrameScaler.h) | 9.0 | 워커별 작업 행을 재사용하고 게시된 프레임과 분리해 임시 버퍼 소유권이 명확하다. |
| [VideoNv12.h](../src/VideoNv12.h) | 8.5 | pack에서 짝수 크기·피치·길이를 검사한다. toBgra는 같은 입력 전제를 외부 호출자에게 맡긴다. |
| [app.rc](../src/app.rc) | 9.0 | 실행 파일 리소스 연결만 맡아 변경 범위가 작다. |
| [long-paths.manifest](../src/long-paths.manifest) | 9.0 | 경로 지원 선언을 별도 매니페스트로 둬 적용 의도가 분명하다. |

## src/editor (6개)

| 파일 | 점수 / 10 | 평가 근거 |
|---|---:|---|
| [AnimationEditModel.h](../src/editor/AnimationEditModel.h) | 8.5 | 트랙 복사·삭제가 대화상자와 분리돼 있다. 편집 후 문서 필드 간 일관성은 각 연산에서 추적해야 한다. |
| [AnimationEditor.h](../src/editor/AnimationEditor.h) | 7.5 | 작업 사본을 두는 구조는 취소에 유리하다. 대화상자 안에서 컨트롤과 트랙 상태를 함께 갱신한다. |
| [EditorDocument.h](../src/editor/EditorDocument.h) | 7.5 | 문서 편집에 필요한 직렬화를 한곳에 두었다. 문자열·정수 쓰기와 문서 변경을 함께 관리한다. |
| [GearLayouts.h](../src/editor/GearLayouts.h) | 8.5 | 기어 모드별 편집 규칙을 공용화했다. 요소의 위치와 모드 전환을 함께 관리한다. |
| [HudImageEditor.h](../src/editor/HudImageEditor.h) | 7.5 | HUD 이미지 편집 흐름은 응집돼 있으나 이미지 가져오기와 Win32 대화상자를 함께 관리한다. |
| [SkinEditor.cpp](../src/editor/SkinEditor.cpp) | 7.0 | 편집기 버퍼링으로 중간 그리기를 숨긴다. 편집 명령과 창 렌더링이 한 구현에 밀집한다. |

## src/skin (21개)

| 파일 | 점수 / 10 | 평가 근거 |
|---|---:|---|
| [GearMode.h](../src/skin/GearMode.h) | 9.0 | 저장되는 기본 모드와 레인 매핑의 의미가 명확하다. |
| [NoteImages.h](../src/skin/NoteImages.h) | 8.0 | 홀드 중 사용할 이미지와 대체 규칙을 명시했다. 노트 파트별 이미지 처리가 큰 헤더에 모여 있다. |
| [SelectionSlotLayout.h](../src/skin/SelectionSlotLayout.h) | 9.0 | 슬롯 번호의 의미와 동기화 규칙을 한곳에 둬 스킨 간 해석 차이를 줄인다. |
| [SevenManiaSkinData.h](../src/skin/SevenManiaSkinData.h) | 9.5 | 호출 스레드, 출력 대상, 실패 시 효과를 선언부에서 바로 확인할 수 있다. |
| [SkinAnchors.h](../src/skin/SkinAnchors.h) | 8.5 | 앵커 규칙을 공용 계산으로 제공한다. 스킨 요소와 해상도 규약을 함께 알아야 한다. |
| [SkinAnimation.h](../src/skin/SkinAnimation.h) | 9.0 | 애니메이션 트랙을 독립 타입으로 정의해 표현 범위가 분명하다. |
| [SkinApplication.cpp](../src/skin/SkinApplication.cpp) | 8.0 | 외부 기어 적용과 기본 요소 보완을 한 진입 경계에서 처리한다. 패키지 정책과 그리기 위임이 함께 있다. |
| [SkinApplication.h](../src/skin/SkinApplication.h) | 8.5 | UI 스레드가 한 패키지를 소유한다는 계약이 명확하다. 스킨 적용과 그리기 API를 함께 제공한다. |
| [SkinData.cpp](../src/skin/SkinData.cpp) | 8.5 | 프레임 스냅샷과 바인딩 해석을 구분한다. 포맷과 값 매칭 규칙은 함께 유지해야 한다. |
| [SkinData.h](../src/skin/SkinData.h) | 9.0 | 쓰기 주체와 읽기 전용 소비자를 분리해 스킨이 엔진 상태를 직접 수정할 경로를 줄였다. |
| [SkinHudImages.h](../src/skin/SkinHudImages.h) | 8.5 | 렌더 대상별 준비와 고정 숫자 버퍼로 반복 할당을 줄인다. HUD별 이미지 규약도 관리한다. |
| [SkinImage.cpp](../src/skin/SkinImage.cpp) | 8.5 | 이미지 정보 판독을 내부 모듈로 분리했다. 지원 형식별 크기·메타데이터 처리를 함께 확인해야 한다. |
| [SkinInflate.c](../src/skin/SkinInflate.c) | 9.0 | 외부 압축 코드가 요구하는 단일 번역 단위를 얇게 구성하고 심볼 접두사 전제를 기록했다. |
| [SkinInternal.h](../src/skin/SkinInternal.h) | 8.5 | 내부 전용 계약을 분리했다. 경로·문자 변환·이미지 검증 선언이 한 헤더를 공유한다. |
| [SkinJson.cpp](../src/skin/SkinJson.cpp) | 8.0 | 문자열 변환과 경로 확인을 공용화했다. JSON 관련 처리와 파일 경로 규칙이 함께 있다. |
| [SkinLoader.cpp](../src/skin/SkinLoader.cpp) | 7.5 | 객체·필드·정수 검증을 헬퍼로 나눴다. 스킨 전체 스키마 검증이 한 구현에 모여 있다. |
| [SkinManager.cpp](../src/skin/SkinManager.cpp) | 9.0 | 등록 중복과 화면 미지원 오류를 구분하며 검증이 끝난 뒤에만 현재 선택을 교체한다. |
| [SkinPackage.h](../src/skin/SkinPackage.h) | 8.0 | 스킨 패키지 모델을 명시적으로 정의한다. 요소 종류와 관리자 API를 아우르는 넓은 공용 헤더다. |
| [SkinRenderer.cpp](../src/skin/SkinRenderer.cpp) | 7.5 | 렌더러 구현이 공개 헤더와 분리돼 있다. 리소스 검증·이벤트·편집용 좌표 변경도 함께 다룬다. |
| [SkinRenderer.h](../src/skin/SkinRenderer.h) | 8.5 | 기어 상태와 렌더 통계를 타입으로 표현한다. 편집과 재생 쪽 요구가 같은 인터페이스에 있다. |
| [SkinZip.cpp](../src/skin/SkinZip.cpp) | 8.0 | ZIP 엔트리 처리를 전용 구현에 둔다. 디렉터리 정보와 압축 데이터 읽기 규약을 함께 검토해야 한다. |

## src/skin/lr2 (14개)

| 파일 | 점수 / 10 | 평가 근거 |
|---|---:|---|
| [Lr2Diagnostics.h](../src/skin/lr2/Lr2Diagnostics.h) | 8.5 | 진단을 그룹화해 반복 문제를 집계할 수 있다. 그룹화와 표시 문자열 생성이 같은 파일에 있다. |
| [Lr2Font.h](../src/skin/lr2/Lr2Font.h) | 7.5 | 글리프와 DX 아카이브를 지원하지만 아카이브 해석과 폰트 모델을 같은 헤더에서 관리한다. |
| [Lr2ImageModel.h](../src/skin/lr2/Lr2ImageModel.h) | 7.5 | 다양한 LR2 이미지 선언을 표현한다. 레이어·바·이미지 모델이 넓은 공용 헤더에 집중된다. |
| [Lr2Parser.cpp](../src/skin/lr2/Lr2Parser.cpp) | 7.5 | 파서 전용 오류 타입과 숫자 변환이 있다. 명령별 해석과 파일 탐색의 책임이 넓다. |
| [Lr2Parser.h](../src/skin/lr2/Lr2Parser.h) | 8.0 | 스크린 종류·사용자 옵션·결과가 명시적이다. 여러 화면이 동일한 파싱 계약을 공유한다. |
| [Lr2PlayTimeline.h](../src/skin/lr2/Lr2PlayTimeline.h) | 9.0 | 리드인과 레인 커버 시간 규칙을 렌더러와 분리했다. |
| [Lr2Preview.cpp](../src/skin/lr2/Lr2Preview.cpp) | 6.5 | 선택·플레이·결과 화면과 여러 렌더 경로가 한 구현에 모여 있다. 공통 동작 수정 시 확인할 화면 조합이 많다. |
| [Lr2Preview.h](../src/skin/lr2/Lr2Preview.h) | 7.5 | 노트·선택 통계 등 의미 있는 타입을 제공하지만 서로 다른 화면의 호출자가 넓은 인터페이스를 공유한다. |
| [Lr2PreviewWindow.inl](../src/skin/lr2/Lr2PreviewWindow.inl) | 8.0 | 창 전용 구현을 분리했다. 진단 표시와 미리보기 창의 상태 관리는 같은 문맥에 있다. |
| [Lr2ScreenState.h](../src/skin/lr2/Lr2ScreenState.h) | 8.5 | 입력 잠금·결정 화면·결과 타이밍을 독립적으로 계산한다. 화면별 타이머 번호 규약에 의존한다. |
| [Lr2SkinConfig.h](../src/skin/lr2/Lr2SkinConfig.h) | 6.0 | 저장 파일 교체가 실패해도 임시 파일 삭제가 성공하면 true를 반환한다. UI가 저장 성공으로 처리할 수 있다. |
| [Lr2SkinLibrary.h](../src/skin/lr2/Lr2SkinLibrary.h) | 8.5 | 탐색 한도를 별도 타입으로 표현해 스킨 폴더 순회 범위를 통제할 수 있다. |
| [Lr2Thumbnail.cpp](../src/skin/lr2/Lr2Thumbnail.cpp) | 8.0 | 후보 파일과 대체 썸네일 경로를 제공한다. 파일 탐색과 이미지 그리기를 한 구현에서 관리한다. |
| [Lr2Thumbnail.h](../src/skin/lr2/Lr2Thumbnail.h) | 9.0 | 썸네일 선택 우선순위를 인터페이스에 설명해 호출자가 결과를 예측할 수 있다. |
