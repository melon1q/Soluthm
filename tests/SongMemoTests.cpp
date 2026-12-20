// Song memos: what is kept of a post, which song shows it, and a file that never loses what was written.
#include "SongMemo.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { ++failures; std::cerr << "FAIL: " << what << "\n"; }
}
std::string bytesOf(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
const std::string normal = "sha256:" + std::string(64, 'a'), another = "sha256:" + std::string(64, 'b'),
    other = "md5:" + std::string(32, 'c');
} // namespace

int main() {
    using Store = bms::SongMemoStore;
    using Result = Store::Result;
    const auto folder = std::filesystem::temp_directory_path() / L"soluthm-song-memo-test";
    std::filesystem::remove_all(folder);
    const auto file = folder / L"song-memos.txt";

    Store store;
    check(store.post({normal}, "2026-01-01 00:00:00", L"text") == Result::Unreadable, "nothing is posted before a load");
    check(store.load(file) && store.readable() && store.size() == 0, "a missing file is an empty store");
    check(store.post({normal}, "2026-01-01 00:00:00", L" \r\n\t ") == Result::Empty, "blank input is no memo");
    check(store.post({"junk"}, "2026-01-01 00:00:00", L"text") == Result::NoChart, "a memo needs a chart");
    check(store.post({normal}, "2026-01-01 00:00:00", std::wstring(Store::maxTextLength + 1, L'x')) == Result::TooLong, "too long");
    check(!std::filesystem::exists(file), "refused posts write nothing");

    const std::wstring written = L"\r\n첫 줄 \\n 은 글자\r\n\t둘째 줄 😀\r\n\r\n";
    const std::wstring kept = L"첫 줄 \\n 은 글자\n\t둘째 줄 😀";
    check(store.post({normal, another, normal}, "2026-12-20 10:00:00", written) == Result::Saved, "posted");
    check(store.post({other}, "2026-12-21 10:00:00", L"another song") == Result::Saved, "posted to another song");
    check(store.post({another}, "2026-12-19 10:00:00", L"older") == Result::Saved, "posted out of order");
    check(store.post({normal}, "2026-12-20 10:00:00", L"same second, later") == Result::Saved, "posted in the same second");

    Store loaded;
    check(loaded.load(file) && loaded.size() == 4, "loaded back");
    auto memos = loaded.find({normal, another});
    check(memos.size() == 3 && memos[0]->text == L"same second, later" && memos[1]->text == kept && memos[2]->text == L"older",
        "newest first, any chart of the song, text as it was written");
    check(memos.size() == 3 && memos[1]->keys.size() == 2 && memos[1]->time == "2026-12-20 10:00:00", "keys once each, and the time");
    check(loaded.find({}).empty() && loaded.find({"md5:" + std::string(32, 'd')}).empty(), "other songs show nothing");

    check(memos.size() == 3 && loaded.remove(memos[1]->id) == Result::Saved && loaded.size() == 3, "removed");
    Store again;
    check(again.load(file) && again.find({normal, another}).size() == 2 && again.find({other}).size() == 1, "the removal was saved");

    { std::ofstream out(file, std::ios::binary | std::ios::app); out << "not a memo\r\n"; }
    check(again.load(file) && again.size() == 3, "an unknown line is not a memo");
    check(again.post({normal}, "2026-12-22 10:00:00", L"after") == Result::Saved, "posted beside it");
    check(bytesOf(file).find("not a memo\n") != std::string::npos, "and it is still in the file");

    { std::ofstream out(file, std::ios::binary | std::ios::trunc); out << std::string(Store::maxFileBytes + 1, 'x'); }
    Store blocked;
    check(!blocked.load(file) && !blocked.readable(), "an oversized file is not taken in");
    check(blocked.post({normal}, "2026-12-22 10:00:00", L"text") == Result::Unreadable && blocked.remove(1) == Result::Unreadable
        && std::filesystem::file_size(file) == Store::maxFileBytes + 1, "and is never written over");

    std::filesystem::remove_all(folder);
    if (failures == 0) std::cout << "BmsSongMemoTests passed\n";
    return failures == 0 ? 0 : 1;
}
