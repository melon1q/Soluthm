#pragma once
// The player's own notes about songs. A song is all of its charts: a memo keeps the chart keys the song had
// when it was posted (FavoriteSet's "sha256:<hex>" / "md5:<hex>") and shows on any song that still has one of
// them, so it survives a rescan, a moved folder and an added or replaced difficulty.
// The file is UTF-8, one memo per line: "<YYYY-MM-DD HH:MM:SS> TAB <key,key,...> TAB <text>", with line breaks,
// tabs and backslashes of the text written as \n, \t and \\. The text is the player's and cannot be rebuilt,
// so the file is replaced in one step, never over a file that could not be read, and unknown lines are kept.
#include "Favorites.h"
#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace bms {

struct SongMemo {
    std::uint64_t id{};            // for this run only: what remove() takes
    std::string time;              // local "YYYY-MM-DD HH:MM:SS"
    std::vector<std::string> keys; // the song's chart keys when it was posted
    std::wstring text;             // lines end with '\n'
};

class SongMemoStore {
public:
    static constexpr std::size_t maxTextLength = 4000;
    static constexpr std::size_t maxMemos = 5000;
    static constexpr std::size_t maxKeys = 32; // charts of one song
    static constexpr std::size_t maxFileBytes = 4u << 20;

    enum class Result { Saved, Empty, NoChart, TooLong, Full, Unreadable, WriteFailed };

    // A missing file is an empty store. False when the file is there but cannot be taken in: nothing is
    // written over it then, and the next load() tries again.
    bool load(const std::filesystem::path& file) {
        file_ = file;
        memos_.clear();
        unknown_.clear();
        readable_ = false;
        ++revision_;
        std::error_code error;
        const bool exists = std::filesystem::exists(file, error);
        if (error) return false;
        if (!exists) return readable_ = true;
        const auto size = std::filesystem::file_size(file, error);
        if (error || size > maxFileBytes) return false;
        std::ifstream in(file, std::ios::binary);
        if (!in) return false;
        std::string bytes(static_cast<std::size_t>(size), '\0');
        if (size && !in.read(bytes.data(), static_cast<std::streamsize>(size))) return false;
        if (bytes.starts_with("\xEF\xBB\xBF")) bytes.erase(0, 3); // an editor may add it
        for (std::size_t start = 0; start < bytes.size();) {
            auto end = bytes.find('\n', start);
            if (end == std::string::npos) end = bytes.size();
            std::string_view line(bytes.data() + start, end - start);
            start = end + 1;
            if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
            if (line.empty()) continue;
            SongMemo memo;
            if (parse(line, memo)) {
                memo.id = ++lastId_;
                memos_.push_back(std::move(memo));
            } else {
                unknown_.emplace_back(line);
            }
        }
        return readable_ = true;
    }
    bool readable() const noexcept { return readable_; }
    std::size_t size() const noexcept { return memos_.size(); }
    // Changes with every load, post and removal, so a reader can keep what it found.
    std::uint64_t revision() const noexcept { return revision_; }

    // Keys past maxKeys are dropped, so the chart the player is on goes first.
    Result post(const std::vector<std::string>& keys, const std::string& time, const std::wstring& text) {
        if (!readable_) return Result::Unreadable;
        SongMemo memo;
        memo.time = time;
        memo.text = tidy(text);
        for (const auto& key : keys)
            if (memo.keys.size() < maxKeys && FavoriteSet::valid(key)
                && std::find(memo.keys.begin(), memo.keys.end(), key) == memo.keys.end()) memo.keys.push_back(key);
        if (memo.text.empty()) return Result::Empty;
        if (memo.keys.empty()) return Result::NoChart;
        if (memo.text.size() > maxTextLength) return Result::TooLong;
        if (memos_.size() >= maxMemos) return Result::Full;
        memo.id = ++lastId_;
        memos_.push_back(std::move(memo));
        ++revision_;
        const auto result = save();
        if (result != Result::Saved) memos_.pop_back();
        return result;
    }
    Result remove(std::uint64_t id) {
        if (!readable_) return Result::Unreadable;
        const auto found = std::find_if(memos_.begin(), memos_.end(), [id](const SongMemo& memo) { return memo.id == id; });
        if (found == memos_.end()) return Result::Saved; // already gone
        const auto at = found - memos_.begin();
        auto removed = std::move(*found);
        memos_.erase(found);
        ++revision_;
        const auto result = save();
        if (result != Result::Saved) memos_.insert(memos_.begin() + at, std::move(removed));
        return result;
    }
    // The memos of the song with any of these chart keys, newest first. Valid until the store changes.
    std::vector<const SongMemo*> find(const std::set<std::string>& keys) const {
        std::vector<const SongMemo*> found;
        // Backwards, so that of two memos of the same second the later post comes first.
        for (auto memo = memos_.rbegin(); memo != memos_.rend(); ++memo)
            if (std::any_of(memo->keys.begin(), memo->keys.end(), [&keys](const std::string& key) { return keys.count(key) != 0; }))
                found.push_back(&*memo);
        std::stable_sort(found.begin(), found.end(), [](const SongMemo* a, const SongMemo* b) { return a->time > b->time; });
        return found;
    }

private:
    // One kind of line break, no blank lines around the text, nothing but spaces counts as nothing.
    static std::wstring tidy(const std::wstring& text) {
        std::wstring result;
        result.reserve(text.size());
        for (const wchar_t ch : text) if (ch != L'\r' && ch != L'\0') result.push_back(ch);
        while (!result.empty() && (result.back() == L'\n' || result.back() == L' ' || result.back() == L'\t')) result.pop_back();
        result.erase(0, std::min(result.find_first_not_of(L'\n'), result.size()));
        return result;
    }
    static std::wstring fromUtf8(std::string_view text) {
        if (text.empty()) return {};
        const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
        std::wstring result(static_cast<std::size_t>(std::max(0, size)), L'\0');
        if (size > 0) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), result.data(), size);
        return result;
    }
    static std::string toUtf8(const std::wstring& text) {
        if (text.empty()) return {};
        const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
        std::string result(static_cast<std::size_t>(std::max(0, size)), '\0');
        if (size > 0) WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size, nullptr, nullptr);
        return result;
    }
    static bool parse(std::string_view line, SongMemo& memo) {
        const auto first = line.find('\t');
        const auto second = first == std::string_view::npos ? first : line.find('\t', first + 1);
        if (second == std::string_view::npos || first != 19) return false;
        memo.time = line.substr(0, first);
        constexpr std::string_view shape = "0000-00-00 00:00:00";
        for (std::size_t i = 0; i < shape.size(); ++i)
            if (shape[i] == '0' ? memo.time[i] < '0' || memo.time[i] > '9' : memo.time[i] != shape[i]) return false;
        auto keys = line.substr(first + 1, second - first - 1);
        while (!keys.empty()) {
            const auto comma = keys.find(',');
            std::string key(keys.substr(0, comma));
            if (!FavoriteSet::valid(key)) return false;
            memo.keys.push_back(std::move(key));
            keys.remove_prefix(comma == std::string_view::npos ? keys.size() : comma + 1);
        }
        std::string text;
        for (std::size_t i = second + 1; i < line.size(); ++i) {
            char ch = line[i];
            if (ch == '\\') {
                if (++i == line.size()) return false;
                if (line[i] == 'n') ch = '\n';
                else if (line[i] == 't') ch = '\t';
                else if (line[i] == '\\') ch = '\\';
                else return false;
            }
            text.push_back(ch);
        }
        memo.text = fromUtf8(text);
        return !memo.keys.empty() && !memo.text.empty();
    }
    static std::string line(const SongMemo& memo) {
        std::string result = memo.time + '\t';
        for (std::size_t i = 0; i < memo.keys.size(); ++i) { if (i) result += ','; result += memo.keys[i]; }
        result += '\t';
        for (const char ch : toUtf8(memo.text)) {
            if (ch == '\n') result += "\\n";
            else if (ch == '\t') result += "\\t";
            else if (ch == '\\') result += "\\\\";
            else result += ch;
        }
        return result;
    }
    Result save() const {
        std::string bytes;
        for (const auto& memo : memos_) bytes += line(memo) + '\n';
        for (const auto& kept : unknown_) bytes += kept + '\n';
        if (bytes.size() > maxFileBytes) return Result::Full;
        std::error_code error;
        if (file_.has_parent_path()) std::filesystem::create_directories(file_.parent_path(), error);
        auto temporary = file_;
        temporary += L".tmp";
        {
            std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
            out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            out.close();
            if (!out) { std::filesystem::remove(temporary, error); return Result::WriteFailed; }
        }
        if (MoveFileExW(temporary.c_str(), file_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return Result::Saved;
        std::filesystem::remove(temporary, error);
        return Result::WriteFailed;
    }

    std::filesystem::path file_;
    std::vector<SongMemo> memos_;      // in the order they were posted
    std::uint64_t revision_{};
    std::vector<std::string> unknown_; // lines that are not a memo, written back as they are
    std::uint64_t lastId_{};
    bool readable_{};
};

} // namespace bms
