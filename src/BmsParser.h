#pragma once

#include "BmsControlFlow.h"
#include <filesystem>
#include <optional>
#include <utility>
#include <cstdint>
#include <array>
#include <string>
#include <unordered_map>
#include <vector>

namespace bms {

inline bool readableAssetExists(const std::filesystem::path& path) {
    std::error_code error;return std::filesystem::is_regular_file(path,error) && !error;
}

enum class LongNoteMode { LN = 1, CN = 2, HCN = 3 };

// Numeric values are persisted in the song metadata cache and passed to the Rust
// song-selection model; never renumber them; add new modes at the end.
enum class ChartMode { Unknown = 0, FiveKey = 1, SevenKey = 2, TenKey = 3, FourteenKey = 4, PopnNine = 5, Other = 6, Keyboard24 = 7,
    FourKey = 8, SixKey = 9, EightKey = 10 }; // BMS files with a #4K, #6K or #8K line (BMZ, Qwilight)
inline constexpr ChartMode lastChartMode = ChartMode::EightKey;
// Keys of 4K, 6K and 8K, whose lanes are 0..keys-1 without a scratch; 0 for the other modes.
constexpr int smallModeKeys(ChartMode mode) noexcept {
    return mode == ChartMode::FourKey ? 4 : mode == ChartMode::SixKey ? 6 : mode == ChartMode::EightKey ? 8 : 0;
}
// Whether lane 0 is a scratch (and lane 8 in double play).
constexpr bool hasScratch(ChartMode mode) noexcept {
    return mode != ChartMode::PopnNine && mode != ChartMode::Keyboard24 && !smallModeKeys(mode);
}
// The 4K / 6K / 8K lane of a 7KEY channel's lane (0 scratch, 1-7 keys), or -1. As in BMZ, 4K and 6K skip the
// middle key (4K: keys 1 2 4 5, 6K: 1 2 3 5 6 7) and 8K counts the scratch as its first key.
constexpr int smallModeLane(ChartMode mode, int lane) noexcept {
    if (lane < 0 || lane > 7) return -1;
    switch (mode) {
    case ChartMode::FourKey: return lane < 1 || lane > 5 ? -1 : lane < 4 ? lane - 1 : lane - 2;
    case ChartMode::SixKey: return lane < 1 ? -1 : lane < 5 ? lane - 1 : lane - 2;
    case ChartMode::EightKey: return lane;
    default: return -1;
    }
}
// Lanes of the widest mode. Every per-lane array of a play has this size, whatever the mode.
inline constexpr int maxLanes = 26;

struct Note {
    // 5K/7K/14K/10K: x%8==0 is scratch, x%8 in 1..7 are keys, x/8 is the player side (0..1).
    // PMS 9K: 0..8 are all keys (no scratch).
    // 4K, 6K, 8K: 0..keys-1 are all keys (no scratch).
    // 24K (bmson keyboard-24k): 0..23 are the keys, 24 is wheel up and 25 wheel down (no scratch).
    int lane{};
    double timeSeconds{};
    double lengthSeconds{};
    std::wstring sampleId;
    std::wstring endSampleId;
    LongNoteMode mode = LongNoteMode::LN;
    bool longNote() const noexcept { return lengthSeconds > 0.0001; }
};

struct HiddenNote { int lane{}; double timeSeconds{}; std::wstring sampleId; };
struct MineNote { int lane{}; double timeSeconds{}; double damage{}; };
struct ValueEvent { double timeSeconds{}, value{}; };
struct TextEvent { double timeSeconds{}; std::wstring text; };
struct BgaColor {int alpha=255,red=0,green=0,blue=0;};
struct ColorEvent {double timeSeconds{};BgaColor color;};
struct SwitchAnimation {
    double frameMilliseconds=100,durationMilliseconds{};int lane{};bool loop{};BgaColor color;
    std::vector<std::wstring> frames;
};
struct SwitchEvent {double timeSeconds{};std::wstring id;};
struct SampleSlice {std::wstring source;double offset{},duration=-1;};
struct SampleEffect { double pitch = 60, volume = 100, durationMilliseconds{}; };

struct BgmEvent {
    double timeSeconds{};
    std::wstring sampleId;
};

struct TempoEvent {
    double timeSeconds{};
    double bpm{};
};

struct ScrollEvent {
    double timeSeconds{};
    double positionSeconds{};
    double speed = 1; // Signed visual velocity; judgement/audio remain on chart time.
    double acceleration{};
};

enum class BgaLayer { Base, Poor, Layer, Layer2 };

struct BgaEvent {
    double timeSeconds{};
    BgaLayer layer{ BgaLayer::Base };
    std::wstring imageId;
};

struct BgaClip {
    std::wstring bitmapId;
    int x{};
    int y{};
    int width{};
    int height{};
    int destinationX{};
    int destinationY{};
    bool cropped{};
};

// What the select screen shows about a chart's notes. Library rows drop notes and tempos, so the
// metadata cache keeps this in their place.
struct ChartSummary {
    int judgementNotes{};
    bool hasLongNotes{};
    double minBpm{}, maxBpm{};
    int longNoteCount{}, chargeTailCount{};
    int scratchNotes{}; // note heads, or -1 in an older cached catalog
};

struct Chart {
    std::wstring catalogGroupKey;
    // Lowercase hex digests of the chart file's raw bytes; empty when the file could not be read.
    std::wstring md5, sha256;
    bool catalogOnly{}; // Selection metadata; reparse before preview/gameplay.
    ChartSummary catalogSummary; // Set on catalogOnly charts only; read it through chartSummary().
    std::filesystem::path path;
    std::wstring title;
    std::wstring subtitle;
    std::wstring artist;
    std::wstring genre;
    std::wstring playLevel;
    std::wstring subartist, comment, charset;
    std::filesystem::path banner;
    int difficulty{}, objectBase = 36, rank = 2;
    bool rankDefaulted = true;
    std::wstring judgementSpec = L"SM-JUDGE-1";
    double extendedRank = -1, total = -1, referenceBpm{}, wavVolume = 100;
    double judgeScale = 1; // practice JUDGERANK: every judge window is multiplied by it
    int courseJudgeLimit{};
    // EXPAND JUDGE (ExtraModes.h): PGREAT / GREAT windows widened. extraAssist: EX NOTE / EX LONG NOTE changed
    // the chart in a way that makes the play an assist (not a record).
    // extraChanged: EX NOTE / EX LONG NOTE changed any note (the library keeps the unchanged chart).
    bool expandJudge{}, extraAssist{}, extraChanged{};
    bool explicitLnMode{};
    LongNoteMode longNoteMode = LongNoteMode::LN;
    std::vector<int> randomSelections;
    std::vector<RandomBranch> randomBranches;
    // The seeds this parse used for #RANDOM/#SWITCH and for random chart options. A replay parses with
    // the same two to get the same chart back.
    std::uint64_t controlSeed{}, optionSeed{};
    std::vector<HiddenNote> invisible;
    std::vector<MineNote> mines;
    std::vector<ValueEvent> judgeRanks, speeds;
    std::vector<TextEvent> texts;
    std::unordered_map<std::wstring, SampleEffect> sampleEffects;
    bool nonMonotonicScroll{},halfJudgement{};
    bool bmson{};
    // Raw BMSON 1.0 percentage, kept separately from the resolved total.
    // A negative value denotes BMS or legacy BMSON absolute TOTAL semantics.
    double bmsonRelativeTotal = -1;
    std::unordered_map<std::wstring,SampleSlice> sampleSlices;
    std::unordered_map<std::wstring,std::vector<std::wstring>> sampleGroups;
    double initialBpm{};
    ChartMode mode{ ChartMode::Unknown };
    // The DP option this loaded chart was arranged with (bms::DpOption in LaneOption.h); 0 for a parsed chart.
    int dpOption{};
    bool playable{};
    bool partialLoad{};
    bool sharedSampleDefinitions{};
    std::vector<std::wstring> silentSampleIds;
    std::vector<std::filesystem::path> missingSampleFiles;
    // Declared #STAGEFILE, #BACKBMP and used #BMP files that are not there. Filled by a BMS parse only.
    std::vector<std::filesystem::path> missingImageFiles;
    std::wstring partialLoadReason;
    std::wstring blockReason;
    std::vector<Note> notes;
    std::vector<BgmEvent> bgm;
    std::vector<TempoEvent> tempos;
    std::vector<ValueEvent> stops; // STOP pauses: start time and length, both in seconds.
    std::vector<double> measureTimes;
    std::vector<ScrollEvent> scroll;
    std::vector<BgaEvent> bga;
    std::array<std::vector<ValueEvent>,4> bgaOpacity;
    std::array<std::vector<ColorEvent>,4> bgaColors;
    std::unordered_map<std::wstring,BgaColor> bitmapColors;
    std::unordered_map<std::wstring,SwitchAnimation> switchAnimations;
    std::vector<SwitchEvent> switchEvents;
    std::vector<std::wstring> options;
    int poorBgaMode{};
    double videoFps{};
    std::unordered_map<std::wstring, std::filesystem::path> samples;
    std::unordered_map<std::wstring, std::filesystem::path> bitmaps;
    std::filesystem::path fallbackVideo;
    std::filesystem::path titleImage;
    std::filesystem::path finishImage;
    std::filesystem::path previewAudio;
    std::vector<std::filesystem::path> previewAudioCandidates;
    bool previewStartDefined{};
    double previewStartSeconds{};
    double previewDurationSeconds = 20;
    std::unordered_map<std::wstring, BgaClip> bgaClips;
    double durationSeconds{};
};

// Records a STOP; back-to-back ones (several on one beat) are one pause.
inline void addStop(Chart& chart, double begin, double end) {
    if (!chart.stops.empty()) {
        auto& last = chart.stops.back();
        const double gap = begin - (last.timeSeconds + last.value);
        if (gap < 1e-9 && gap > -1e-9) { last.value = end - last.timeSeconds; return; }
    }
    chart.stops.push_back({begin, end - begin});
}

// True when the BPM changes during the chart (beatoraja's minBPM < maxBPM): the case where BPM guide is an assist.
inline bool tempoVaries(const Chart& chart) {
    for (const auto& tempo : chart.tempos)
        if (tempo.bpm != chart.tempos.front().bpm) return true;
    return false;
}

struct ParseResult {
    Chart chart;
    std::vector<std::wstring> errors;
    std::vector<std::wstring> warnings;
};

class BmsParser {
    struct SharedDefinition { std::wstring chartPath, value; };
    struct DirectoryData {
        std::unordered_map<std::wstring, std::filesystem::path> files;
        std::vector<std::filesystem::path> charts, bgaFiles;
        std::unordered_map<std::wstring, std::vector<SharedDefinition>> definitions;
        bool definitionsReady{};
    };
    bool reuseDirectoryData_{};
    uint64_t seed_{};
    std::optional<std::pair<std::uint64_t,std::uint64_t>> replaySeeds_;
    bool assetRecovery_ = true;
    std::vector<int> branchChoices_;
    mutable std::unordered_map<std::wstring, DirectoryData> directories_;
    DirectoryData& directoryData(const std::filesystem::path& directory) const;
    void loadSharedDefinitions(DirectoryData& data) const;
public:
    // Batch scans use one parser per song folder. A fresh parser snapshots file
    // names once; ordinary calls refresh the snapshot on every parse.
    explicit BmsParser(bool reuseDirectoryData = false, uint64_t seed = 0, bool assetRecovery = true)
        : reuseDirectoryData_(reuseDirectoryData), seed_(seed), assetRecovery_(assetRecovery) {}
    // Parse with the Chart::controlSeed and Chart::optionSeed of an earlier parse.
    void useSeeds(std::uint64_t control, std::uint64_t option) { replaySeeds_ = {control, option}; }
    // Take these #RANDOM / #SWITCH branches, by position in Chart::randomBranches; 0 or a missing one is drawn.
    void chooseBranches(std::vector<int> choices) { branchChoices_ = std::move(choices); }
    ParseResult parse(const std::filesystem::path& path) const;
    static std::wstring modeLabel(ChartMode mode);
};

std::wstring toLower(std::wstring value);

} // namespace bms
