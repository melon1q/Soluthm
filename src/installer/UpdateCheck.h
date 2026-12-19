#pragma once
// Which release to update to, and whether the downloaded file is the one the release lists.
// No downloading here; Maintenance.cpp fetches with bms::table::httpGet.
#include "JsonValue.h"
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>
#pragma comment(lib, "bcrypt.lib")

namespace soluthm::update {
// Every release so far is marked pre-release, which /releases/latest leaves out.
inline constexpr wchar_t releasesUrl[] = L"https://api.github.com/repos/melon1q/Soluthm/releases?per_page=30";
inline constexpr wchar_t downloadPrefix[] = L"https://github.com/melon1q/Soluthm/releases/download/";

struct Version {
    unsigned major{}, minor{}, patch{}, revision{};
    std::vector<std::wstring> pre; // "beta.1"; empty for a final release
};
inline bool digits(const std::wstring& text) {
    return !text.empty() && text.size() <= 9 && std::all_of(text.begin(), text.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; });
}
// "v1.2.3", "1.2.3-beta.1" or "1.2.3.4-beta". An omitted revision is zero.
inline std::optional<Version> parseVersion(std::wstring text) {
    if (!text.empty() && (text[0] == L'v' || text[0] == L'V')) text.erase(0, 1);
    if (const auto build = text.find(L'+'); build != text.npos) text.resize(build);
    const auto dash = text.find(L'-');
    const auto split = [](const std::wstring& value) {
        std::vector<std::wstring> parts;
        for (std::size_t begin = 0;;) {
            const auto dot = value.find(L'.', begin);
            parts.push_back(value.substr(begin, dot == value.npos ? value.npos : dot - begin));
            if (dot == value.npos) return parts;
            begin = dot + 1;
        }
    };
    const auto core = split(text.substr(0, dash));
    if ((core.size() != 3 && core.size() != 4) || !std::all_of(core.begin(), core.end(), digits)) return std::nullopt;
    Version version{unsigned(std::stoul(core[0])), unsigned(std::stoul(core[1])), unsigned(std::stoul(core[2])),
        core.size() == 4 ? unsigned(std::stoul(core[3])) : 0, {}};
    if (dash != text.npos) {
        version.pre = split(text.substr(dash + 1));
        if (std::any_of(version.pre.begin(), version.pre.end(), [](const auto& part) { return part.empty(); })) return std::nullopt;
    }
    return version;
}
// Semantic version order: a pre-release comes before its release.
inline bool newer(const Version& a, const Version& b) {
    if (a.major != b.major) return a.major > b.major;
    if (a.minor != b.minor) return a.minor > b.minor;
    if (a.patch != b.patch) return a.patch > b.patch;
    if (a.revision != b.revision) return a.revision > b.revision;
    if (a.pre.empty() || b.pre.empty()) return a.pre.empty() && !b.pre.empty();
    for (std::size_t i = 0; i < a.pre.size() && i < b.pre.size(); ++i) {
        if (a.pre[i] == b.pre[i]) continue;
        const bool x = digits(a.pre[i]), y = digits(b.pre[i]);
        if (x && y) return std::stoul(a.pre[i]) > std::stoul(b.pre[i]);
        if (x != y) return y; // words come after numbers
        return a.pre[i] > b.pre[i];
    }
    return a.pre.size() > b.pre.size();
}

struct Release {
    std::wstring version, url, sha256;
    std::uint64_t size{};
};
inline bool hexDigest(const std::wstring& text) {
    return text.size() == 64 && std::all_of(text.begin(), text.end(), [](wchar_t c) { return std::iswxdigit(c) != 0; });
}
// The highest release above `current` that has a setup exe with a SHA-256 digest, downloadable from
// this repository. Throws on text that is not the release list.
inline std::optional<Release> pickRelease(const std::wstring& json, const std::wstring& current) {
    const auto installed = parseVersion(current);
    const auto root = bms::JsonReader(json).read();
    if (root.type != bms::JsonValue::Type::Array) throw std::runtime_error("not a release list");
    std::optional<Release> best;
    Version bestVersion;
    if (!installed) return best;
    for (const auto& release : root.array) {
        if (release[L"draft"].boolean) continue;
        const auto version = parseVersion(release[L"tag_name"].str());
        if (!version || !newer(*version, *installed) || (best && !newer(*version, bestVersion))) continue;
        for (const auto& asset : release[L"assets"].array) {
            const auto name = asset[L"name"].str(), url = asset[L"browser_download_url"].str();
            auto digest = asset[L"digest"].str();
            if (!name.starts_with(L"SoluthmSetup-") || !name.ends_with(L".exe") || !url.starts_with(downloadPrefix) ||
                !digest.starts_with(L"sha256:")) continue;
            digest.erase(0, 7);
            if (!hexDigest(digest)) continue;
            auto tag = release[L"tag_name"].str();
            if (tag.starts_with(L"v")) tag.erase(0, 1);
            best = Release{tag, url, digest, std::uint64_t(asset[L"size"].num())};
            bestVersion = *version;
            break;
        }
    }
    return best;
}

inline std::wstring sha256Hex(const void* data, std::size_t size) {
    BCRYPT_ALG_HANDLE algorithm{};
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0) return {};
    unsigned char digest[32]{};
    const bool ok = BCryptHash(algorithm, nullptr, 0, static_cast<PUCHAR>(const_cast<void*>(data)), ULONG(size), digest, sizeof(digest)) >= 0;
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (!ok) return {};
    std::wstring out;
    for (const auto byte : digest) { out += L"0123456789abcdef"[byte >> 4]; out += L"0123456789abcdef"[byte & 15]; }
    return out;
}
// The downloaded bytes are the file the release lists.
inline bool matches(const std::string& body, const Release& release) {
    if (release.size && body.size() != release.size) return false;
    const auto actual = sha256Hex(body.data(), body.size());
    return !actual.empty() && _wcsicmp(actual.c_str(), release.sha256.c_str()) == 0;
}
} // namespace soluthm::update
