#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace bms {

enum class ChartMode { Unknown, FiveKey, SevenKey, TenKey, FourteenKey, PopnNine, Other };

struct Note {
    int lane{}; // 0 = scratch, 1..7 = keys
    double timeSeconds{};
    double lengthSeconds{};
    std::wstring sampleId;
    bool longNote() const noexcept { return lengthSeconds > 0.0001; }
};

struct BgmEvent {
    double timeSeconds{};
    std::wstring sampleId;
};

struct TempoEvent {
    double timeSeconds{};
    double bpm{};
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

struct Chart {
    std::filesystem::path path;
    std::wstring title;
    std::wstring subtitle;
    std::wstring artist;
    std::wstring playLevel;
    double initialBpm{};
    ChartMode mode{ ChartMode::Unknown };
    bool playable{};
    bool sharedSampleDefinitions{};
    std::vector<std::wstring> silentSampleIds;
    std::wstring blockReason;
    std::vector<Note> notes;
    std::vector<BgmEvent> bgm;
    std::vector<TempoEvent> tempos;
    std::vector<BgaEvent> bga;
    std::unordered_map<std::wstring, std::filesystem::path> samples;
    std::unordered_map<std::wstring, std::filesystem::path> bitmaps;
    std::filesystem::path fallbackVideo;
    std::unordered_map<std::wstring, BgaClip> bgaClips;
    double durationSeconds{};
};

struct ParseResult {
    Chart chart;
    std::vector<std::wstring> errors;
};

class BmsParser {
public:
    ParseResult parse(const std::filesystem::path& path) const;
    static std::wstring modeLabel(ChartMode mode);
};

std::wstring toLower(std::wstring value);

} // namespace bms
