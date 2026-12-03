#include "skin/beatoraja/BeatorajaSkin.h"
#include "skin/beatoraja/LuaSkinTable.h"
#include "skin/SkinInternal.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <set>

namespace soluthm::skin::beatoraja {
namespace {
using J = bms::JsonValue;
using T = J::Type;
using detail::utf8;

Bytes readBytes(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) detail::fail(ErrorCode::Io, utf8(file.filename().wstring()), "Cannot open beatoraja skin file");
    return Bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

Bytes readBoundedBytes(const std::filesystem::path& file, std::uint64_t limit) {
    const auto label = utf8(file.filename().wstring());
    std::ifstream in(file, std::ios::binary | std::ios::ate);
    const auto size = in.tellg();
    if (size < 0) detail::fail(ErrorCode::Io, label, "Cannot open skin file");
    if (static_cast<std::uint64_t>(size) > limit)
        detail::fail(ErrorCode::LimitExceeded, label, "Skin file byte limit exceeded");
    Bytes bytes(static_cast<std::size_t>(size));
    in.seekg(0);
    if (!bytes.empty() && !in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
        detail::fail(ErrorCode::Io, label, "Cannot read skin file");
    return bytes;
}

std::wstring extension(const std::filesystem::path& file) {
    auto name = file.extension().wstring();
    for (auto& c : name) c = static_cast<wchar_t>(towlower(c));
    return name;
}

J readLuaSkin(const std::filesystem::path& file, const Limits& limits) {
    const auto label = utf8(file.filename().wstring());
    const auto bytes = readBoundedBytes(file, limits.jsonBytes);
    auto input = detail::wide(std::string(bytes.begin(), bytes.end()), label);
    if (!input.empty() && input.front() == 0xfeff) input.erase(0, 1);
    return LuaSkinTable(input, limits, label).read();
}

std::filesystem::path luaAsset(const std::filesystem::path& root, const std::wstring& name) {
    if (name.empty() || name.find_first_of(L":*?|\"<>") != std::wstring::npos ||
        std::any_of(name.begin(), name.end(), [](wchar_t c) { return c < 32; })) return {};
    const std::filesystem::path relative(name);
    if (relative.has_root_path()) return {};
    for (const auto& part : relative) {
        const auto& component = part.native();
        if (component == L".") continue;
        if (component.empty() || component.back() == L'.' || component.back() == L' ') return {};
    }
    std::error_code error;
    const auto path = std::filesystem::canonical(root / relative, error);
    if (error || !std::filesystem::is_regular_file(path, error)) return {};
    const auto [rootEnd, suffix] = std::mismatch(root.begin(), root.end(), path.begin(), path.end());
    return rootEnd == root.end() && suffix != path.end() ? path : std::filesystem::path{};
}

// beatoraja skins are UTF-8 in practice; old Japanese skins may be Shift_JIS.
std::wstring decodeText(const Bytes& data) {
    std::size_t skip = data.size() >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF ? 3 : 0;
    const auto* text = reinterpret_cast<const char*>(data.data()) + skip;
    const int size = static_cast<int>(data.size() - skip);
    if (size <= 0) return {};
    for (UINT page : {static_cast<UINT>(CP_UTF8), 932u}) {
        const DWORD flags = page == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0;
        const int count = MultiByteToWideChar(page, flags, text, size, nullptr, 0);
        if (count <= 0) continue;
        std::wstring out(static_cast<std::size_t>(count), L'\0');
        MultiByteToWideChar(page, flags, text, size, out.data(), count);
        return out;
    }
    detail::fail(ErrorCode::InvalidJson, "", "Unreadable skin text encoding");
}

J parse(const std::filesystem::path& file, const Limits& limits = {}) {
    std::error_code error;
    const auto size = std::filesystem::file_size(file, error);
    if (!error && size > limits.jsonBytes)
        detail::fail(ErrorCode::LimitExceeded, utf8(file.filename().wstring()), "JSON byte limit exceeded");
    const auto text = utf8(sanitizeJson(decodeText(readBytes(file))));
    return detail::json(Bytes(text.begin(), text.end()), utf8(file.filename().wstring()), limits);
}

std::wstring key(const J& value) {
    if (value.type == T::String) return value.string;
    if (value.type == T::Number && value.number >= INT_MIN && value.number <= INT_MAX)
        return std::to_wstring(static_cast<int>(value.number));
    return {};
}
int integer(const J& value, int fallback = 0) {
    if (value.type == T::Number && value.number >= INT_MIN && value.number <= INT_MAX)
        return static_cast<int>(value.number);
    if (value.type == T::String) { try { return std::stoi(value.string); } catch (...) {} }
    return fallback;
}

bool optionEnabled(const J& condition, const std::set<int>& selected) {
    const auto enabled = [&](const J& item) {
        if (item.type != T::Number) return false;
        const int id = integer(item);
        return id < 0 ? id != INT_MIN && !selected.contains(-id) : selected.contains(id);
    };
    if (condition.type == T::Null) return true;
    if (condition.type != T::Array) return enabled(condition);
    return std::all_of(condition.array.begin(), condition.array.end(), [&](const J& item) {
        return item.type == T::Array
            ? std::any_of(item.array.begin(), item.array.end(), enabled) : enabled(item);
    });
}

class Includes {
public:
    Includes(const std::filesystem::path& entry, const Limits& limits, std::vector<std::string>& notes, bool allowIncludes)
        : limits_(limits), notes_(notes), allowIncludes_(allowIncludes) {
        if (allowIncludes_) active_.push_back(std::filesystem::weakly_canonical(entry));
    }

    std::set<int> selected;

    J expand(const J& value, const std::filesystem::path& file, bool array, unsigned depth = 0) {
        J result;
        if (depth >= limits_.jsonDepth || ++nodes_ > limits_.jsonNodes) {
            warn(file, "JSON expansion limit exceeded");
            return result;
        }
        if (value.type == T::Object && value.object.contains(L"include")) {
            if (!allowIncludes_) { warn(file, "include is unavailable in literal Lua skins"); return result; }
            const auto& name = value[L"include"].string;
            try {
                if (name.empty()) { warn(file, "empty include path"); return result; }
                const auto path = std::filesystem::weakly_canonical(file.parent_path() / name);
                if (std::find(active_.begin(), active_.end(), path) != active_.end()) {
                    warn(file, "cyclic include: " + utf8(name));
                    return result;
                }
                if (++files_ > limits_.files) { warn(file, "include file limit exceeded"); return result; }
                const auto document = parse(path, limits_);
                if (document.type != T::Object && document.type != T::Array) {
                    warn(file, "unexpected include shape: " + utf8(name));
                    return result;
                }
                active_.push_back(path);
                result = expand(document, path, array, depth + 1);
                active_.pop_back();
            } catch (const detail::Failure& failure) {
                warn(file, "include " + utf8(name) + ": " + failure.error.message);
            } catch (const std::filesystem::filesystem_error& error) {
                warn(file, "include " + utf8(name) + ": " + error.code().message());
            }
            return result;
        }
        if (array) {
            result.type = T::Array;
            const auto append = [&](const J& item, bool asArray) {
                auto expanded = expand(item, file, asArray, depth + 1);
                if (asArray) {
                    for (auto& entry : expanded.array) result.array.push_back(std::move(entry));
                } else if (expanded.type != T::Null) {
                    result.array.push_back(std::move(expanded));
                }
            };
            if (value.type == T::Object) append(value, false);
            for (const auto& item : value.array) {
                if (item.object.contains(L"if") && (item.object.contains(L"value") || item.object.contains(L"values"))) {
                    if (optionEnabled(item[L"if"], selected)) {
                        if (item.object.contains(L"value")) append(item[L"value"], false);
                        if (item.object.contains(L"values")) append(item[L"values"], true);
                    }
                } else append(item, item.object.contains(L"include"));
            }
        } else if (value.type == T::Array) {
            for (const auto& branch : value.array)
                if (branch.object.contains(L"value") && optionEnabled(branch[L"if"], selected))
                    return expand(branch[L"value"], file, false, depth + 1);
        } else if (value.type == T::Object) {
            result = value;
            for (const auto* field : {L"item", L"dst"})
                if (value.object.contains(field))
                    result.object[field] = expand(value[field], file, true, depth + 1);
        }
        return result;
    }

private:
    void warn(const std::filesystem::path& file, const std::string& message) {
        if (notes_.size() < 64) notes_.push_back(utf8(file.filename().wstring()) + ": " + message);
    }
    const Limits& limits_;
    std::vector<std::string>& notes_;
    bool allowIncludes_;
    std::vector<std::filesystem::path> active_;
    std::size_t files_{1}, nodes_{};
};

bool hasDestination(const J& root) {
    const auto& destination = root[L"destination"];
    return destination.type == T::Array || destination.type == T::Object;
}

std::string identifierFrom(const std::wstring& stem) {
    std::string out = "beatoraja-";
    bool any = false;
    for (wchar_t c : stem) {
        if (out.size() >= 90) break;
        if ((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9')) { out += static_cast<char>(c); any = true; }
        else if (c >= L'A' && c <= L'Z') { out += static_cast<char>(c - L'A' + L'a'); any = true; }
        else if (out.back() != '-') out += '-';
    }
    while (out.back() == '-') out.pop_back();
    return any ? out : "beatoraja-skin";
}

std::string bounded(const std::wstring& text, const std::string& fallback) {
    if (text.empty()) return fallback;
    return utf8(text.size() > 200 ? text.substr(0, 200) : text);
}

// "parts/*.png" style wildcard: prefer the filepath option's default name, else the first match.
std::filesystem::path resolveSource(const std::filesystem::path& base, std::wstring path,
                                    const std::map<std::wstring, std::wstring>& defaults) {
    std::replace(path.begin(), path.end(), L'\\', L'/');
    if (const auto bar = path.find(L'|'); bar != std::wstring::npos) path = path.substr(0, bar);
    const auto star = path.find(L'*');
    if (star == std::wstring::npos) return base / path;
    const auto slash = path.rfind(L'/', star);
    const auto folder = base / (slash == std::wstring::npos ? L"" : path.substr(0, slash));
    const auto pattern = slash == std::wstring::npos ? path : path.substr(slash + 1);
    const auto starAt = pattern.find(L'*');
    const auto prefix = pattern.substr(0, starAt), suffix = pattern.substr(starAt + 1);
    const auto lower = [](std::wstring s) { for (auto& c : s) c = static_cast<wchar_t>(towlower(c)); return s; };
    std::vector<std::filesystem::path> matches;
    std::error_code error;
    for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
        const auto name = lower(it->path().filename().wstring());
        if (name.size() >= prefix.size() + suffix.size() && name.starts_with(lower(prefix)) && name.ends_with(lower(suffix)))
            matches.push_back(it->path());
    }
    std::sort(matches.begin(), matches.end());
    if (const auto chosen = defaults.find(path); chosen != defaults.end())
        for (const auto& match : matches)
            if (lower(match.stem().wstring()) == lower(chosen->second) || lower(match.filename().wstring()) == lower(chosen->second)) return match;
    return matches.empty() ? std::filesystem::path{} : matches.front();
}

struct Frame { double time{}, x{}, y{}, w{}, h{}, a = 255, r = 255, g = 255, b = 255, angle{}; };

std::vector<Frame> frames(const J& dst) {
    std::vector<Frame> out;
    Frame current;
    for (const auto& item : dst.array) {
        const auto read = [&](const wchar_t* name, double& field) { if (item[name].type == T::Number) field = item[name].number; };
        read(L"time", current.time); read(L"x", current.x); read(L"y", current.y); read(L"w", current.w); read(L"h", current.h);
        read(L"a", current.a); read(L"r", current.r); read(L"g", current.g); read(L"b", current.b); read(L"angle", current.angle);
        out.push_back(current); // beatoraja inherits omitted values from the previous keyframe
    }
    return out;
}

std::uint8_t channel(double value) { return static_cast<std::uint8_t>(std::clamp(value, 0.0, 255.0)); }
} // namespace

std::wstring sanitizeJson(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size());
    bool inString = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const wchar_t c = text[i];
        if (inString) {
            out += c;
            if (c == L'\\' && i + 1 < text.size()) out += text[++i];
            else if (c == L'"') inString = false;
            continue;
        }
        if (c == L'"') { inString = true; out += c; continue; }
        if (c == L'/' && i + 1 < text.size() && text[i + 1] == L'/') { while (i < text.size() && text[i] != L'\n') ++i; out += L'\n'; continue; }
        if (c == L'/' && i + 1 < text.size() && text[i + 1] == L'*') {
            const auto end = text.find(L"*/", i + 2);
            i = end == std::wstring::npos ? text.size() : end + 1;
            out += L' ';
            continue;
        }
        if (c == L',') {
            std::size_t next = i + 1;
            for (;;) {
                while (next < text.size() && iswspace(text[next])) ++next;
                if (next + 1 < text.size() && text[next] == L'/' && text[next + 1] == L'/') { while (next < text.size() && text[next] != L'\n') ++next; continue; }
                if (next + 1 < text.size() && text[next] == L'/' && text[next + 1] == L'*') { const auto end = text.find(L"*/", next + 2); next = end == std::wstring::npos ? text.size() : end + 2; continue; }
                break;
            }
            if (next < text.size() && (text[next] == L']' || text[next] == L'}')) continue; // trailing comma
            if (next < text.size() && text[next] == L',') continue;                          // empty element ",,"
        }
        out += c;
    }
    return out;
}

const char* numberBinding(int ref) noexcept {
    switch (ref) {
    case 100: return "play.beatorajaPoint";
    case 101: case 71: return "play.exScore";
    case 104: return "play.combo";
    case 75: case 105: return "play.maxCombo";
    case 107: return "play.beatorajaGauge";
    case 90: return "play.maxBpm";
    case 91: return "play.minBpm";
    case 160: return "play.currentBpm";
    default: return "";
    }
}
const char* textBinding(int ref) noexcept {
    switch (ref) {
    case 10: return "song.title";
    case 12: return "song.fullTitle";
    case 11: return "song.subtitle";
    case 13: return "song.genre";
    case 14: return "song.artist";
    default: return "";
    }
}

bool isBeatorajaSkin(const std::filesystem::path& file) noexcept {
    try {
        const auto ext = extension(file);
        if (ext == L".luaskin") return true;
        if (ext != L".json") return false;
        return hasDestination(parse(file));
    } catch (...) { return false; }
}

ConvertResult convert(const std::filesystem::path& file, Limits limits) noexcept {
    ConvertResult result;
    auto& notes = result.notes;
    SkinLoader loader(limits);
    try {
        const bool lua = extension(file) == L".luaskin";
        auto root = lua ? readLuaSkin(file, limits) : parse(file, limits);
        if (!hasDestination(root)) detail::fail(ErrorCode::InvalidManifest, "destination", "Beatoraja skin needs a destination table");
        const int type = integer(root[L"type"], 0);
        if (!((type >= 0 && type <= 4) || type == 16 || type == 17))
            detail::fail(ErrorCode::UnsupportedVersion, "type", "Only beatoraja play skins (type 0-4, 16, 17) are supported");
        const double width = root[L"w"].num(1280), height = root[L"h"].num(720);
        if (!(width >= 1 && width <= 16384 && height >= 1 && height <= 16384)) detail::fail(ErrorCode::InvalidManifest, "w/h", "Invalid skin resolution");
        const auto base = file.parent_path();
        const auto luaRoot = lua ? std::filesystem::canonical(base.empty() ? std::filesystem::path(L".") : base)
                                 : std::filesystem::path{};

        // Custom options: the default ("def") item, else the first one, is selected.
        Includes includes(file, limits, notes, !lua);
        const auto properties = includes.expand(root[L"property"], file, true);
        for (const auto& property : properties.array) {
            const auto& items = property[L"item"].array;
            if (items.empty()) continue;
            const J* chosen = &items.front();
            for (const auto& item : items) if (!property[L"def"].string.empty() && item[L"name"].string == property[L"def"].string) chosen = &item;
            includes.selected.insert(integer((*chosen)[L"op"]));
        }
        for (const auto* field : {L"filepath", L"source", L"image", L"value", L"text", L"destination"})
            root.object[field] = includes.expand(root[field], file, true);
        root.object[L"note"] = includes.expand(root[L"note"], file, false);
        std::map<std::wstring, std::wstring> pathDefaults;
        for (const auto& option : root[L"filepath"].array) {
            auto path = option[L"path"].string;
            std::replace(path.begin(), path.end(), L'\\', L'/');
            pathDefaults[path] = option[L"def"].string;
        }

        SkinPackage package;
        auto& m = package.manifest;
        m.format = "Soluthm.Skin";
        m.formatVersion = 1;
        m.id = identifierFrom(file.parent_path().filename().wstring() + L"-" + file.stem().wstring());
        m.name = bounded(root[L"name"].string, utf8(file.stem().wstring()).empty() ? "beatoraja skin" : utf8(file.stem().wstring()));
        m.author = bounded(root[L"author"].string, "unknown");
        m.skinVersion = "1.0.0";
        m.description = lua ? "Converted from a literal beatoraja Lua play skin" : "Converted from a beatoraja JSON play skin";
        m.resolution = {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)};
        m.supportedScreens = {ScreenKind::Play};

        // Sources: PNG/JPEG only; image sizes are read now so "-1"/0 sizes can use the full image.
        std::map<std::wstring, std::string> sourceIds;
        int sourceIndex = 0;
        auto luaAssetBudget = limits.totalBytes;
        if (lua && root[L"source"].array.size() > limits.files)
            detail::fail(ErrorCode::LimitExceeded, "source", "Lua skin source count limit exceeded");
        for (const auto& source : root[L"source"].array) {
            const auto id = key(source[L"id"]);
            const auto& name = source[L"path"].string;
            const auto path = lua ? luaAsset(luaRoot, name) : resolveSource(base, name, pathDefaults);
            if (id.empty() || path.empty()) {
                notes.push_back((lua ? "local Lua source unavailable: " : "source not found: ") + utf8(name));
                continue;
            }
            try {
                auto bytes = std::make_shared<Bytes>(lua ? readBoundedBytes(path, std::min<std::uint64_t>(limits.fileBytes, luaAssetBudget))
                                                        : readBytes(path));
                if (lua) luaAssetBudget -= bytes->size();
                const bool png = bytes->size() > 8 && (*bytes)[0] == 0x89 && (*bytes)[1] == 'P';
                const bool jpeg = bytes->size() > 3 && (*bytes)[0] == 0xFF && (*bytes)[1] == 0xD8;
                if (!png && !jpeg) { notes.push_back("unsupported image format (PNG/JPEG only): " + utf8(path.filename().wstring())); continue; }
                const auto resourceId = "src-" + std::to_string(sourceIndex++);
                SkinResource resource{resourceId, "assets/images/" + resourceId + (png ? ".png" : ".jpg"), png ? ResourceKind::Png : ResourceKind::Jpeg, bytes, 0, 0};
                detail::imageInfo(resource, limits);
                m.resourcePaths.emplace(resourceId, ResourcePath{resource.path, true});
                package.resources.emplace(resourceId, std::move(resource));
                sourceIds[id] = resourceId;
            } catch (const detail::Failure& failure) {
                notes.push_back("image skipped (" + failure.error.message + "): " + utf8(path.filename().wstring()));
            }
        }

        // Element definitions by id.
        std::map<std::wstring, const J*> images, values, texts;
        for (const auto& item : root[L"image"].array) images[key(item[L"id"])] = &item;
        for (const auto& item : root[L"value"].array) values[key(item[L"id"])] = &item;
        for (const auto& item : root[L"text"].array) texts[key(item[L"id"])] = &item;
        const auto noteImage = [&](const std::wstring& imageId) -> std::optional<PlayNoteImage> {
            if (imageId.empty()) return {};
            const auto image = images.find(imageId);
            if (image == images.end()) return {};
            const auto& def = *image->second;
            const auto resource = sourceIds.find(key(def[L"src"]));
            if (resource == sourceIds.end()) return {};
            const auto& asset = package.resources.at(resource->second);
            const double x = def[L"x"].num(0), y = def[L"y"].num(0);
            const double w = def[L"w"].num(-1), h = def[L"h"].num(-1);
            const int divx = std::max(1, integer(def[L"divx"], 1));
            const int divy = std::max(1, integer(def[L"divy"], 1));
            SkinRect crop{x, y, std::floor((w <= 0 ? asset.width - x : w) / divx),
                               std::floor((h <= 0 ? asset.height - y : h) / divy)};
            if (x < 0 || y < 0 || crop.width <= 0 || crop.height <= 0 ||
                x + crop.width > asset.width || y + crop.height > asset.height) return {};
            return PlayNoteImage{resource->second, crop};
        };
        const auto& noteSet = root[L"note"];
        const auto noteId = key(noteSet[L"id"]);
        const auto bgaId = key(includes.expand(root[L"bga"], file, false)[L"id"]);
        const auto convertPlayfield = [&]() -> std::optional<PlayfieldDesign> {
            const auto& rects = noteSet[L"dst"].array;
            if (type != 0 || rects.size() != 8) return {};
            const double y = rects.front()[L"y"].num(-1), h = rects.front()[L"h"].num(0);
            if (y < 0 || h <= 0 || y + h > height) return {};
            PlayfieldDesign field{};
            field.top = height - y - h;
            field.judgeY = height - y;
            const auto& sizes = noteSet[L"size"].array;
            const auto modernLongBody = !noteSet[L"lnbodyActive"].array.empty();
            const std::array partFields{L"note", L"lnstart", modernLongBody ? L"lnbody" : L"lnactive",
                L"lnend", L"mine", L"lnstart", modernLongBody ? L"lnbodyActive" : L"lnbody", L"lnend"};
            for (std::size_t index = 0; index < rects.size(); ++index) {
                // Beatoraja stores keys 1–7 then scratch, regardless of the visual ordering.
                auto& lane = field.lanes[(index + 1) % field.lanes.size()];
                lane.x = rects[index][L"x"].num(-1);
                lane.width = rects[index][L"w"].num(0);
                if (lane.x < 0 || lane.width <= 0 || lane.x + lane.width > width) return {};
                for (std::size_t part = 0; part < partFields.size(); ++part) {
                    const auto& ids = noteSet[partFields[part]].array;
                    if (index < ids.size()) lane.images[part] = noteImage(key(ids[index]));
                }
                const auto& tap = lane.images[static_cast<std::size_t>(NotePart::Tap)];
                lane.noteHeight = index < sizes.size() ? sizes[index].num(0) : tap ? tap->source.height : 0;
                if (lane.noteHeight < 0 || lane.noteHeight > h) return {};
            }
            return field;
        };

        SkinScreen screen;
        screen.kind = ScreenKind::Play;
        screen.resolution = m.resolution;
        std::set<std::string> skippedIds;
        int index = 0;
        bool hasBgaViewport = false;
        for (const auto& destination : root[L"destination"].array) {
            const auto id = key(destination[L"id"]);
            const auto note = [&](const std::string& why) { if (skippedIds.insert(utf8(id) + why).second) notes.push_back(utf8(id) + ": " + why); };
            if (screen.elements.size() >= limits.elements) { note("element limit reached"); break; }

            // Option conditions: custom options (900-999) are evaluated; game-state options are ignored (treated as true).
            bool visible = true;
            for (const auto& op : destination[L"op"].array) {
                const int value = integer(op);
                if ((value >= 900 && value < 1000) || (value <= -900 && value > -1000))
                    visible &= value > 0 ? includes.selected.contains(value) : !includes.selected.contains(-value);
            }
            if (!visible) continue;

            if (!noteId.empty() && id == noteId) {
                if (!screen.playfield) screen.playfield = convertPlayfield();
                if (!screen.playfield) note("expected a 7KEY note set with eight valid lanes");
                continue;
            }
            const auto keyframes = frames(destination[L"dst"]);
            if (keyframes.empty()) { note("no dst keyframes"); continue; }
            const int timer = integer(destination[L"timer"], 0);
            if (timer != 0 && timer != 40 && timer != 41 && timer != 46) { note("event timer " + std::to_string(timer) + " is not supported"); continue; }

            SkinElement e;
            e.id = "bj-" + std::to_string(index);
            e.z = index;
            const bool bga = !bgaId.empty() && id == bgaId;
            if (bga) {
                if (hasBgaViewport) { note("additional BGA destination is not supported"); continue; }
                if (timer != 0) { note("BGA destination timer is not supported"); continue; }
                e.id = "play-bga-viewport";
                e.kind = ElementKind::Box;
                e.boxMode = "solid";
            } else if (const auto image = images.find(id); image != images.end()) {
                const J& def = *image->second;
                const auto resource = sourceIds.find(key(def[L"src"]));
                if (resource == sourceIds.end()) { note("image source missing"); continue; }
                const auto& r = package.resources.at(resource->second);
                double sx = def[L"x"].num(0), sy = def[L"y"].num(0), sw = def[L"w"].num(-1), sh = def[L"h"].num(-1);
                if (sw <= 0) sw = r.width - sx;
                if (sh <= 0) sh = r.height - sy;
                const int divx = std::max(1, integer(def[L"divx"], 1)), divy = std::max(1, integer(def[L"divy"], 1));
                SkinRect source{sx, sy, std::floor(sw / divx), std::floor(sh / divy)};
                if (source.width <= 0 || source.height <= 0 || sx < 0 || sy < 0 || sx + source.width > r.width || sy + source.height > r.height) { note("image rectangle outside source"); continue; }
                e.kind = ElementKind::Image;
                e.resource = resource->second;
                e.source = source;
                const int cycle = integer(def[L"cycle"]);
                const int imageTimer = integer(def[L"timer"], -1);
                const bool supportedTimer = imageTimer == -1 || imageTimer == 0 || imageTimer == 40 || imageTimer == 41 || imageTimer == 46;
                const auto count = static_cast<std::int64_t>(divx) * divy;
                int columns = divx, rows = divy;
                const int variants = integer(def[L"len"], 1);
                if (variants > 1) {
                    note("sprite uses the first image variant");
                    // Variants can start or end partway through a row. Keep the first frame.
                    columns = rows = 1;
                }
                if (columns * std::int64_t(rows) > 1 && cycle > 0) {
                    if (!supportedTimer || count > 4096 || sx + source.width * divx > r.width ||
                        sy + source.height * divy > r.height) {
                        note("unsupported sprite timer or atlas grid; using the first frame");
                    } else {
                        e.kind = ElementKind::Sprite;
                        e.sprite = SpriteGrid{static_cast<unsigned>(source.width), static_cast<unsigned>(source.height),
                                              static_cast<unsigned>(columns), static_cast<unsigned>(rows)};
                        e.spritePlayback = SpritePlayback{cycle / 1000.0, std::max(0, imageTimer)};
                    }
                }
            } else if (const auto value = values.find(id); value != values.end()) {
                const J& def = *value->second;
                const auto binding = numberBinding(integer(def[L"ref"], -1));
                if (!*binding) { note("number ref " + std::to_string(integer(def[L"ref"], -1)) + " is not supported"); continue; }
                e.kind = ElementKind::Number;
                e.binding = binding;
                e.defaultValue = std::int64_t{0};
                const int digits = std::clamp(integer(def[L"digit"], 0), 0, 32);
                if (integer(def[L"zeropadding"], 0) > 0) e.numberFormat.minDigits = static_cast<unsigned>(digits);
                const int align = integer(def[L"align"], 0);
                e.textStyle.align = align == 1 ? TextAlign::Left : align == 2 ? TextAlign::Center : TextAlign::Right;
                note("number digits use a system font instead of digit images");
            } else if (const auto text = texts.find(id); text != texts.end()) {
                const J& def = *text->second;
                const auto binding = textBinding(integer(def[L"ref"], -1));
                const auto constant = def[L"constantText"].string;
                if (!*binding && constant.empty()) { note("text ref " + std::to_string(integer(def[L"ref"], -1)) + " is not supported"); continue; }
                e.kind = ElementKind::Text;
                e.binding = binding;
                e.text = utf8(constant.size() > 4000 ? constant.substr(0, 4000) : constant);
                const int align = integer(def[L"align"], 0);
                e.textStyle.align = align == 1 ? TextAlign::Center : align == 2 ? TextAlign::Right : TextAlign::Left;
            } else {
                note("engine-drawn or unsupported object");
                continue;
            }

            // beatoraja uses a bottom-left origin; Soluthm uses top-left.
            const auto place = [&](const Frame& f, double& x, double& y, double& w, double& h) {
                x = f.x; w = f.w; h = f.h;
                if (w < 0) { x += w; w = -w; }
                double bottom = f.y;
                if (h < 0) { bottom += h; h = -h; }
                y = height - bottom - h;
            };
            const Frame& first = keyframes.front();
            place(first, e.x, e.y, e.width, e.height);
            if (e.width <= 0 || e.height <= 0) { note("zero-size destination"); continue; }
            if (bga) {
                if (first.a <= 0) { note("invisible first BGA destination"); continue; }
                if (keyframes.size() > 1 || first.angle != 0 || first.a != 255)
                    note("BGA uses only its first destination rectangle");
                e.opacity = 0;
                screen.elements.push_back(std::move(e));
                hasBgaViewport = true;
                ++index;
                continue;
            }
            e.opacity = std::clamp(first.a / 255.0, 0.0, 1.0);
            e.tint = {channel(first.r), channel(first.g), channel(first.b), 255};
            e.rotation = first.angle;
            if (e.kind == ElementKind::Text || e.kind == ElementKind::Number) {
                e.textStyle.fontSize = static_cast<unsigned>(std::clamp(e.height * 0.85, 1.0, 256.0));
                e.textStyle.verticalAlign = TextVerticalAlign::Center;
            }

            // Keyframes -> x/y/opacity animation tracks (size changes are not animated).
            const double duration = keyframes.back().time / 1000.0;
            if (keyframes.size() > 1 && duration > 0 && duration <= 3600) {
                std::map<std::wstring, std::vector<std::pair<double, double>>> tracks;
                bool sizeChanges = false;
                for (const auto& f : keyframes) {
                    double x, y, w, h;
                    place(f, x, y, w, h);
                    sizeChanges |= std::abs(w - e.width) > 0.5 || std::abs(h - e.height) > 0.5;
                    const double t = std::clamp(f.time / 1000.0, 0.0, duration);
                    for (auto [name, v] : {std::pair{L"x", x}, std::pair{L"y", y}, std::pair{L"opacity", std::clamp(f.a / 255.0, 0.0, 1.0)}}) {
                        auto& keys = tracks[name];
                        if (!keys.empty() && t <= keys.back().first) keys.back().second = v; // same time: last value wins
                        else keys.emplace_back(t, v);
                    }
                }
                if (sizeChanges) note("size animation is not supported");
                auto& list = e.extensions.object[L"animations"];
                e.extensions.type = T::Object;
                list.type = T::Array;
                const bool loop = timer == 0 && integer(destination[L"loop"], -1) >= 0;
                for (auto& [name, keys] : tracks) {
                    if (std::all_of(keys.begin(), keys.end(), [&](const auto& k) { return std::abs(k.second - keys.front().second) < 1e-6; })) continue;
                    if (keys.size() > 256) keys.resize(256);
                    J track; track.type = T::Object;
                    const auto set = [&](const wchar_t* field, J value) { track.object[field] = std::move(value); };
                    J text; text.type = T::String;
                    text.string = L"bj-" + std::to_wstring(index) + L"-" + name; set(L"id", text);
                    text.string = name; set(L"property", text);
                    J number; number.type = T::Number; number.number = duration; set(L"duration", number);
                    J flag; flag.type = T::Boolean; flag.boolean = loop; set(L"loop", flag);
                    J array; array.type = T::Array;
                    for (const auto& [time, v] : keys) {
                        J k; k.type = T::Object;
                        J kt; kt.type = T::Number; kt.number = time; k.object[L"time"] = kt;
                        J kv; kv.type = T::Number; kv.number = v; k.object[L"value"] = kv;
                        array.array.push_back(std::move(k));
                    }
                    set(L"keys", std::move(array));
                    list.array.push_back(std::move(track));
                }
                // The renderer skips layers whose base opacity is 0, so a fade-in must start from 1 and let the track drive it.
                if (std::any_of(list.array.begin(), list.array.end(), [](const J& t) { return t[L"property"].string == L"opacity"; })) e.opacity = 1;
                if (list.array.empty()) { e.extensions = {}; }
                else if (list.array.size() > 64) list.array.resize(64);
            }
            if (timer != 0) {
                e.extensions.type = T::Object;
                const auto setNumber = [&](const wchar_t* name, double number) {
                    auto& field = e.extensions.object[name];
                    field.type = T::Number;
                    field.number = number;
                };
                setNumber(L"beatorajaTimer", timer);
                setNumber(L"beatorajaFirstFrame", first.time / 1000.0);
                setNumber(L"beatorajaLastFrame", duration);
                setNumber(L"beatorajaLoopStart", integer(destination[L"loop"]) / 1000.0);
            }
            // Preserve the note object's position in destination order for both render paths.
            if (screen.playfield) e.afterPlayfield = true;
            screen.elements.push_back(std::move(e));
            ++index;
        }
        if (screen.elements.empty() && !screen.playfield) detail::fail(ErrorCode::InvalidScreen, "destination", "No supported beatoraja elements were found");
        if (screen.playfield) for (auto& element : screen.elements)
            if (!element.afterPlayfield) element.afterPlayfield = false;
        package.screens.emplace(ScreenKind::Play, std::move(screen));
        result.loaded = loader.prepare(std::move(package));
    } catch (const detail::Failure& failure) {
        result.loaded = LoadResult{{}, failure.error};
    } catch (const std::bad_alloc&) {
        result.loaded = LoadResult{{}, SkinError{ErrorCode::AllocationFailed, "", "Skin allocation failed"}};
    } catch (const std::exception& e) {
        result.loaded = LoadResult{{}, SkinError{ErrorCode::InvalidModel, "", e.what()}};
    }
    return result;
}
}
