// Opt-in diagnostic runner for the real application, audio transport and paint loop.
#include "../src/Main.cpp"
#include <iostream>

struct AudioEngineTestAccess {
    static uint64_t emptyPadding(AudioEngine& audio) { return audio.emptyPaddingEvents_.load(); }
    static uint64_t failures(AudioEngine& audio) { return audio.renderFailures_.load(); }
    static uint64_t cpuTicks(AudioEngine& audio) {
        FILETIME created{}, exited{}, kernel{}, user{};
        if (!audio.worker_.joinable() || !GetThreadTimes(audio.worker_.native_handle(), &created, &exited, &kernel, &user)) return 0;
        const auto ticks = [](FILETIME time) { return (uint64_t(time.dwHighDateTime) << 32) | time.dwLowDateTime; };
        return ticks(kernel) + ticks(user);
    }
};

namespace {
std::filesystem::path profileChart, profileCsv;
double profileStart = 30, profileDuration = 10;
int profileFps{};
bool profileGpu{}, profileStarted{}, profileLoading{}, profileReflex{};
size_t profileNextNote{};
std::chrono::steady_clock::time_point profileBegan = std::chrono::steady_clock::now();
int profileResult = 1;
uint64_t audioCpuStart{};
uint64_t gpuUploadStart{}, gpuSubmitStart{};
uint64_t gpuSamplesStart{};
double gpuBusyStart{};
uint64_t audioEmptyStart{}, audioFailuresStart{};
void CALLBACK profileTick(HWND, UINT, UINT_PTR timer, DWORD) {
    if (!gWindow) return;
    if (std::chrono::steady_clock::now() - profileBegan > std::chrono::seconds(90)) {
        std::cerr << "Gameplay profile timed out\n"; KillTimer(nullptr, timer); DestroyWindow(gWindow); return;
    }
    if (!profileLoading && !gLoading && !gPlaying) {
        stopBrowseMedia();
        gCharts = {bms::BmsParser().parse(profileChart).chart};
        if (!gCharts[0].playable) { std::wcerr << gCharts[0].blockReason; KillTimer(nullptr, timer); DestroyWindow(gWindow); return; }
        buildSongGroups(); rebuildSongRows(0);
        gCompositionEnabled = profileGpu; gTargetFps = profileFps; gReflexRequested = profileReflex;
        gGrooveGaugeMode = GrooveGaugeMode::Normal;
        beginSelectedChart(); profileLoading = true; return;
    }
    if (!gPlaying) return;
    if (gPaused) resumePlayback();
    if (!profileStarted) {
        std::wstring error;
        if (!gAudio.startAt(profileStart, error)) { std::wcerr << error; KillTimer(nullptr, timer); DestroyWindow(gWindow); return; }
        gPlayhead = profileStart; gBgaEventIndex = 0; gBgaActiveImages.fill(L"");
        updateBgaState(gCharts[0], gPlayhead);
        const auto& notes = gCharts[0].notes;
        profileNextNote = static_cast<size_t>(std::lower_bound(notes.begin(), notes.end(), profileStart,
            [](const auto& note, double time) { return note.timeSeconds < time; }) - notes.begin());
        gMissScanIndex = profileNextNote;
        std::fill_n(gHit.begin(), profileNextNote, uint8_t{1});
        BMS_PERF_SESSION(profileCsv); profileStarted = true;
        audioCpuStart = AudioEngineTestAccess::cpuTicks(gAudio);
        audioEmptyStart = AudioEngineTestAccess::emptyPadding(gAudio);
        audioFailuresStart = AudioEngineTestAccess::failures(gAudio);
        gpuUploadStart = gCompositionPresenter.uploadedBytes(); gpuSubmitStart = gCompositionPresenter.submittedFrames();
        gpuBusyStart = gCompositionPresenter.gpuMilliseconds();
        gpuSamplesStart = gCompositionPresenter.gpuSamples();
        std::wcout << L"Chart=" << gCharts[0].title << L" notes=" << notes.size() << L" mode=" << (profileGpu ? L"GPU" : L"CPU")
            << L" size=" << gWindowWidth << L"x" << gWindowHeight << L" buffer=" << gSoundBufferFrames << L" fps_setting=" << profileFps << L'\n';
    }
    const double position = gAudio.positionSeconds();
    const auto& notes = gCharts[0].notes;
    // Reproduce input, score, changing combo text and keysounds without manual play.
    while (profileNextNote < notes.size() && notes[profileNextNote].timeSeconds <= position) {
        const auto lane = static_cast<size_t>(notes[profileNextNote++].lane);
        if (lane >= gPressed.size()) continue;
        gPressed[lane] = false; pressLane(static_cast<int>(lane));
    }
    if (position >= profileStart + profileDuration) {
        std::cout << "reflex_active=" << (gCompositionPresenter.lowLatency().active() == latency::Mode::Reflex)
            << " driver_low_latency=" << gCompositionPresenter.lowLatency().enabledInDriver() << " marker_frame=" << gCompositionPresenter.lowLatency().frameId() << '\n';
        std::cout << "GPU fallback=" << gGpuUnavailable << " measured_fps=" << gMeasuredFps << '\n';
        std::cout << "audio_thread_cpu_ms=" << (AudioEngineTestAccess::cpuTicks(gAudio) - audioCpuStart) / 10000.0 << '\n';
        std::cout << "audio_empty_padding_events=" << AudioEngineTestAccess::emptyPadding(gAudio) - audioEmptyStart
            << " audio_render_failures=" << AudioEngineTestAccess::failures(gAudio) - audioFailuresStart << '\n';
        std::cout << "gpu_upload_MiB=" << (gCompositionPresenter.uploadedBytes() - gpuUploadStart) / (1024.0 * 1024)
            << " submitted_frames=" << gCompositionPresenter.submittedFrames() - gpuSubmitStart
            << " gpu_busy_ms=" << gCompositionPresenter.gpuMilliseconds() - gpuBusyStart
            << " gpu_samples=" << gCompositionPresenter.gpuSamples() - gpuSamplesStart << '\n';
        perf::trace.file.flush(); perf::trace.file.close();
        profileResult = profileGpu && gGpuUnavailable ? 1 : 0;
        KillTimer(nullptr, timer); DestroyWindow(gWindow);
    }
}
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 4) { std::wcerr << L"Usage: BmsGameplayProfile chart.bms trace.csv cpu|gpu [start_seconds] [duration_seconds] [fps: 0=unlimited,-1=vsync] [off|reflex]\n"; return 2; }
    profileChart = std::filesystem::absolute(argv[1]); profileCsv = std::filesystem::absolute(argv[2]);
    profileGpu = std::wstring(argv[3]) == L"gpu";
    if (argc > 4) profileStart = std::stod(argv[4]);
    if (argc > 5) profileDuration = std::stod(argv[5]);
    if (argc > 6) profileFps = std::stoi(argv[6]);
    if (argc > 7) profileReflex = std::wstring(argv[7]) == L"reflex";
    if (std::find(frameRateValues.begin(), frameRateValues.end(), profileFps) == frameRateValues.end()) return 2;
    const auto timer = SetTimer(nullptr, 0, 10, profileTick);
    wWinMain(GetModuleHandleW(nullptr), nullptr, nullptr, SW_SHOWNORMAL);
    KillTimer(nullptr, timer);
    return profileResult;
}
