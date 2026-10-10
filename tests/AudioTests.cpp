#include "AudioEngine.h"

#include <mfapi.h>
#include <filesystem>
#include <iostream>
#include <stdexcept>

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "AudioTests requires the sample chart directory.\n";
        return 2;
    }
    const HRESULT startup = MFStartup(MF_VERSION, MFSTARTUP_LITE);
    if (FAILED(startup)) {
        std::cerr << "Media Foundation startup failed.\n";
        return 1;
    }
    int result = 0;
    {
        const std::filesystem::path samples(argv[1]);
        auto parsed = bms::BmsParser().parse(samples / L"TimingAndKeys.bme");
        if (!parsed.chart.playable) {
            std::cerr << "Sample chart is not playable.\n";
            result = 1;
        } else {
            AudioEngine audio;
            std::wstring error;
            if (!audio.prepare(parsed.chart, error)) {
                std::wcerr << L"WAV decode test failed: " << error << L"\n";
                result = 1;
            } else {
                std::cout << "AudioTests: Windows Media Foundation WAV decode passed.\n";
            }
        }
        if (result == 0 && argc > 2) {
            const std::filesystem::path externalPath(argv[2]);
            bms::Chart encodedChart;
            if (bms::toLower(externalPath.extension().wstring()) == L".ogg")
                encodedChart.samples.emplace(L"01", externalPath);
            else {
                auto externalParsed = bms::BmsParser().parse(externalPath);
                if (!externalParsed.chart.playable) {
                    std::wcerr << L"External chart is not playable: " << externalParsed.chart.blockReason << L"\n";
                    result = 1;
                } else encodedChart = std::move(externalParsed.chart);
            }
            AudioEngine encodedAudio;
            std::wstring error;
            if (result == 0 && !encodedAudio.prepare(encodedChart, error)) {
                std::wcerr << L"Encoded audio decode test failed: " << error << L"\n";
                result = 1;
            } else if (result == 0) {
                std::cout << "AudioTests: external encoded audio decode passed.\n";
            }
        }
    }
    MFShutdown();
    return result;
}
