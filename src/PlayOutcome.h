#pragma once

namespace bms {

// What the pause menu's QUIT does. A scored play ends as a failure (the same path as an empty gauge),
// while practice and the no-input benchmark never fail and so keep going straight back to song select.
enum class PauseQuitAction { ReturnToSelect, FailToResult };

constexpr PauseQuitAction pauseQuitAction(bool playing, bool practice, bool noInputBenchmark) noexcept {
    return playing && !practice && !noInputBenchmark ? PauseQuitAction::FailToResult : PauseQuitAction::ReturnToSelect;
}

struct PlayOutcome {
    bool cleared{};
    bool failed{};
};

// A play the player gave up on counts as failed whatever the gauge says, and never as cleared.
constexpr PlayOutcome playOutcome(bool gaugeClearConditionMet, bool gaugeDepleted, bool abandoned) noexcept {
    const bool failed = gaugeDepleted || abandoned;
    return {gaugeClearConditionMet && !failed, failed};
}

} // namespace bms
