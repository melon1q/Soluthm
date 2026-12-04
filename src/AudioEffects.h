#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

// LR2's effector: three slots, each with a type, a target and two parameters, applied in slot order.
// How the parameters map follows the Lunatic Vibes F reimplementation; the tone is Soluthm's own.
enum class EffectType { Off, Reverb, Delay, LowPass, HighPass, Flanger, Chorus, Distortion };
enum class EffectTarget { Master, Key, Bgm };

struct EffectSettings {
    static constexpr int slotCount = 3, typeCount = 8, targetCount = 3;
    struct Slot {
        bool on{};
        int type{}, target{};
        int first{}, second{}; // 0..100
    };
    bool enabled{true}; // The settings screen's switch over all three slots.
    std::array<Slot, slotCount> slots{};

    // One 64-bit word (20 bits a slot, then the bypass), so the render thread never sees half a change.
    std::uint64_t pack() const noexcept {
        std::uint64_t word = enabled ? 0 : 1ull << 60;
        for (int i = 0; i < slotCount; ++i) {
            const Slot& slot = slots[i];
            const std::uint64_t bits = (slot.on ? 1u : 0u) |
                static_cast<unsigned>(std::clamp(slot.type, 0, typeCount - 1)) << 1 |
                static_cast<unsigned>(std::clamp(slot.target, 0, targetCount - 1)) << 4 |
                static_cast<unsigned>(std::clamp(slot.first, 0, 100)) << 6 |
                static_cast<unsigned>(std::clamp(slot.second, 0, 100)) << 13;
            word |= bits << (i * 20);
        }
        return word;
    }
    static EffectSettings unpack(std::uint64_t word) noexcept {
        EffectSettings settings;
        settings.enabled = (word >> 60 & 1) == 0;
        for (int i = 0; i < slotCount; ++i) {
            const auto bits = static_cast<unsigned>(word >> (i * 20) & 0xfffff);
            settings.slots[i] = {(bits & 1) != 0, static_cast<int>(bits >> 1 & 7), static_cast<int>(bits >> 4 & 3),
                static_cast<int>(bits >> 6 & 127), static_cast<int>(bits >> 13 & 127)};
        }
        return settings;
    }
    bool active(int slot) const noexcept {
        return enabled && slots[slot].on && slots[slot].type != static_cast<int>(EffectType::Off);
    }
    // True when a slot needs the key or BGM sounds apart from the rest of the mix.
    bool needsBuses() const noexcept {
        for (int i = 0; i < slotCount; ++i)
            if (active(i) && slots[i].target != static_cast<int>(EffectTarget::Master)) return true;
        return false;
    }
};

// Delay lines and filter history of one output stream. prepare() allocates; process() never does.
class EffectRack {
public:
    // Before the stream starts: a second of stereo delay line per slot.
    void prepare(std::uint32_t rate) {
        rate_ = rate;
        for (Slot& slot : slots_) {
            slot.line.assign(static_cast<std::size_t>(rate) * 21 / 20 * 2, 0.0f);
            slot.clear();
            slot.applied = 0;
        }
    }

    // In place on interleaved stereo: the active slots aimed at this target.
    void process(float* samples, std::size_t frames, EffectTarget target, const EffectSettings& settings) noexcept {
        for (int i = 0; i < EffectSettings::slotCount; ++i) {
            Slot& slot = slots_[i];
            const auto& wanted = settings.slots[i];
            if (slot.line.empty() || wanted.target != static_cast<int>(target)) continue;
            // A tail belongs to one type and target: switching either (or off and on) starts silent.
            const int key = settings.active(i) ? 1 + wanted.type * 4 + wanted.target : 0;
            if (key != slot.applied) {
                slot.clear();
                slot.applied = key;
            }
            if (!key) continue;
            const double first = wanted.first / 100.0, second = wanted.second / 100.0;
            switch (static_cast<EffectType>(wanted.type)) {
            case EffectType::Reverb: reverb(slot, samples, frames, first, second); break;
            case EffectType::Delay: delay(slot, samples, frames, first, second); break;
            case EffectType::LowPass: filter(slot, samples, frames, 22000.0 / std::pow(1.06, (1.0 - first) * 100.0), second, false); break;
            case EffectType::HighPass: filter(slot, samples, frames, 22.0 * std::pow(1.06, first * 100.0), second, true); break;
            case EffectType::Flanger:
                modulate(slot, samples, frames, std::min(20.0, 0.02 * std::pow(1.06, second * 100.0)), 0.0005, 0.005 * std::max(0.01, first));
                break;
            case EffectType::Chorus: modulate(slot, samples, frames, first * 20.0, 0.010, 0.008 * second); break;
            case EffectType::Distortion: distort(samples, frames, first); break;
            default: break;
            }
        }
    }

private:
    struct Slot {
        std::vector<float> line;
        std::array<std::size_t, 12> position{};
        std::array<double, 2> z1{}, z2{};
        double phase{};
        int applied{};
        void clear() noexcept {
            std::fill(line.begin(), line.end(), 0.0f);
            position = {};
            z1 = z2 = {};
            phase = 0;
        }
    };

    // A tail decaying through silence would otherwise reach denormals and cost CPU.
    static float flush(float value) noexcept { return std::abs(value) < 1e-12f ? 0.0f : value; }

    // Four combs and two all-passes a channel (Schroeder). first: decay up to 20 s, second: wet level.
    void reverb(Slot& slot, float* samples, std::size_t frames, double first, double second) noexcept {
        static constexpr std::array<double, 6> milliseconds{29.7, 37.1, 41.1, 43.7, 5.0, 1.7};
        const double decay = std::clamp(first * 20.0, 0.1, 20.0);
        const float wet = static_cast<float>(std::sqrt(second));
        std::array<std::size_t, 12> length{}, offset{};
        std::array<float, 12> feedback{};
        std::size_t total = 0;
        for (std::size_t i = 0; i < length.size(); ++i) {
            // The right channel's lines are a little longer, which widens the tail.
            const double time = (milliseconds[i % 6] + (i >= 6 ? 0.5 : 0.0)) / 1000.0;
            length[i] = std::max<std::size_t>(1, static_cast<std::size_t>(time * rate_));
            offset[i] = total;
            total += length[i];
            feedback[i] = static_cast<float>(std::pow(10.0, -3.0 * time / decay));
        }
        if (total > slot.line.size()) return;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            for (std::size_t channel = 0; channel < 2; ++channel) {
                float& sample = samples[frame * 2 + channel];
                const std::size_t base = channel * 6;
                float tail = 0;
                for (std::size_t i = base; i < base + 4; ++i) {
                    float& cell = slot.line[offset[i] + slot.position[i]];
                    tail += cell * 0.25f;
                    cell = flush(sample + cell * feedback[i]);
                    if (++slot.position[i] == length[i]) slot.position[i] = 0;
                }
                for (std::size_t i = base + 4; i < base + 6; ++i) {
                    float& cell = slot.line[offset[i] + slot.position[i]];
                    const float delayed = cell;
                    cell = flush(tail + delayed * 0.7f);
                    tail = delayed - cell * 0.7f;
                    if (++slot.position[i] == length[i]) slot.position[i] = 0;
                }
                sample += tail * wet;
            }
        }
    }

    // first: echo time up to 1 s, second: wet level. Each echo feeds back at half level.
    void delay(Slot& slot, float* samples, std::size_t frames, double first, double second) noexcept {
        const std::size_t size = slot.line.size() / 2;
        const std::size_t back = std::clamp<std::size_t>(static_cast<std::size_t>(std::max(0.001, first) * rate_), 1, size - 1);
        const float wet = static_cast<float>(std::sqrt(second));
        std::size_t& write = slot.position[0];
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const std::size_t read = (write + size - back) % size;
            for (std::size_t channel = 0; channel < 2; ++channel) {
                float& sample = samples[frame * 2 + channel];
                const float echo = slot.line[read * 2 + channel];
                slot.line[write * 2 + channel] = flush(sample + echo * 0.5f);
                sample += echo * wet;
            }
            if (++write == size) write = 0;
        }
    }

    // RBJ cookbook low or high pass. resonance 0..1 is a Q of 1..10.
    void filter(Slot& slot, float* samples, std::size_t frames, double cutoff, double resonance, bool high) noexcept {
        const double omega = 6.283185307179586 * std::min(cutoff, rate_ * 0.45) / rate_;
        const double cosine = std::cos(omega), alpha = std::sin(omega) / (2.0 * (1.0 + 9.0 * resonance));
        const double a0 = 1.0 + alpha;
        const double b1 = (high ? -(1.0 + cosine) : 1.0 - cosine) / a0;
        const double b0 = std::abs(b1) / 2.0;
        const double a1 = -2.0 * cosine / a0, a2 = (1.0 - alpha) / a0;
        for (std::size_t channel = 0; channel < 2; ++channel) {
            double z1 = slot.z1[channel], z2 = slot.z2[channel];
            for (std::size_t frame = 0; frame < frames; ++frame) {
                float& sample = samples[frame * 2 + channel];
                const double in = sample;
                const double out = b0 * in + z1;
                z1 = b1 * in - a1 * out + z2;
                z2 = b0 * in - a2 * out;
                sample = static_cast<float>(out);
            }
            slot.z1[channel] = std::abs(z1) < 1e-15 ? 0.0 : z1;
            slot.z2[channel] = std::abs(z2) < 1e-15 ? 0.0 : z2;
        }
    }

    // Flanger and chorus: an equal mix with a copy whose delay swings between base and base + depth seconds.
    void modulate(Slot& slot, float* samples, std::size_t frames, double hertz, double base, double depth) noexcept {
        const std::size_t size = slot.line.size() / 2;
        std::size_t& write = slot.position[0];
        const double step = 6.283185307179586 * hertz / rate_;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const double back = (base + depth * (0.5 + 0.5 * std::sin(slot.phase))) * rate_;
            const double at = static_cast<double>(write) + static_cast<double>(size) - back;
            const std::size_t whole = static_cast<std::size_t>(at);
            const float part = static_cast<float>(at - whole);
            for (std::size_t channel = 0; channel < 2; ++channel) {
                float& sample = samples[frame * 2 + channel];
                slot.line[write * 2 + channel] = sample;
                const float a = slot.line[whole % size * 2 + channel], b = slot.line[(whole + 1) % size * 2 + channel];
                sample = (sample + a + (b - a) * part) * 0.5f;
            }
            if (++write == size) write = 0;
            slot.phase += step;
            if (slot.phase > 6.283185307179586) slot.phase -= 6.283185307179586;
        }
    }

    // Soft clipping that tightens as the level rises; 0 leaves the signal as it is.
    static void distort(float* samples, std::size_t frames, double level) noexcept {
        const float amount = static_cast<float>(std::min(level, 0.99));
        const float k = 2.0f * amount / (1.0f - amount);
        for (std::size_t i = 0; i < frames * 2; ++i) {
            const float x = std::clamp(samples[i] / 32768.0f, -1.0f, 1.0f);
            samples[i] = (1.0f + k) * x / (1.0f + k * std::abs(x)) * 32768.0f;
        }
    }

    std::array<Slot, EffectSettings::slotCount> slots_{};
    std::uint32_t rate_{44100};
};
