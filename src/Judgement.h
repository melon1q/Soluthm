#pragma once

#include <cmath>

enum class TimingJudgement { PGreat, Great, Good, Bad, Poor };

inline constexpr double JUDGEMENT_PGREAT_SECONDS = 1.0 / 60.0;
inline constexpr double JUDGEMENT_GREAT_SECONDS = 1.0 / 30.0;
inline constexpr double JUDGEMENT_GOOD_SECONDS = 7.0 / 60.0;
inline constexpr double JUDGEMENT_BAD_SECONDS = 0.25;
inline constexpr double LONG_NOTE_RELEASE_WINDOW_SECONDS = 7.0 / 60.0;
inline constexpr double JUDGEMENT_WINDOW_SECONDS = JUDGEMENT_BAD_SECONDS;

inline TimingJudgement judgeTimingOffset(double offsetSeconds) {
    const double offset = std::abs(offsetSeconds);
    if (offset <= JUDGEMENT_PGREAT_SECONDS) return TimingJudgement::PGreat;
    if (offset <= JUDGEMENT_GREAT_SECONDS) return TimingJudgement::Great;
    if (offset <= JUDGEMENT_GOOD_SECONDS) return TimingJudgement::Good;
    if (offset <= JUDGEMENT_BAD_SECONDS) return TimingJudgement::Bad;
    return TimingJudgement::Poor;
}
