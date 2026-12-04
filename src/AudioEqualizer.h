#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

// LR2's equalizer: seven peaking bands over the whole mix, each -12..+12 dB.
// The band frequencies are the ones the LR2 select skin prints beside its sliders.
struct EqualizerSettings {
    static constexpr int bandCount = 7;
    static constexpr int maxGainDb = 12;
    bool enabled{};
    std::array<int, bandCount> gains{}; // dB

    // One 64-bit word (a byte per band, then the switch), so the render thread never sees half a change.
    std::uint64_t pack() const noexcept {
        std::uint64_t word = enabled ? 1ull << 56 : 0;
        for (int band = 0; band < bandCount; ++band) {
            const int gain = std::clamp(gains[band], -maxGainDb, maxGainDb);
            word |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(gain)) << (band * 8);
        }
        return word;
    }
    static EqualizerSettings unpack(std::uint64_t word) noexcept {
        EqualizerSettings settings;
        settings.enabled = (word >> 56 & 1) != 0;
        for (int band = 0; band < bandCount; ++band)
            settings.gains[band] = static_cast<std::int8_t>(word >> (band * 8) & 0xff);
        return settings;
    }
};

// Filter history of one output stream. Only the thread that mixes that stream touches it.
class Equalizer {
public:
    static constexpr std::array<double, EqualizerSettings::bandCount> frequencies{
        62.0, 160.0, 400.0, 1000.0, 2500.0, 6300.0, 16000.0};

    void reset() noexcept { bands_ = {}; applied_ = 0; rate_ = 0; active_ = 0; }

    // In place on interleaved stereo. Does nothing while off or flat.
    void process(float* samples, std::size_t frames, std::uint32_t rate, std::uint64_t settings) noexcept {
        if (settings != applied_ || rate != rate_) configure(rate, settings);
        for (int i = 0; i < active_; ++i) {
            Band& band = bands_[order_[i]];
            for (std::size_t channel = 0; channel < 2; ++channel) {
                double z1 = band.z1[channel], z2 = band.z2[channel];
                for (std::size_t frame = 0; frame < frames; ++frame) {
                    float& sample = samples[frame * 2 + channel];
                    const double in = sample;
                    const double out = band.b0 * in + z1;
                    z1 = band.b1 * in - band.a1 * out + z2;
                    z2 = band.b2 * in - band.a2 * out;
                    sample = static_cast<float>(out);
                }
                // A tail decaying through silence would otherwise reach denormals and cost CPU.
                band.z1[channel] = std::abs(z1) < 1e-15 ? 0.0 : z1;
                band.z2[channel] = std::abs(z2) < 1e-15 ? 0.0 : z2;
            }
        }
    }

private:
    struct Band { double b0{1}, b1{}, b2{}, a1{}, a2{}; std::array<double, 2> z1{}, z2{}; };

    // RBJ cookbook peaking filter. Q 1 gives each band about the spacing to its neighbours.
    void configure(std::uint32_t rate, std::uint64_t settings) noexcept {
        applied_ = settings;
        rate_ = rate;
        active_ = 0;
        const EqualizerSettings values = EqualizerSettings::unpack(settings);
        for (int index = 0; index < EqualizerSettings::bandCount; ++index) {
            Band& band = bands_[index];
            // A band too close to Nyquist for this output rate is left out.
            if (!values.enabled || values.gains[index] == 0 || frequencies[index] >= rate * 0.45) {
                band = {};
                continue;
            }
            const double amplitude = std::pow(10.0, values.gains[index] / 40.0);
            const double omega = 6.283185307179586 * frequencies[index] / rate;
            const double alpha = std::sin(omega) / 2.0, cosine = std::cos(omega);
            const double a0 = 1.0 + alpha / amplitude;
            band.b0 = (1.0 + alpha * amplitude) / a0;
            band.b1 = band.a1 = -2.0 * cosine / a0;
            band.b2 = (1.0 - alpha * amplitude) / a0;
            band.a2 = (1.0 - alpha / amplitude) / a0;
            order_[active_++] = index;
        }
    }

    std::array<Band, EqualizerSettings::bandCount> bands_{};
    std::array<int, EqualizerSettings::bandCount> order_{};
    int active_{};
    std::uint64_t applied_{};
    std::uint32_t rate_{};
};
