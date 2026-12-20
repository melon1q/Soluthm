#pragma once
#include <windows.h>
#include <audioclient.h>
#include <mmreg.h>
#include <algorithm>
#include <cmath>
#include <cstdint>

// The sample layout written to the device. The mix is float at int16 scale, interleaved stereo.
enum class OutputSample { Int16, Int24, Int32, Float32 };

inline uint32_t outputSampleBytes(OutputSample sample) noexcept {
    return sample == OutputSample::Int16 ? 2u : sample == OutputSample::Int24 ? 3u : 4u;
}

// The first two device channels carry the mix (mono devices get the average), the rest stay silent.
inline void writeOutputFrames(const float* mix, uint32_t frames, void* target, uint32_t channels,
    OutputSample sample) noexcept {
    auto* bytes = static_cast<uint8_t*>(target);
    const uint32_t width = outputSampleBytes(sample);
    std::fill_n(bytes, static_cast<size_t>(frames) * channels * width, uint8_t{});
    for (uint32_t i = 0; i < frames; ++i) {
        for (uint32_t channel = 0; channel < std::min(channels, 2u); ++channel) {
            const float source = channels == 1 ? (mix[i * 2] + mix[i * 2 + 1]) * 0.5f : mix[i * 2 + channel];
            const float value = std::clamp(source, -32768.0f, 32767.0f);
            auto* out = bytes + (static_cast<size_t>(i) * channels + channel) * width;
            switch (sample) {
            case OutputSample::Int16: *reinterpret_cast<int16_t*>(out) = static_cast<int16_t>(value); break;
            case OutputSample::Int24: {
                const auto wide = static_cast<uint32_t>(static_cast<int32_t>(value * 256.0f));
                out[0] = static_cast<uint8_t>(wide); out[1] = static_cast<uint8_t>(wide >> 8); out[2] = static_cast<uint8_t>(wide >> 16);
                break;
            }
            case OutputSample::Int32: *reinterpret_cast<int32_t*>(out) = static_cast<int32_t>(value * 65536.0f); break;
            case OutputSample::Float32: *reinterpret_cast<float*>(out) = value / 32768.0f; break;
            }
        }
    }
}

// Exclusive mode takes only what the hardware itself accepts, which usually is not the float format of the
// shared mixer. Asks for each layout in turn, at the device's own channel count first, then stereo.
inline bool findExclusiveFormat(IAudioClient* client, uint32_t rate, const WAVEFORMATEX* mix,
    WAVEFORMATEXTENSIBLE& format, OutputSample& sample) noexcept {
    struct Layout { OutputSample sample; WORD containerBits, validBits; };
    static constexpr Layout layouts[]{{OutputSample::Float32, 32, 32}, {OutputSample::Int32, 32, 32},
        {OutputSample::Int32, 32, 24}, {OutputSample::Int24, 24, 24}, {OutputSample::Int16, 16, 16}};
    const WORD mixChannels = mix && mix->nChannels >= 1 && mix->nChannels <= 8 ? mix->nChannels : 2;
    const DWORD mixMask = mix && mix->wFormatTag == WAVE_FORMAT_EXTENSIBLE && mix->cbSize >= 22 ?
        reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(mix)->dwChannelMask : 0;
    const auto supported = [&](const WAVEFORMATEX* wanted) {
        WAVEFORMATEX* closest{};
        const HRESULT result = client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, wanted, &closest);
        if (closest) CoTaskMemFree(closest);
        return result == S_OK;
    };
    const WORD channelChoices[]{mixChannels, 2};
    for (const WORD channels : channelChoices) {
        for (const Layout& layout : layouts) {
            format = {};
            format.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
            format.Format.nChannels = channels;
            format.Format.nSamplesPerSec = rate;
            format.Format.wBitsPerSample = layout.containerBits;
            format.Format.nBlockAlign = static_cast<WORD>(channels * layout.containerBits / 8);
            format.Format.nAvgBytesPerSec = rate * format.Format.nBlockAlign;
            format.Format.cbSize = sizeof(format) - sizeof(format.Format);
            format.Samples.wValidBitsPerSample = layout.validBits;
            format.dwChannelMask = channels == mixChannels && mixMask ? mixMask :
                channels == 1 ? 0x4 : channels == 2 ? 0x3 : 0; // front centre; front left and right
            // KSDATAFORMAT_SUBTYPE_PCM / _IEEE_FLOAT, spelled out to need no extra import library.
            format.SubFormat = {static_cast<unsigned long>(layout.sample == OutputSample::Float32 ? 3 : 1),
                0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
            sample = layout.sample;
            if (supported(&format.Format)) return true;
        }
    }
    // Some older drivers take 16-bit stereo only in the plain structure.
    format = {};
    format.Format = {WAVE_FORMAT_PCM, 2, rate, rate * 4, 4, 16, 0};
    sample = OutputSample::Int16;
    return supported(&format.Format);
}
