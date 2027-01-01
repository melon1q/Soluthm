#pragma once
// Replays: what a play did, in the order it did it, and the files they are kept in.
//
// A replay is not just the key presses. Holds, mines and missed notes are judged once per frame, and
// their order against a key press decides the combo and (through its limits) the gauge, so a replay
// also keeps every frame tick that changed the play. Playing a replay runs exactly those steps with
// the recorded times and judges nothing else, so the result does not depend on the frame rate or on
// the timing offsets set while watching.
//
// With the steps it keeps what is needed to rebuild the same play: the parser's #RANDOM seeds, the
// lane option and its seed, the gauge and the judgement profile, and a fingerprint of the arranged
// notes that has to match before the replay is played. A play of ADAPTIVE RANDOM keeps its lanes themselves:
// they came from the player's plays of that day.
#include "BmsParser.h"
#include "LaneArrangement.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

namespace bms {

// Press and Release are judged key input. Lift is a key that came up without being judged (paused,
// or the window lost focus). Tick is a frame whose time alone changed the play. Quit ends the play.
// LaneOffset sets a lane's own judge offset from there on: its judge field holds milliseconds. The judge time
// of every other step is the common one, without the lane's offset.
enum class ReplayAction : char { Press = 'P', ScratchA='A', ScratchB='B', Reverse='V', Release = 'R', Lift = 'L', Tick = 'T', Quit = 'Q', LaneOffset = 'O' };

struct ReplayEvent {
    ReplayAction action{ReplayAction::Tick};
    int lane{};
    double playhead{};  // The heard song time of the step; a replay runs it once the song gets here.
    double judge{};     // The time it was judged at.
    bool operator==(const ReplayEvent&) const = default;
};

// The lanes ADAPTIVE RANDOM gave the play, before the lane option of the other side. Version, mode and strength say
// how they came about (AdaptiveRandom.h); playing them back needs the lanes alone.
struct AdaptiveLanes {
    int version{}, mode{}, strength{};
    LaneArrangement lanes;
    bool operator==(const AdaptiveLanes&) const = default;
};

struct ReplayData {
    std::wstring chartKey;                        // The chart's record key.
    std::uint64_t layout{};                       // replayLayoutFingerprint of the arranged chart.
    std::uint64_t controlSeed{}, optionSeed{};    // Chart::controlSeed and Chart::optionSeed.
    std::uint64_t laneSeed{};
    int trainer{},assists{},sRandomCorrection{}; // absent in legacy replays
    int laneOption{}, gaugeMode{}, judgementProfile{};
    int laneOption2P{};                           // The 2P side's lane option; absent (OFF) in replays saved before it existed.
    int dpOption{};                               // bms::DpOption (only FLIP is ever recorded); absent (OFF) in older replays.
    // Gauge auto shift and its bottom gauge (GrooveGauge.h); absent (OFF) in older replays.
    int gaugeAutoShift{}, gaugeShiftBottom{};
    // The result of the recorded play.
    int exScore{}, maxCombo{};
    bool cleared{};
    int missCount{};                              // BP, counting the notes an early end never reached; absent in older replays.
    std::array<int,5> judgements{};
    long long savedAt{};                          // Seconds since 1970.
    bool emptyPoor{};                             // Played with empty POOR; absent in older replays, which play back without it.
    bool lr2Judgement{};                          // Absent in replays recorded with the original Soluthm timing rules.
    std::optional<AdaptiveLanes> adaptive;        // Only with LaneOption::Adaptive; absent in every other replay.
    std::vector<ReplayEvent> events;
    bool operator==(const ReplayData&) const = default;
};

inline constexpr std::size_t replayEventLimit = 500'000;
inline constexpr std::size_t replayFileByteLimit = 32u << 20;

// The notes and mines as they are played, after #RANDOM, chart options and the lane option. Times are
// rounded to microseconds.
inline std::uint64_t replayLayoutFingerprint(const Chart& chart) {
    std::uint64_t hash = 14695981039346656037ull;
    const auto add = [&hash](std::int64_t value) {
        for (int byte = 0; byte < 8; ++byte) {
            hash ^= static_cast<std::uint8_t>(static_cast<std::uint64_t>(value) >> (byte * 8));
            hash *= 1099511628211ull;
        }
    };
    const auto time = [&add](double seconds) { add(std::isfinite(seconds) ? std::llround(seconds * 1e6) : -1); };
    add(static_cast<int>(chart.mode));
    add(static_cast<std::int64_t>(chart.notes.size()));
    for (const auto& note : chart.notes) {
        add(note.lane); time(note.timeSeconds); time(note.lengthSeconds); add(static_cast<int>(note.mode));
    }
    add(static_cast<std::int64_t>(chart.mines.size()));
    for (const auto& mine : chart.mines) { add(mine.lane); time(mine.timeSeconds); time(mine.damage); }
    return hash;
}

namespace replay_detail {
inline std::string narrow(const std::wstring& value) {
    if (value.empty()) return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(std::max(0, size)), '\0');
    if (size > 0) WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), out.data(), size, nullptr, nullptr);
    return out;
}
inline std::wstring widen(std::string_view value) {
    if (value.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(std::max(0, size)), L'\0');
    if (size > 0) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), out.data(), size);
    return out;
}
// Shortest text that reads back as the same double.
inline void append(std::string& out, double value) {
    char buffer[64];
    const auto end = std::to_chars(buffer, buffer + sizeof(buffer), value).ptr;
    out.append(buffer, end);
}
template <class Number>
bool read(std::string_view text, Number& value) {
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return !text.empty() && error == std::errc{} && end == text.data() + text.size();
}
inline std::string_view takeUntil(std::string_view& text, char separator) {
    const auto at = text.find(separator);
    const auto head = text.substr(0, at);
    text.remove_prefix(at == std::string_view::npos ? text.size() : at + 1);
    return head;
}
} // namespace replay_detail

inline std::string serializeReplay(const ReplayData& data) {
    std::string out = "SMREPLAY 1\n";
    const auto line = [&out](const char* key, const std::string& value) { out += key; out += '='; out += value; out += '\n'; };
    line("chart", replay_detail::narrow(data.chartKey));
    line("layout", std::to_string(data.layout));
    line("controlSeed", std::to_string(data.controlSeed));
    line("optionSeed", std::to_string(data.optionSeed));
    if(data.trainer)line("trainer",std::to_string(data.trainer));
    if(data.sRandomCorrection)line("sRandomCorrection","1");
    if(data.assists)line("assists",std::to_string(data.assists));
    line("laneSeed", std::to_string(data.laneSeed));
    line("laneOption", std::to_string(data.laneOption));
    line("laneOption2P", std::to_string(data.laneOption2P));
    line("dpOption", std::to_string(data.dpOption));
    line("gauge", std::to_string(data.gaugeMode));
    line("gaugeAutoShift", std::to_string(data.gaugeAutoShift));
    line("gaugeShiftBottom", std::to_string(data.gaugeShiftBottom));
    line("profile", std::to_string(data.judgementProfile));
    line("exScore", std::to_string(data.exScore));
    line("maxCombo", std::to_string(data.maxCombo));
    line("cleared", data.cleared ? "1" : "0");
    line("missCount", std::to_string(data.missCount));
    for (std::size_t i = 0; i < data.judgements.size(); ++i)
        line(("judge" + std::to_string(i)).c_str(), std::to_string(data.judgements[i]));
    line("savedAt", std::to_string(data.savedAt));
    line("emptyPoor", data.emptyPoor ? "1" : "0");
    line("lr2Judgement", data.lr2Judgement ? "1" : "0");
    if (data.adaptive) {
        line("adaptive", std::to_string(data.adaptive->version) + ' ' + std::to_string(data.adaptive->mode) + ' ' + std::to_string(data.adaptive->strength));
        line("adaptiveNotes", data.adaptive->lanes.notes);
        line("adaptiveHidden", data.adaptive->lanes.invisible);
        line("adaptiveMines", data.adaptive->lanes.mines);
    }
    line("events", std::to_string(data.events.size()));
    out.reserve(out.size() + data.events.size() * 48);
    for (const auto& event : data.events) {
        out += static_cast<char>(event.action);
        out += ' '; out += std::to_string(event.lane);
        out += ' '; replay_detail::append(out, event.playhead);
        out += ' '; replay_detail::append(out, event.judge);
        out += '\n';
    }
    out += "end\n";
    return out;
}

// Nothing for a damaged, truncated or unknown-version file.
inline std::optional<ReplayData> parseReplay(std::string_view text) {
    using replay_detail::read;
    using replay_detail::takeUntil;
    if (text.size() > replayFileByteLimit || takeUntil(text, '\n') != "SMREPLAY 1") return std::nullopt;
    std::unordered_map<std::string_view, std::string_view> header;
    for (;;) {
        if (text.empty() || header.size() > 64) return std::nullopt;
        auto value = takeUntil(text, '\n');
        const auto key = takeUntil(value, '=');
        header.emplace(key, value);
        if (key == "events") break;
    }
    ReplayData data;
    bool valid = true;
    const auto number = [&](const char* key, auto& out) {
        const auto found = header.find(key);
        valid = valid && found != header.end() && read(found->second, out);
    };
    number("layout", data.layout);
    number("controlSeed", data.controlSeed);
    number("optionSeed", data.optionSeed);
    if(header.count("trainer"))number("trainer",data.trainer);
    if(header.count("sRandomCorrection"))number("sRandomCorrection",data.sRandomCorrection);
    if(header.count("assists"))number("assists",data.assists);
    number("laneSeed", data.laneSeed);
    number("laneOption", data.laneOption);
    if (header.find("laneOption2P") != header.end()) number("laneOption2P", data.laneOption2P);
    if (header.find("dpOption") != header.end()) number("dpOption", data.dpOption);
    number("gauge", data.gaugeMode);
    if (header.find("gaugeAutoShift") != header.end()) number("gaugeAutoShift", data.gaugeAutoShift);
    if (header.find("gaugeShiftBottom") != header.end()) number("gaugeShiftBottom", data.gaugeShiftBottom);
    number("profile", data.judgementProfile);
    number("exScore", data.exScore);
    number("maxCombo", data.maxCombo);
    int cleared = 0;
    number("cleared", cleared);
    data.cleared = cleared != 0;
    if (header.find("missCount") != header.end()) number("missCount", data.missCount);
    for (std::size_t i = 0; i < data.judgements.size(); ++i) number(("judge" + std::to_string(i)).c_str(), data.judgements[i]);
    number("savedAt", data.savedAt);
    if (header.find("emptyPoor") != header.end()) {
        int emptyPoor = 0;
        number("emptyPoor", emptyPoor);
        data.emptyPoor = emptyPoor != 0;
    }
    if (header.find("lr2Judgement") != header.end()) {
        int lr2Judgement = 0;
        number("lr2Judgement", lr2Judgement);
        data.lr2Judgement = lr2Judgement == 1;
    }
    if (const auto found = header.find("adaptive"); found != header.end()) {
        auto numbers = found->second;
        auto& adaptive = data.adaptive.emplace();
        valid = valid && read(takeUntil(numbers, ' '), adaptive.version) && read(takeUntil(numbers, ' '), adaptive.mode) && read(numbers, adaptive.strength);
        const auto lanes = [&](const char* key, std::string& out) {
            const auto list = header.find(key);
            valid = valid && list != header.end() && validLaneText(list->second);
            if (valid) out = list->second;
        };
        lanes("adaptiveNotes", adaptive.lanes.notes);
        lanes("adaptiveHidden", adaptive.lanes.invisible);
        lanes("adaptiveMines", adaptive.lanes.mines);
    }
    std::size_t count = 0;
    number("events", count);
    if (const auto chart = header.find("chart"); chart != header.end()) data.chartKey = replay_detail::widen(chart->second);
    if (!valid || data.chartKey.empty() || count > replayEventLimit) return std::nullopt;
    data.events.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        auto row = takeUntil(text, '\n');
        const auto action = takeUntil(row, ' ');
        ReplayEvent event;
        if (action.size() != 1 || std::string_view("PRLTQABVO").find(action[0]) == std::string_view::npos) return std::nullopt;
        event.action = static_cast<ReplayAction>(action[0]);
        const bool fields = read(takeUntil(row, ' '), event.lane) && read(takeUntil(row, ' '), event.playhead) && read(row, event.judge);
        if (!fields || event.lane < 0 || event.lane >= maxLanes || !std::isfinite(event.playhead) || !std::isfinite(event.judge))
            return std::nullopt;
        data.events.push_back(event);
    }
    if (takeUntil(text, '\n') != "end") return std::nullopt;
    return data;
}

// Collects the steps of the play in progress. A play too long to keep is dropped whole rather than cut.
class ReplayRecorder {
public:
    void reset(bool record) { events_.clear(); active_ = record; }
    bool active() const noexcept { return active_; }
    void add(const ReplayEvent& event) {
        if (!active_) return;
        if (events_.size() >= replayEventLimit) { reset(false); return; }
        events_.push_back(event);
    }
    // A frame tick goes in before it is judged, so that a play it ends already holds it. A tick that
    // turned out to change nothing is taken out again with the mark returned here.
    std::size_t addTick(double playhead, double judge) {
        add({ReplayAction::Tick, 0, playhead, judge});
        return events_.size();
    }
    void dropTick(std::size_t mark) {
        if (active_ && mark && events_.size() == mark && events_.back().action == ReplayAction::Tick) events_.pop_back();
    }
    const std::vector<ReplayEvent>& events() const noexcept { return events_; }
private:
    std::vector<ReplayEvent> events_;
    bool active_{};
};

// Plays a replay forward: due() hands out each step once, in recorded order.
class ReplayCursor {
public:
    void reset(std::shared_ptr<const ReplayData> data) { data_ = std::move(data); next_ = 0; }
    void clear() { data_.reset(); next_ = 0; }
    bool finished() const noexcept { return !data_ || next_ >= data_->events.size(); }
    // Stops at the first step the song has not reached, or when the handler returns false (the play
    // ended). The handler may clear or reset the cursor.
    template <class Handler>
    void due(double playhead, Handler&& handler) {
        const auto data = data_;
        while (data && data_ == data && next_ < data->events.size() && data->events[next_].playhead <= playhead)
            if (!handler(data->events[next_++])) return;
    }
private:
    std::shared_ptr<const ReplayData> data_;
    std::size_t next_{};
};

// The four replays kept per chart, each replaced by its own measure: the best EX score, the latest
// play, the fewest misses and the longest combo. The order is the skins' replay slots 1 to 4.
enum class ReplaySlot { Best, Last, FewestMisses, LongestCombo };
inline constexpr std::size_t replaySlotCount = 4;
using ReplaySlots = std::array<bool, replaySlotCount>; // which slots a chart has

// The slot the select screen moves to: the next one the chart has, or simply the next when it has none.
inline ReplaySlot nextReplaySlot(ReplaySlot from, const ReplaySlots& available) noexcept {
    const auto at = static_cast<std::size_t>(from);
    for (std::size_t step = 1; step <= replaySlotCount; ++step)
        if (available[(at + step) % replaySlotCount]) return static_cast<ReplaySlot>((at + step) % replaySlotCount);
    return static_cast<ReplaySlot>((at + 1) % replaySlotCount);
}

// One file per chart and slot in a folder beside the play records.
class ReplayStore {
public:
    void setDirectory(const std::filesystem::path& directory) {
        if (directory == directory_) return;
        directory_ = directory;
        known_.clear();
        ++displayRevision_;
    }
    std::filesystem::path file(const std::wstring& chartKey, ReplaySlot slot) const {
        std::uint64_t hash = 14695981039346656037ull;
        for (const wchar_t ch : chartKey) {
            hash ^= static_cast<std::uint16_t>(ch);
            hash *= 1099511628211ull;
        }
        constexpr std::array<const wchar_t*, replaySlotCount> suffixes{L"-best", L"-last", L"-bp", L"-combo"};
        return directory_ / (std::to_wstring(hash) + suffixes[static_cast<std::size_t>(slot)] + L".smreplay");
    }
    // Nothing for a missing or damaged file, or one that belongs to another chart.
    std::optional<ReplayData> load(const std::wstring& chartKey, ReplaySlot slot, int manual=0) const {
        if (directory_.empty() || chartKey.empty()) return std::nullopt;
        auto path = file(chartKey, slot);
        if(manual)path+=L".manual"+std::to_wstring(manual);
        std::error_code ec;
        const auto size = std::filesystem::file_size(path, ec);
        if (ec || size == 0 || size > replayFileByteLimit) return std::nullopt;
        std::ifstream in(path, std::ios::binary);
        std::string bytes(static_cast<std::size_t>(size), '\0');
        if (!in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) return std::nullopt;
        auto data = parseReplay(bytes);
        if (!data || data->chartKey != chartKey) return std::nullopt;
        return data;
    }
    // Keeps a finished play as the latest one, and in each other slot where it beats the replay kept
    // there: a higher EX score, fewer misses or a longer combo (or an equal one that cleared where the
    // kept one did not). False if a write failed. `written` reports the slots this play now holds.
    bool saveFinished(const ReplayData& data, ReplaySlots* written = nullptr) {
        if (directory_.empty() || data.chartKey.empty()) return false;
        known_.erase(data.chartKey);
        ++displayRevision_;
        const auto put = [&](ReplaySlot slot) {
            const bool done = write(file(data.chartKey, slot), data);
            if (written) (*written)[static_cast<std::size_t>(slot)] = done;
            return done;
        };
        bool saved = put(ReplaySlot::Last);
        // gain: how much better this play is than the kept one by the slot's measure.
        const auto keep = [&](ReplaySlot slot, auto gain) {
            const auto kept = load(data.chartKey, slot);
            if (!kept || gain(*kept) > 0 || (gain(*kept) == 0 && data.cleared && !kept->cleared))
                saved = put(slot) && saved;
        };
        keep(ReplaySlot::Best, [&](const ReplayData& kept) { return data.exScore - kept.exScore; });
        keep(ReplaySlot::FewestMisses, [&](const ReplayData& kept) { return kept.missCount - data.missCount; });
        keep(ReplaySlot::LongestCombo, [&](const ReplayData& kept) { return data.maxCombo - kept.maxCombo; });
        return saved;
    }
    // Whether the chart has a replay file. The answer is remembered, since the select screen asks every frame.
    bool exists(const std::wstring& chartKey) {
        const auto slots = availableSlots(chartKey);
        return std::find(slots.begin(), slots.end(), true) != slots.end();
    }
    ReplaySlots cachedSlots(const std::wstring& chartKey) const {
        const auto found = known_.find(chartKey);
        return found == known_.end() ? ReplaySlots{} : found->second;
    }
    bool hasCachedReplay(const std::wstring& chartKey) const {
        const auto slots = cachedSlots(chartKey);
        return std::find(slots.begin(), slots.end(), true) != slots.end();
    }
    // A single in-flight lookup keeps selection rendering off the filesystem.
    // If selection changes during the lookup, the UI requests the latest chart upon completion.
    void requestDisplaySlots(const std::wstring& chartKey) {
        if (directory_.empty() || chartKey.empty() || displayLookup_.valid() || known_.contains(chartKey)) return;
        try {
            displayKey_ = chartKey;
            displayLookupRevision_ = displayRevision_;
            displayLookup_ = std::async(std::launch::async, [paths = slotPaths(chartKey)] { return probeSlots(paths); });
        } catch (const std::system_error&) {
            // The next selection can try again if the worker could not start.
        }
    }
    bool hasPendingDisplaySlots() const { return displayLookup_.valid(); }
    bool pollDisplaySlots() {
        if (!displayLookup_.valid() || displayLookup_.wait_for(std::chrono::seconds::zero()) != std::future_status::ready)
            return false;
        const auto slots = displayLookup_.get();
        if (displayLookupRevision_ == displayRevision_) known_.try_emplace(displayKey_, slots);
        return true;
    }
    ReplaySlots availableSlots(const std::wstring& chartKey) {
        if (directory_.empty() || chartKey.empty()) return {};
        if (const auto found = known_.find(chartKey); found != known_.end()) return found->second;
        const auto found = probeSlots(slotPaths(chartKey));
        known_.emplace(chartKey, found);
        return found;
    }
    // Manual slots are independent of automatic bests.
    bool saveManual(const ReplayData& data,int slot) const {
        auto path=file(data.chartKey,ReplaySlot::Last);
        path+=L".manual"+std::to_wstring(slot);
        return write(path,data);
    }
private:
    using SlotPaths = std::array<std::filesystem::path, replaySlotCount>;
    SlotPaths slotPaths(const std::wstring& chartKey) const {
        SlotPaths paths;
        for (std::size_t slot = 0; slot < paths.size(); ++slot)
            paths[slot] = file(chartKey, static_cast<ReplaySlot>(slot));
        return paths;
    }
    static ReplaySlots probeSlots(const SlotPaths& paths) {
        ReplaySlots found{};
        std::error_code ec;
        for (std::size_t slot = 0; slot < found.size(); ++slot)
            found[slot] = std::filesystem::is_regular_file(paths[slot], ec);
        return found;
    }
    bool write(const std::filesystem::path& path, const ReplayData& data) const {
        std::error_code ec;
        std::filesystem::create_directories(directory_, ec);
        auto temp = path;
        temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
        const auto bytes = serializeReplay(data);
        if (bytes.size() > replayFileByteLimit) return false;
        bool written = false;
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            written = out && out.write(bytes.data(), static_cast<std::streamsize>(bytes.size())) && out.flush();
        }
        if (written && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
        DeleteFileW(temp.c_str());
        return false;
    }
    std::filesystem::path directory_;
    std::unordered_map<std::wstring, ReplaySlots> known_;
    std::wstring displayKey_;
    std::uint64_t displayRevision_{}, displayLookupRevision_{};
    std::future<ReplaySlots> displayLookup_;
};

} // namespace bms
