#include "skin/beatoraja/BeatorajaSkin.h"
#include "skin/beatoraja/LuaSkinTable.h"
#include "skin/beatoraja/LuaExecution.h"
#include "skin/SkinInternal.h"
#include "skin/BeatorajaBitmapFont.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwctype>
#include <fstream>
#include <map>
#include <set>
#include <span>

namespace soluthm::skin::beatoraja {
namespace {
constexpr std::size_t maxSkinVideos = 4; // movie images per screen; each has its own decoder thread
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

bool relativeLuaPath(const std::wstring& name) {
    if (name.empty() || name.find_first_of(L":*?|\"<>") != std::wstring::npos ||
        std::any_of(name.begin(), name.end(), [](wchar_t c) { return c < 32; })) return false;
    const std::filesystem::path relative(name);
    if (relative.has_root_path()) return false;
    for (const auto& part : relative) {
        const auto& component = part.native();
        if (component == L"." || component == L"..") continue; // ".." stays bounded by luaPath's root check
        if (component.empty() || component.back() == L'.' || component.back() == L' ') return false;
    }
    return true;
}

std::filesystem::path luaPath(const std::filesystem::path& root,
                             const std::filesystem::path& candidate, bool directory = false) {
    std::error_code error;
    const auto path = std::filesystem::canonical(candidate, error);
    if (error) return {};
    const auto [rootEnd, suffix] = std::mismatch(root.begin(), root.end(), path.begin(), path.end());
    if (rootEnd != root.end() || (!directory && suffix == path.end())) return {};
    const bool valid = directory ? std::filesystem::is_directory(path, error) : std::filesystem::is_regular_file(path, error);
    return valid ? path : std::filesystem::path{};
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

const J* defaultOption(const J& property) {
    const auto& items = property[L"item"].array;
    if (items.empty()) return nullptr;
    const auto& preferred = property[L"def"].string;
    if (!preferred.empty()) {
        const auto item = std::find_if(items.rbegin(), items.rend(), [&](const auto& candidate) {
            return candidate[L"name"].string == preferred;
        });
        if (item != items.rend()) return &*item;
    }
    return &items.front();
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
            if (!allowIncludes_) { warn(file, "include is unavailable in declarative Lua skins"); return result; }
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

// Beatoraja skins often share images from the skin set folder ("skin/default/play/play7.luaskin" uses "../system.png").
// Assets may come from the nearest ancestor directly under a "skin"/"Skins"/"Theme" folder; Lua modules stay inside the entry folder.
std::filesystem::path luaAssetRoot(const std::filesystem::path& entryFolder) {
    auto folder = entryFolder;
    for (int depth = 0; depth < 4 && folder.has_parent_path() && folder.parent_path() != folder; ++depth) {
        auto parent = folder.parent_path().filename().wstring();
        for (auto& c : parent) c = static_cast<wchar_t>(towlower(c));
        if (parent == L"skin" || parent == L"skins" || parent == L"theme") return folder; // beatoraja, Soluthm Assets/Skins, LR2 Theme
        folder = folder.parent_path();
    }
    return entryFolder;
}

// Whether Lua source names something of BMZ: the global `bmz`, a field such as bmzDetailMenu, or one of the
// value numbers only BMZ has and nothing else in a skin is likely to be (main_state.number(19170)).
// Comments and strings do not count: skins mention BMZ in notes and picture names without using it.
bool luaNamesBmz(std::string_view text) {
    const auto word = [](char c) { return c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    // [[ or [==[ at i: the position after its closing bracket, or 0 when no long bracket opens there.
    const auto longBracket = [&](std::size_t i) -> std::size_t {
        auto level = i + 1;
        while (level < text.size() && text[level] == '=') ++level;
        if (text[i] != '[' || level >= text.size() || text[level] != '[') return 0;
        const auto close = "]" + std::string(level - i - 1, '=') + "]";
        const auto end = text.find(close, level + 1);
        return end == std::string_view::npos ? text.size() : end + close.size();
    };
    for (std::size_t i = 0; i < text.size();) {
        const char c = text[i];
        if (c == '-' && text.substr(i, 2) == "--") {
            i += 2;
            if (const auto end = i < text.size() ? longBracket(i) : 0) i = end;
            else while (i < text.size() && text[i] != '\n') ++i;
        } else if (c == '"' || c == '\'') {
            for (++i; i < text.size() && text[i] != c && text[i] != '\n'; ++i) if (text[i] == '\\') ++i;
            ++i;
        } else if (word(c)) {
            const auto start = i;
            while (i < text.size() && word(text[i])) ++i;
            const auto name = text.substr(start, i - start);
            if (name == "19061" || name == "19062" || name == "19170" || name == "19250" || name == "bmz" || (name.starts_with("bmz") && name[3] >= 'A' && name[3] <= 'Z')) return true;
        } else if (const auto end = c == '[' ? longBracket(i) : 0) i = end;
        else ++i;
    }
    return false;
}
// The same for what the skin holds: bmz... fields, and value numbers only BMZ has (docs/BMZ-Skin-Extensions.md).
bool usesBmzValues(const J& value) {
    if (value.type == T::Array) return std::any_of(value.array.begin(), value.array.end(), usesBmzValues);
    if (value.type != T::Object) return false;
    for (const auto& [key, child] : value.object) {
        if (key.starts_with(L"bmz")) return true;
        if (child.type == T::Number) {
            const int id = integer(child);
            if (key == L"ref" && (id == 344 || id == 345 || id == 1902 || (id >= 1930 && id <= 1959) || id == 1978 ||
                    id == 19061 || id == 19062 || id == 19170 || id == 19250)) return true;
            if (key == L"act" && id == beatorajaBmzDailyResetAction) return true;
        } else if (usesBmzValues(child)) return true;
    }
    return false;
}

class LuaSkinFiles {
public:
    LuaSkinFiles(const std::filesystem::path& entry, const Limits& limits)
        : limits_(limits), root_(std::filesystem::canonical(std::filesystem::absolute(entry).parent_path())),
          assetRoot_(luaAssetRoot(root_)),
          entry_(std::make_shared<const std::filesystem::path>(root_ / entry.filename())),
          remainingBytes_(limits.totalBytes) {}

    J read(std::vector<std::string>& notes) {
        auto optionsFile=*entry_;
        optionsFile+=L".options.json";
        if(std::filesystem::exists(optionsFile))return execute(notes,optionsFile);
        const auto previousNotes=notes.size();
        try {
            return readDeclarative(notes);
        } catch(const detail::Failure& error) {
            const auto& info=error.error;
            if(info.code!=ErrorCode::NotFound&&
               (info.code!=ErrorCode::InvalidJson||!info.message.starts_with("Lua table at character")))throw;
        }
        modules_.clear();active_.clear();config_.reset();
        remainingBytes_=limits_.totalBytes;
        notes.resize(previousNotes);
        return execute(notes,{});
    }

    J readDeclarative(std::vector<std::string>& notes) {
        const auto document = resolve(parseFile(entry_), 0);
        if (!document || document->literal.type != T::Object)
            detail::fail(ErrorCode::InvalidManifest, label(*entry_), "Lua skin must return a named table");

        Includes sections(*entry_, limits_, notes, false);
        const auto header = [&](const wchar_t* name) {
            const auto field = document->fields.find(name);
            if (field == document->fields.end()) return J{};
            return sections.expand(materialize(resolve(field->second, 0), 0), *entry_, true);
        };

        auto config = make(T::Object);
        auto options = make(T::Object);
        auto enabled = make(T::Array);
        for (const auto& property : header(L"property").array) {
            if (const auto* chosen = defaultOption(property)) {
                const auto id = integer((*chosen)[L"op"]);
                sections.selected.insert(id);
                auto value = number(id);
                const auto& name = property[L"name"].string;
                if (!name.empty()) options->fields.try_emplace(name, value);
                enabled->items.push_back(std::move(value));
            }
        }
        config->fields.emplace(L"option", std::move(options));
        config->fields.emplace(L"enabled_options", std::move(enabled));

        auto files = make(T::Object);
        for (const auto& file : header(L"filepath").array) {
            const auto& name = file[L"name"].string;
            if (name.empty() || files->fields.contains(name)) continue;
            const auto chosen = selectFile(file);
            if (chosen.empty()) {
                notes.push_back("Lua file option unavailable: " + utf8(name));
                continue;
            }
            auto value = make(T::String);
            value->literal.string = chosen.lexically_relative(root_).generic_wstring();
            files->fields.emplace(name, std::move(value));
        }
        config->fields.emplace(L"file_path", std::move(files));

        auto offsets = make(T::Object);
        for (const auto& offset : header(L"offset").array) {
            const auto& name = offset[L"name"].string;
            if (name.empty() || offsets->fields.contains(name)) continue;
            auto values = make(T::Object);
            const auto zero = number(0);
            for (const auto* key : {L"x", L"y", L"w", L"h", L"r", L"a"}) values->fields.emplace(key, zero);
            offsets->fields.emplace(name, std::move(values));
        }
        config->fields.emplace(L"offset", std::move(offsets));
        config_ = std::move(config);
        evaluations_ = 0;
        expandedChars_ = 0;
        return materialize(document, 0);
    }

    std::filesystem::path asset(const J& source) const {
        const auto& name = source[L"path"].string;
        if(executable&&name.find(L'*')!=std::wstring::npos)return selectFile(withChoice(source,pathChoices_));
        if (!relativeLuaPath(name)) return {};
        return luaPath(assetRoot_, root_ / source[L"__soluthm_lua_origin"].string / name);
    }

    Bytes readAsset(const std::filesystem::path& asset) {
        return read(asset, limits_.fileBytes);
    }

    std::size_t fileCount() const {return modules_.size()+scripts_.size();}
    std::shared_ptr<LuaCallbacks> callbacks;
    std::set<int> selectedOptions;
    bool executable{};
    bool bmz{}; // a script read so far names something of BMZ

private:
    J execute(std::vector<std::string>& notes,const std::filesystem::path& optionsFile) {
        executable=true;
        J settings;
        if(!optionsFile.empty()){
            const auto path=luaPath(root_,optionsFile);
            if(path.empty())detail::fail(ErrorCode::UnsafePath,label(optionsFile),"Lua options file must be inside the skin folder");
            settings=detail::json(read(path,limits_.jsonBytes),label(path),limits_,true);
            if(settings.type!=T::Object)detail::fail(ErrorCode::InvalidJson,label(path),"Expected a Lua options object");
        }
        std::map<std::wstring,std::wstring> choices;
        const auto resolve=[&](std::string_view name) {
            J file;file.type=T::Object;
            auto& pattern=file.object[L"path"];pattern.type=T::String;pattern.string=detail::wide(std::string(name),"Lua path");
            const auto resolved=selectFile(withChoice(file,choices),true);
            return resolved.empty()?std::string{}:utf8(resolved.lexically_relative(root_).generic_wstring());
        };
        auto result=executeSkin(limits_,[&](std::string_view name){return readScript(name);},
            [&](const J& header) {
                J config;config.type=T::Object;
                for(const auto* name:{L"option",L"file_path",L"offset"})config.object[name].type=T::Object;
                auto& enabled=config.object[L"enabled_options"];enabled.type=T::Array;
                auto& options=config.object[L"option"].object;
                auto& files=config.object[L"file_path"].object;
                auto& offsets=config.object[L"offset"].object;
                for(const auto& property:header[L"property"].array) {
                    const auto& name=property[L"name"].string;
                    const auto& choice=settings[L"option"][name];
                    const J* item=defaultOption(property);
                    for(const auto& candidate:property[L"item"].array)
                        if((choice.type==T::String&&choice.string==candidate[L"name"].string)||
                           (choice.type==T::Number&&integer(choice)==integer(candidate[L"op"]))) {item=&candidate;break;}
                    if(!item)continue;
                    J value;value.type=T::Number;value.number=integer((*item)[L"op"]);
                    selectedOptions.insert(static_cast<int>(value.number));
                    if(!name.empty())options.try_emplace(name,value);
                    enabled.array.push_back(std::move(value));
                }
                for(auto file:header[L"filepath"].array){
                    const auto& name=file[L"name"].string;
                    if(name.empty()||files.contains(name))continue;
                    const auto& choice=settings[L"file_path"][name];
                    if(choice.type==T::String)file.object[L"def"]=choice;
                    const auto selected=selectFile(file,true);
                    if(selected.empty()){notes.push_back("Lua file option unavailable: "+utf8(name));continue;}
                    auto pattern=file[L"path"].string;
                    std::replace(pattern.begin(),pattern.end(),L'\\',L'/');
                    choices[pattern]=selected.filename().wstring();
                    auto& value=files[name];value.type=T::String;
                    value.string=selected.lexically_relative(root_).generic_wstring();
                }
                for(const auto& offset:header[L"offset"].array){
                    const auto& name=offset[L"name"].string;
                    if(name.empty()||offsets.contains(name))continue;
                    auto& row=offsets[name];row.type=T::Object;
                    for(const auto* key:{L"x",L"y",L"w",L"h",L"r",L"a"}){
                        auto& value=row.object[key];value.type=T::Number;
                        if(offset[key].boolean)value.number=std::clamp(settings[L"offset"][name][key].num(),-1000000.0,1000000.0);
                    }
                }
                return config;
            },resolve);
        pathChoices_=std::move(choices);
        callbacks=std::move(result.callbacks);
        if(result.nonFinite)notes.push_back("Lua skin numbers that were not finite were read as 0: "+std::to_string(result.nonFinite));
        return std::move(result.root);
    }

    std::pair<std::string,Bytes> readScript(std::string_view name) {
        std::filesystem::path path;
        if(name.starts_with("file:")){
            // io.open(path, "r"): a text file inside the skin folder, read-only.
            const auto relative=detail::wide(std::string(name.substr(5)),"Lua file path");
            if(relativeLuaPath(relative))path=luaPath(root_,root_/relative);
            if(path.empty())detail::fail(ErrorCode::NotFound,label(*entry_),"Skin file not found: "+std::string(name.substr(5)));
            if(const auto cached=scripts_.find(path);cached!=scripts_.end())return {label(path),cached->second};
            if(scripts_.size()>=limits_.files)detail::fail(ErrorCode::LimitExceeded,label(path),"Lua script count limit exceeded");
            auto [stored,inserted]=scripts_.emplace(path,read(path,limits_.jsonBytes));
            return {label(path),stored->second};
        }
        if(name.empty())path=luaPath(root_,*entry_);
        else {
            // "lua.utils" and "lua/utils" (LuaJ's package.path accepts both, e.g. WMII) name the same file.
            auto module=detail::wide(std::string(name),"Lua module");
            std::replace(module.begin(),module.end(),L'/',L'.');
            if(module.empty()||module.size()>256||module.front()==L'.'||module.back()==L'.'||
               module.find(L"..")!=std::wstring::npos||
               std::any_of(module.begin(),module.end(),[](wchar_t c){
                   return c!=L'.'&&c!=L'_'&&c!=L'-'&&!iswalnum(c);
               }))detail::fail(ErrorCode::UnsafePath,label(*entry_),"Invalid Lua module name");
            std::replace(module.begin(),module.end(),L'.',L'/');
            path=luaPath(root_,root_/(module+L".lua"));
            if(path.empty())path=luaPath(root_,root_/module/L"init.lua");
        }
        if(path.empty())detail::fail(ErrorCode::NotFound,label(*entry_),"Local Lua script not found: "+std::string(name));
        if(const auto cached=scripts_.find(path);cached!=scripts_.end())return {label(path),cached->second};
        if(scripts_.size()>=limits_.files)detail::fail(ErrorCode::LimitExceeded,label(path),"Lua script count limit exceeded");
        auto [stored,inserted]=scripts_.emplace(path,read(path,limits_.jsonBytes));
        return {label(path),stored->second};
    }

    std::string label(const std::filesystem::path& file) const {
        return utf8(file.lexically_relative(root_).generic_wstring());
    }
    Bytes read(const std::filesystem::path& file, std::uint64_t fileLimit) {
        auto bytes = readBoundedBytes(file, std::min(fileLimit, remainingBytes_));
        remainingBytes_ -= bytes.size();
        if (!bmz && file.extension() != L".json")
            bmz = luaNamesBmz({reinterpret_cast<const char*>(bytes.data()), bytes.size()});
        return bytes;
    }
    LuaNode make(T type) const {
        auto result = std::make_shared<LuaTableNode>();
        result->literal.type = type;
        result->file = entry_;
        return result;
    }
    LuaNode number(int value) const {
        auto result = make(T::Number);
        result->literal.number = value;
        return result;
    }
    LuaNode parseFile(std::shared_ptr<const std::filesystem::path> file) {
        if (const auto found = modules_.find(*file); found != modules_.end()) return found->second;
        if (std::find(active_.begin(), active_.end(), *file) != active_.end()) {
            std::string chain;
            for (const auto& path : active_) chain += label(path) + " -> ";
            detail::fail(ErrorCode::InvalidJson, label(*file), "Lua module cycle: " + chain + label(*file));
        }
        if (modules_.size() + active_.size() >= limits_.files ||
            active_.size() >= std::min(limits_.jsonDepth, 64u))
            detail::fail(ErrorCode::LimitExceeded, label(*file), "Lua module file count or depth exceeded");
        active_.push_back(*file);
        const auto bytes = read(*file, limits_.jsonBytes);
        const auto path = label(*file);
        auto input = detail::wide(std::string(bytes.begin(), bytes.end()), path);
        if (!input.empty() && input.front() == 0xfeff) input.erase(0, 1);
        auto result = LuaSkinTable(input, limits_, path, file, nodes_, [&](std::wstring_view name) {
            std::wstring module(name);
            std::replace(module.begin(), module.end(), L'/', L'.'); // "lua/utils" is "lua.utils"
            constexpr std::wstring_view allowed = L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.";
            if (module.empty() || module.front() == L'.' || module.back() == L'.' ||
                module.find(L"..") != std::wstring::npos || module.find_first_not_of(allowed) != std::wstring::npos)
                detail::fail(ErrorCode::UnsafePath, path, "Invalid Lua module name: " + utf8(module));
            std::replace(module.begin(), module.end(), L'.', L'/');
            auto target = luaPath(root_, root_ / (module + L".lua"));
            if (target.empty()) target = luaPath(root_, root_ / module / L"init.lua");
            if (target.empty())
                detail::fail(ErrorCode::NotFound, path, "Lua module not found within skin folder: " + utf8(std::wstring(name)));
            return parseFile(std::make_shared<const std::filesystem::path>(std::move(target)));
        }).read();
        active_.pop_back();
        return modules_.emplace(*file, std::move(result)).first->second;
    }
    LuaNode resolve(LuaNode node, unsigned depth) {
        if (!node) return {};
        if (++evaluations_ > limits_.jsonNodes || depth >= std::min(limits_.jsonDepth, 64u))
            detail::fail(ErrorCode::LimitExceeded, label(*node->file), "Expanded Lua value or depth limit exceeded");
        if (!node->base && !node->config) return node;
        if (node->config && !config_)
            detail::fail(ErrorCode::InvalidJson, label(*node->file), "Lua character " + std::to_string(node->position) +
                         ": skin_config cannot be read while resolving the skin header");
        auto target = resolve(node->config ? config_ : node->base, depth + 1);
        for (const auto& key : node->access) {
            if (!target) return {};
            if (const auto* name = std::get_if<std::wstring>(&key)) {
                const auto field = target->fields.find(*name);
                target = field == target->fields.end() ? LuaNode{} : resolve(field->second, depth + 1);
            } else {
                const auto index = std::get<std::size_t>(key) - 1;
                target = index >= target->items.size() ? LuaNode{} : resolve(target->items[index], depth + 1);
            }
        }
        return target;
    }
    J materialize(const LuaNode& node, unsigned depth) {
        if (!node) return {};
        charge(node->literal.string.size(), *node->file);
        auto result = node->literal;
        for (const auto& [key, child] : node->fields) {
            charge(key.size(), *node->file);
            const auto value = resolve(child, depth + 1);
            result.object.emplace(key, materialize(value, depth + 1));
            if (key == L"path" && value && value->literal.type == T::String) {
                J origin;
                origin.type = T::String;
                origin.string = value->file->parent_path().lexically_relative(root_).generic_wstring();
                charge(origin.string.size(), *value->file);
                result.object.emplace(L"__soluthm_lua_origin", std::move(origin));
            }
        }
        for (const auto& child : node->items)
            result.array.push_back(materialize(resolve(child, depth + 1), depth + 1));
        return result;
    }
    void charge(std::size_t chars, const std::filesystem::path& file) {
        expandedChars_ += chars;
        if (expandedChars_ > limits_.jsonBytes)
            detail::fail(ErrorCode::LimitExceeded, label(file), "Expanded Lua text limit exceeded");
    }
    // Applies the player's choice for a filepath pattern. As in beatoraja, a path that continues below the pattern
    // ("bomb/*|1|/BOMB.png" under the option "bomb/*|1|") names a file inside the chosen folder.
    static J withChoice(J file, const std::map<std::wstring, std::wstring>& choices) {
        auto& path = file.object[L"path"].string;
        std::replace(path.begin(), path.end(), L'\\', L'/');
        if (const auto exact = choices.find(path); exact != choices.end()) {
            auto& def = file.object[L"def"]; def.type = T::String; def.string = exact->second;
            return file;
        }
        for (const auto& [pattern, chosen] : choices) {
            if (path.size() <= pattern.size() || !path.starts_with(pattern) || path[pattern.size()] != L'/') continue;
            path = pattern.substr(0, pattern.find(L'*')) + chosen + path.substr(pattern.size());
            break;
        }
        return file;
    }
    // directories: a pattern may also pick a folder (its def by name, else the first when it matches no file).
    std::filesystem::path selectFile(const J& file, bool directories = false) const {
        auto pattern = file[L"path"].string;
        std::replace(pattern.begin(), pattern.end(), L'\\', L'/');
        // "*|1|" tells options over the same folder apart; the tag is no part of the file name.
        if (const auto bar = pattern.find(L'|'); bar != std::wstring::npos) pattern.erase(bar, pattern.rfind(L'|') - bar + 1);
        const auto base = root_ / file[L"__soluthm_lua_origin"].string;
        const auto star = pattern.find(L'*');
        if (star == std::wstring::npos)
            return relativeLuaPath(pattern) ? luaPath(assetRoot_, base / pattern) : std::filesystem::path{};
        const auto slash = pattern.rfind(L'/');
        if (pattern.find(L'*', star + 1) != std::wstring::npos || (slash != std::wstring::npos && star < slash))
            return {};
        const auto folder = slash == std::wstring::npos ? L"." : pattern.substr(0, slash);
        auto probe = pattern;
        probe[star] = L'x';
        if (!relativeLuaPath(probe) || !relativeLuaPath(folder)) return {};
        const auto dir = luaPath(assetRoot_, base / folder, true);
        if (dir.empty()) return {};
        const auto lower = [](std::wstring text) {
            for (auto& ch : text) ch = static_cast<wchar_t>(towlower(ch));
            return text;
        };
        const auto start = slash == std::wstring::npos ? 0 : slash + 1;
        const auto prefix = lower(pattern.substr(start, star - start));
        const auto suffix = lower(pattern.substr(star + 1));
        const auto preferred = lower(file[L"def"].string);
        std::filesystem::path first, match, firstFolder;
        unsigned visited = 0;
        for (const auto& item : std::filesystem::directory_iterator(dir)) {
            if (++visited > limits_.files)
                detail::fail(ErrorCode::LimitExceeded, label(dir), "Lua file option directory limit exceeded");
            const auto name = lower(item.path().filename().wstring());
            if (name.size() < prefix.size() + suffix.size() || !name.starts_with(prefix) || !name.ends_with(suffix)) continue;
            auto candidate = luaPath(assetRoot_, item.path());
            const bool folderItem = candidate.empty() && directories;
            if (folderItem) candidate = luaPath(assetRoot_, item.path(), true);
            if (candidate.empty()) continue;
            if (auto& earliest = folderItem ? firstFolder : first; earliest.empty() || candidate < earliest) earliest = candidate;
            if (!preferred.empty() && (preferred == name || preferred == lower(item.path().stem().wstring())) &&
                (match.empty() || candidate < match)) match = candidate;
        }
        return !match.empty() ? match : !first.empty() ? first : firstFolder;
    }

    const Limits& limits_;
    std::filesystem::path root_;
    std::filesystem::path assetRoot_;
    std::shared_ptr<const std::filesystem::path> entry_;
    std::uint64_t remainingBytes_;
    std::map<std::filesystem::path, LuaNode> modules_;
    std::map<std::filesystem::path,Bytes> scripts_;
    std::map<std::wstring,std::wstring> pathChoices_;
    std::vector<std::filesystem::path> active_;
    LuaNode config_;
    std::size_t nodes_{}, evaluations_{}, expandedChars_{};
};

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
        std::error_code typeError;
        if(!it->is_regular_file(typeError))continue;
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
std::vector<int> gaugeSlots(std::size_t count,std::size_t index) {
    static const std::vector<std::vector<int>> four{{0,4,6,10,12,16,18,22,24,28,30,34},{1,5,7,11,13,17,19,23,25,29,31,35},
        {2,8,14,20,26,32},{3,9,15,21,27,33}};
    static const std::vector<std::vector<int>> eight{{12,16,18,22},{13,17,19,23},{14,20},{15,21},
        {0,4,6,10,24,28,30,34},{1,5,7,11,25,29,31,35},{2,8,26,32},{3,9,27,33}};
    static const std::vector<std::vector<int>> twelve{{12,18},{13,19},{14,20},{15,21},
        {0,6,24,30},{1,7,25,31},{2,8,26,32},{3,9,27,33},{16,22}, {17,23}, {4,10,28,34}, {5,11,29,35}};
    switch(count){
    case 4:return four[index];
    case 8:return eight[index];
    case 12:return twelve[index];
    case 36:return {static_cast<int>(index)};
    default:return {};
    }
}

// Read the family name used by the existing private GDI font loader.
std::string fontFamily(const Bytes& bytes) {
    const auto u16=[&](std::size_t p){return unsigned(bytes[p])*256+bytes[p+1];};
    const auto u32=[&](std::size_t p){return std::uint32_t(u16(p))*65536+u16(p+2);};
    if(bytes.size()<12||12+std::size_t(u16(4))*16>bytes.size())return {};
    for(std::size_t i=0;i<u16(4);++i){
        const auto entry=12+16*i;
        if(u32(entry)!=0x6e616d65)continue;
        const std::size_t start=u32(entry+8),size=u32(entry+12);
        if(start>bytes.size()||size>bytes.size()-start||size<6)return {};
        const auto records=u16(start+2),strings=u16(start+4);
        if(6+12*records>size||strings>size)return {};
        std::wstring family;
        for(std::size_t n=0;n<records;++n){
            const auto p=start+6+12*n;
            const auto platform=u16(p),language=u16(p+4),id=u16(p+6),length=u16(p+8);
            const std::size_t offset=std::size_t(strings)+u16(p+10);
            if((id!=1&&id!=16)||(platform!=0&&platform!=3)||length%2||length>62||!length||offset+length>size)continue;
            if(!family.empty()&&language!=0x409)continue;
            family.clear();
            for(std::size_t c=0;c<length;c+=2)family+=static_cast<wchar_t>(u16(start+offset+c));
            if(family.find(L'\0')!=std::wstring::npos)family.clear();
            else if(language==0x409&&id==16)break;
        }
        return utf8(family);
    }
    return {};
}
} // namespace

std::wstring sanitizeJson(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size());
    bool inString = false;
    // libGDX also accepts values without a separating comma ("}\n{"): insert one after a finished value.
    const auto valueEnded = [&] {
        const auto last = out.find_last_not_of(L" \t\r\n");
        if (last == std::wstring::npos) return false;
        const wchar_t p = out[last];
        return p == L'}' || p == L']' || p == L'"' || iswdigit(p) || p == L'e' || p == L'l';
    };
    for (std::size_t i = 0; i < text.size(); ++i) {
        const wchar_t c = text[i];
        if (!inString && (c == L'"' || c == L'{' || c == L'[') && valueEnded()) out += L',';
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
        // "value": {{"x":20, ...}}, in the default play5.json is a typo for one "{" (the second "}" closes the
        // enclosing object); libGDX tolerates it, so a "{" directly after "{" is dropped.
        if (c == L'{') {
            const auto last = out.find_last_not_of(L" \t\r\n");
            if (last != std::wstring::npos && out[last] == L'{') continue;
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

const char* numberBinding(int ref, ScreenKind screen) noexcept {
    if (screen == ScreenKind::Result) switch (ref) {
    case 110: return "result.perfect";
    case 111: return "result.great";
    case 112: return "result.good";
    case 113: return "result.bad";
    case 114: return "result.poor";
    // 170-178 are beatoraja's best-before / this play / difference rows (HIGHSCORE2, SCORE3, DIFF_HIGHSCORE2,
    // TARGET_MAXCOMBO, MAXCOMBO3, DIFF_MAXCOMBO, TARGET_MISSCOUNT, MISSCOUNT2, DIFF_MISSCOUNT).
    case 101: case 71: case 171: return "result.exScore";
    case 100: return "result.beatorajaPoint";
    case 75: case 105: case 174: return "result.maxCombo";
    case 102: return "result.rate";
    case 103: return "result.rateDecimal";
    case 74: case 106: return "result.totalNotes";
    case 150: case 170: return "result.bestExScore";
    case 152: case 172: return "result.diffBest";
    case 121: case 151: case 271: return "result.targetExScore"; // TARGET_SCORE, TARGET_SCORE2, RIVAL_SCORE
    case 108: case 128: case 153: return "result.diffTarget";    // DIFF_EXSCORE, DIFF_EXSCORE2, DIFF_TARGETSCORE
    case 173: return "result.bestMaxCombo";
    case 175: return "result.diffMaxCombo";
    case 76: case 177: return "result.missCount";
    case 176: return "result.bestMissCount";
    case 178: return "result.diffMissCount";
    case 179: return "result.irRank";
    case 370: return "result.clearLamp";
    case 1978: return "play.diffNextBorder";
    case 374: return "play.timingMean";
    case 375: return "play.timingMeanDecimal";
    case 376: return "play.timingDeviation";
    case 377: return "play.timingDeviationDecimal";
    case 96: return "chart.level";
    case 107: return "play.beatorajaGauge";
    case 410: return "play.earlyPerfect";
    case 411: return "play.latePerfect";
    case 412: return "play.earlyGreat";
    case 413: return "play.lateGreat";
    case 414: return "play.earlyGood";
    case 415: return "play.lateGood";
    case 416: return "play.earlyBad";
    case 417: return "play.lateBad";
    case 418: return "play.earlyPoor";
    case 419: return "play.latePoor";
    case 420: return "play.miss";
    case 421: return "play.earlyMiss";
    case 422: return "play.lateMiss";
    case 423: return "play.totalEarly";
    case 424: return "play.totalLate";
    case 425: return "play.comboBreak";
    case 426: return "play.poorMiss";
    case 427: return "play.badPoorMiss";
    case 371: return "result.bestClearLamp";
    case 90: return "play.maxBpm";
    case 91: return "play.minBpm";
    case 21: return "clock.year";
    case 22: return "clock.month";
    case 23: return "clock.day";
    case 24: return "clock.hour";
    case 25: return "clock.minute";
    case 26: return "clock.second";
    case 27: return "app.uptimeHour";
    case 28: return "app.uptimeMinute";
    case 29: return "app.uptimeSecond";
    default: return "";
    }
    switch (ref) {
    case 100: return "play.beatorajaPoint";
    case 101: case 71: return "play.exScore";
    case 104: return "play.combo";
    case 75: case 105: return "play.maxCombo";
    case 107: return "play.beatorajaGauge";
    case 90: return "play.maxBpm";
    case 91: return "play.minBpm";
    case 160: return "play.currentBpm";
    // Judgement counts and total notes so far use the result bindings, which are also filled during play.
    case 110: return "result.perfect";
    case 111: return "result.great";
    case 112: return "result.good";
    case 113: return "result.bad";
    case 114: return "result.poor";
    case 74: case 106: return "result.totalNotes";
    case 96: return "chart.level";
    case 161: return "play.elapsedMinute";
    case 162: return "play.elapsedSecond";
    case 163: return "play.remainMinute";
    case 164: return "play.remainSecond";
    case 165: return "play.loadProgress";
    case 310: return "play.hiSpeed";
    case 311: return "play.hiSpeedDecimal";
    case 312: return "play.duration";
    case 313: return "play.durationGreen";
    case 1312: return "play.duration1312";
    case 1313: return "play.duration1313";
    case 1314: return "play.duration1314";
    case 1315: return "play.duration1315";
    case 1316: return "play.duration1316";
    case 1317: return "play.duration1317";
    case 1318: return "play.duration1318";
    case 1319: return "play.duration1319";
    case 1320: return "play.duration1320";
    case 1321: return "play.duration1321";
    case 1322: return "play.duration1322";
    case 1323: return "play.duration1323";
    case 1324: return "play.duration1324";
    case 1325: return "play.duration1325";
    case 1326: return "play.duration1326";
    case 1327: return "play.duration1327";
    case 14: return "play.laneCover";
    case 314: return "play.lift";
    case 316: return "play.laneCoverFull";
    case 315: return "play.hidden";
    case 12: return "play.judgeTiming";
    case 92: return "play.mainBpm";
    case 407: return "play.gaugeDecimal";
    case 102: case 155: return "play.rate";
    case 103: case 156: return "play.rateDecimal";
    case 410: return "play.earlyPerfect";
    case 411: return "play.latePerfect";
    case 412: return "play.earlyGreat";
    case 413: return "play.lateGreat";
    case 414: return "play.earlyGood";
    case 415: return "play.lateGood";
    case 416: return "play.earlyBad";
    case 417: return "play.lateBad";
    case 418: return "play.earlyPoor";
    case 419: return "play.latePoor";
    case 420: return "play.miss";
    case 421: return "play.earlyMiss";
    case 422: return "play.lateMiss";
    case 423: return "play.totalEarly";
    case 424: return "play.totalLate";
    case 425: return "play.comboBreak";
    case 426: return "play.poorMiss";
    case 427: return "play.badPoorMiss";
    case 525: return "play.judgeOffset";
    case 150: return "play.bestExScore";
    case 121: case 151: return "play.targetExScore";
    case 152: return "play.diffBest";
    case 153: case 128: return "play.diffTarget";
    case 154: return "play.diffNextRank";
    case 374: return "play.timingMean";
    case 375: return "play.timingMeanDecimal";
    case 376: return "play.timingDeviation";
    case 377: return "play.timingDeviationDecimal";
    case 1978: return "play.diffNextBorder";
    case 122: case 157: return "play.targetRate";
    case 123: case 158: return "play.targetRateDecimal";
    case 350: return "play.notesNormal";
    case 351: return "play.notesLong";
    case 352: return "play.notesScratch";
    case 353: return "play.notesBss";
    case 354: return "play.notesMine";
    case 368: return "play.chartTotal";
    case 19061: return "play.bpmPreviewTo";
    case 19062: return "play.bpmPreviewFrom";
    case 20: return "play.fps";
    case 21: return "clock.year";
    case 22: return "clock.month";
    case 23: return "clock.day";
    case 24: return "clock.hour";
    case 25: return "clock.minute";
    case 26: return "clock.second";
    case 27: return "app.uptimeHour";
    case 28: return "app.uptimeMinute";
    case 29: return "app.uptimeSecond";
    default: return "";
    }
}
const char* textBinding(int ref) noexcept {
    switch (ref) {
    case 2: return "player.name"; // beatoraja STRING_PLAYER
    case 10: return "song.title";
    case 12: return "song.fullTitle";
    case 11: return "song.subtitle";
    case 13: return "song.genre";
    case 14: return "song.artist";
    case 15: return "song.subartist";
    case 16: return "song.fullArtist";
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

std::optional<SkinHeader> readHeader(const std::filesystem::path& file) noexcept {
    try {
        const auto ext = extension(file);
        if (ext != L".luaskin" && ext != L".json") return {};
        if (file.filename().wstring().ends_with(L".options.json")) return {};
        Limits limits;
        std::vector<std::string> notes;
        std::optional<LuaSkinFiles> lua;
        if (ext == L".luaskin") lua.emplace(file, limits);
        const auto root = lua ? lua->read(notes) : parse(file, limits);
        if (!hasDestination(root) && root[L"type"].type == T::Null) return {};
        SkinHeader header;
        header.type = integer(root[L"type"], 0);
        header.name = bounded(root[L"name"].string, utf8(file.stem().wstring()));
        header.author = bounded(root[L"author"].string, "");
        header.bmz = (header.type >= 22 && header.type <= 24) || (lua && lua->bmz) || usesBmzValues(root);
        return header;
    } catch (...) { return {}; }
}

std::optional<SkinCustomization> readCustomization(const std::filesystem::path& file) noexcept {
    try {
        // One read for both the validity check of readHeader and the entries: running a Lua skin is slow.
        const auto ext = extension(file);
        if ((ext != L".luaskin" && ext != L".json") || file.filename().wstring().ends_with(L".options.json")) return {};
        Limits limits;
        std::vector<std::string> notes;
        std::optional<LuaSkinFiles> lua;
        if (ext == L".luaskin") lua.emplace(file, limits);
        const auto root = lua ? lua->read(notes) : parse(file, limits);
        if (!hasDestination(root) && root[L"type"].type == T::Null) return {};
        J settings;
        auto optionsFile = file; optionsFile += L".options.json";
        if (std::filesystem::exists(optionsFile))
            settings = detail::json(readBoundedBytes(optionsFile, limits.jsonBytes), utf8(optionsFile.filename().wstring()), limits, true);
        SkinCustomization out;
        for (const auto& property : root[L"property"].array) {
            const auto& items = property[L"item"].array;
            if (items.empty() || out.options.size() >= 256) continue;
            SkinCustomization::Option option{property[L"name"].string, {}, 0};
            const auto& choice = settings[L"option"][option.name];
            const auto* chosen = defaultOption(property);
            for (const auto& item : items)
                if ((choice.type == T::String && choice.string == item[L"name"].string) ||
                    (choice.type == T::Number && integer(choice) == integer(item[L"op"]))) { chosen = &item; break; }
            for (std::size_t i = 0; i < items.size(); ++i) {
                option.items.push_back(items[i][L"name"].string);
                if (&items[i] == chosen) option.selected = i;
            }
            out.options.push_back(std::move(option));
        }
        const auto lower = [](std::wstring s) { for (auto& c : s) c = static_cast<wchar_t>(towlower(c)); return s; };
        for (const auto& entry : root[L"filepath"].array) {
            auto pattern = entry[L"path"].string;
            std::replace(pattern.begin(), pattern.end(), L'\\', L'/');
            if (const auto bar = pattern.find(L'|'); bar != std::wstring::npos) pattern = pattern.substr(0, bar);
            const auto star = pattern.find(L'*');
            if (star == std::wstring::npos || out.files.size() >= 256) continue;
            const auto slash = pattern.rfind(L'/', star);
            const auto folder = file.parent_path() / entry[L"__soluthm_lua_origin"].string / (slash == std::wstring::npos ? L"" : pattern.substr(0, slash));
            const auto name = slash == std::wstring::npos ? pattern : pattern.substr(slash + 1);
            const auto prefix = lower(name.substr(0, name.find(L'*'))), suffix = lower(name.substr(name.find(L'*') + 1));
            SkinCustomization::File option{entry[L"name"].string, {}, 0};
            std::error_code error;
            for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end && option.choices.size() < 512; it.increment(error)) {
                const auto candidate = lower(it->path().filename().wstring());
                if (candidate.size() >= prefix.size() + suffix.size() && candidate.starts_with(prefix) && candidate.ends_with(suffix))
                    option.choices.push_back(it->path().filename().wstring());
            }
            if (option.choices.empty()) continue;
            std::sort(option.choices.begin(), option.choices.end());
            const auto wanted = lower(settings[L"file_path"][option.name].str(entry[L"def"].string));
            for (std::size_t i = 0; i < option.choices.size(); ++i)
                if (lower(option.choices[i]) == wanted || lower(std::filesystem::path(option.choices[i]).stem().wstring()) == wanted) { option.selected = i; break; }
            out.files.push_back(std::move(option));
        }
        constexpr std::array<const wchar_t*, 6> axes{L"x", L"y", L"w", L"h", L"r", L"a"};
        for (const auto& entry : root[L"offset"].array) {
            if (out.offsets.size() >= 256) break;
            SkinCustomization::Offset offset{entry[L"name"].string, {}, {}};
            for (std::size_t i = 0; i < axes.size(); ++i) {
                offset.axes[i] = entry[axes[i]].boolean;
                offset.values[i] = static_cast<int>(std::clamp(settings[L"offset"][offset.name][axes[i]].num(), -9999.0, 9999.0));
            }
            if (std::any_of(offset.axes.begin(), offset.axes.end(), [](bool on) { return on; })) out.offsets.push_back(std::move(offset));
        }
        return out;
    } catch (...) { return {}; }
}

bool saveCustomization(const std::filesystem::path& file, const SkinCustomization& customization) noexcept {
    try {
        const auto quote = [](const std::wstring& text) {
            std::string out = "\"";
            for (const char c : utf8(text)) {
                if (c == '"' || c == '\\') { out += '\\'; out += c; }
                else if (static_cast<unsigned char>(c) < 0x20) { char code[8]; std::snprintf(code, sizeof code, "\\u%04x", c); out += code; }
                else out += c;
            }
            return out + "\"";
        };
        // Choices are stored by name, and a skin may give two entries one name (Luxez-Flat does). The name is written
        // once, at its first entry, with the choice that was changed. Returns null for the later entries.
        std::optional<SkinCustomization> before;
        const auto written = [&](const auto& list, auto entries, auto choice, std::size_t i) -> decltype(&list[i]) {
            const auto same = [&](const auto& entry) { return entry.name == list[i].name; };
            const auto here = list.begin() + static_cast<std::ptrdiff_t>(i);
            if (std::any_of(list.begin(), here, same)) return nullptr;
            if (std::none_of(here + 1, list.end(), same)) return &list[i];
            if (!before) before = readCustomization(file).value_or(SkinCustomization{});
            const auto& old = (*before).*entries;
            for (auto k = i; k < list.size() && k < old.size(); ++k)
                if (same(list[k]) && list[k].*choice != old[k].*choice) return &list[k];
            return &list[i];
        };
        std::string json = "{\n  \"option\": {";
        const char* separator = "";
        for (std::size_t n = 0; n < customization.options.size(); ++n) {
            const auto* kept = written(customization.options, &SkinCustomization::options, &SkinCustomization::Option::selected, n);
            if (!kept || kept->items.empty()) continue;
            const auto& option = *kept;
            json += separator; json += "\n    " + quote(option.name) + ": " + quote(option.items[std::min(option.selected, option.items.size() - 1)]);
            separator = ",";
        }
        json += "\n  },\n  \"file_path\": {";
        separator = "";
        for (std::size_t n = 0; n < customization.files.size(); ++n) {
            const auto* kept = written(customization.files, &SkinCustomization::files, &SkinCustomization::File::selected, n);
            if (!kept || kept->choices.empty()) continue;
            const auto& entry = *kept;
            json += separator; json += "\n    " + quote(entry.name) + ": " + quote(entry.choices[std::min(entry.selected, entry.choices.size() - 1)]);
            separator = ",";
        }
        json += "\n  },\n  \"offset\": {";
        separator = "";
        constexpr std::array<const char*, 6> axes{"x", "y", "w", "h", "r", "a"};
        for (std::size_t n = 0; n < customization.offsets.size(); ++n) {
            const auto* kept = written(customization.offsets, &SkinCustomization::offsets, &SkinCustomization::Offset::values, n);
            if (!kept) continue;
            const auto& offset = *kept;
            json += separator; json += "\n    " + quote(offset.name) + ": {";
            for (std::size_t i = 0; i < axes.size(); ++i)
                json += std::string(i ? ", \"" : "\"") + axes[i] + "\": " + std::to_string(offset.values[i]);
            json += "}";
            separator = ",";
        }
        json += "\n  }\n}\n";
        auto optionsFile = file; optionsFile += L".options.json";
        auto temporary = optionsFile; temporary += L".tmp";
        {
            std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
            if (!out.write(json.data(), static_cast<std::streamsize>(json.size()))) return false;
        }
        std::error_code error;
        std::filesystem::rename(temporary, optionsFile, error);
        if (error) { std::filesystem::remove(temporary, error); return false; }
        return true;
    } catch (...) { return false; }
}

ConvertResult convert(const std::filesystem::path& file, Limits limits, ScreenKind target) noexcept {
    ConvertResult result;
    auto& notes = result.notes;
    SkinLoader loader(limits);
    try {
        std::optional<LuaSkinFiles> lua;
        if (extension(file) == L".luaskin") lua.emplace(file, limits);
        auto root = lua ? lua->read(notes) : parse(file, limits);
        if (!hasDestination(root)) detail::fail(ErrorCode::InvalidManifest, "destination", "Beatoraja skin needs a destination table");
        const int type = integer(root[L"type"], 0);
        if (target == ScreenKind::Result) {
            // 15 (course result) reads the same refs as a song's result; the host feeds it the course totals.
            if (type != 7 && type != 15) detail::fail(ErrorCode::UnsupportedVersion, "type", "Expected a beatoraja result skin (type 7 or 15)");
        } else if (target == ScreenKind::Select) {
            // 8 (key config) and 9 (skin select) are select screens without song bars, as in LR2.
            if (type != 5 && type != 8 && type != 9) detail::fail(ErrorCode::UnsupportedVersion, "type", "Expected a beatoraja select skin (type 5, 8 or 9)");
        } else if (target == ScreenKind::SongIntro) {
            if (type != 6) detail::fail(ErrorCode::UnsupportedVersion, "type", "Expected a beatoraja decide skin (type 6)");
        } else if (target != ScreenKind::Play || !((type >= 0 && type <= 4) || type == 16 || type == 17 || (type >= 22 && type <= 24)))
            detail::fail(ErrorCode::UnsupportedVersion, "type", "Only beatoraja play skins (type 0-4, 16, 17, 22-24) are supported");
        const double width = root[L"w"].num(1280), height = root[L"h"].num(720);
        if (!(width >= 1 && width <= 16384 && height >= 1 && height <= 16384)) detail::fail(ErrorCode::InvalidManifest, "w/h", "Invalid skin resolution");
        const auto base = file.parent_path();
        J settings;
        auto optionsFile=file;optionsFile+=L".options.json";
        if(std::filesystem::exists(optionsFile))
            settings=detail::json(readBoundedBytes(optionsFile,limits.jsonBytes),utf8(optionsFile.filename().wstring()),limits,true);

        // Custom options: the default ("def") item, else the first one, is selected.
        Includes includes(file, limits, notes, !lua);
        const auto properties = includes.expand(root[L"property"], file, true);
        if(lua&&lua->executable)includes.selected=lua->selectedOptions;
        else for (const auto& property : properties.array) {
            const auto& choice=settings[L"option"][property[L"name"].string];
            const auto* chosen=defaultOption(property);
            for(const auto& item:property[L"item"].array)
                if((choice.type==T::String&&choice.string==item[L"name"].string)||
                   (choice.type==T::Number&&integer(choice)==integer(item[L"op"]))){chosen=&item;break;}
            if(chosen)includes.selected.insert(integer((*chosen)[L"op"]));
        }
        for (const auto* field : {L"filepath",L"offset",L"font",L"source",L"image",L"imageset",L"value",L"floatvalue",
                                  L"text",L"judge",L"hiddenCover",L"liftCover",L"destination"})
            root.object[field] = includes.expand(root[field], file, true);
        root.object[L"note"] = includes.expand(root[L"note"], file, false);
        // Soluthm extensions. Names are read only inside this block, so an older build draws none of it.
        J block;
        if (const auto& declared = root[L"soluthm"]; declared.type != T::Null) {
            if (declared[L"version"].type == T::Number && integer(declared[L"version"]) == soluthmExtensionVersion) {
                block = declared;
                for (const auto* field : {L"image", L"imageset", L"value", L"text", L"destination"})
                    block.object[field] = includes.expand(declared[field], file, true);
            } else notes.push_back("soluthm block ignored: unsupported or missing version");
        }
        std::map<std::wstring, std::wstring> pathDefaults;
        for (const auto& option : root[L"filepath"].array) {
            auto path = option[L"path"].string;
            std::replace(path.begin(), path.end(), L'\\', L'/');
            pathDefaults[path] = settings[L"file_path"][option[L"name"].string].str(option[L"def"].string);
        }

        SkinPackage package;
        package.beatoraja=true;
        if(lua)package.lua=lua->callbacks;
        auto& m = package.manifest;
        m.format = "Soluthm.Skin";
        m.formatVersion = 1;
        m.id = identifierFrom(file.parent_path().filename().wstring() + L"-" + file.stem().wstring());
        m.name = bounded(root[L"name"].string, utf8(file.stem().wstring()).empty() ? "beatoraja skin" : utf8(file.stem().wstring()));
        m.author = bounded(root[L"author"].string, "unknown");
        m.skinVersion = "1.0.0";
        m.description = std::string("Converted from a beatoraja ") + (lua ? "Lua " : "JSON ") + (target == ScreenKind::Result ? "result skin" : target == ScreenKind::Select ? "select skin" : target == ScreenKind::SongIntro ? "decide skin" : "play skin");
        m.resolution = {static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)};
        m.supportedScreens = {target};

        // Sources: PNG/JPEG only; image sizes are read now so "-1"/0 sizes can use the full image.
        std::map<std::wstring, std::string> sourceIds;
        std::map<std::wstring, std::filesystem::path> videoSources; // movie sources: drawn by the renderer's decoder
        int sourceIndex = 0;
        if (lua && lua->fileCount()+root[L"source"].array.size()+root[L"font"].array.size()>limits.files)
            detail::fail(ErrorCode::LimitExceeded, "source", "Lua skin module and source count limit exceeded");
        for (const auto& source : root[L"source"].array) {
            const auto id = key(source[L"id"]);
            const auto& name = source[L"path"].string;
            const auto path = lua ? lua->asset(source) : resolveSource(base, name, pathDefaults);
            if (id.empty() || path.empty()) {
                notes.push_back((lua ? "local Lua source unavailable: " : "source not found: ") + utf8(name));
                continue;
            }
            if (const auto ext = extension(path); ext == L".mp4" || ext == L".m4v" || ext == L".wmv" || ext == L".avi" ||
                ext == L".mpg" || ext == L".mpeg" || ext == L".m1v" || ext == L".webm" || ext == L".mkv") {
                std::error_code missing;
                if (!std::filesystem::is_regular_file(path, missing)) { notes.push_back("movie not found: " + utf8(name)); continue; }
                if (videoSources.size() >= maxSkinVideos) { notes.push_back("movie skipped (at most 4 per screen): " + utf8(name)); continue; }
                videoSources[id] = path;
                continue;
            }
            try {
                auto bytes = std::make_shared<Bytes>(lua ? lua->readAsset(path) : readBytes(path));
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
        std::map<std::wstring, const J*> images, values, texts, sets, judges, graphs, sliders;
        for (const auto& item : root[L"graph"].array) graphs[key(item[L"id"])] = &item;
        for (const auto& item : root[L"slider"].array) sliders[key(item[L"id"])] = &item;
        std::map<std::wstring, const J*> judgeGraphs, bpmGraphs, gaugeGraphs;
        for (const auto& item : root[L"gaugegraph"].array) gaugeGraphs[key(item[L"id"])] = &item;
        std::map<std::wstring, std::pair<const J*,int>> visualizers;
        for (const auto& item : root[L"timingvisualizer"].array) visualizers[key(item[L"id"])] = {&item,0};
        for (const auto& item : root[L"hiterrorvisualizer"].array) visualizers[key(item[L"id"])] = {&item,1};
        for (const auto& item : root[L"timingdistributiongraph"].array) visualizers[key(item[L"id"])] = {&item,2};
        for (const auto& item : root[L"judgegraph"].array) judgeGraphs[key(item[L"id"])] = &item;
        for (const auto& item : root[L"bpmgraph"].array) bpmGraphs[key(item[L"id"])] = &item;
        for (const auto& item : root[L"image"].array) images[key(item[L"id"])] = &item;
        for(const auto* field:{L"hiddenCover",L"liftCover"})
            for(const auto& item:root[field].array)images[key(item[L"id"])]=&item;
        for (const auto& item : root[L"value"].array) values[key(item[L"id"])] = &item;
        for (const auto& item : root[L"floatvalue"].array) values[key(item[L"id"])] = &item;
        for (const auto& item : root[L"text"].array) texts[key(item[L"id"])] = &item;
        for (const auto& item : root[L"imageset"].array) sets[key(item[L"id"])] = &item;
        for (const auto& item : root[L"judge"].array) judges[key(item[L"id"])] = &item;
        // BMZ `panel`: a plain coloured rectangle. Luxez-Flat lays transparent ones over the option bar as click
        // areas, with the action on the destination.
        std::map<std::wstring, const J*> panels;
        for (const auto& item : root[L"panel"].array) panels[key(item[L"id"])] = &item;
        std::set<const J*> soluthmDefs;
        const std::pair<const wchar_t*, std::map<std::wstring, const J*>*> blockTables[] = {
            {L"image", &images}, {L"imageset", &sets}, {L"value", &values}, {L"text", &texts}};
        for (const auto& [field, table] : blockTables)
            for (const auto& item : block[field].array) {
                const auto id = key(item[L"id"]);
                if (id.empty() || images.contains(id) || values.contains(id) || texts.contains(id) || sets.contains(id) ||
                    judges.contains(id) || graphs.contains(id) || sliders.contains(id)) {
                    notes.push_back(utf8(id) + ": soluthm definition id is empty or already used");
                    continue;
                }
                (*table)[id] = &item;
                soluthmDefs.insert(&item);
            }
        std::map<std::wstring,std::pair<std::string,std::string>> fonts;
        std::map<std::wstring,std::shared_ptr<const BitmapFont>> bitmapFonts;
        for(const auto& font:root[L"font"].array){
            const auto id=key(font[L"id"]);
            if(id.empty())continue;
            const auto path=lua?lua->asset(font):resolveSource(base,font[L"path"].string,pathDefaults);
            if(!path.empty()&&extension(path)==L".fnt"){
                // Only the glyph table is read here; the renderer decodes the pages it needs.
                try {
                    const auto bytes=lua?lua->readAsset(path):readBoundedBytes(path,limits.fileBytes);
                    auto parsed=parseBitmapFont({reinterpret_cast<const char*>(bytes.data()),bytes.size()},path.parent_path());
                    if(!parsed){notes.push_back("bitmap font skipped: "+utf8(path.filename().wstring()));continue;}
                    parsed->distanceField=integer(font[L"type"])==1;
                    bitmapFonts.try_emplace(id,std::make_shared<const BitmapFont>(std::move(*parsed)));
                }catch(const detail::Failure& failure){notes.push_back("bitmap font skipped: "+failure.error.message);}
                continue;
            }
            if(path.empty()||(extension(path)!=L".ttf"&&extension(path)!=L".otf"))continue;
            try {
                auto bytes=std::make_shared<Bytes>(lua?lua->readAsset(path):readBoundedBytes(path,limits.fileBytes));
                const auto family=fontFamily(*bytes);
                if(family.empty())continue;
                const auto resourceId="font-"+std::to_string(fonts.size());
                const auto name="assets/fonts/"+resourceId+utf8(extension(path));
                if(!fonts.try_emplace(id,resourceId,family).second)continue;
                package.resources.emplace(resourceId,SkinResource{resourceId,name,ResourceKind::Font,bytes});
                m.resourcePaths.emplace(resourceId,ResourcePath{name,true});
            }catch(const detail::Failure& failure){notes.push_back("font skipped: "+failure.error.message);}
        }
        const auto atlas=[&](const J& def)->std::optional<SkinAtlas>{
            const auto resource=sourceIds.find(key(def[L"src"]));
            if(resource==sourceIds.end())return {};
            const auto& asset=package.resources.at(resource->second);
            const auto x=def[L"x"].num(),y=def[L"y"].num();
            const auto w=def[L"w"].num(-1),h=def[L"h"].num(-1);
            const auto columns=std::max(1,integer(def[L"divx"],1)),rows=std::max(1,integer(def[L"divy"],1));
            if(std::int64_t(columns)*rows>4096)return {};
            const auto cw=std::floor((w<=0?asset.width-x:w)/columns),ch=std::floor((h<=0?asset.height-y:h)/rows);
            if(x<0||y<0||cw<1||ch<1||x+cw*columns>asset.width||y+ch*rows>asset.height)return {};
            return SkinAtlas{resource->second,{x,y,cw,ch},unsigned(columns),unsigned(rows),
                std::clamp(def[L"cycle"].num()/1000.,0.,3600.),integer(def[L"timer"])};
        };
        const auto imageAtlas=[&](const std::wstring& id)->std::optional<SkinAtlas>{
            const auto found=images.find(id);
            return found==images.end()?std::nullopt:atlas(*found->second);
        };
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
            const double cycle = std::clamp(def[L"cycle"].num(0) / 1000., 0., 3600.);
            return PlayNoteImage{resource->second, crop, unsigned(divx), unsigned(divy), cycle};
        };
        const auto& noteSet = root[L"note"];
        const auto noteId = key(noteSet[L"id"]);
        const auto bgaId = target == ScreenKind::Play ? key(includes.expand(root[L"bga"], file, false)[L"id"]) : std::wstring{};
        std::string playfieldFailure;
        const auto convertPlayfield = [&]() -> std::optional<PlayfieldDesign> {
            const auto fail=[&](std::string why){playfieldFailure=std::move(why);return std::optional<PlayfieldDesign>{};};
            const auto& rects = noteSet[L"dst"].array;
            // Beatoraja lane order per play type -> engine lane (see PlayfieldDesign::lanes).
            static constexpr std::array<std::array<int,16>,5> engineLane{{
                {1,2,3,4,5,6,7,0},                          // 7KEY: keys 1-7, scratch
                {1,2,3,4,5,0},                              // 5KEY: keys 1-5, scratch
                {1,2,3,4,5,6,7,0,9,10,11,12,13,14,15,8},    // 14KEY: 1P keys, 1P scratch, 2P keys, 2P scratch
                {1,2,3,4,5,0,9,10,11,12,13,8},              // 10KEY
                {0,1,2,3,4,5,6,7,8}}};                      // 9KEY: buttons 1-9
            static constexpr std::array<std::size_t,5> laneCount{8,6,16,12,9};
            // 24KEY (16) lanes are already in engine order: keys 1-24, wheel up, wheel down. So are BMZ's 4KEYS (22),
            // 6KEYS (23) and 8KEYS (24): keys 1-N.
            const bool ordered = type == 16 || type >= 22;
            const std::size_t expected = type == 16 ? std::tuple_size_v<decltype(PlayfieldDesign::lanes)> :
                type >= 22 && type <= 24 ? static_cast<std::size_t>(type - 20) * 2 : type >= 0 && type <= 4 ? laneCount[static_cast<std::size_t>(type)] : 0;
            if (!expected || rects.size() != expected)
                return fail("note dst count "+std::to_string(rects.size())+" does not match the play type");
            const double y = rects.front()[L"y"].num(-1), h = rects.front()[L"h"].num(0);
            if (y < 0 || h <= 0 || y + h > height)
                return fail("note lane height out of range (y "+std::to_string(y)+", h "+std::to_string(h)+")");
            PlayfieldDesign field{};
            field.keyMode = type;
            field.top = height - y - h;
            field.judgeY = height - y;
            const auto& sizes = noteSet[L"size"].array;
            const auto modernLongBody = !noteSet[L"lnbodyActive"].array.empty();
            const bool modernHcn=!noteSet[L"hcnbodyActive"].array.empty();
            const std::array partFields{L"note", L"lnstart", modernLongBody ? L"lnbody" : L"lnactive",
                L"lnend", L"mine", L"lnstart", modernLongBody ? L"lnbodyActive" : L"lnbody", L"lnend",
                L"hcnstart",modernHcn?L"hcnbody":L"hcnactive",L"hcnend",modernHcn?L"hcnbodyActive":L"hcnbody",
                modernHcn?L"hcnbodyMiss":L"hcnreactive",modernHcn?L"hcnbodyReactive":L"hcndamage",
                L"processed",L"hidden"};
            for (std::size_t index = 0; index < rects.size(); ++index) {
                auto& lane = field.lanes[static_cast<std::size_t>(ordered?int(index):engineLane[static_cast<std::size_t>(type)][index])];
                lane.x = rects[index][L"x"].num(-1);
                lane.width = rects[index][L"w"].num(0);
                if (lane.x < 0 || lane.width <= 0 || lane.x + lane.width > width)
                    return fail("note lane "+std::to_string(index+1)+" outside the screen (x "+std::to_string(lane.x)+
                        ", w "+std::to_string(lane.width)+")");
                for (std::size_t part = 0; part < partFields.size(); ++part) {
                    const auto& ids = noteSet[partFields[part]].array;
                    if (index < ids.size()) lane.images[part] = noteImage(key(ids[index]));
                    // BMZ note.auto: same part lists for the notes AUTO SCRATCH plays.
                    const auto& autoIds = noteSet[L"auto"][partFields[part]].array;
                    if (index < autoIds.size()) lane.autoImages[part] = noteImage(key(autoIds[index]));
                }
                const auto& tap = lane.images[static_cast<std::size_t>(NotePart::Tap)];
                lane.noteHeight = index < sizes.size() ? sizes[index].num(0) : tap ? tap->source.height : 0;
                if (lane.noteHeight < 0 || lane.noteHeight > h)
                    return fail("note size of lane "+std::to_string(index+1)+" out of range ("+
                        std::to_string(lane.noteHeight)+")");
            }
            constexpr std::array markerNames{L"group",L"bpm",L"stop",L"time"};
            for(std::size_t kind=0;kind<markerNames.size();++kind){
                for(const auto& marker:noteSet[markerNames[kind]].array){
                    if(field.markers[kind].size()>=8)break;
                    const auto image=noteImage(key(marker[L"id"]));
                    const auto geometry=frames(marker[L"dst"]);
                    if(!image||geometry.empty())continue;
                    const auto& f=geometry.front();
                    if(f.w<=0||f.h<=0||f.w>width||f.h>height||std::abs(f.x)>width||std::abs(f.y)>height)continue;
                    field.markers[kind].push_back({*image,{f.x,height-f.y-f.h-field.judgeY,f.w,f.h},
                        static_cast<float>(std::clamp(f.a/255.,0.,1.))});
                }
            }
            return field;
        };

        SkinScreen screen;
        screen.kind = target;
        screen.resolution = m.resolution;
        std::set<std::string> skippedIds;
        int index = 0;
        bool hasBgaViewport = false;
        double bgaViewportAlpha = 0; // highest alpha of the BGA destination kept so far
        const auto supportsTimer=[target](int timer) {
            const bool selectTimer=(timer>=10&&timer<=14)||(timer>=21&&timer<=26)||
                (timer>=31&&timer<=36)||timer==141;
            return (!selectTimer||target==ScreenKind::Select)&&
                std::find(beatorajaTimerIds.begin(),beatorajaTimerIds.end(),timer)!=beatorajaTimerIds.end();
        };
        struct Destination {J fields;int grade=-1,group=-1;bool combo{},shift{};int parentDraw{};
            int barSlot=-1,barIndex=0;BeatorajaLayer::BarPart barPart{};unsigned barTextMask{};double barRestX{},barRestY{};
            bool clickable{},soluthm{};};
        std::vector<Destination> destinations;
        int judgeGroup=0;
        // Select songlist: its destination entry expands into one bar per slot (liston for the centre slot,
        // listoff for the rest, both drawn with liston's image set), then the bar parts per slot. Parts are
        // authored relative to their bar (origin bottom-left of the bar); they are rebased so the renderer
        // only adds the bar's drawn top-left. Order follows beatoraja: bars, titles, trophies, lamps, levels, labels.
        const J& songlist = root[L"songlist"];
        const auto expandSonglist = [&] {
            const auto& on = songlist[L"liston"].array;
            const auto& off = songlist[L"listoff"].array;
            const int slots = std::min<int>(static_cast<int>(std::max(on.size(), off.size())), 60);
            const int center = std::clamp(integer(songlist[L"center"], 0),0,std::max(0,slots-1));
            const auto& clickable = songlist[L"clickable"];
            const auto last = [](const J& d, const wchar_t* axis) {
                double v = 0;
                for (const auto& f : d[L"dst"].array) if (f[axis].type == T::Number) v = f[axis].number;
                return v;
            };
            std::vector<double> barHeight(static_cast<std::size_t>(std::max(slots, 0)), -1);
            for (const auto& [name, value] : {std::pair{L"beatorajaBarSlots", slots}, std::pair{L"beatorajaBarCenter", center}}) {
                auto& field = screen.extensions.object[name]; field.type = T::Number; field.number = value;
            }
            screen.extensions.type = T::Object;
            for (int s = 0; s < slots; ++s) {
                const auto& list = s == center ? on : off;
                if (std::size_t(s) >= list.size() || list[s].type != T::Object || std::size_t(s) >= on.size()) continue;
                J bar = list[s];
                bar.object[L"id"] = on[s][L"id"];
                const double x = last(list[s], L"x"), y = last(list[s], L"y"), h = last(list[s], L"h");
                if (h <= 0) continue;
                barHeight[std::size_t(s)] = h;
                Destination entry{std::move(bar)};
                entry.barSlot = s; entry.barPart = BeatorajaLayer::BarPart::Bar;
                entry.clickable=clickable.type==T::Null||std::any_of(clickable.array.begin(),clickable.array.end(),
                    [s](const auto& slot){return integer(slot,-1)==s;});
                entry.barRestX = x; entry.barRestY = height - y - h;
                destinations.push_back(std::move(entry));
            }
            unsigned textMask = 0;
            const auto& textList = songlist[L"text"].array;
            for (std::size_t k = 0; k < textList.size() && k < 11; ++k) if (!key(textList[k][L"id"]).empty()) textMask |= 1u << k;
            const std::pair<const wchar_t*, BeatorajaLayer::BarPart> parts[] = {
                {L"text", BeatorajaLayer::BarPart::Text}, {L"trophy", BeatorajaLayer::BarPart::Trophy},
                {L"lamp", BeatorajaLayer::BarPart::Lamp}, {L"level", BeatorajaLayer::BarPart::Level},
                {L"label", BeatorajaLayer::BarPart::Label}, {L"graph", BeatorajaLayer::BarPart::Graph}};
            for (const auto& [field, part] : parts) {
                const auto& object=songlist[field];
                const auto entries=object.type==T::Object?std::span<const J>(&object,1):std::span<const J>(object.array);
                for (int s = 0; s < slots; ++s) {
                    if (barHeight[std::size_t(s)] <= 0) continue;
                    for (std::size_t k = 0; k < entries.size() && k < 16; ++k) {
                        if (entries[k].type != T::Object || key(entries[k][L"id"]).empty()) continue;
                        if (destinations.size() >= limits.elements) return;
                        J child = entries[k];
                        for (auto& frame : child.object[L"dst"].array)
                            if (auto at = frame.object.find(L"y"); at != frame.object.end() && at->second.type == T::Number)
                                at->second.number += height - barHeight[std::size_t(s)];
                        Destination entry{std::move(child)};
                        entry.barSlot = s; entry.barPart = part; entry.barIndex = static_cast<int>(k); entry.barTextMask = textMask;
                        destinations.push_back(std::move(entry));
                    }
                }
            }
        };
        // Where each root id's last placement ends, for the soluthm block's "after".
        std::map<std::wstring, std::size_t> rootEnds;
        std::wstring placing;
        const auto closeRoot = [&] { if (!placing.empty()) rootEnds[placing] = destinations.size(); };
        for(const auto& parent:root[L"destination"].array){
            closeRoot();
            if(destinations.size()>=limits.elements)break;
            placing = key(parent[L"id"]);
            if (target == ScreenKind::Select && songlist.type == T::Object && !key(songlist[L"id"]).empty() &&
                key(parent[L"id"]) == key(songlist[L"id"])) { expandSonglist(); continue; }
            const auto found=judges.find(key(parent[L"id"]));
            if(found==judges.end()){destinations.push_back({parent});continue;}
            if(integer((*found->second)[L"index"])!=0)continue;
            const auto& judgement=*found->second;
            const auto& labels=judgement[L"images"].array;
            const auto& numbers=judgement[L"numbers"].array;
            for(int grade=0;grade<7&&std::size_t(grade)<labels.size();++grade){
                if(key(labels[grade][L"id"]).empty())continue;
                const auto add=[&](J child,bool combo) {
                    if(child.type!=T::Object||destinations.size()>=limits.elements)return;
                    auto& ops=child.object[L"op"];ops.type=T::Array;
                    ops.array.insert(ops.array.end(),parent[L"op"].array.begin(),parent[L"op"].array.end());
                    if(child[L"timer"].type==T::Null){
                        if(parent[L"timer"].type!=T::Null)child.object[L"timer"]=parent[L"timer"];
                        else {auto& timer=child.object[L"timer"];timer.type=T::Number;timer.number=46;}
                    }
                    if(combo&&!labels[grade][L"dst"].array.empty()){
                        const auto& origin=labels[grade][L"dst"].array.front();
                        for(auto& frame:child.object[L"dst"].array){
                            for(const auto* axis:{L"x",L"y"}){
                                auto at=frame.object.find(axis);
                                if(at!=frame.object.end())at->second.number+=origin[axis].num();
                            }
                        }
                    }
                    destinations.push_back({std::move(child),grade,judgeGroup,combo,judgement[L"shift"].boolean,
                        package.lua?luaCallback(parent[L"draw"]):0});
                };
                if((grade<3||grade==6)&&std::size_t(grade)<numbers.size()&&!key(numbers[grade][L"id"]).empty())
                    add(numbers[grade],true);
                add(labels[grade],false);
            }
            ++judgeGroup;
        }
        closeRoot();
        // A block placement goes just above the last root placement named by "after", else above them all.
        std::multimap<std::size_t, const J*> added;
        for (const auto& item : block[L"destination"].array) {
            if (destinations.size() + added.size() >= limits.elements) break;
            const auto after = key(item[L"after"]);
            const auto at = rootEnds.find(after);
            if (!after.empty() && at == rootEnds.end())
                notes.push_back(utf8(key(item[L"id"])) + ": no root placement to draw after: " + utf8(after));
            added.emplace(at == rootEnds.end() ? destinations.size() : at->second, &item);
        }
        // From the back, so earlier positions stay valid; equal positions keep the block's order.
        for (auto it = added.end(); it != added.begin();) {
            --it;
            Destination entry{*it->second};
            entry.soluthm = true;
            destinations.insert(destinations.begin() + static_cast<std::ptrdiff_t>(it->first), std::move(entry));
        }
        // A string that is not a number is a Soluthm name.
        const auto isName = [](const J& v) { return v.type == T::String && integer(v, INT_MIN) == INT_MIN; };
        const auto bindable = [target](std::string_view name, std::initializer_list<BindingType> types) {
            const auto* binding = SkinBindingRegistry::find(name);
            return binding && std::find(types.begin(), types.end(), binding->type) != types.end() &&
                SkinBindingRegistry::allowed(binding->id, target);
        };
        for (const auto& entry : destinations) {
            const auto& destination=entry.fields;
            const auto id = key(destination[L"id"]);
            const auto note = [&](const std::string& why) { if (skippedIds.insert(utf8(id) + why).second) notes.push_back(utf8(id) + ": " + why); };
            if (screen.elements.size() >= limits.elements) { note("element limit reached"); break; }

            // Option conditions: custom options (900-999) are evaluated; game-state options are ignored (treated as true).
            bool visible = true;
            LuaElementCallbacks callbacks;
            auto visual=std::make_shared<BeatorajaLayer>();
            visual->judge=entry.grade;visual->judgeGroup=entry.group;visual->shiftJudge=!entry.combo&&entry.shift;
            visual->barSlot=entry.barSlot;visual->barPart=entry.barPart;visual->barIndex=entry.barIndex;
            visual->barTextMask=entry.barTextMask;visual->barRestX=entry.barRestX;visual->barRestY=entry.barRestY;
            visual->selectBarClickable=entry.clickable;
            const auto callback=[&](const J& value){return package.lua?luaCallback(value):0;};
            const auto selectAction=[&](const J& def){
                if(target==ScreenKind::Result){
                    // What beatoraja's result answers: save the replay (19, 316-318), favourite chart (90), the ranking
                    // (210) and the skin's own functions. The option buttons do nothing there.
                    const int act=integer(def[L"act"]);
                    if(act==19||(act>=316&&act<=318)||act==90||act==210)visual->selectButton=act;
                    visual->selectAction=callback(def[L"act"]);
                    visual->clickMode=std::clamp(integer(def[L"click"]),0,3);
                    return;
                }
                if(target!=ScreenKind::Select||entry.barSlot>=0)return;
                visual->selectButton=std::max(0,integer(def[L"act"]));
                if(integer(def[L"act"])==beatorajaBmzDailyResetAction)visual->selectButton=beatorajaBmzDailyResetAction;
                if(soluthmDefs.contains(&def)&&isName(def[L"act"])){
                    if(def[L"act"].string==L"accuracyLimit")visual->selectButton=soluthmAccuracyLimitAction;
                    else note("soluthm action '"+utf8(def[L"act"].string)+"' is not supported");
                }
                visual->selectAction=callback(def[L"act"]);
                visual->clickMode=std::clamp(integer(def[L"click"]),0,3);
            };
            if(entry.parentDraw)callbacks.conditions.push_back(entry.parentDraw);
            if(const auto draw=callback(destination[L"draw"]);draw)callbacks.conditions.push_back(draw);
            // A plain boolean `draw` (e.g. `not someFunction` -> false) is ignored by beatoraja's loader, not a hide.
            for (const auto& op : destination[L"op"].array) {
                if(const auto fn=callback(op);fn){callbacks.conditions.push_back(fn);continue;}
                if(entry.soluthm&&isName(op)){
                    // Unlike an unknown number (treated as true), a name that cannot be read hides the element.
                    const auto name=utf8(op.string);
                    if(bindable(std::string_view(name).substr(name.starts_with('!')?1:0),{BindingType::Boolean}))
                        visual->bindingConditions.push_back(name);
                    else {note("soluthm condition '"+name+"' is not a boolean of this screen");visible=false;}
                    continue;
                }
                const int value = integer(op);
                if ((value >= 900 && value < 1000) || (value <= -900 && value > -1000))
                    visible &= value > 0 ? includes.selected.contains(value) : !includes.selected.contains(-value);
                else if(value&&beatorajaOption({},value).has_value())visual->conditions.push_back(value);
            }
            if (!visible) continue;
            if (entry.soluthm && ((!noteId.empty() && id == noteId) || (!bgaId.empty() && id == bgaId))) {
                note("notes and BGA cannot be placed from the soluthm block");
                continue;
            }

            if (!noteId.empty() && id == noteId) {
                if (!screen.playfield) screen.playfield = convertPlayfield();
                if (!screen.playfield) note("notes skipped: "+playfieldFailure);
                continue;
            }
            auto keyframes = frames(destination[L"dst"]);
            if (keyframes.empty()) { note("no dst keyframes"); continue; }
            // Keyframes at the same time: beatoraja uses the last of them from that time on, so
            // {time=300,a=0},{time=300,a=255} (Luxez-Flat's option buttons) shows at full alpha, not hidden.
            for (std::size_t i = keyframes.size(); i-- > 1;)
                if (keyframes[i - 1].time == keyframes[i].time) keyframes.erase(keyframes.begin() + static_cast<std::ptrdiff_t>(i - 1));
            callbacks.timer=callback(destination[L"timer"]);
            const int timer = integer(destination[L"timer"], 0);
            if (timer!=0&&!supportsTimer(timer)) {
                note("event timer " + std::to_string(timer) + " is not supported");continue;
            }

            SkinElement e;
            double textAnchor = 0; // beatoraja text: dst x is the left edge, centre or right edge by align
            bool textScaled = false; // beatoraja draws a sized font at dst h / size, so its em is the dst height
            e.id = "bj-" + std::to_string(index);
            e.z = index;
            const bool bga = !bgaId.empty() && id == bgaId;
            // A skin may place the BGA a second time for the practice setup (STATE_PRACTICE, 1080).
            const bool practiceBga = bga && std::any_of(destination[L"op"].array.begin(), destination[L"op"].array.end(),
                [](const J& op) { return integer(op) == 1080; });
            if (bga) {
                // Only one BGA viewport is drawn, although beatoraja draws every BGA destination in order; which one
                // is kept is decided below.
                if (hasBgaViewport && !practiceBga) note("additional BGA destination is not supported; the first most opaque one is used");
                if (timer != 0||callbacks.timer) { note("BGA destination timer is not supported"); continue; }
                // A `draw` function (WMII: BGA on or practice) is not evaluated for the viewport; like a numeric op
                // on the BGA, the engine's own BGA setting decides whether the BGA is shown.
                if (!callbacks.conditions.empty()) note("BGA draw condition is left to the engine's BGA setting");
                e.id = "play-bga-viewport";
                e.kind = ElementKind::Box;
                e.boxMode = "solid";
            } else if(id==key(root[L"gauge"][L"id"])&&!id.empty()){
                const auto& gauge=root[L"gauge"];
                visual->kind=BeatorajaLayer::Kind::Gauge;
                visual->atlases.resize(36);
                visual->segments=std::clamp(integer(gauge[L"parts"],50),1,256);
                visual->range=std::clamp(integer(gauge[L"range"],3),0,32);
                visual->gaugeAnimation=std::clamp(integer(gauge[L"type"]),0,3);
                visual->cycle=std::clamp(gauge[L"cycle"].num(33)/1000.,.001,10.);
                const auto& nodes=gauge[L"nodes"].array;
                for(std::size_t i=0;i<nodes.size()&&i<36;++i)
                    if(const auto sprite=imageAtlas(key(nodes[i]));sprite)
                        for(const auto slot:gaugeSlots(nodes.size(),i))visual->atlases[slot]=*sprite;
                if(std::none_of(visual->atlases.begin(),visual->atlases.end(),[](const auto& sprite){return !sprite.resource.empty();})){
                    note("unsupported or empty gauge nodes");continue;
                }
                e.kind=ElementKind::Box;
            } else if(const auto gg=gaugeGraphs.find(id);gg!=gaugeGraphs.end()&&target==ScreenKind::Result){
                // gaugegraph: the host bakes the play's gauge history with the skin's colours (graph slot 4).
                // color: 4 per gauge type (assist easy, easy, normal, hard, ex-hard, hazard): line and area
                // at or above the border, then line and area below it.
                const J& def=*gg->second;
                static constexpr std::array<std::uint32_t,24> defaults{0xffff8888u,0xff442222u,0xffff00ffu,0xff440044u,
                    0xffff0088u,0xff440022u,0xff00ffffu,0xff004444u,0xffff0000u,0xff440000u,0xff00ff00u,0xff004400u,
                    0xffff0000u,0xff440000u,0xffff0000u,0xff440000u,0xffffff00u,0xff444400u,0xffffff00u,0xff444400u,
                    0xffccccccu,0xff444444u,0xffccccccu,0xff444444u};
                visual->colors.assign(defaults.begin(),defaults.end());
                const auto& colors=def[L"color"].array;
                for(std::size_t i=0;i<colors.size()&&i<defaults.size();++i){
                    const auto text=colors[i].str();
                    if(text.size()<6)continue;
                    const auto rgb=std::wcstoul(text.substr(0,6).c_str(),nullptr,16);
                    visual->colors[i]=0xff000000u|static_cast<std::uint32_t>(rgb);
                }
                visual->kind=BeatorajaLayer::Kind::Distribution;
                visual->ref=4;
                visual->cycle=std::clamp(def[L"delay"].num(0)/1000.,0.,60.);
                e.kind=ElementKind::Box;
            } else if(const auto viz=visualizers.find(id);viz!=visualizers.end()&&target==(viz->second.second==2?ScreenKind::Result:ScreenKind::Play)){
                // timingvisualizer / hiterrorvisualizer: the renderer bakes the recent judges with these settings
                // (beatoraja SkinTimingVisualizer / SkinHitErrorVisualizer; JsonSkin defaults).
                // timingdistributiongraph: the same, from the whole play on the result (SkinTimingDistributionGraph).
                const J& def=*viz->second.first;
                auto& v=visual->visualizer;
                v.type=viz->second.second;
                const bool hit=v.type==1,distribution=v.type==2;
                v.width=std::clamp(integer(def[L"width"],301),1,4096);
                v.judgeMs=std::clamp(integer(def[L"judgeWidthMillis"],150),1,2000);
                v.lineWidth=std::clamp(integer(def[L"lineWidth"],1),1,distribution?v.width:4);
                v.drawAverage=integer(def[L"drawAverage"],1)==1;v.drawDeviation=integer(def[L"drawDev"],1)==1;
                v.colorMode=integer(def[L"colorMode"],1);v.hiterrorMode=integer(def[L"hiterrorMode"],1);
                v.emaMode=integer(def[L"emaMode"],1);v.window=std::clamp(integer(def[L"windowLength"],30),1,100);
                v.transparent=integer(def[L"transparent"])==1;v.decay=integer(def[L"drawDecay"],1)==1;
                v.alpha=def[L"alpha"].num(.1);
                const auto rgba=[&](const wchar_t* field,const wchar_t* fallback){
                    auto text=def[field].str(fallback);
                    const bool valid=text.size()>=6&&std::all_of(text.begin(),text.end(),[](wchar_t c){return iswxdigit(c)!=0;});
                    if(!valid)text=L"FF0000FF";
                    if(text.size()<8)text=text.substr(0,6)+L"FF";
                    return static_cast<std::uint32_t>(std::wcstoul(text.substr(0,8).c_str(),nullptr,16));
                };
                v.colors={rgba(L"lineColor",hit?L"99CCFF80":L"00FF00FF"),rgba(L"centerColor",L"FFFFFFFF"),
                    rgba(L"PGColor",hit?L"99CCFF80":L"000088FF"),rgba(L"GRColor",hit?L"F2CB3080":L"008800FF"),
                    rgba(L"GDColor",hit?L"14CC8f80":L"888800FF"),rgba(L"BDColor",hit?L"FF1AB380":L"880000FF"),
                    rgba(L"PRColor",hit?L"CC292980":L"000000FF"),rgba(L"emaColor",L"FF0000FF")};
                if(distribution){
                    v.colors[0]=rgba(L"graphColor",L"00FF00FF");v.colors[1]=rgba(L"averageColor",L"FFFFFFFF");
                    v.colors[7]=rgba(L"devColor",L"FFFFFFFF");
                }else if(v.transparent)v.colors[6]=0;
                visual->kind=BeatorajaLayer::Kind::Visualizer;
                e.kind=ElementKind::Box;
            } else if(const auto jg=judgeGraphs.find(id),bg=bpmGraphs.find(id);
                      (target==ScreenKind::Play||target==ScreenKind::Result||(target==ScreenKind::Select&&
                          (bg!=bpmGraphs.end()||(jg!=judgeGraphs.end()&&integer((*jg->second)[L"type"])==0))))&&
                      (jg!=judgeGraphs.end()||bg!=bpmGraphs.end())){
                // judgegraph (0 notes, 1 judge, 2 fast/slow) and bpmgraph: host-baked chart images.
                const bool bpm=jg==judgeGraphs.end();
                const J& def=bpm?*bg->second:*jg->second;
                visual->kind=BeatorajaLayer::Kind::Distribution;
                visual->ref=bpm?3:std::clamp(integer(def[L"type"]),0,2);
                visual->cycle=std::clamp(def[L"delay"].num(bpm?0:500)/1000.,0.,60.);
                visual->background=!bpm&&integer(def[L"backTexOff"])==0;
                e.kind=ElementKind::Box;
            } else if((id==L"-100"&&target==ScreenKind::SongIntro)||
                      // Play: the stage file and BACKBMP (Rmz-skin shows them while the chart loads).
                      ((target==ScreenKind::Play||target==ScreenKind::Result)&&(id==L"-100"||id==L"-101"))||
                      (target==ScreenKind::Select&&(id==L"-100"||id==L"-101"||id==L"-102"))){
                // beatoraja stagefile: the host fills the title box with the chart's stage image (clear without one).
                e.kind=ElementKind::Box;
                e.boxMode=id==L"-100"?"title":id==L"-101"?"backbmp":"banner";
                visual->fill=3;
            } else if(const auto panel=panels.find(id);panel!=panels.end()){
                const auto& def=*panel->second;
                // RRGGBB or RRGGBBAA. A see-through panel (alpha 00) draws nothing and only takes clicks.
                auto color=def[L"color"].type==T::String?def[L"color"].string:std::wstring{};
                if(color.starts_with(L'#'))color.erase(0,1);
                if((color.size()!=6&&color.size()!=8)||!std::all_of(color.begin(),color.end(),[](wchar_t c){return c<128&&iswxdigit(c)!=0;})){
                    note("panel colour is not RRGGBB or RRGGBBAA");continue;
                }
                const auto rgb=static_cast<std::uint32_t>(std::wcstoul(color.substr(0,6).c_str(),nullptr,16));
                const auto alpha=color.size()==8?static_cast<std::uint32_t>(std::wcstoul(color.substr(6).c_str(),nullptr,16)):255u;
                visual->panelColor=alpha<<24|rgb;
                selectAction(def[L"act"].type==T::Null?destination:def);
                e.kind=ElementKind::Box;
                e.boxMode="solid";
                visual->fill=alpha?4:3;
            } else if(id==L"-110"||id==L"-111"){
                // beatoraja reserved images: -110 solid black, -111 solid white (tinted by dst colour).
                e.kind=ElementKind::Box;
                e.boxMode="solid";
                visual->fill=id==L"-110"?1:2;
            } else if(const auto graph=graphs.find(id),slider=sliders.find(id);graph!=graphs.end()||slider!=sliders.end()){
                // beatoraja graph: crop the image to a 0..1 rate; slider: move the image by rate*range pixels.
                const bool isSlider=graph==graphs.end();
                const J& def=isSlider?*slider->second:*graph->second;
                const int rateType=integer(def[L"type"],isSlider?0:101);
                callbacks.value=callback(def[L"value"]);
                const bool folderLamps=target==ScreenKind::Select&&!isSlider&&rateType==-1;
                if(!folderLamps&&!callbacks.value&&(beatorajaRateSlot(rateType,isSlider)<0||
                   (isSlider&&rateType==8&&target!=ScreenKind::Result&&target!=ScreenKind::Select)||
                   (!isSlider&&(rateType==103||(rateType>=105&&rateType<=109))&&target!=ScreenKind::Select))){
                    note(std::string(isSlider?"slider":"graph")+" type "+std::to_string(rateType)+" is not supported");continue;
                }
                const auto sprite=atlas(def);
                if(!sprite||(folderLamps&&sprite->columns*sprite->rows%beatorajaLampCount!=0)){
                    note("invalid graph or slider atlas");continue;
                }
                visual->kind=folderLamps?BeatorajaLayer::Kind::FolderLamps:
                    isSlider?BeatorajaLayer::Kind::Slider:BeatorajaLayer::Kind::Graph;
                visual->atlases.push_back(*sprite);
                visual->ref=rateType;
                visual->direction=std::clamp(integer(def[L"angle"],isSlider?0:1),0,3);
                visual->range=std::clamp(integer(def[L"range"]),-100000,100000);
                visual->selectSlider=isSlider&&!callbacks.value&&visual->range!=0&&
                    (target==ScreenKind::Select?rateType==1||rateType==7||rateType==8||(rateType>=17&&rateType<=19):target==ScreenKind::Result&&rateType==8)&&
                    (def[L"changeable"].type==T::Null||def[L"changeable"].boolean);
                callbacks.spriteTimer=callback(def[L"timer"]);
                e.kind=ElementKind::Box;
            } else if(const auto set=sets.find(id);set!=sets.end()){
                const auto& def=*set->second;
                selectAction(def);
                visual->kind=BeatorajaLayer::Kind::ImageSet;
                if(soluthmDefs.contains(&def)&&isName(def[L"ref"])){
                    visual->imageBinding=utf8(def[L"ref"].string);
                    if(!bindable(visual->imageBinding,{BindingType::Integer,BindingType::Boolean})){
                        note("soluthm ref '"+visual->imageBinding+"' is not a number or boolean of this screen");continue;
                    }
                }
                visual->ref=integer(def[L"ref"],-1);
                callbacks.value=callback(def[L"value"]);
                for(const auto& asset:def[L"images"].array){
                    if(visual->atlases.size()>=256)break;
                    visual->atlases.push_back(imageAtlas(key(asset)).value_or(SkinAtlas{}));
                }
                if(visual->atlases.empty())continue;
                e.kind=ElementKind::Box;
            } else if (const auto image = images.find(id); image != images.end()) {
                const J& def = *image->second;
                selectAction(def);
                for(const auto* field:{L"hiddenCover",L"liftCover"})
                    if(std::any_of(root[field].array.begin(),root[field].array.end(),[&](const auto& cover){return &cover==&def;}))
                        visual->cover=std::wstring_view(field)==L"hiddenCover"?1:2;
                visual->coverLine=def[L"disapearLine"].num(-1);
                visual->linkLift=def[L"isDisapearLineLinkLift"].type==T::Null?visual->cover==1:def[L"isDisapearLineLinkLift"].boolean;
                // A movie is drawn whole: beatoraja ignores the image rectangle for a movie source.
                if (const auto movie = videoSources.find(key(def[L"src"])); movie != videoSources.end()) {
                    e.kind = ElementKind::Box; e.boxMode = "movie";
                    visual->fill = 3; visual->video = movie->second;
                } else {
                const auto resource = sourceIds.find(key(def[L"src"]));
                if (resource == sourceIds.end()) { note("image source missing"); continue; }
                const auto& r = package.resources.at(resource->second);
                double sx = def[L"x"].num(0), sy = def[L"y"].num(0), sw = def[L"w"].num(-1), sh = def[L"h"].num(-1);
                if (sw <= 0) sw = r.width - sx;
                if (sh <= 0) sh = r.height - sy;
                const int divx = std::max(1, integer(def[L"divx"], 1)), divy = std::max(1, integer(def[L"divy"], 1));
                // beatoraja draws a region that runs a little past the image edge (Luxez-Flat's search window asks
                // for 388 px of a 387 px image); keep what lies inside the image. Only an overrun of up to 2 px:
                // a region further out is still skipped, as before.
                constexpr double edgeSlack = 2;
                if (sx >= 0 && sy >= 0 && divx == 1 && divy == 1 && sx + sw <= r.width + edgeSlack && sy + sh <= r.height + edgeSlack) {
                    sw = std::min(sw, r.width - sx);
                    sh = std::min(sh, r.height - sy);
                }
                SkinRect source{sx, sy, std::floor(sw / divx), std::floor(sh / divy)};
                if (source.width <= 0 || source.height <= 0 || sx < 0 || sy < 0 || sx + source.width > r.width || sy + source.height > r.height) { note("image rectangle outside source"); continue; }
                e.kind = ElementKind::Image;
                e.resource = resource->second;
                e.source = source;
                const int cycle = integer(def[L"cycle"]);
                const int imageTimer = integer(def[L"timer"], -1);
                const bool supportedTimer=imageTimer<=0||supportsTimer(imageTimer);
                const auto count = static_cast<std::int64_t>(divx) * divy;
                int columns = divx, rows = divy;
                const int variants = integer(def[L"len"], 1);
                if(variants>1){
                    if(count<=4096&&count%variants==0){visual->variantFrames=static_cast<int>(count/variants);visual->ref=integer(def[L"ref"],-1);}
                    else {columns=rows=1;note("invalid image variant grid");}
                }
                if (columns * std::int64_t(rows) > 1 && (cycle > 0||visual->variantFrames)) {
                    if (!supportedTimer || count > 4096 || sx + source.width * divx > r.width ||
                        sy + source.height * divy > r.height) {
                        note("unsupported sprite timer or atlas grid; using the first frame");
                    } else {
                        e.kind = ElementKind::Sprite;
                        e.sprite = SpriteGrid{static_cast<unsigned>(source.width), static_cast<unsigned>(source.height),
                                              static_cast<unsigned>(columns), static_cast<unsigned>(rows)};
                        e.spritePlayback = SpritePlayback{std::max(.001,cycle / 1000.0), std::max(0, imageTimer)};
                        visual->cycle=std::max(0,cycle)/1000.;
                        callbacks.spriteTimer=callback(def[L"timer"]);
                    }
                }
                }
            } else if (const auto value = values.find(id); value != values.end()) {
                const J& def = *value->second;
                callbacks.value=callback(def[L"value"]);
                const bool decimal=def[L"fketa"].type!=T::Null||def[L"iketa"].type!=T::Null;
                const auto named=soluthmDefs.contains(&def)&&isName(def[L"ref"])?utf8(def[L"ref"].string):std::string{};
                if(!named.empty()&&!bindable(named,{BindingType::Integer,BindingType::Real})){
                    note("soluthm ref '"+named+"' is not a number of this screen");continue;
                }
                const auto ref=integer(def[L"ref"],-1);
                const bool selectRef=target==ScreenKind::Select&&beatorajaSelectNumberRef(ref);
                if(selectRef)visual->selectNumber=ref;
                // Ranking values stay blank until the server answers, so they take no binding and its default of 0.
                const bool irRef=(target==ScreenKind::Select||target==ScreenKind::Result)&&entry.barSlot<0&&
                    !callbacks.value&&IrRankingView::isBeatorajaNumber(ref);
                if(irRef)visual->irNumber=ref;
                const auto binding = !named.empty()?named.c_str():selectRef||irRef?"":entry.combo?"play.combo":decimal&&ref==107?"play.gauge":numberBinding(ref,target);
                const bool hostRef=!*binding&&!callbacks.value&&!selectRef&&!irRef&&entry.barSlot<0&&beatorajaHostNumberSlot(ref,target)>=0;
                if(hostRef)visual->hostNumber=ref;
                if (!*binding&&!callbacks.value&&!selectRef&&!irRef&&!hostRef&&entry.barSlot<0) { note("number ref " + std::to_string(ref) + " is not supported"); continue; }
                e.kind = ElementKind::Number;
                e.binding = binding;
                e.defaultValue = std::int64_t{0};
                const int digits=decimal?std::clamp(integer(def[L"iketa"],3),1,16):
                    std::clamp(integer(def[L"digit"],0),0,32);
                e.numberFormat.decimals=decimal?std::clamp(integer(def[L"fketa"]),0,9):0;
                if (integer(def[L"zeropadding"], 0) > 0) e.numberFormat.minDigits = static_cast<unsigned>(digits);
                const int align = integer(def[L"align"], 0);
                e.textStyle.align = align == 1 ? TextAlign::Left : align == 2 ? TextAlign::Center : TextAlign::Right;
                const auto digitAtlas=atlas(def);
                if(digitAtlas&&digitAtlas->columns*digitAtlas->rows>=10&&digits){
                    visual->kind=BeatorajaLayer::Kind::Digits;
                    visual->atlases.push_back(*digitAtlas);
                    visual->digits=digits;visual->align=align;
                    // beatoraja reads "padding" only for sets without a sign.
                    const bool signedSet=!decimal&&digitAtlas->columns*digitAtlas->rows%24==0;
                    visual->padding=integer(def[L"zeropadding"],signedSet?0:integer(def[L"padding"]));
                    e.numberFormat.minDigits=0; // the digit layer fills leading positions itself (see SkinRenderer)
                    visual->spacing=std::clamp(def[L"space"].num(),-10000.,10000.);
                    visual->gain=std::clamp(def[L"gain"].num(1),-1e6,1e6);
                    visual->signedDigits=def[L"isSignvisible"].boolean;
                    callbacks.spriteTimer=callback(def[L"timer"]);
                }else note("number digits use a system font instead of digit images");
            } else if (const auto text = texts.find(id); text != texts.end()) {
                const J& def = *text->second;
                callbacks.value=callback(def[L"value"]);
                const auto named=soluthmDefs.contains(&def)&&isName(def[L"ref"])?utf8(def[L"ref"].string):std::string{};
                if(!named.empty()&&!bindable(named,{BindingType::String})){
                    note("soluthm ref '"+named+"' is not a text of this screen");continue;
                }
                const int ref=integer(def[L"ref"],-1);
                if(target==ScreenKind::Select&&beatorajaSelectTextSlot(ref)>=0)visual->selectText=ref;
                // BMZ fills this select text by its id: the key mode filter.
                if(target==ScreenKind::Select&&id==L"bmz_select_mode"&&def[L"ref"].type==T::Null)visual->selectText=beatorajaBmzSelectModeText;
                visual->selectSearch=target==ScreenKind::Select&&ref==30;
                if((target==ScreenKind::Select||target==ScreenKind::Result)&&entry.barSlot<0&&!callbacks.value&&
                   IrRankingView::isBeatorajaText(ref))visual->irText=ref;
                const auto binding = !named.empty()?named.c_str():textBinding(ref);
                const auto constant = def[L"constantText"].string;
                if(!*binding&&constant.empty()&&!callbacks.value&&entry.barSlot<0&&visual->selectText<0&&visual->irText<0&&
                   beatorajaHostTextSlot(ref,target)>=0)visual->hostText=ref;
                if (!*binding&&constant.empty()&&!callbacks.value&&entry.barSlot<0&&visual->selectText<0&&visual->irText<0&&visual->hostText<0) { note("text ref " + std::to_string(ref) + " is not supported"); continue; }
                e.kind = ElementKind::Text;
                e.binding = binding;
                e.text = utf8(constant.size() > 4000 ? constant.substr(0, 4000) : constant);
                if(const auto font=fonts.find(key(def[L"font"]));font!=fonts.end()){
                    e.resource=font->second.first;e.textStyle.font=font->second.second;
                }
                if(const auto font=bitmapFonts.find(key(def[L"font"]));font!=bitmapFonts.end()){visual->bitmapFont=font->second;visual->bitmapFontSize=std::max(0,integer(def[L"size"]));}
                if(const auto size=integer(def[L"size"]);size>0){e.textStyle.fontSize=std::clamp(size,1,256);textScaled=true;}
                // beatoraja overflow: 0 runs past the box, 1 shrinks to fit, 2 truncates; only 0 is drawn unclipped.
                e.textStyle.clip=integer(def[L"overflow"],0)!=0;
                const int align = integer(def[L"align"], 0);
                e.textStyle.align = align == 1 ? TextAlign::Center : align == 2 ? TextAlign::Right : TextAlign::Left;
                textAnchor = align == 1 ? 0.5 : align == 2 ? 1.0 : 0.0;
            } else {
                note("engine-drawn or unsupported object");
                continue;
            }

            Frame offset{};
            offset.a=0;
            const auto applyOffset=[&](int id){
                if(!id)return;
                for(const auto& declared:root[L"offset"].array){
                    if(integer(declared[L"id"])!=id)continue;
                    const auto& configured=settings[L"offset"][declared[L"name"].string];
                    const auto read=[&](const wchar_t* axis){return declared[axis].boolean?std::clamp(configured[axis].num(),-1000000.,1000000.):0.;};
                    offset.x+=read(L"x");offset.y+=read(L"y");offset.w+=read(L"w");offset.h+=read(L"h");
                    offset.angle+=read(L"r");offset.a+=read(L"a");
                    break;
                }
            };
            applyOffset(integer(destination[L"offset"]));
            // Offsets 1 and 2 are beatoraja's turntable angles, read every frame rather than from the settings.
            for(const int id:{integer(destination[L"offset"])})if(id==1||id==2)visual->turntable=id;
            for(const auto& offsetId:destination[L"offsets"].array)if(const int id=integer(offsetId);id==1||id==2)visual->turntable=id;
            for(const auto& offsetId:destination[L"offsets"].array)applyOffset(integer(offsetId));
            // beatoraja uses a bottom-left origin; Soluthm uses top-left.
            const auto place = [&](const Frame& f, double& x, double& y, double& w, double& h) {
                x=f.x+offset.x;w=f.w+offset.w;h=f.h+offset.h;
                if (w < 0) { x += w; w = -w; }
                x -= w * textAnchor;
                double bottom=f.y+offset.y;
                if (h < 0) { bottom += h; h = -h; }
                y = height - bottom - h;
            };
            const Frame& first = keyframes.front();
            place(first, e.x, e.y, e.width, e.height);
            // A destination may start at zero size and grow (a score graph rising from h=0); only one that never
            // has an area is dropped.
            if (e.width <= 0 || e.height <= 0) {
                // The resting box takes the first frame with an area; the width/height tracks still start at zero.
                bool grows = false;
                for (const auto& f : keyframes) {
                    double x{}, y{}, w{}, h{}; place(f, x, y, w, h);
                    if (w > 0 && h > 0) { e.width = w; e.height = h; grows = true; break; }
                }
                if (!grows) { note("zero-size destination"); continue; }
            }
            if (practiceBga && hasBgaViewport) {
                // beatoraja draws its practice setup into this box; the host puts its rows there.
                for (auto& viewport : screen.elements) if (viewport.id == "play-bga-viewport") {
                    J rect; rect.type = T::Array;
                    for (const double v : {e.x, e.y, e.width, e.height}) { J n; n.type = T::Number; n.number = v; rect.array.push_back(n); }
                    viewport.extensions.type = T::Object;
                    viewport.extensions.object[L"practiceRect"] = std::move(rect);
                }
                continue;
            }
            if (bga) {
                if (std::none_of(keyframes.begin(), keyframes.end(), [](const Frame& f) { return f.a > 0; })) { note("invisible BGA destination"); continue; }
                if (std::any_of(keyframes.begin(), keyframes.end(), [](const Frame& f) { return f.angle != 0; }))
                    note("BGA rotation is not supported");
                const bool fades = std::any_of(keyframes.begin(), keyframes.end(), [](const Frame& f) { return f.a != 255; });
                if (keyframes.size() > 1 || fades) {
                    // Moving or faded BGA: the host interpolates these rectangles and alpha on the play clock (playBgaViewport).
                    J list; list.type = T::Array;
                    for (const auto& f : keyframes) {
                        if (list.array.size() >= 256) break;
                        double x, y, w, h; place(f, x, y, w, h);
                        J key; key.type = T::Array;
                        for (const double v : {f.time / 1000.0, x, y, w, h, std::clamp(f.a / 255.0, 0.0, 1.0)}) { J n; n.type = T::Number; n.number = v; key.array.push_back(n); }
                        list.array.push_back(std::move(key));
                    }
                    e.extensions.type = T::Object;
                    e.extensions.object[L"bgaFrames"] = std::move(list);
                    J loop; loop.type = T::Number; loop.number = integer(destination[L"loop"], -1) / 1000.0;
                    e.extensions.object[L"bgaLoop"] = loop;
                }
                e.opacity = 0;
                // One viewport only: a later destination replaces the kept one only when it is more opaque (BMZ
                // mz-select: a dim copy below the sharp layer). Otherwise the first one stays, since later copies are
                // usually side previews or a practice-only box behind a `draw` function that is not evaluated here.
                double alpha = 0;
                for (const auto& f : keyframes) alpha = std::max(alpha, f.a);
                if (hasBgaViewport && alpha <= bgaViewportAlpha) continue;
                bgaViewportAlpha = alpha;
                if (hasBgaViewport) {
                    // Replace the lower BGA destination; keep a practice box it already received.
                    for (auto it = screen.elements.begin(); it != screen.elements.end(); ++it) if (it->id == "play-bga-viewport") {
                        if (it->extensions.type == T::Object && it->extensions.object.count(L"practiceRect")) {
                            e.extensions.type = T::Object;
                            e.extensions.object[L"practiceRect"] = it->extensions.object[L"practiceRect"];
                        }
                        screen.elements.erase(it);
                        break;
                    }
                }
                screen.elements.push_back(std::move(e));
                hasBgaViewport = true;
                ++index;
                continue;
            }
            e.opacity=std::clamp((first.a+offset.a)/255.,0.,1.);
            e.tint = {channel(first.r), channel(first.g), channel(first.b), 255};
            e.rotation=-first.angle-offset.angle;
            visual->linear=integer(destination[L"filter"])!=0;
            visual->blend=integer(destination[L"blend"]);
            if(const auto& mouse=destination[L"mouseRect"];mouse.type==T::Object)
                visual->mouseRect=SkinRect{mouse[L"x"].num(0),mouse[L"y"].num(0),mouse[L"w"].num(0),mouse[L"h"].num(0)};
            visual->flipX=first.w<0;visual->flipY=first.h<0;
            constexpr double pivotX[]{.5,0,.5,1,0,.5,1,0,.5,1};
            constexpr double pivotY[]{.5,1,1,1,.5,.5,.5,0,0,0};
            const auto pivot=std::clamp(integer(destination[L"center"]),0,9);
            visual->pivotX=pivotX[pivot];visual->pivotY=pivotY[pivot];
            if (e.kind == ElementKind::Text || e.kind == ElementKind::Number) {
                if(textScaled)e.textStyle.fontSize=static_cast<unsigned>(std::clamp(std::round(e.height),1.,256.));
                else if(e.textStyle.fontSize==32)e.textStyle.fontSize=static_cast<unsigned>(std::clamp(e.height*.85,1.,256.));
                e.textStyle.verticalAlign = TextVerticalAlign::Center;
            }

            const double duration = keyframes.back().time / 1000.0;
            if (keyframes.size() > 1 && duration > 0 && duration <= 3600) {
                std::map<std::wstring, std::vector<std::pair<double, double>>> tracks;
                for (const auto& f : keyframes) {
                    double x, y, w, h;
                    place(f, x, y, w, h);
                    const double t = std::clamp(f.time / 1000.0, 0.0, duration);
                    for(auto [name,v]:{std::pair{L"x",x},std::pair{L"y",y},std::pair{L"width",w},std::pair{L"height",h},
                        std::pair{L"rotation",-f.angle-offset.angle},std::pair{L"red",f.r/255.},std::pair{L"green",f.g/255.},
                        std::pair{L"blue",f.b/255.},std::pair{L"opacity",std::clamp((f.a+offset.a)/255.,0.,1.)}}){
                        auto& keys = tracks[name];
                        if (!keys.empty() && t <= keys.back().first) keys.back().second = v; // same time: last value wins
                        else keys.emplace_back(t, v);
                    }
                }
                auto& list = e.extensions.object[L"animations"];
                e.extensions.type = T::Object;
                list.type = T::Array;
                for (auto& [name, keys] : tracks) {
                    if (std::all_of(keys.begin(), keys.end(), [&](const auto& k) { return std::abs(k.second - keys.front().second) < 1e-6; })) continue;
                    if (keys.size() > 256) keys.resize(256);
                    J track; track.type = T::Object;
                    const auto set = [&](const wchar_t* field, J value) { track.object[field] = std::move(value); };
                    J text; text.type = T::String;
                    text.string = L"bj-" + std::to_wstring(index) + L"-" + name; set(L"id", text);
                    text.string = name; set(L"property", text);
                    J number; number.type = T::Number; number.number = duration; set(L"duration", number);
                    const int acc=keyframes.front().time>=0&&!destination[L"dst"].array.empty()?integer(destination[L"dst"].array.front()[L"acc"]):0;
                    if(acc>=1&&acc<=3){text.string=acc==1?L"ease-in":acc==2?L"ease-out":L"step";set(L"easing",text);}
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
            {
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
                auto& source = e.extensions.object[L"beatorajaId"]; // the skin's object id, for diagnostics
                source.type = T::String;
                source.string = id;
            }
            // Preserve the note object's position in destination order for both render paths.
            if (screen.playfield) e.afterPlayfield = true;
            if(callbacks.value||callbacks.timer||callbacks.spriteTimer||!callbacks.conditions.empty())e.lua=std::move(callbacks);
            e.beatoraja=std::move(visual);
            screen.elements.push_back(std::move(e));
            ++index;
        }
        // beatoraja draws the key list itself, so a key config skin (type 8) may have nothing of its own.
        if (screen.elements.empty() && !screen.playfield && !(target == ScreenKind::Select && type == 8)) detail::fail(ErrorCode::InvalidScreen, "destination", "No supported beatoraja elements were found");
        if (screen.playfield) for (auto& element : screen.elements)
            if (!element.afterPlayfield) element.afterPlayfield = false;
        // Play skins state how long the fail shutters (close, timer 3) and the clear fade (fadeout, timer 2)
        // run before the next scene; the host holds the result screen for that long.
        // Decide skins add scene (when timer 2 starts by itself) and input (when keys are accepted).
        for (const auto* field : {L"close", L"fadeout", L"scene", L"input"}) {
            const double ms = root[field].num(0);
            if (ms > 0 && std::isfinite(ms)) {
                std::wstring name = field; name[0] = static_cast<wchar_t>(std::towupper(name[0]));
                auto& value = screen.extensions.object[L"beatoraja" + name];
                value.type = T::Number; value.number = std::min(ms, 60000.);
            }
        }
        // BMZ BPM CHANGE PREVIEW: the skin asks for it with `bmzBpmChangePreview = {leadMs = ...}`; the host then
        // feeds 19061/19062, options 19064-19066 and timer 19068 for the change that is that close.
        if (const auto& preview = root[L"bmzBpmChangePreview"]; target == ScreenKind::Play && preview.type == T::Object) {
            const double lead = preview[L"leadMs"].num(2000);
            auto& value = screen.extensions.object[L"bmzBpmChangePreviewLeadMs"];
            value.type = T::Number; value.number = std::isfinite(lead) ? std::clamp(lead, 1., 60000.) : 2000.;
        }
        if (screen.extensions.type == T::Null && !screen.extensions.object.empty()) screen.extensions.type = T::Object;
        package.screens.emplace(target, std::move(screen));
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
