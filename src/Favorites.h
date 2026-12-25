#pragma once
// The player's favorite charts. A chart is remembered by its hash (SHA-256, or MD5 when only that is known),
// never by its place in the library or its path, so a favorite survives a rescan, a moved song folder and a
// library that is rebuilt in another order. The file is one key per line ("sha256:<hex>" or "md5:<hex>").
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

namespace bms {

class FavoriteSet {
public:
    // Both hashes are kept as they come (library metadata normally has both).
    static bool hasHash(const std::wstring& md5, const std::wstring& sha256) { return !key("md5:", md5).empty() || !key("sha256:", sha256).empty(); }

    bool contains(const std::wstring& md5, const std::wstring& sha256) const {
        const auto sha = key("sha256:", sha256), legacy = key("md5:", md5);
        return (!sha.empty() && keys_.count(sha) != 0) || (!legacy.empty() && keys_.count(legacy) != 0);
    }
    // Adds the chart, or removes it when it already is one (under either hash). True when it is a favorite now;
    // a chart with no hash is never added.
    bool toggle(const std::wstring& md5, const std::wstring& sha256) {
        const auto sha = key("sha256:", sha256), legacy = key("md5:", md5);
        if (contains(md5, sha256)) { keys_.erase(sha); keys_.erase(legacy); return false; }
        const auto& chosen = !sha.empty() ? sha : legacy;
        if (chosen.empty()) return false;
        keys_.insert(chosen);
        return true;
    }
    std::size_t size() const noexcept { return keys_.size(); }

    // A missing file is an empty set. Lines that are not a key are ignored. A file that is there but cannot be read
    // (another program holds it) leaves the set unread: it is not saved until a load works, or the file would be lost.
    bool load(const std::filesystem::path& file) {
        keys_.clear();
        unread_ = false;
        std::ifstream in(file, std::ios::binary);
        if (!in) {
            std::error_code error;
            unread_ = std::filesystem::status(file, error).type() != std::filesystem::file_type::not_found;
            return false;
        }
        std::string line;
        while (std::getline(in, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            if (valid(line)) keys_.insert(line);
        }
        unread_ = in.bad();
        return !unread_;
    }
    bool unread() const noexcept { return unread_; }
    // Written beside the file and moved over it, so a failed write keeps the old list.
    bool save(const std::filesystem::path& file) const {
        if (unread_) return false;
        std::error_code error;
        if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), error);
        auto temporary = file;
        temporary += L".tmp";
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        for (const auto& item : keys_) out << item << "\n";
        out.close();
        if (out) {
            std::filesystem::rename(temporary, file, error);
            if (!error) return true;
        }
        std::filesystem::remove(temporary, error);
        return false;
    }

    // "<prefix><lower-case hex>", or empty for no hash or text that is not hexadecimal. Song memos
    // (SongMemo.h) remember charts by the same keys.
    static std::string key(const char* prefix, const std::wstring& hash) {
        if (hash.empty()) return {};
        std::string text(prefix);
        for (const wchar_t ch : hash) {
            if (ch > 127 || !std::isxdigit(static_cast<unsigned char>(ch))) return {};
            text.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
        }
        return text;
    }
    // Whether the text is one of those keys.
    static bool valid(const std::string& line) {
        const auto body = line.rfind("sha256:", 0) == 0 ? line.substr(7) : line.rfind("md5:", 0) == 0 ? line.substr(4) : std::string{};
        return !body.empty() && std::all_of(body.begin(), body.end(), [](char ch) { return std::isxdigit(static_cast<unsigned char>(ch)) != 0; });
    }

private:
    std::set<std::string> keys_;
    bool unread_ = false;
};

} // namespace bms
