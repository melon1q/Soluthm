#pragma once
#include <windows.h>
#include <cwctype>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace bms {
// One save pass over an INI file that writes only the values that differ from the file.
// Every WritePrivateProfileStringW call rewrites the whole file (about 5 ms each), so rewriting every
// setting stalled the select screen for hundreds of milliseconds per button press. Each section is read
// once per pass; nothing is kept between passes, so other writers of the same file are always seen.
class ProfileUpdate {
public:
    explicit ProfileUpdate(std::filesystem::path file) : file_(std::move(file)) {}
    // A null value removes the key. Returns false only when a needed write fails.
    bool write(const wchar_t* section, const wchar_t* key, const wchar_t* value) {
        auto& stored = read(section);
        const auto name = lower(key);
        const auto found = stored.find(name);
        if (value ? found != stored.end() && found->second == value : found == stored.end()) return true;
        if (!WritePrivateProfileStringW(section, key, value, file_.c_str())) return false;
        if (value) stored[name] = value;
        else stored.erase(name);
        ++writes_;
        return true;
    }
    int writes() const noexcept { return writes_; }

private:
    using Section = std::unordered_map<std::wstring, std::wstring>;
    static std::wstring lower(std::wstring text) { // INI keys ignore case.
        for (auto& c : text) c = static_cast<wchar_t>(std::towlower(c));
        return text;
    }
    Section& read(const wchar_t* section) {
        const auto [slot, added] = sections_.try_emplace(section);
        if (!added) return slot->second;
        std::vector<wchar_t> buffer(4096);
        DWORD length = 0;
        // size - 2 means the section did not fit.
        while ((length = GetPrivateProfileSectionW(section, buffer.data(), static_cast<DWORD>(buffer.size()),
                    file_.c_str())) == buffer.size() - 2 && buffer.size() < (1u << 20))
            buffer.resize(buffer.size() * 2);
        for (size_t at = 0; at < length;) {
            const std::wstring line(buffer.data() + at);
            at += line.size() + 1;
            const auto equals = line.find(L'=');
            // The first of two duplicate keys is the one Windows reads.
            if (equals != std::wstring::npos) slot->second.emplace(lower(line.substr(0, equals)), line.substr(equals + 1));
        }
        return slot->second;
    }
    std::filesystem::path file_;
    std::unordered_map<std::wstring, Section> sections_;
    int writes_{};
};
}
