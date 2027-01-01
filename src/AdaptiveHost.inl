// ADAPTIVE RANDOM in the game (AdaptiveRandom.h). What the player's plays say is read from the pattern cache on the
// history worker, the lanes are worked out on the loading worker, and the window thread puts them on the chart.
// A play with them is no record: no score, history row, automatic replay or IR score comes of it (PlayOutcome.h).
// Included from Main.cpp before the loading worker.

constexpr UINT WM_ADAPTIVE_PROFILES = WM_APP + 137;
constexpr int adaptivePlayLimit = 1000; // history rows looked through, the list length of the play history analysis

struct AdaptiveProfiles {
    std::wstring rule; // of the plays they came from
    std::array<bms::adaptive::Profile, static_cast<std::size_t>(bms::lastChartMode) + 1> modes{};
};
std::shared_ptr<const AdaptiveProfiles> gAdaptiveProfiles; // null until read, and then read as no plays at all

// Reads the plays the skill profile has worked out (SkillProfileHost.inl), the best one of each chart.
void requestAdaptiveProfiles() {
    if (!gWindow || skillCacheFile().empty()) return;
    gHistory.post([rule = ruleSuffix(), file = skillCacheFile(), target = gWindow](bms::history::Store& store) {
        auto out = std::make_unique<AdaptiveProfiles>();
        out->rule = rule;
        std::error_code error;
        if (bms::pattern::Cache cache; std::filesystem::exists(file, error) && cache.open(file)) {
            struct Best { double accuracy{}; bms::skill::Play play; };
            std::array<std::map<std::wstring, Best>, static_cast<std::size_t>(bms::lastChartMode) + 1> best;
            for (const auto& row : store.recentPlays(adaptivePlayLimit)) {
                if (row.rule != rule || row.abandoned || row.notes <= 0 || !row.hasReplay) continue;
                const auto data = cache.loadPlay(skillPlayName(row));
                auto play = data ? bms::skill::unpack(*data) : std::nullopt;
                if (!play) continue;
                const double accuracy = bms::judgementAccuracy(row.judgements, row.notes);
                const auto [at, added] = best[static_cast<std::size_t>(play->mode)].try_emplace(row.chart, Best{accuracy, *play});
                if (!added && accuracy > at->second.accuracy) at->second = {accuracy, *play};
            }
            for (std::size_t mode = 0; mode < best.size(); ++mode) {
                std::vector<bms::skill::Play> plays;
                plays.reserve(best[mode].size());
                for (const auto& [chart, one] : best[mode]) plays.push_back(one.play);
                out->modes[mode] = bms::adaptive::profileOf(plays);
            }
        }
        if (PostMessageW(target, WM_ADAPTIVE_PROFILES, 0, reinterpret_cast<LPARAM>(out.get()))) out.release();
    });
}
// The profiles of the rule in use, or null: plays under other rules were judged differently.
std::shared_ptr<const AdaptiveProfiles> adaptiveProfiles() {
    return gAdaptiveProfiles && gAdaptiveProfiles->rule == ruleSuffix() ? gAdaptiveProfiles : nullptr;
}

struct AdaptiveRequest {
    bms::adaptive::Settings settings;
    std::array<bool, 2> sides{};
    std::shared_ptr<const AdaptiveProfiles> profiles;
    std::uint64_t seed{};
};
// What the play about to load needs. Empty when its lanes are already known or the option is off; a side the chart
// turns out not to have is dropped by makeAdaptivePlan.
std::optional<AdaptiveRequest> adaptiveRequest() {
    if (gReplay || gGhost || gRetry || gPractice.enabled || gCourse.running()) return std::nullopt;
    AdaptiveRequest out{gAdaptiveSettings, {gLaneOption == bms::LaneOption::Adaptive && gTrainer.empty(), gLaneOption2P == bms::LaneOption::Adaptive}, adaptiveProfiles()};
    if (!out.sides[0] && !out.sides[1]) return std::nullopt;
    out.seed = (std::uint64_t(std::random_device{}()) << 32) ^ std::random_device{}();
    return out;
}
// Any thread: reads nothing but its arguments.
std::shared_ptr<const bms::adaptive::Plan> makeAdaptivePlan(const bms::Chart& chart, const AdaptiveRequest& request, const std::atomic_bool* cancel) {
    bms::adaptive::Plan plan;
    plan.settings = request.settings;
    for (int side = 0; side < 2; ++side)
        plan.sides[static_cast<std::size_t>(side)] = request.sides[static_cast<std::size_t>(side)] && bms::laneOptionKeys(chart, side).size() >= 2;
    if (!plan.sides[0] && !plan.sides[1]) return nullptr;
    static const bms::adaptive::Profile neutral;
    const auto& profile = request.profiles ? request.profiles->modes[static_cast<std::size_t>(chart.mode)] : neutral;
    plan.result = bms::adaptive::arrange(chart, plan.sides, plan.settings, profile, request.seed, cancel);
    return std::make_shared<const bms::adaptive::Plan>(std::move(plan));
}

// Puts the lanes on the chart of the play being prepared, before the lane option of the other side. False only for a
// replay whose lanes do not belong to the chart.
bool applyAdaptiveLanes(bms::Chart& chart, const std::shared_ptr<const bms::ReplayData>& recorded) {
    const std::array<bool, 2> sides{gPlayLaneOption == bms::LaneOption::Adaptive, gPlayLaneOption2P == bms::LaneOption::Adaptive};
    if (!sides[0] && !sides[1]) return true;
    std::shared_ptr<const bms::adaptive::Plan> plan;
    if (recorded) {
        if (!recorded->adaptive) return false;
        bms::adaptive::Plan saved;
        saved.settings.mode = bms::adaptive::modeFromInt(recorded->adaptive->mode);
        saved.settings.strength = std::clamp(recorded->adaptive->strength, 0, 100);
        saved.sides = sides;
        saved.result.lanes = recorded->adaptive->lanes;
        plan = std::make_shared<const bms::adaptive::Plan>(std::move(saved));
    } else if (gRetry && gRetry->adaptive) plan = gRetry->adaptive;
    else plan = gPlaybackJob.adaptive;
    // Without a loading worker (the host tests), or if the sides came out otherwise.
    if (!plan || plan->sides != sides)
        plan = makeAdaptivePlan(chart, {gAdaptiveSettings, sides, adaptiveProfiles(), gPlayLaneSeed}, nullptr);
    if (!plan) return !recorded;
    if (!bms::applyLaneArrangement(chart, plan->result.lanes)) {
        if (recorded) return false;
        auto original = *plan; // plays the chart as it is, and still as a play of this option
        original.result = {bms::laneArrangementOf(chart), 0, true};
        plan = std::make_shared<const bms::adaptive::Plan>(std::move(original));
    }
    gAdaptivePlan = std::move(plan);
    return true;
}

void drawPlayMessage(HDC dc, const std::wstring& line, int y, COLORREF color);
// The result screen of such a play, above any skin.
void drawAdaptiveResultNotice(HDC dc) {
    if (!gShowingResult || gCourseResultShown || !gAdaptivePlan || replaying()) return;
    constexpr COLORREF color = RGB(255, 214, 20);
    drawPlayMessage(dc, uiText(L"ADAPTIVE RANDOM · 비공식 플레이 · 로컬 스코어와 IR에 반영되지 않습니다"), 10, color);
    int top = 36;
    if (gAdaptivePlan->result.fallback) { drawPlayMessage(dc, uiText(L"최적화한 배치를 만들지 못해 원본 배치로 플레이했습니다"), top, color); top += 26; }
    if (gAdaptiveReplay) drawPlayMessage(dc, uiText(L"Ctrl+1~4 : 이 플레이의 리플레이 저장"), top, color);
}
