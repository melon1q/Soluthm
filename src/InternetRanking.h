#pragma once

#include "ChartHash.h"
#include "ChartRules.h"
#include "JsonValue.h"
#include <windows.h>
#include <winhttp.h>
#include <algorithm>
#include <chrono>
#include <climits>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#pragma comment(lib, "winhttp.lib")

namespace bms::ir {
struct ChartKey {
    std::wstring id;
    int notes{};

    bool valid() const {
        return notes > 0 && notes <= 1'000'000 && id.size() == 64 &&
            id.find_first_not_of(L"0123456789abcdef") == std::wstring::npos;
    }
};

inline ChartKey chartKey(const Chart& chart, int notes) {
    ChartKey key{chart.sha256, notes};
    if (!key.valid() || chart.randomSelections.empty()) return key;
    std::string variant;
    variant.reserve(key.id.size());
    for (const wchar_t hex : key.id) variant.push_back(static_cast<char>(hex));
    for (const int selection : chart.randomSelections) variant += ":" + std::to_string(selection);
    key.id = detail::bcryptHexDigest(BCRYPT_SHA256_ALGORITHM, variant.data(), variant.size());
    return key;
}

struct Score { int ex{}, accuracy{}; };
struct Row { int rank{}; std::wstring alias; Score score; };
struct Reply {
    std::vector<Row> top;
    std::optional<Row> own;
    std::wstring error;
};

struct ServerAddress {
    std::wstring host, path;
    INTERNET_PORT port{};
    bool secure{};
};

inline std::optional<ServerAddress> parseAddress(const std::wstring& address) {
    const auto scheme = address.find(L"://");
    if (scheme == std::wstring::npos || address.find_first_of(L"?#\\\r\n\t ") != std::wstring::npos) return {};
    const auto authorityEnd = address.find(L'/', scheme + 3);
    if (address.find(L'@', scheme + 3) < authorityEnd) return {};
    URL_COMPONENTS parts{sizeof(parts)};
    parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwUserNameLength = parts.dwPasswordLength = DWORD(-1);
    if (!WinHttpCrackUrl(address.c_str(), 0, 0, &parts) || !parts.dwHostNameLength ||
        parts.dwUserNameLength || parts.dwPasswordLength) return {};
    ServerAddress server;
    server.host.assign(parts.lpszHostName, parts.dwHostNameLength);
    server.secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
    if (!server.secure && (parts.nScheme != INTERNET_SCHEME_HTTP ||
        (server.host != L"127.0.0.1" && _wcsicmp(server.host.c_str(), L"localhost") != 0))) return {};
    server.port = parts.nPort;
    if (parts.dwUrlPathLength) server.path.assign(parts.lpszUrlPath, parts.dwUrlPathLength);
    while (!server.path.empty() && server.path.back() == L'/') server.path.pop_back();
    return server;
}

inline bool validToken(std::wstring_view token) {
    return token.size() == 64 && token.find_first_not_of(L"0123456789abcdef") == std::wstring_view::npos;
}

inline std::optional<Row> parseRow(const JsonValue& value, int notes) {
    const double rank = value[L"rank"].num(-1);
    const double ex = value[L"ex_score"].num(-1);
    const double accuracy = value[L"accuracy_score"].num(-1);
    auto alias = value[L"alias"].str();
    if (rank < 1 || rank > INT_MAX || rank != std::floor(rank) ||
        ex < 0 || ex > 2 * notes || ex != std::floor(ex) ||
        accuracy < 0 || accuracy > 1'000'000 || accuracy != std::floor(accuracy) ||
        alias.empty() || alias.size() > 48 ||
        std::any_of(alias.begin(), alias.end(), [](wchar_t ch) { return ch < 32 || ch == 127; })) return {};
    return Row{static_cast<int>(rank), std::move(alias), {static_cast<int>(ex), static_cast<int>(accuracy)}};
}

inline std::wstring statusError(DWORD status) {
    if (status == 401) return L"참가 토큰을 확인하세요.";
    if (status == 404) return L"서버 주소와 Soluthm IR 서버 버전을 확인하세요.";
    if (status == 400) return L"서버에서 채보 또는 점수 형식을 거부했습니다.";
    return L"IR 서버 응답 오류 (HTTP " + std::to_wstring(status) + L").";
}

inline Reply request(const ServerAddress& server, const std::wstring& token,
        const ChartKey& chart, const std::optional<Score>& score) {
    const auto connectionError = [] {
        return Reply{{}, {}, L"IR 서버에 연결하지 못했습니다. 주소와 연결 상태를 확인하세요."};
    };
    const auto responseError = [] {
        return Reply{{}, {}, L"IR 서버 응답을 읽지 못했습니다."};
    };
    struct Handle {
        HINTERNET value{};
        ~Handle() { if (value) WinHttpCloseHandle(value); }
    };
    Handle session{WinHttpOpen(L"Soluthm-IR/1.0", server.secure ? WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY :
        WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.value || !WinHttpSetTimeouts(session.value, 3500, 3500, 3500, 5000)) return connectionError();
    Handle connection{WinHttpConnect(session.value, server.host.c_str(), server.port, 0)};
    if (!connection.value) return connectionError();
    const auto path = server.path + L"/v1/leaderboard/" + chart.id + L"/" + std::to_wstring(chart.notes);
    Handle http{WinHttpOpenRequest(connection.value, score ? L"POST" : L"GET", path.c_str(),
        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, server.secure ? WINHTTP_FLAG_SECURE : 0)};
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    if (!http.value || !WinHttpSetOption(http.value, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled)))
        return connectionError();

    auto headers = L"Accept: application/json\r\nAuthorization: Bearer " + token + L"\r\n";
    std::string body;
    if (score) {
        headers += L"Content-Type: application/json\r\n";
        body = "{\"ex_score\":" + std::to_string(score->ex) +
            ",\"accuracy_score\":" + std::to_string(score->accuracy) + "}";
    }
    const auto length = static_cast<DWORD>(body.size());
    if (!WinHttpSendRequest(http.value, headers.c_str(), DWORD(-1), body.empty() ? nullptr : body.data(), length, length, 0)
        || !WinHttpReceiveResponse(http.value, nullptr)) return connectionError();
    DWORD status{}, statusSize = sizeof(status);
    if (!WinHttpQueryHeaders(http.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX)) return responseError();
    if (status != 200) return Reply{{}, {}, statusError(status)};

    std::string bytes;
    char buffer[4096];
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    for (;;) {
        DWORD read{};
        if (std::chrono::steady_clock::now() > deadline) return responseError();
        if (!WinHttpReadData(http.value, buffer, sizeof(buffer), &read)) return responseError();
        if (!read) break;
        if (bytes.size() + read > sizeof(buffer) * 4) return responseError();
        bytes.append(buffer, read);
    }
    const auto size = static_cast<int>(bytes.size());
    const int chars = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), size, nullptr, 0);
    if (!chars) return responseError();
    std::wstring payload(static_cast<size_t>(chars), L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), size, payload.data(), chars))
        return responseError();
    try {
        const auto parsed = JsonReaderCpp(payload).read();
        const auto& top = parsed[L"top"];
        const auto& own = parsed[L"own"];
        if (top.type != JsonValue::Type::Array || top.array.size() > 20) return responseError();
        Reply reply;
        for (const auto& entry : top.array) {
            auto row = parseRow(entry, chart.notes);
            if (!row) return responseError();
            reply.top.push_back(std::move(*row));
        }
        if (own.type != JsonValue::Type::Null) {
            reply.own = parseRow(own, chart.notes);
            if (!reply.own) return responseError();
        }
        if (score && !reply.own) return responseError();
        return reply;
    } catch (const std::exception&) {
        return responseError();
    }
}
} // namespace bms::ir
