#include "AudioEngine.h"
#include "PracticePreview.h"
#include "SongSelection.h"
#include "skin/lr2/Lr2SkinConfig.h"

#include <fstream>
#include <future>
#include <iostream>
#include <set>
#include <stdexcept>

namespace {

constexpr uint32_t sampleRate = 44100;
constexpr uint32_t pcmBytes = 4096 * 4;

void require(bool condition, const char* failure) {
    if (!condition) throw std::runtime_error(failure);
}

void writeWave(const std::filesystem::path& path) {
    std::ofstream out(path, std::ios::binary);
    const auto write = [&](auto value) {
        out.write(reinterpret_cast<const char*>(&value), sizeof(value));
    };
    out.write("RIFF", 4); write(uint32_t{36 + pcmBytes}); out.write("WAVEfmt ", 8);
    write(uint32_t{16}); write(uint16_t{1}); write(uint16_t{2}); write(sampleRate);
    write(sampleRate * 4); write(uint16_t{4}); write(uint16_t{16});
    out.write("data", 4); write(pcmBytes);
    const std::array<char, pcmBytes> silence{};
    out.write(silence.data(), silence.size());
    out.close();
    require(bool(out), "could not create WAV fixture");
}

void verifyLockedSettingsSave(const std::filesystem::path& root) {
    using namespace soluthm::skin::lr2;
    const auto store = root / L"lr2-choices.txt";
    const auto skin = root / L"select.lr2skin";
    SkinChoices saved, attempted;
    saved.options["layout"] = "old";
    attempted.options["layout"] = "new";
    require(saveSkinChoices(store, skin, saved), "initial LR2 settings save failed");
    const auto lock = CreateFileW(store.c_str(), GENERIC_READ, FILE_SHARE_READ,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    require(lock != INVALID_HANDLE_VALUE, "could not lock the LR2 settings file");
    struct CloseFile { HANDLE value; ~CloseFile() { CloseHandle(value); } } close{lock};
    require(!saveSkinChoices(store, skin, attempted), "locked LR2 settings reported success");
    require(loadSkinChoices(store, skin).options == saved.options, "locked LR2 settings changed");
    auto temporary = store;
    temporary += L".tmp";
    require(!std::filesystem::exists(temporary), "failed LR2 save left its temporary file");
}

void verifyMalformedUtf16() {
    std::vector<bms::Chart> charts(5);
    const std::array<wchar_t, 5> suffixes{L'a', 0xD800, 0xD801, 0xFFFD, 0xFDD0};
    for (size_t index = 0; index < charts.size(); ++index) {
        auto& chart = charts[index];
        chart.path = std::filesystem::path(L"C:/Songs") / (std::wstring(L"folder-") + suffixes[index]) / L"chart.bms";
        chart.title = std::wstring(L"Song-") + suffixes[index];
        chart.mode = bms::ChartMode::SevenKey;
        chart.playable = true;
    }
    bms::ui::SongSelectionModel model;
    model.setIndividualCharts(true);
    model.rebuild(charts);
    const auto verify = [&] {
        require(model.groups().size() == charts.size(), "malformed UTF-16 dropped or merged charts");
        std::set<std::wstring> directories;
        for (size_t index = 0; index < model.groups().size(); ++index) {
            const auto& group = model.groups()[index];
            require(group.chartIndices.size() == 1, "malformed UTF-16 merged chart identities");
            const auto original = group.chartIndices.front();
            require(original < charts.size() && group.directory.find(suffixes[original]) != std::wstring::npos,
                "selection lost its native UTF-16 identity");
            require(model.selectGroup(static_cast<int>(index)) && model.selectedChartIndex() == static_cast<int>(original),
                "selection did not resolve to the original chart");
            directories.insert(group.directory);
        }
        require(directories.size() == charts.size(), "projected UTF-16 identities collided");
    };
    verify();
    model.toggleSort();
    verify();
    model.setIndividualCharts(false);
    model.rebuild(charts);
    verify();
}

} // namespace

struct PracticePreviewTestAccess {
    static void verifyWorkerExceptions(const bms::Chart& chart) {
        PracticePreview preview;
        const auto fail = [] { throw std::bad_alloc{}; };
        preview.startWorker(preview.worker_, preview.ready_, preview.prepareThrew_, fail);
        preview.worker_.join();
        require(preview.ready_ && preview.failed(), "preview decode exception did not publish a failure");

        preview.prepare(chart);
        preview.worker_.join();
        require(preview.ready_ && preview.audio_ && !preview.failed(), "preview could not recover after a decode exception");
        preview.startWorker(preview.rateWorker_, preview.rateDone_, preview.rateThrew_, fail);
        preview.rateWorker_.join();
        require(preview.rateDone_ && preview.failed(), "preview rate exception did not publish a failure");
        preview.select(0, 0.08, 1);
        require(!preview.failed(), "preview retry retained a stale rate error");
    }
};

struct AudioEngineTestAccess {
    static void verifyPcmLimit(const bms::Chart& base) {
        AudioEngine audio;
        audio.sampleRate_ = sampleRate;
        audio.decodeRateReady_ = true;
        std::wstring error;
        const auto reject = [&](const bms::Chart& chart, size_t budget, const char* failure) {
            audio.pcmBudget_ = budget;
            require(!audio.prepare(chart, error) && error.find(L"PCM") != std::wstring::npos &&
                audio.decodedBytes() == 0 && audio.samples_.empty(), failure);
        };

        auto transformed = base;
        transformed.samples[L"02"] = base.samples.at(L"01");
        transformed.sampleEffects[L"01"].pitch = 48;
        transformed.sampleEffects[L"02"].pitch = 48;
        reject(transformed, pcmBytes * 3 - 4, "pitch expansion ignored the combined PCM budget");
        audio.pcmBudget_ = pcmBytes * 3;
        require(audio.prepare(transformed, error) && audio.decodedBytes() == pcmBytes * 2 &&
            audio.samples_.at(L"01") == audio.samples_.at(L"02"), "same transformation did not reuse PCM");

        auto sliced = base;
        sliced.bmson = true;
        sliced.sampleSlices[L"slice"] = {L"01", 0, -1};
        reject(sliced, pcmBytes - 4, "BMSON stem ignored the PCM budget");
        sliced.sampleSlices[L"again"] = {L"01", 0, -1};
        sliced.sampleSlices[L"tail"] = {L"01", 0.01, -1};
        audio.pcmBudget_ = pcmBytes;
        require(audio.prepare(sliced, error) && audio.decodedBytes() == pcmBytes && !audio.samples_.contains(L"01") &&
            audio.samples_.at(L"slice") == audio.samples_.at(L"again"), "BMSON stem ID retained or equal slices copied");
        const auto full = audio.samples_.at(L"slice")->samples();
        const auto tail = audio.samples_.at(L"tail")->samples();
        require(tail.data() == full.data() + 882 && tail.size() + 882 == full.size(),
            "BMSON tail did not share its stereo sample range");
        auto grouped = base;
        grouped.sampleGroups[L"group"] = {L"01"};
        reject(grouped, pcmBytes * 2 - 4, "sample group ignored the PCM budget");

        audio.pcmBudget_ = pcmBytes * 3 - 4;
        require(audio.prepare(base, error) && audio.decodedBytes() == pcmBytes, "base PCM failed to prepare");
        require(!audio.preparePlaybackRate(0.5, error) && error.find(L"PCM") != std::wstring::npos &&
            audio.decodedBytes() == pcmBytes && audio.playbackSamples_.empty(), "rate copy ignored the combined PCM budget");
        require(audio.preparePlaybackRate(1.25, error) && audio.decodedBytes() > pcmBytes &&
            audio.decodedBytes() <= audio.pcmBudget_, "valid rate preparation did not recover");
    }

    static void verifyOutputOwnership(const bms::Chart& chart) {
        AudioEngine output;
        std::wstring error;
        require(output.loadEffect(L"click", chart.samples.at(L"01"), error), "could not load the test UI effect");
        require(output.startEffectsOnly(error), "could not start WASAPI UI effects");
        auto* const client = output.audioClient_;
        const auto stopEvent = output.stopEvent_;
        auto loader = output.makeSongLoader();
        std::promise<bool> prepared;
        auto result = prepared.get_future();
        std::jthread worker([&] {
            const auto com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            bool okay = false;
            try {
                std::wstring workerError;
                okay = loader->prepare(chart, workerError) && loader->preparePlaybackRate(1.25, workerError);
            } catch (...) {}
            prepared.set_value(okay);
            if (SUCCEEDED(com)) CoUninitialize();
        });
        const bool effectQueued = output.triggerEffect(L"click");
        const bool loaded = result.get();
        const bool uiSurvived = output.isRunning() && output.audioClient_ == client &&
            output.stopEvent_ == stopEvent && output.decodedBytes() == 0 && output.triggerEffect(L"click");
        worker.join();
        require(loaded && effectQueued && uiSurvived, "loading worker interfered with active WASAPI UI output");

        const size_t bytes = loader->decodedBytes();
        output.adoptPreparedSong(*loader);
        require(bytes > 0 && output.decodedBytes() == bytes && !output.isRunning() &&
            output.hasEffect(L"click") && output.startAt(0, error, 1.25),
            "UI thread did not adopt and play the prepared song");
    }
};

int main() {
    const auto root = std::filesystem::temp_directory_path() /
        (L"BmsSourceAuditTests-" + std::to_wstring(GetCurrentProcessId()));
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const HRESULT mf = MFStartup(MF_VERSION, MFSTARTUP_LITE);
    int result = 0;
    try {
        require(SUCCEEDED(com) && SUCCEEDED(mf), "could not initialize Windows audio decoding");
        std::filesystem::create_directories(root);
        bms::Chart chart;
        chart.durationSeconds = 1;
        chart.samples[L"01"] = root / L"keysound.wav";
        writeWave(chart.samples.at(L"01"));
        PracticePreviewTestAccess::verifyWorkerExceptions(chart);
        std::cout << "PASS: practice workers handle and recover from exceptions\n";
        verifyLockedSettingsSave(root);
        std::cout << "PASS: locked LR2 settings report failure and preserve data\n";
        verifyMalformedUtf16();
        std::cout << "PASS: malformed UTF-16 keeps all song identities selectable\n";
        AudioEngineTestAccess::verifyOutputOwnership(chart);
        std::cout << "PASS: live WASAPI UI output survives worker loading and UI adopts song\n";
        AudioEngineTestAccess::verifyPcmLimit(chart);
        std::cout << "PASS: PCM budget covers effects, slices, groups and rate copies\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        result = 1;
    }
    std::error_code ignored;
    for (const auto* file : {L"keysound.wav", L"lr2-choices.txt", L"lr2-choices.txt.tmp"})
        std::filesystem::remove(root / file, ignored);
    std::filesystem::remove(root, ignored);
    if (SUCCEEDED(mf)) MFShutdown();
    if (SUCCEEDED(com)) CoUninitialize();
    return result;
}
