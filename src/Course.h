#pragma once
// Courses (dan / class certification): an ordered list of charts played back to back on one gauge, with
// constraints, and a result for the whole run. Courses come from a difficulty table's header ("course":
// an array of arrays of {name, md5[] or sha256[], constraint[], trophy[]}, the format beatoraja's table
// tools publish). This file holds the model, the parser, the run state machine and the course record; the
// host (Main.cpp) only starts stages and forwards what each stage scored.
//
// Constraints that are applied: grade / grade_mirror / grade_random (lane option limit, and no EASY gauge),
// no_speed, judge restrictions, LN types and 5/7/9-key gauges. Unknown rules prevent ranked saves.
#include "JsonValue.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace bms::course {

struct Trophy { std::wstring name; double missRate{100}, scoreRate{0}; };
struct Stage { std::wstring md5, sha256; };
struct Course {
    std::wstring name;
    std::vector<Stage> stages;
    std::vector<std::wstring> constraint; // lower case, as published
    std::vector<Trophy> trophies;         // in the order published (easiest first)
};

namespace detail {
inline std::wstring cleanHash(std::wstring text) {
    const auto first = text.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos) return {};
    text = text.substr(first, text.find_last_not_of(L" \t\r\n") - first + 1);
    for (auto& c : text) c = static_cast<wchar_t>(std::towlower(c));
    return text;
}
inline std::wstring cleanText(std::wstring text) {
    const auto first = text.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos) return {};
    return text.substr(first, text.find_last_not_of(L" \t\r\n") - first + 1);
}
} // namespace detail

// The "course" value of a table header: an array of arrays of course objects (a flat array of objects is
// accepted too). A course whose chart list holds an entry with no usable hash is dropped as a whole,
// since the order of the stages is the course.
inline std::vector<Course> parseCourses(const JsonValue& list) {
    std::vector<Course> courses;
    const auto add = [&](const JsonValue& item) {
        if (item.type != JsonValue::Type::Object) return;
        Course course;
        course.name = detail::cleanText(item[L"name"].str());
        const auto& md5 = item[L"md5"].array;
        const auto& sha = item[L"sha256"].array;
        for (size_t i = 0, n = std::max(md5.size(), sha.size()); i < n; ++i) {
            Stage stage;
            if (i < md5.size()) stage.md5 = detail::cleanHash(md5[i].str());
            if (i < sha.size()) stage.sha256 = detail::cleanHash(sha[i].str());
            if (stage.md5.size() != 32) stage.md5.clear();
            if (stage.sha256.size() != 64) stage.sha256.clear();
            if (stage.md5.empty() && stage.sha256.empty()) return;
            course.stages.push_back(std::move(stage));
        }
        if (course.stages.empty()) return;
        for (const auto& value : item[L"constraint"].array)
            if (auto text = detail::cleanHash(value.str()); !text.empty()) course.constraint.push_back(std::move(text));
        for (const auto& value : item[L"trophy"].array) {
            if (value.type != JsonValue::Type::Object) continue;
            Trophy trophy{detail::cleanText(value[L"name"].str()), value[L"missrate"].num(100), value[L"scorerate"].num(0)};
            if (!trophy.name.empty()) course.trophies.push_back(std::move(trophy));
        }
        if (course.name.empty()) course.name = L"COURSE";
        courses.push_back(std::move(course));
    };
    for (const auto& item : list.array) {
        if (item.type == JsonValue::Type::Array) for (const auto& inner : item.array) add(inner);
        else add(item);
    }
    return courses;
}

// ---- constraints ---------------------------------------------------------------------------------
enum class LaneRule { Free, Off, Mirror, Random }; // the most a course lets the player's lane option do
struct Constraints {
    int lnOverride{},judgeLimit{},gaugeKeys{};
    bool grade{};                       // class course: no EASY gauge, lane option limited by laneRule
    LaneRule laneRule{LaneRule::Free};
    bool noSpeed{};                     // hi-speed cannot be changed
    std::vector<std::wstring> unsupported;
};
inline Constraints constraintsOf(const Course& course) {
    Constraints out;
    for (const auto& text : course.constraint) {
        if (text == L"grade") { out.grade = true; out.laneRule = LaneRule::Off; }
        else if (text == L"grade_mirror") { out.grade = true; out.laneRule = LaneRule::Mirror; }
        else if (text == L"grade_random") { out.grade = true; out.laneRule = LaneRule::Random; }
        else if (text == L"no_speed") out.noSpeed = true;
        else if (text == L"gauge_lr2") {} // this player's gauges are LR2's already
        else if(text==L"no_good"||text==L"no_great")out.judgeLimit=std::max(out.judgeLimit,text==L"no_good"?1:2);
        else if(text==L"gauge_5k"||text==L"gauge_7k"||text==L"gauge_9k"){
            const int keys=text[6]-L'0';
            if(out.gaugeKeys && out.gaugeKeys!=keys)out.unsupported.push_back(text);
            out.gaugeKeys=keys;
        }
        else if (text == L"ln" || text == L"cn" || text == L"hcn") {
            const int mode = text == L"ln" ? 1 : text == L"cn" ? 2 : 3;
            if (out.lnOverride && out.lnOverride != mode) out.unsupported.push_back(text);
            out.lnOverride = mode;
        } else out.unsupported.push_back(text);
    }
    return out;
}
// The player's lane option (0 OFF, 1 MIRROR, 2 RANDOM, 3 S-RANDOM, ...) as the course allows it.
inline int restrictLaneOption(const Constraints& constraints, int option) noexcept {
    switch (constraints.laneRule) {
    case LaneRule::Off: return 0;
    case LaneRule::Mirror: return option == 1 ? 1 : 0;
    case LaneRule::Random: return option == 1 || option == 2 ? option : 0; // S-RANDOM and the later ones are not allowed
    default: return option;
    }
}

// ---- finding the charts in the library -----------------------------------------------------------
class LibraryIndex {
    struct Slot { int index{-1}; bool playable{}; };
    std::unordered_map<std::wstring, Slot> md5_, sha256_;
    static void put(std::unordered_map<std::wstring, Slot>& map, const std::wstring& hash, int index, bool playable) {
        if (hash.empty()) return;
        auto& slot = map[hash];
        if (slot.index < 0 || (!slot.playable && playable)) slot = {index, playable};
    }
public:
    void clear() { md5_.clear(); sha256_.clear(); }
    void add(int index, const std::wstring& md5, const std::wstring& sha256, bool playable) {
        put(md5_, md5, index, playable);
        put(sha256_, sha256, index, playable);
    }
    int find(const Stage& stage) const {
        if (!stage.md5.empty()) if (const auto at = md5_.find(stage.md5); at != md5_.end()) return at->second.index;
        if (!stage.sha256.empty()) if (const auto at = sha256_.find(stage.sha256); at != sha256_.end()) return at->second.index;
        return -1;
    }
};
// Library chart index per stage, -1 for a stage the library lacks.
inline std::vector<int> resolve(const Course& course, const LibraryIndex& library) {
    std::vector<int> out;
    out.reserve(course.stages.size());
    for (const auto& stage : course.stages) out.push_back(library.find(stage));
    return out;
}
inline size_t ownedStages(const std::vector<int>& resolved) {
    return static_cast<size_t>(std::count_if(resolved.begin(), resolved.end(), [](int i) { return i >= 0; }));
}

// ---- the run -------------------------------------------------------------------------------------
struct StageResult {
    int exScore{}, noteCount{}, missCount{};
    int maxCombo{}, points{};     // for the course result: the best stage combo, LR2 score points
    std::array<int, 5> judgements{};
    double gauge{};              // the gauge when the stage ended, carried into the next one
    bool depleted{}, abandoned{};
    bool clearConditionMet{};    // the gauge's own clear condition (only the last stage needs it)
};
struct Totals {
    int exScore{}, noteCount{}, missCount{};
    int maxCombo{};
    long long notePoints{};       // each stage's points times its notes
    int points() const noexcept { return noteCount > 0 ? static_cast<int>(notePoints / noteCount) : 0; }
    std::array<int, 5> judgements{};
    double exRate() const noexcept { return noteCount > 0 ? exScore * 100.0 / (noteCount * 2.0) : 0.0; }
    double missRate() const noexcept { return noteCount > 0 ? missCount * 100.0 / noteCount : 0.0; }
};

enum class State { Idle, Playing, Between, Cleared, Failed };

class Run {
    Course course_;
    Constraints constraints_;
    std::vector<int> charts_;
    size_t stage_{};
    State state_{State::Idle};
    bool aborted_{};
    double gauge_{};
    Totals totals_;
    size_t failedStage_{};
public:
    // charts: the library chart for every stage, in order (none may be -1).
    bool start(Course course, std::vector<int> charts) {
        if (course.stages.empty() || charts.size() != course.stages.size() ||
            std::any_of(charts.begin(), charts.end(), [](int i) { return i < 0; })) return false;
        *this = Run{};
        constraints_ = constraintsOf(course);
        course_ = std::move(course);
        charts_ = std::move(charts);
        state_ = State::Playing;
        return true;
    }
    State state() const noexcept { return state_; }
    bool running() const noexcept { return state_ == State::Playing || state_ == State::Between; }
    bool active() const noexcept { return state_ != State::Idle; }
    bool continues() const noexcept { return state_ == State::Between; }
    bool aborted() const noexcept { return aborted_; }
    const Course& course() const noexcept { return course_; }
    const Constraints& constraints() const noexcept { return constraints_; }
    size_t stage() const noexcept { return stage_; }
    size_t stageCount() const noexcept { return charts_.size(); }
    bool finalStage() const noexcept { return stage_ + 1 >= charts_.size(); }
    int chartIndex() const noexcept { return stage_ < charts_.size() ? charts_[stage_] : -1; }
    int chartAt(size_t stage) const noexcept { return stage < charts_.size() ? charts_[stage] : -1; }
    size_t failedStage() const noexcept { return failedStage_; }
    // The gauge value the next stage starts at; only meaningful from the second stage.
    double carriedGauge() const noexcept { return gauge_; }
    const Totals& totals() const noexcept { return totals_; }

    // What the stage that just ended scored.
    void stageFinished(const StageResult& result) {
        if (state_ != State::Playing) return;
        totals_.exScore += result.exScore;
        totals_.noteCount += result.noteCount;
        totals_.missCount += result.missCount;
        totals_.maxCombo = std::max(totals_.maxCombo, result.maxCombo);
        totals_.notePoints += static_cast<long long>(result.points) * result.noteCount;
        for (size_t i = 0; i < totals_.judgements.size(); ++i) totals_.judgements[i] += result.judgements[i];
        gauge_ = result.gauge;
        if (result.depleted || result.abandoned) { state_ = State::Failed; failedStage_ = stage_; aborted_ = result.abandoned && !result.depleted; }
        else if (finalStage()) {
            state_ = result.clearConditionMet ? State::Cleared : State::Failed;
            failedStage_ = stage_;
        } else state_ = State::Between;
    }
    // The chart of the next stage, or -1 when the run is not waiting for one.
    int advance() {
        if (state_ != State::Between) return -1;
        ++stage_;
        state_ = State::Playing;
        return charts_[stage_];
    }
    // The library moved the next stage's chart: keep the course on it.
    void retarget(int chartIndex) { if (stage_ < charts_.size() && chartIndex >= 0) charts_[stage_] = chartIndex; }
    // The player left (load failure, quit before a stage ended): the course is over, not cleared.
    void abort() {
        if (!running()) return;
        state_ = State::Failed;
        failedStage_ = stage_;
        aborted_ = true;
    }
    void reset() { *this = Run{}; }
};

// ---- trophies and the course record --------------------------------------------------------------
// Index into course.trophies of the best trophy the cleared run earned, or -1. A trophy needs the miss
// rate at or under its missrate and the EX score rate at or over its scorerate.
inline int earnedTrophy(const Course& course, const Totals& totals) {
    int best = -1;
    for (size_t i = 0; i < course.trophies.size(); ++i)
        if (totals.missRate() <= course.trophies[i].missRate && totals.exRate() >= course.trophies[i].scoreRate) best = static_cast<int>(i);
    return best;
}

struct Record {
    int played{}, cleared{}, bestEx{}, bestTrophy{-1};
    bool operator==(const Record&) const = default;
};
// Folds one finished run into the record. Returns true when something besides the play count improved.
inline bool applyRun(Record& record, const Run& run) {
    if (run.state() != State::Cleared && run.state() != State::Failed) return false;
    if (run.totals().noteCount == 0) return false; // quit before any stage ended: not a play
    ++record.played;
    if (run.state() != State::Cleared) return false;
    ++record.cleared;
    bool improved = false;
    if (run.totals().exScore > record.bestEx) { record.bestEx = run.totals().exScore; improved = true; }
    if (const int trophy = earnedTrophy(run.course(), run.totals()); trophy > record.bestTrophy) { record.bestTrophy = trophy; improved = true; }
    return improved;
}

// A course is the same course when its charts, their order and its constraints are the same; the name
// can change on the table without losing the record.
inline std::wstring recordKey(const Course& course) {
    std::uint64_t hash = 14695981039346656037ull;
    const auto add = [&hash](const std::wstring& text) {
        for (const wchar_t c : text) { hash ^= static_cast<std::uint64_t>(c); hash *= 1099511628211ull; }
        hash ^= 0x7c; hash *= 1099511628211ull;
    };
    for (const auto& stage : course.stages) add(!stage.md5.empty() ? stage.md5 : stage.sha256);
    std::vector<std::wstring> constraints = course.constraint;
    std::sort(constraints.begin(), constraints.end());
    for (const auto& text : constraints) add(text);
    wchar_t buffer[17];
    swprintf_s(buffer, L"%016llx", static_cast<unsigned long long>(hash));
    return buffer;
}

// course-records.ini next to the other settings; one section per course key.
inline Record loadRecord(const std::filesystem::path& file, const std::wstring& key) {
    Record record;
    if (file.empty()) return record;
    const auto read = [&](const wchar_t* name, int fallback) {
        return static_cast<int>(GetPrivateProfileIntW(key.c_str(), name, fallback, file.c_str()));
    };
    record.played = std::max(0, read(L"Played", 0));
    record.cleared = std::max(0, read(L"Cleared", 0));
    record.bestEx = std::max(0, read(L"BestEx", 0));
    record.bestTrophy = std::clamp(read(L"BestTrophy", -1), -1, 64);
    return record;
}
inline bool saveRecord(const std::filesystem::path& file, const std::wstring& key, const Record& record) {
    if (file.empty()) return false;
    const auto write = [&](const wchar_t* name, int value) {
        return WritePrivateProfileStringW(key.c_str(), name, std::to_wstring(value).c_str(), file.c_str()) != 0;
    };
    return write(L"Played", record.played) & write(L"Cleared", record.cleared) &
           write(L"BestEx", record.bestEx) & write(L"BestTrophy", record.bestTrophy);
}

// "BRONZE", "SILVER", "GOLD" for the usual medal names, otherwise the name as published.
inline std::wstring trophyLabel(const Trophy& trophy) {
    std::wstring name = trophy.name;
    for (auto& c : name) c = static_cast<wchar_t>(std::towupper(c));
    constexpr wchar_t suffix[] = L"MEDAL";
    if (name.size() > 5 && name.compare(name.size() - 5, 5, suffix) == 0) name.resize(name.size() - 5);
    return name;
}

} // namespace bms::course
