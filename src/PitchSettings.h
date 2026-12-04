#pragma once

#include <cmath>

// LR2's pitch control, as the Lunatic Vibes F reimplementation reads its three types: FREQUENCY moves
// speed and pitch together, KEY PITCH only the musical key, BGM SPEED only the tempo. It applies to a
// play (the chart and all its sounds), not to select-screen previews.
struct PitchSettings {
    static constexpr int typeCount = 3, maxSemitones = 12;
    static constexpr int frequency = 0, keyPitch = 1, bgmSpeed = 2;
    bool on{};
    int type{};
    int semitones{}; // -12..+12

    double ratio() const noexcept { return on ? std::pow(2.0, semitones / 12.0) : 1.0; }
    // How fast the chart and its sounds run.
    double speed() const noexcept { return type == keyPitch ? 1.0 : ratio(); }
    // How far the sounds' pitch moves.
    double transpose() const noexcept { return type == bgmSpeed ? 1.0 : ratio(); }
};
