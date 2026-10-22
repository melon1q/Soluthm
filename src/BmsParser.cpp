#include "BmsParser.h"
#include "PreviewTiming.h"

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stack>
#include <windows.h>

namespace bms {
namespace {

struct RawObject {
    int measure{};
    double position{};
    int channel{};
    std::wstring id;
    int line{};
};

struct LaneObject {
    RawObject raw;
    int lane{};
    bool longChannel{};
};

struct TimedObject {
    double time{};
    int lane{-1};
    int channel{};
    std::wstring id;
};

struct Condition {
    bool parentActive{};
    bool branchMatched{};
};

std::wstring trim(std::wstring value) {
    const auto first = std::find_if_not(value.begin(), value.end(), [](wchar_t c) { return std::iswspace(c) != 0; });
    const auto last = std::find_if_not(value.rbegin(), value.rend(), [](wchar_t c) { return std::iswspace(c) != 0; }).base();
    if (first >= last) return {};
    return std::wstring(first, last);
}

std::vector<std::wstring> splitLines(const std::wstring& text) {
    std::vector<std::wstring> lines;
    std::wistringstream input(text);
    std::wstring line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        lines.push_back(std::move(line));
    }
    return lines;
}

std::wstring decodeBytes(const std::vector<char>& bytes) {
    if (bytes.empty()) return {};
    const char* data = bytes.data();
    int size = static_cast<int>(bytes.size());
    if (size >= 3 && static_cast<unsigned char>(data[0]) == 0xEF && static_cast<unsigned char>(data[1]) == 0xBB && static_cast<unsigned char>(data[2]) == 0xBF) {
        data += 3; size -= 3;
    }
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data, size, nullptr, 0);
    if (count > 0) {
        std::wstring decoded(static_cast<size_t>(count), L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, data, size, decoded.data(), count);
        return decoded;
    }
    count = MultiByteToWideChar(932, 0, data, size, nullptr, 0);
    if (count <= 0) throw std::runtime_error("UTF-8/Shift-JIS 변환에 실패했습니다.");
    std::wstring decoded(static_cast<size_t>(count), L'\0');
    MultiByteToWideChar(932, 0, data, size, decoded.data(), count);
    return decoded;
}

std::wstring readText(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) throw std::runtime_error("파일을 열 수 없습니다.");
    const auto size = in.tellg();
    if (size < 0 || size > std::numeric_limits<int>::max()) throw std::runtime_error("invalid chart size");
    std::vector<char> bytes(static_cast<size_t>(size));
    in.seekg(0);
    if (!bytes.empty() && !in.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) throw std::runtime_error("chart read failed");
    return decodeBytes(bytes);
}

std::wstring koreanArchiveFilename(const std::wstring& filename) {
    // Older Korean ZIP extractors can interpret Shift-JIS filename bytes as
    // CP949. Only use a lossless, reversible alias; never guess by similarity.
    if (std::all_of(filename.begin(), filename.end(), [](wchar_t c) { return c < 128; })) return {};
    const auto encode = [](const std::wstring& value, UINT codePage) {
        BOOL substituted = FALSE;
        const int size = WideCharToMultiByte(codePage, WC_NO_BEST_FIT_CHARS, value.data(),
            static_cast<int>(value.size()), nullptr, 0, nullptr, &substituted);
        if (size <= 0 || substituted) return std::string{};
        std::string bytes(static_cast<size_t>(size), '\0');
        if (!WideCharToMultiByte(codePage, WC_NO_BEST_FIT_CHARS, value.data(),
            static_cast<int>(value.size()), bytes.data(), size, nullptr, &substituted) || substituted) return std::string{};
        return bytes;
    };
    const auto bytes = encode(filename, 932);
    if (bytes.empty()) return {};
    const int size = MultiByteToWideChar(949, MB_ERR_INVALID_CHARS, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
    if (size <= 0) return {};
    std::wstring alias(static_cast<size_t>(size), L'\0');
    if (!MultiByteToWideChar(949, MB_ERR_INVALID_CHARS, bytes.data(), static_cast<int>(bytes.size()), alias.data(), size)) return {};
    if (alias == filename || encode(alias, 949) != bytes) return {};
    return alias;
}

int parseChannel(const std::wstring& value) {
    try {
        size_t used = 0;
        int channel = std::stoi(value, &used, 10);
        if (used == value.size()) return channel;
    } catch (...) {}
    try {
        size_t used = 0;
        int channel = std::stoi(value, &used, 16);
        if (used == value.size()) return channel;
    } catch (...) {}
    return 0;
}

bool parseDouble(const std::wstring& value, double& out) {
    try {
        size_t used = 0;
        out = std::stod(value, &used);
        return used == value.size() && std::isfinite(out);
    } catch (...) { return false; }
}

bool parseInt(const std::wstring& value, int& out) {
    try {
        size_t used = 0;
        out = std::stoi(value, &used);
        return used == value.size();
    } catch (...) { return false; }
}

bool tryDataLine(const std::wstring& line, int& measure, int& channel, std::wstring& data) {
    const auto value = trim(line);
    if (value.size() < 9 || value[0] != L'#' || value[6] != L':') return false;
    if (!std::all_of(value.begin() + 1, value.begin() + 4, [](wchar_t c) { return c >= L'0' && c <= L'9'; })) return false;
    measure = std::stoi(value.substr(1, 3));
    channel = parseChannel(value.substr(4, 2));
    data = value.substr(7);
    return !data.empty();
}

bool mapLane(int channel, int& lane, bool& isLong) {
    isLong = channel >= 51 && channel <= 59;
    int normalized = isLong ? channel - 40 : channel;
    if (normalized == 16) lane = 0;
    else if (normalized >= 11 && normalized <= 15) lane = normalized - 10;
    else if (normalized == 18) lane = 6;
    else if (normalized == 19) lane = 7;
    else return false;
    return (channel >= 11 && channel <= 19) || isLong;
}

bool isPlayerOneChannel(int c) { return (c >= 11 && c <= 19) || (c >= 31 && c <= 39) || (c >= 51 && c <= 59); }
bool isPlayerTwoChannel(int c) { return (c >= 21 && c <= 29) || (c >= 41 && c <= 49) || (c >= 61 && c <= 69); }

ChartMode determineMode(const std::filesystem::path& path, int player, const std::set<int>& channels) {
    const auto ext = toLower(path.extension().wstring());
    if (ext == L".pms") return ChartMode::PopnNine;
    bool p1 = std::any_of(channels.begin(), channels.end(), isPlayerOneChannel);
    bool p2 = std::any_of(channels.begin(), channels.end(), isPlayerTwoChannel);
    if (player == 3 || p2) {
        const bool seven = channels.contains(18) || channels.contains(19) || channels.contains(28) || channels.contains(29) || channels.contains(58) || channels.contains(59) || channels.contains(68) || channels.contains(69);
        return seven ? ChartMode::FourteenKey : ChartMode::TenKey;
    }
    if (player != 0 && player != 1) return ChartMode::Other;
    if (ext == L".bme") return ChartMode::SevenKey;
    const bool extension = channels.contains(18) || channels.contains(19) || channels.contains(38) || channels.contains(39) || channels.contains(58) || channels.contains(59);
    if (extension) return ChartMode::SevenKey;
    if (p1) return ChartMode::FiveKey;
    return ChartMode::Unknown;
}

struct ConditionEvent { double beat{}; int channel{}; int lane{-1}; std::wstring id; };

int eventPriority(int channel) {
    if (channel == 3 || channel == 8) return 0;
    // Objects on the STOP beat occur at its beginning, not after its delay.
    if (channel == 9) return 3;
    if (channel == 1) return 1;
    return 2;
}

} // namespace

std::wstring toLower(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return value;
}

std::wstring BmsParser::modeLabel(ChartMode mode) {
    switch (mode) {
    case ChartMode::FiveKey: return L"5키";
    case ChartMode::SevenKey: return L"7+1키";
    case ChartMode::TenKey: return L"10키";
    case ChartMode::FourteenKey: return L"14키";
    case ChartMode::PopnNine: return L"PMS 9키";
    case ChartMode::Other: return L"기타";
    default: return L"판별 불가";
    }
}

BmsParser::DirectoryData& BmsParser::directoryData(const std::filesystem::path& directory) const {
    const auto absolute = std::filesystem::absolute(directory).lexically_normal();
    const auto key = toLower(absolute.wstring());
    if (auto found = directories_.find(key); found != directories_.end()) return found->second;
    DirectoryData data;
    const std::set<std::wstring> chartExtensions{ L".bms", L".bme", L".bml", L".pms" };
    const std::set<std::wstring> bgaExtensions{ L".bmp", L".png", L".jpg", L".jpeg", L".gif", L".mp4", L".m4v", L".mov", L".wmv", L".avi", L".mpeg", L".mpg" };
    std::error_code ec;
    for (std::filesystem::directory_iterator it(absolute, std::filesystem::directory_options::skip_permission_denied, ec), end;
         it != end; it.increment(ec)) {
        if (ec) { ec.clear(); continue; }
        if (!it->is_regular_file(ec) || ec) { ec.clear(); continue; }
        const auto file = it->path();
        data.files.try_emplace(toLower(file.filename().wstring()), file);
        const auto extension = toLower(file.extension().wstring());
        if (chartExtensions.contains(extension)) data.charts.push_back(file);
        if (bgaExtensions.contains(extension)) data.bgaFiles.push_back(file);
    }
    std::sort(data.bgaFiles.begin(), data.bgaFiles.end(), [](const auto& a, const auto& b) {
        return toLower(a.filename().wstring()) < toLower(b.filename().wstring());
    });
    return directories_.emplace(key, std::move(data)).first->second;
}

void BmsParser::loadSharedDefinitions(DirectoryData& data) const {
    if (data.definitionsReady) return;
    for (const auto& candidate : data.charts) {
        try {
            std::unordered_map<std::wstring, std::wstring> fileDefinitions;
            for (const auto& line : splitLines(readText(candidate))) {
                std::wistringstream row(line);
                std::wstring key, value;
                if (!(row >> key)) continue;
                key = toLower(std::move(key));
                if (key.size() != 6 || key.rfind(L"#wav", 0) != 0) continue;
                std::getline(row, value);
                value = trim(std::move(value));
                if (!value.empty()) fileDefinitions.try_emplace(key.substr(4), std::move(value));
            }
            const auto chartKey = toLower(candidate.lexically_normal().wstring());
            for (auto& [id, value] : fileDefinitions) data.definitions[id].push_back({chartKey, std::move(value)});
        } catch (...) { /* A broken sibling must not interrupt the scan. */ }
    }
    data.definitionsReady = true;
}

ParseResult BmsParser::parse(const std::filesystem::path& path) const {
    if (!reuseDirectoryData_) directories_.clear();
    ParseResult result;
    auto& chart = result.chart;
    chart.path = path;
    chart.title = path.stem().wstring();

    std::wstring text;
    try { text = readText(path); }
    catch (const std::exception&) {
        chart.blockReason = L"파일을 읽을 수 없음";
        return result;
    }

    std::unordered_map<std::wstring, std::wstring> headers;
    std::unordered_map<std::wstring, std::wstring> sampleNames;
    std::unordered_map<std::wstring, std::wstring> bitmapNames;
    std::unordered_map<std::wstring, BgaClip> bgaClips;
    std::unordered_map<std::wstring, double> bpmDefinitions, stopDefinitions;
    std::vector<RawObject> objects;
    std::map<int, double> measureScales;
    std::set<int> channels;
    int player = 0, randomValue = 1, lnType = 1;
    double baseBpm = 0;
    std::wstring lnObj;
    bool hasLnObj = false, unsupportedLn = false, malformed = false;
    std::stack<Condition> conditions;
    bool active = true;
    int lineNumber = 0;

    for (const auto& rawLine : splitLines(text)) {
        ++lineNumber;
        const auto line = trim(rawLine);
        if (line.empty() || line[0] == L';') continue;

        int measure = 0, channel = 0;
        std::wstring data;
        if (tryDataLine(line, measure, channel, data)) {
            if (!active) continue;
            if (channel == 2) {
                double scale = 0;
                if (!parseDouble(data, scale) || scale <= 0 || scale > 16) {
                    malformed = true;
                    result.errors.push_back(L"" + std::to_wstring(lineNumber) + L"행: 마디 길이 데이터가 잘못되었습니다.");
                } else measureScales[measure] = scale;
                continue;
            }
            if (data.size() % 2 != 0) {
                malformed = true;
                result.errors.push_back(std::to_wstring(lineNumber) + L"행: 오브젝트 데이터 길이가 짝수가 아닙니다.");
                continue;
            }
            channels.insert(channel);
            const size_t slots = data.size() / 2;
            for (size_t i = 0; i < slots; ++i) {
                std::wstring id = data.substr(i * 2, 2);
                std::transform(id.begin(), id.end(), id.begin(), ::towupper);
                if (id == L"00") continue;
                objects.push_back({ measure, static_cast<double>(i) / slots, channel, std::move(id), lineNumber });
            }
            continue;
        }

        if (line[0] != L'#') continue;
        size_t split = line.find_first_of(L" \t");
        std::wstring key = toLower(line.substr(1, split == std::wstring::npos ? split : split - 1));
        std::wstring value = split == std::wstring::npos ? L"" : trim(line.substr(split + 1));
        if (key == L"random" || key == L"setrandom") {
            int maxValue = 0;
            if (parseInt(value, maxValue) && maxValue > 0 && key == L"random") randomValue = 1;
            continue;
        }
        if (key == L"if" || key == L"elseif") {
            int expected = 0;
            parseInt(value, expected);
            if (key == L"if") {
                conditions.push({ active, expected == randomValue });
                active = active && expected == randomValue;
            } else if (!conditions.empty()) {
                auto c = conditions.top(); conditions.pop();
                const bool match = !c.branchMatched && expected == randomValue;
                c.branchMatched = c.branchMatched || match;
                conditions.push(c);
                active = c.parentActive && match;
            }
            continue;
        }
        if (key == L"else") {
            if (!conditions.empty()) {
                auto c = conditions.top(); conditions.pop();
                active = c.parentActive && !c.branchMatched;
                c.branchMatched = true; conditions.push(c);
            }
            continue;
        }
        if (key == L"endif" || key == L"endrandom") {
            if (key == L"endif" && !conditions.empty()) { active = conditions.top().parentActive; conditions.pop(); }
            continue;
        }
        if (!active) continue;

        if (key.size() == 5 && key.rfind(L"wav", 0) == 0) sampleNames[key.substr(3)] = value;
        else if (key.size() == 5 && key.rfind(L"bmp", 0) == 0) bitmapNames[key.substr(3)] = value;
        else if (key.size() == 5 && key.rfind(L"bga", 0) == 0) {
            std::wistringstream args(value);
            std::wstring bitmapToken;
            int x1 = 0, y1 = 0, x2 = 0, y2 = 0, dx = 0, dy = 0;
            if (args >> bitmapToken >> x1 >> y1 >> x2 >> y2 >> dx >> dy) {
                int bitmapNumber = 0;
                BgaClip clip;
                if (parseInt(bitmapToken, bitmapNumber) && bitmapNumber >= 0 && bitmapNumber <= 255) {
                    wchar_t bitmapId[3]{};
                    swprintf_s(bitmapId, L"%02X", bitmapNumber);
                    clip.bitmapId = bitmapId;
                } else {
                    clip.bitmapId = bitmapToken;
                    std::transform(clip.bitmapId.begin(), clip.bitmapId.end(), clip.bitmapId.begin(), ::towupper);
                }
                clip.x = std::max(0, x1);
                clip.y = std::max(0, y1);
                clip.width = std::abs(x2 - x1);
                clip.height = std::abs(y2 - y1);
                clip.destinationX = dx;
                clip.destinationY = dy;
                clip.cropped = clip.width > 0 && clip.height > 0;
                bgaClips[key.substr(3)] = std::move(clip);
            }
        }
        else if (key.size() == 5 && key.rfind(L"bpm", 0) == 0) { double n{}; if (parseDouble(value, n) && n > 0) bpmDefinitions[key.substr(3)] = n; }
        else if (key.size() == 6 && key.rfind(L"stop", 0) == 0) { double n{}; if (parseDouble(value, n) && n >= 0) stopDefinitions[key.substr(4)] = n; }
        else if (key == L"player") parseInt(value, player);
        else if (key == L"title" || key == L"subtitle" || key == L"artist" || key == L"genre" || key == L"playlevel" || key == L"difficulty" || key == L"bpm" ||
            key == L"stagefile" || key == L"backbmp" || key == L"preview" || key == L"previewpoint" ||
            key == L"previewstart" || key == L"previewduration") headers[key] = value;
        else if (key == L"lnobj") { lnObj = value; std::transform(lnObj.begin(), lnObj.end(), lnObj.begin(), ::towupper); hasLnObj = true; }
        else if (key == L"lntype") { parseInt(value, lnType); unsupportedLn = lnType != 1; }
        else if (key == L"stp") result.errors.push_back(L"지원하지 않는 명령어 #STP");
        else if (key == L"scroll" || key.rfind(L"scroll", 0) == 0) result.errors.push_back(L"지원하지 않는 스크롤 변경 명령어 #" + key);
    }

    if (headers.contains(L"bpm")) parseDouble(headers[L"bpm"], baseBpm);
    chart.title = headers.contains(L"title") ? headers[L"title"] : path.stem().wstring();
    chart.subtitle = headers[L"subtitle"];
    chart.artist = headers[L"artist"];
    chart.genre = headers[L"genre"];
    double previewStart{}, previewDuration{};
    const auto previewPosition = headers.contains(L"previewstart") ? headers[L"previewstart"] : headers[L"previewpoint"];
    if (parseDouble(previewPosition, previewStart) && std::isfinite(previewStart) && previewStart >= 0) {
        chart.previewStartSeconds = previewStart;
        chart.previewStartDefined = true;
    }
    if (parseDouble(headers[L"previewduration"], previewDuration) && std::isfinite(previewDuration) && previewDuration > 0)
        chart.previewDurationSeconds = std::clamp(previewDuration, 1.0, 120.0);
    // #DIFFICULTY is a chart category (Beginner/Normal/Hyper/etc.), not its
    // numeric play level. Preserve #PLAYLEVEL verbatim and never infer it.
    chart.playLevel = headers.contains(L"playlevel") ? headers[L"playlevel"] : L"";
    chart.initialBpm = baseBpm > 0 ? baseBpm : 120;
    chart.mode = determineMode(path, player, channels);

    const bool hasLongChannel = std::any_of(objects.begin(), objects.end(), [](const RawObject& o) { return o.channel >= 51 && o.channel <= 59; });
    if (unsupportedLn || (hasLongChannel && lnType != 1)) result.errors.push_back(L"LNTYPE 1 이외의 롱노트는 지원하지 않습니다.");
    if (player == 2) chart.mode = ChartMode::Other;

    std::wstring modeError;
    switch (chart.mode) {
    case ChartMode::SevenKey: break;
    case ChartMode::FiveKey: modeError = L"5키 채보는 실행할 수 없습니다."; break;
    case ChartMode::TenKey: modeError = L"10키 채보는 실행할 수 없습니다."; break;
    case ChartMode::FourteenKey: modeError = L"14키 채보는 실행할 수 없습니다."; break;
    case ChartMode::PopnNine: modeError = L"PMS 채보는 실행할 수 없습니다."; break;
    case ChartMode::Unknown: modeError = L"키 모드를 확정할 수 없습니다."; break;
    default: modeError = L"지원하지 않는 플레이 방식입니다."; break;
    }

    std::vector<LaneObject> laneObjects;
    for (const auto& o : objects) {
        int lane = -1; bool isLong = false;
        if (o.channel >= 31 && o.channel <= 39) continue; // invisible notes affect mode detection, not playfield timing.
        if (mapLane(o.channel, lane, isLong)) laneObjects.push_back({ o, lane, isLong });
    }

    int maxMeasure = 0;
    for (const auto& o : objects) maxMeasure = std::max(maxMeasure, o.measure);
    std::vector<double> measureStart(static_cast<size_t>(maxMeasure + 2), 0), measureSpan(static_cast<size_t>(maxMeasure + 1), 4);
    for (int m = 0; m <= maxMeasure; ++m) {
        const auto scale = measureScales.find(m);
        measureSpan[static_cast<size_t>(m)] = 4.0 * (scale == measureScales.end() ? 1.0 : scale->second);
        measureStart[static_cast<size_t>(m + 1)] = measureStart[static_cast<size_t>(m)] + measureSpan[static_cast<size_t>(m)];
    }

    std::vector<ConditionEvent> timeline;
    for (const auto& o : objects) {
        if ((o.channel >= 0xD1 && o.channel <= 0xD9) || (o.channel >= 0xDA && o.channel <= 0xE9))
            result.errors.push_back(L"미지원 지뢰 노트 채널이 있습니다.");
        const double beat = measureStart[static_cast<size_t>(o.measure)] + o.position * measureSpan[static_cast<size_t>(o.measure)];
        if (o.channel == 1 || o.channel == 3 || o.channel == 4 || o.channel == 6 || o.channel == 7 || o.channel == 8 || o.channel == 9 || o.channel == 10)
            timeline.push_back({ beat, o.channel, -1, o.id });
    }
    for (const auto& o : laneObjects) {
        const double beat = measureStart[static_cast<size_t>(o.raw.measure)] + o.raw.position * measureSpan[static_cast<size_t>(o.raw.measure)];
        timeline.push_back({ beat, o.raw.channel, o.lane, o.raw.id });
    }
    // Definition keys are lowercase. Canonicalize timing IDs as well: STOP0A
    // and later entries are essential to high-BPM STOP-effect charts.
    for (auto& event : timeline)
        if (event.channel == 8 || event.channel == 9) event.id = toLower(event.id);
    std::stable_sort(timeline.begin(), timeline.end(), [](const ConditionEvent& a, const ConditionEvent& b) {
        if (a.beat != b.beat) return a.beat < b.beat;
        return eventPriority(a.channel) < eventPriority(b.channel);
    });

    std::vector<TimedObject> longEvents;
    double bpm = chart.initialBpm, seconds = 0, previousBeat = 0;
    chart.tempos.push_back({ 0, bpm });
    chart.scroll.push_back({ 0, 0, 1 });
    const auto scrollEvent = [&](double time, double beat, double speed) {
        const ScrollEvent event{ time, beat * 60.0 / chart.initialBpm, speed };
        if (chart.scroll.back().timeSeconds == time) chart.scroll.back() = event;
        else chart.scroll.push_back(event);
    };
    for (const auto& o : timeline) {
        seconds += (o.beat - previousBeat) * 60.0 / bpm;
        previousBeat = o.beat;
        if (o.channel == 3) {
            try { int value = std::stoi(o.id, nullptr, 16); if (value > 0) { bpm = value; chart.tempos.push_back({ seconds, bpm }); } else result.errors.push_back(L"잘못된 직접 BPM 값입니다."); }
            catch (...) { result.errors.push_back(L"잘못된 직접 BPM 값입니다."); }
            scrollEvent(seconds, o.beat, bpm / chart.initialBpm);
        } else if (o.channel == 8) {
            if (bpmDefinitions.contains(o.id)) { bpm = bpmDefinitions[o.id]; chart.tempos.push_back({ seconds, bpm }); }
            else result.errors.push_back(L"BPM 정의가 없습니다: #BPM" + o.id);
            scrollEvent(seconds, o.beat, bpm / chart.initialBpm);
        } else if (o.channel == 9) {
            const double stopBegin = seconds;
            if (stopDefinitions.contains(o.id)) seconds += stopDefinitions[o.id] * 60.0 / bpm / 48.0;
            else result.errors.push_back(L"STOP 정의가 없습니다: #STOP" + o.id);
            if (seconds > stopBegin) {
                scrollEvent(stopBegin, o.beat, 0);
                scrollEvent(seconds, o.beat, bpm / chart.initialBpm);
            }
        } else if (o.channel == 1) {
            chart.bgm.push_back({ seconds, o.id });
        } else if (o.channel == 4 || o.channel == 6 || o.channel == 7 || o.channel == 10) {
            const BgaLayer layer = o.channel == 4 ? BgaLayer::Base : o.channel == 6 ? BgaLayer::Poor : o.channel == 7 ? BgaLayer::Layer : BgaLayer::Layer2;
            chart.bga.push_back({ seconds, layer, o.id });
        } else {
            if (o.channel >= 51 && o.channel <= 59) {
                longEvents.push_back({ seconds, o.lane, o.channel, o.id });
            } else {
                chart.notes.push_back({ o.lane, seconds, 0, o.id });
            }
        }
    }
    chart.durationSeconds = seconds;

    if (hasLnObj) {
        for (int lane = 0; lane <= 7; ++lane) {
            std::vector<Note> row;
            for (const auto& n : chart.notes) if (n.lane == lane) row.push_back(n);
            std::sort(row.begin(), row.end(), [](const Note& a, const Note& b) { return a.timeSeconds < b.timeSeconds; });
            std::vector<Note> replacement;
            int pending = -1;
            for (const auto& note : row) {
                if (toLower(note.sampleId) == toLower(lnObj)) {
                    if (pending < 0) result.errors.push_back(L"LNOBJ 종료 오브젝트 앞에 시작 노트가 없습니다.");
                    else { replacement[static_cast<size_t>(pending)].lengthSeconds = std::max(0.0, note.timeSeconds - replacement[static_cast<size_t>(pending)].timeSeconds); pending = -1; }
                    continue;
                }
                replacement.push_back(note);
                pending = static_cast<int>(replacement.size()) - 1;
            }
            chart.notes.erase(std::remove_if(chart.notes.begin(), chart.notes.end(), [lane](const Note& n) { return n.lane == lane; }), chart.notes.end());
            chart.notes.insert(chart.notes.end(), replacement.begin(), replacement.end());
        }
    }

    if (hasLongChannel) {
        for (int lane = 0; lane <= 7; ++lane) {
            std::vector<TimedObject> row;
            for (const auto& o : longEvents) if (o.lane == lane) row.push_back(o);
            std::sort(row.begin(), row.end(), [](const TimedObject& a, const TimedObject& b) { return a.time < b.time; });
            for (size_t i = 0; i + 1 < row.size(); i += 2) {
                const auto start = row[i], end = row[i + 1];
                chart.notes.erase(std::remove_if(chart.notes.begin(), chart.notes.end(), [&](const Note& n) { return n.lane == lane && std::abs(n.timeSeconds - start.time) < 1e-6; }), chart.notes.end());
                chart.notes.erase(std::remove_if(chart.notes.begin(), chart.notes.end(), [&](const Note& n) { return n.lane == lane && std::abs(n.timeSeconds - end.time) < 1e-6; }), chart.notes.end());
                chart.notes.push_back({ lane, start.time, std::max(0.0, end.time - start.time), start.id });
            }
            if (row.size() % 2) result.errors.push_back(L"롱노트 시작·종료 오브젝트 수가 맞지 않습니다.");
        }
    }

    std::set<std::wstring> needed;
    for (const auto& n : chart.notes) needed.insert(n.sampleId);
    for (const auto& e : chart.bgm) needed.insert(e.sampleId);
    if (hasLnObj) needed.erase(lnObj);
    if (chart.notes.empty()) result.errors.push_back(L"플레이 가능한 노트가 없습니다.");
    auto& chartDirectory = directoryData(path.parent_path());
    const auto ownPath = toLower(std::filesystem::absolute(path).lexically_normal().wstring());
    const auto resolveSamplePath = [&](const std::filesystem::path& requested) {
        auto& files = directoryData(requested.parent_path()).files;
        if (const auto exact = files.find(toLower(requested.filename().wstring())); exact != files.end())
            return std::pair{exact->second, true};
        // Preserve the declared file first; otherwise resolve WAV/OGG/MP3 by stem.
        const auto stem = toLower(requested.stem().wstring());
        for (const auto* extension : { L".wav", L".ogg", L".mp3" }) {
            const auto candidate = files.find(stem + extension);
            if (candidate != files.end()) return std::pair{candidate->second, true};
        }
        // Keep normal Unicode filenames ahead of archive-encoding fallbacks.
        const auto archiveName = koreanArchiveFilename(requested.filename().wstring());
        if (!archiveName.empty()) {
            const auto exact = files.find(toLower(archiveName));
            if (exact != files.end()) return std::pair{exact->second, true};
            const auto archiveStem = toLower(std::filesystem::path(archiveName).stem().wstring());
            for (const auto* extension : { L".wav", L".ogg", L".mp3" }) {
                const auto candidate = files.find(archiveStem + extension);
                if (candidate != files.end()) return std::pair{candidate->second, true};
            }
        }
        // Some zero-based GM sample sets omit gm_001 while keeping gm_000 and
        // gm_002. Map that one missing entry to the available first sample so
        // the chart remains playable instead of failing on the missing file.
        if (stem == L"gm_001") {
            bool hasFirst = false, hasSecond = false;
            for (const auto* extension : { L".wav", L".ogg", L".mp3" }) {
                hasFirst |= files.contains(std::wstring(L"gm_000") + extension);
                hasSecond |= files.contains(std::wstring(L"gm_002") + extension);
            }
            if (hasFirst && hasSecond) {
                for (const auto* extension : { L".wav", L".ogg", L".mp3" }) {
                    const auto candidate = files.find(std::wstring(L"gm_000") + extension);
                    if (candidate != files.end()) return std::pair{candidate->second, true};
                }
            }
        }
        return std::pair{requested, false};
    };
    for (const auto& id : needed) {
        auto found = sampleNames.find(toLower(id));
        if (found == sampleNames.end()) found = sampleNames.find(id);
        if (found == sampleNames.end()) {
            loadSharedDefinitions(chartDirectory);
            const auto shared = chartDirectory.definitions.find(toLower(id));
            if (shared != chartDirectory.definitions.end()) {
                for (const auto& donor : shared->second) {
                    if (donor.chartPath == ownPath) continue;
                    found = sampleNames.emplace(toLower(id), donor.value).first;
                    chart.sharedSampleDefinitions = true;
                    break;
                }
            }
        }
        if (found == sampleNames.end()) {
            // An omitted #WAV definition is a silent object in BMS. Keep the
            // note/BGM event and its timing, but do not prepare an audio sample.
            chart.silentSampleIds.push_back(id);
            continue;
        }
        const auto [samplePath, exists] = resolveSamplePath(path.parent_path() / std::filesystem::path(found->second));
        const auto absoluteSample = std::filesystem::absolute(samplePath);
        if (exists) chart.samples[id] = absoluteSample;
        else if (std::find(chart.missingSampleFiles.begin(), chart.missingSampleFiles.end(), absoluteSample) == chart.missingSampleFiles.end())
            chart.missingSampleFiles.push_back(absoluteSample);
    }
    // Incomplete sample sets still keep every note and its timing. Missing
    // sounds stay silent instead of blocking all otherwise available audio.
    if (chart.samples.empty() && !chart.missingSampleFiles.empty())
        result.errors.push_back(L"음원 파일을 찾을 수 없습니다: " + chart.missingSampleFiles.front().wstring());

    chart.bgaClips = std::move(bgaClips);
    const std::set<std::wstring> imageExtensions{L".bmp", L".png", L".jpg", L".jpeg", L".gif"};
    const auto resolveImage = [&](const std::wstring& declared, std::initializer_list<const wchar_t*> names) {
        if (!declared.empty()) {
            const auto requested = path.parent_path() / std::filesystem::path(declared);
            if (std::filesystem::is_regular_file(requested)) return std::filesystem::absolute(requested);
            const auto found = chartDirectory.files.find(toLower(requested.filename().wstring()));
            if (found != chartDirectory.files.end()) return std::filesystem::absolute(found->second);
        }
        for (const auto* name : names) {
            for (const auto& candidate : chartDirectory.bgaFiles) {
                if (!imageExtensions.contains(toLower(candidate.extension().wstring()))) continue;
                if (toLower(candidate.stem().wstring()) == name) return std::filesystem::absolute(candidate);
            }
        }
        return std::filesystem::path{};
    };
    chart.titleImage = resolveImage(headers[L"stagefile"], {L"title", L"stagefile"});
    const std::vector<std::wstring> previewExtensions{L".wav", L".ogg", L".mp3", L".flac", L".m4a", L".aac", L".wma", L".opus", L".aiff", L".aif"};
    const auto addPreview = [&](const std::filesystem::path& file) {
        const auto absolute = std::filesystem::absolute(file).lexically_normal();
        if (std::none_of(chart.previewAudioCandidates.begin(), chart.previewAudioCandidates.end(), [&](const auto& item) {
            return toLower(item.wstring()) == toLower(absolute.wstring());
        })) chart.previewAudioCandidates.push_back(absolute);
    };
    auto declaredPreview = trim(headers[L"preview"]);
    if (declaredPreview.size() >= 2 && declaredPreview.front() == L'"' && declaredPreview.back() == L'"')
        declaredPreview = declaredPreview.substr(1, declaredPreview.size() - 2);
    if (!declaredPreview.empty()) {
        const auto requested = (path.parent_path() / declaredPreview).lexically_normal();
        auto& files = directoryData(requested.parent_path()).files;
        if (const auto exact = files.find(toLower(requested.filename().wstring())); exact != files.end()) addPreview(exact->second);
        for (const auto& extension : previewExtensions) {
            const auto found = files.find(toLower(requested.stem().wstring()) + extension);
            if (found != files.end()) addPreview(found->second);
        }
    }
    std::vector<std::filesystem::path> previews;
    const auto previewRank = [](const auto& file) {
        auto stem = toLower(file.stem().wstring());
        while (!stem.empty() && (stem.front() == L'_' || stem.front() == L'-' || stem.front() == L' ')) stem.erase(stem.begin());
        if (stem == L"preview") return 0;
        if (stem.starts_with(L"preview")) return 1;
        if (stem == L"highlight" || stem == L"demo" || stem == L"trailer") return 2;
        return 3;
    };
    for (const auto& [name, file] : chartDirectory.files) {
        const auto extension = toLower(file.extension().wstring());
        if (previewRank(file) < 3 && std::find(previewExtensions.begin(), previewExtensions.end(), extension) != previewExtensions.end()) previews.push_back(file);
    }
    std::sort(previews.begin(), previews.end(), [&](const auto& a, const auto& b) {
        const int rankA = previewRank(a), rankB = previewRank(b);
        return rankA != rankB ? rankA < rankB : toLower(a.filename().wstring()) < toLower(b.filename().wstring());
    });
    for (const auto& file : previews) addPreview(file);
    if (!chart.previewAudioCandidates.empty()) chart.previewAudio = chart.previewAudioCandidates.front();
    chart.finishImage = resolveImage(headers[L"backbmp"], {L"finish", L"result", L"backbmp"});
    if (chart.finishImage.empty()) chart.finishImage = chart.titleImage;
    if (!chart.titleImage.empty()) chart.bitmaps[L"__titlecard"] = chart.titleImage;
    if (!chart.finishImage.empty()) chart.bitmaps[L"__finishcard"] = chart.finishImage;

    for (const auto& [id, name] : bitmapNames) {
        const auto bitmapPath = path.parent_path() / std::filesystem::path(name);
        chart.bitmaps[id] = std::filesystem::absolute(bitmapPath);
    }

    // A same-basename BGA is the preferred fallback; otherwise pick a stable
    // image/video candidate from the chart folder. Explicit BMS events still
    // render above this fallback.
    const std::set<std::wstring> videoExtensions{ L".mp4", L".m4v", L".mov", L".wmv", L".avi", L".mpeg", L".mpg" };
    auto bgaFiles = chartDirectory.bgaFiles;
    std::erase_if(bgaFiles, [&](const auto& candidate) {
        const auto stem = toLower(candidate.stem().wstring());
        const auto absolute = std::filesystem::absolute(candidate).lexically_normal();
        return imageExtensions.contains(toLower(candidate.extension().wstring())) &&
            (absolute == chart.titleImage || absolute == chart.finishImage || stem == L"title" || stem == L"stagefile" ||
                stem == L"finish" || stem == L"result" || stem == L"backbmp");
    });
    if (!bgaFiles.empty()) {
        const auto matching = std::find_if(bgaFiles.begin(), bgaFiles.end(), [&](const auto& candidate) {
            return _wcsicmp(candidate.stem().c_str(), path.stem().c_str()) == 0;
        });
        auto fallbackIt = matching;
        if (fallbackIt == bgaFiles.end()) {
            const auto tagged = std::find_if(bgaFiles.begin(), bgaFiles.end(), [](const auto& candidate) {
                return toLower(candidate.stem().wstring()).find(L"bga") != std::wstring::npos;
            });
            if (tagged != bgaFiles.end()) {
                fallbackIt = tagged;
                const auto rank = [](const auto& file) {
                    const auto ext = toLower(file.extension().wstring());
                    if (ext == L".mp4") return 0;
                    if (ext == L".mpeg") return 1;
                    if (ext == L".mpg") return 2;
                    if (ext == L".m4v") return 3;
                    if (ext == L".mov") return 4;
                    if (ext == L".wmv") return 5;
                    if (ext == L".avi") return 6;
                    return 10;
                };
                for (auto it = std::next(tagged); it != bgaFiles.end(); ++it) {
                    if (toLower(it->stem().wstring()).find(L"bga") == std::wstring::npos) continue;
                    const int rankNext = rank(*it), rankBest = rank(*fallbackIt);
                    if (rankNext < rankBest || (rankNext == rankBest && toLower(it->filename().wstring()) < toLower(fallbackIt->filename().wstring()))) fallbackIt = it;
                }
            } else {
                const auto firstVideo = std::find_if(bgaFiles.begin(), bgaFiles.end(), [&](const auto& file) {
                    return videoExtensions.contains(toLower(file.extension().wstring()));
                });
                fallbackIt = firstVideo == bgaFiles.end() ? bgaFiles.begin() : firstVideo;
            }
        }
        const auto& fallback = *fallbackIt;
        const auto extension = toLower(fallback.extension().wstring());
        if (videoExtensions.contains(extension)) chart.fallbackVideo = std::filesystem::absolute(fallback);
        else {
            chart.bitmaps[L"__fallback"] = std::filesystem::absolute(fallback);
            chart.bga.insert(chart.bga.begin(), { 0.0, BgaLayer::Base, L"__fallback" });
        }
    }

    if (!chart.notes.empty()) {
        const auto last = std::max_element(chart.notes.begin(), chart.notes.end(), [](const Note& a, const Note& b) { return a.timeSeconds + a.lengthSeconds < b.timeSeconds + b.lengthSeconds; });
        chart.durationSeconds = std::max(chart.durationSeconds, last->timeSeconds + last->lengthSeconds);
    }
    std::sort(chart.notes.begin(), chart.notes.end(), [](const Note& a, const Note& b) { return a.timeSeconds < b.timeSeconds; });
    if (!chart.previewStartDefined) chart.previewStartSeconds = automaticPreviewStart(chart);
    if (modeError.empty() && !result.errors.empty()) modeError = result.errors.front();
    if (modeError.empty() && malformed) modeError = L"잘못된 채보 데이터입니다.";
    chart.playable = modeError.empty();
    chart.blockReason = modeError;
    return result;
}

} // namespace bms
