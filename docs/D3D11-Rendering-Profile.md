# Soluthm Direct3D 11 렌더링 분석 및 측정

## 렌더링 경로와 비용

| 경로 | 코드 위치 | 관찰한 비용과 처리 |
| --- | --- | --- |
| 프레임 진입·출력 | `PlayerWindow.inl`의 `WM_PAINT`, `CompositionPresenter.h`의 `prepare`, `present`, `drawFrame` | 출력 가능 신호를 CPU 그림 준비 전에 확인하는 처리가 이미 있다. D2D가 오프스크린 BGRA8 표면에 그린 후 `CopyResource`로 스왑체인에 복사한다. 1920×1080 BGRA8 한 장은 약 7.91 MiB다. 복사 대역폭과 메모리 상주량은 GPU 캡처로 확인해야 한다. |
| 노트·자체 스킨 | `GameplayRender.inl`의 가시 범위 탐색과 `gGpuNotePass`, `skin/SkinRenderer.cpp`의 `prepare`, `draw` | 단조 스크롤은 이진 탐색과 클리핑을 사용한다. 자체 스킨의 하이브리드 경로는 일부 그림을 CPU에서 만들고 영역을 업로드한다. 정적 스킨 비트맵, 글리프, 스프라이트는 이미 캐시한다. GPU 명령의 투명 사각형·완전히 잘린 스프라이트와 연속 중복 Transform을 생략했다. |
| Beatoraja | `SkinRenderer.cpp`의 `drawImported`, `draw`, `CompositionPresenter.h`의 `bitmapSprite`, `drawFrame` | 아틀라스 비트맵과 연속 호환 노트 스프라이트를 재사용한다. 효과 및 클립에 필요한 Transform만 제출한다. 배경을 참조하는 일부 블렌드는 `Flush`와 `CopyFromBitmap`이 남는다. |
| LR2 | `skin/lr2/Lr2Preview.cpp`의 `PreviewScene::draw`, `Lr2HybridUpscale.h`, `CompositionPresenter.h`의 `setFrameUpscale` | LR2 그림 순서, 블렌드, 원본/출력 좌표와 클립 경계를 이용한다. 글리프 배치와 Hybrid 업스케일의 전체화면 삼각형이 이미 있다. 일반 비트맵의 투명 출력과 중복 Transform만 생략했다. 배경 참조 블렌드의 부분 복사, 선택적 업스케일 표면, 화면 유지와 스크린샷 readback이 남는다. |
| BGA 영상 | `VideoBga.h`의 `open`과 샘플 읽기, `AsyncVideoBga.h`, `VideoFrameScaler.h`, `CompositionPresenter.h`의 `prepareVideo`, `uploadVideo` | Media Foundation의 NV12 버퍼는 행 피치가 맞으면 연속된 Y/UV 데이터를 묶어 복사한다. GPU 경로는 NV12 영상 프로세서에서 BGRA로 변환하며, 같은 GPU 리소스에서 디코딩된 버퍼와 색공간이 같으면 CPU 캔버스가 다시 준비돼도 업로드를 재사용한다. 새 프레임은 매핑된 피치가 같을 때 Y/UV를 한 번에 복사한다. 동적 NV12 → 기본 사용 NV12 GPU 복사는 프로세서 입력 호환성에 필요하다. CPU 경로는 NV12에서 필요한 BGRA 출력 또는 HUD 영역을 바로 생성하고, 원본과 출력 크기가 같으면 보간을 생략한다. |
| BGA 정지 이미지·합성 | `Main.cpp`의 `drawBgaBackplate`, `CompositionPresenter.h`의 `hybridBackground`, `uploadHybridBackdrop`, `uploadHybrid` | 고정 뷰포트의 크기 제한, 변경 세대 추적, GPU 소스 이미지 재사용과 행 단위 업로드가 이미 있다. BGA 표시를 끄면 GPU 배경 텍스처와 영상 변환 리소스를 해제하고 검은 Clear 위에 기존 CPU HUD 영역을 합성한다. |
| RmlUi·GDI | `RmlSongListRenderer.cpp`의 프레임 readback, `RmlSettingsHost.cpp`의 그리기, `SkinApplication.cpp`의 오버레이 | RmlUi 오프스크린 출력 및 일부 스킨 폴백은 스테이징 복사와 동기 `Map(READ)`를 사용한다. 플레이의 일반 스왑체인 제출 경로와 별도로 측정한다. |

Direct2D 경로에서 물리 D3D11 Draw·바인딩 호출과 버퍼 소유권은 Direct2D에 있다. `DrawBitmap`, `DrawSpriteBatch`, `FillRectangle` 호출 수를 합산해도 실제 드라이버 제출 횟수를 얻을 수 없다. 추가 배치와 아틀라스는 동일한 텍스처·필터·클립·블렌드를 쓰는 연속 구간에 한정해야 한다. 스킨 전체를 텍스처 기준으로 재정렬하거나 모든 스킨을 하나의 아틀라스로 다시 패킹하면 레이어 순서와 보간 경계에 영향을 줄 수 있다. 현재 GPU 비트맵 공유는 동일 렌더 타깃 및 같은 리소스·변환 조건에 재사용된다. 기기별 텍스처 중복과 상태 변경 빈도는 GPU 캡처에 남겨 판별한다.

일반 플레이에서 확인할 다음 후보는 출력 표면 복사와 반복되는 CPU HUD 업로드다. 백버퍼 직접 출력은 화면 유지와 스크린샷뿐 아니라 스왑체인 대기 동작을 포함한 A/B 비교가 필요하다. BGA zero-copy 디코드는 디코더 서피스 인덱스·수명, seek/loop, 색공간, CPU/GDI 폴백을 함께 검증해야 한다. 기존 NV12와 BGRA 포맷은 이 경로의 변환 및 알파 방식을 보존한다.

백버퍼 직접 출력은 일부만 선택 기능으로 넣었다(`SOLUTHM_DIRECT_BACKBUFFER=1`, `tools/Start-PresentVariant.ps1 -DirectBackbuffer`, 기본 끔). 대상은 beatoraja 플레이 스킨(스프라이트 배치 경로)의 하이브리드 프레임이며, 프레임 텍스처와 전체 화면 `CopyResource`를 건너뛰고 스왑체인 버퍼를 3장 쓴다. 내장 기어, LR2 스킨, CPU 프레임은 기존 복사 경로다. 진단 CSV의 variant에 `+direct-bb`가 붙고, 곡 중 한 번도 적용되지 않았으면 variant 끝에 `-unused`가 덧붙는다. 절감량과 표시 대기(놓친 간격·P99) 영향은 아직 측정하지 않았다.

## 측정 절차

게임 안에서 바로 확인하려면 [성능 프로파일러](FrameProfiler.md)(F5)를 쓴다. 아래는 외부 도구와 플레이 진단 CSV를 쓰는 절차다.

1. 동일한 PC, GPU, 해상도·주사율, 스킨, 차트, 창 모드 및 리플레이 구간을 사용한다. baseline과 candidate에서 VSync를 끄고 60/120/240 FPS와 BGA 켬/끔의 여섯 조합을 각각 실행한다. BGA 끔 조건은 게임의 BGA 밝기 0으로 설정하고, BGA 켬 조건은 실제 영상이 재생되는 동일 차트와 같은 밝기를 사용한다. 각 측정의 `target_fps`, `bga_brightness`, 해상도 및 실제 제출률을 확인한다.
2. 후보 빌드는 `tools/Start-PresentVariant.ps1 -Variant candidate -ProfileRendering`으로 실행한다. 같은 차트를 자동 반복할 때는 `-NoInputBenchmark -BenchRepeat 2`를 추가한다. 기록 위치는 활성 설정 폴더의 `presentation-diagnostics.csv`다. 첫 기록에서 기존 CSV 헤더가 다르면 이전 파일이 `.old.csv`로 이동한다.
3. `avg_submit_fps`는 일시정지·GDI 전환 경계의 공백을 뺀 정상 GPU 제출 간격 평균의 역수다. `one_percent_low_submit_fps`는 저장된 간격 중 가장 느린 1%의 평균을 사용한다. 처음 최대 65,536개 간격을 보관하므로 긴 실행에서는 `interval_samples`와 `intervals_observed`를 함께 본다. `cpu_mean_ms`는 기록된 그리기 시도의 WM_PAINT 준비 및 제출 호출 경과 시간이다.
4. `gpu_mean_ms`는 D3D11 timestamp 구간의 평균이다. 업로드·합성과 마지막 GPU 복사를 포함한다. Present, DWM, 화면 표시 시간은 구간 밖이다. 비동기로 준비된 쿼리만 읽으므로 `gpu_samples`로 표본 수를 확인한다. `pdh_gpu_mean_pct`는 약 1초 간격으로 관찰한 Soluthm 프로세스의 GPU 엔진 합계(100% 상한)다. `dxgi_local_peak_bytes` 및 `dxgi_nonlocal_peak_bytes`는 출력 어댑터 노드 0에서 관찰한 프로세스 사용량의 최고 표본이다. UMA에서 Local 값은 시스템 메모리일 수 있다. 수집에 실패한 값은 빈 필드다.
5. 두 실행 파일을 같은 방식으로 비교하려면 PresentMon을 `--process_name Soluthm.exe --output_file capture.csv --track_gpu_video`로 실행한다. 플레이 중인 스왑체인과 비교 구간을 선택해 `MsGPUBusy`, `MsCPUBusy`, `MsBetweenDisplayChange`와 표시된 프레임을 비교한다. 실제 표시 성능과 Soluthm CSV의 제출 성능은 각각 기록한다. [PresentMon CLI 및 CSV 필드](https://github.com/GameTechDev/PresentMon/blob/main/README-ConsoleApplication.md)
6. D3D11 Draw Calls/frame과 상태 변경은 동일 장면을 RenderDoc으로 별도 캡처해 Event Browser의 `Draw*`, `*SetShader*`, `*SetShaderResources*`, `OMSetBlendState`, 복사·업로드 이벤트를 확인한다. 시간 비교용 캡처와 분리하고, 스킨의 텍스처 및 렌더 타깃 포맷·크기는 리소스 목록에서 확인한다. [RenderDoc 캡처 및 Event Browser](https://github.com/baldurk/renderdoc/blob/v1.x/docs/getting_started/quick_start.rst)

## 결과 범위

작업 트리의 기존 플레이 진단(2026-12-10)은 1920×1080, 240Hz, 무제한 모드에서 GPU 제출 18,848회, 지연 102,209회, NV12 업로드 1,905회를 79.21초 동안 기록했다. 해당 값은 변경 전후를 통제한 측정이 아니며 GPU 사용률이나 VRAM 값도 포함하지 않는다. 이번 변경의 실측 절감률은 기록하지 않았다.

NV12 변환을 분리해 측정한 Linux GCC 14.2 `-O2` 환경에서는 1920×1080 합성 프레임을 1040×585 BGRA로 변환하는 시간의 중앙값이 11.61ms에서 10.16ms로 줄었다. 기존 경로와 변경 경로를 예열한 뒤 순서를 교대해 각각 25회 측정했으며 출력 픽셀이 일치했다. Windows의 Media Foundation 디코딩과 D3D11 업로드, 플레이 프레임 시간은 미측정이다.
