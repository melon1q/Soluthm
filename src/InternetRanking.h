#pragma once

#include "ChartHash.h"
#include "ChartRules.h"
#include "JsonValue.h"
#include <windows.h>
#include <winhttp.h>
#include <algorithm>
#include <array>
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

struct Score {
    int ex{}, accuracy{}, lamp{}, combo{};
    std::array<int64_t, 5> units{};
    std::wstring attempt;
};
struct Row { int rank{}; std::wstring alias; Score score; };
struct Reply {
    std::vector<Row> top;
    std::optional<Row> own;
    std::wstring error;
    std::wstring token;
    std::vector<std::wstring> details;
    ChartKey targetChart;
    std::optional<int> targetEx;
    bool registered{}; // the chart was registered on the way
};

inline std::wstring newAttempt() {
    std::array<unsigned char, 16> bytes{};
    if (!BCRYPT_SUCCESS(BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()),
            BCRYPT_USE_SYSTEM_PREFERRED_RNG))) return {};
    std::wstring result;
    constexpr wchar_t digits[] = L"0123456789abcdef";
    for (auto byte : bytes) {
        result += digits[byte >> 4];
        result += digits[byte & 15];
    }
    return result;
}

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

inline bool validAlias(std::wstring_view alias) {
    return alias.size() >= 3 && alias.size() <= 24 &&
        alias.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789_") == std::wstring_view::npos;
}

inline std::string accountBody(std::wstring_view alias, std::wstring_view password) {
    constexpr char hex[] = "0123456789abcdef";
    std::string body = "{\"alias\":\"";
    for (const auto ch : alias) body += static_cast<char>(ch);
    body += "\",\"password\":\"";
    for (unsigned ch : password) {
        body += "\\u";
        for (int shift : {12, 8, 4, 0}) body += hex[(ch >> shift) & 15];
    }
    return body + "\"}";
}

inline std::wstring lampText(int lamp) {
    constexpr const wchar_t* names[] = {L"-", L"FAIL", L"ASSIST", L"EASY", L"NORMAL",
        L"HARD", L"EX HARD", L"FULL COMBO", L"PERFECT"};
    return lamp >= 0 && lamp < static_cast<int>(std::size(names)) ? names[lamp] : L"-";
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
    const double lamp = value[L"lamp"].num(), combo = value[L"combo"].num();
    if (lamp < 0 || lamp > 8 || lamp != std::floor(lamp) ||
        combo < 0 || combo > 10'000'000 || combo != std::floor(combo)) return {};
    return Row{static_cast<int>(rank), std::move(alias),
        {static_cast<int>(ex), static_cast<int>(accuracy), static_cast<int>(lamp), static_cast<int>(combo)}};
}

// The server's own words for why a chart cannot be registered on its own; everything else follows the status.
inline std::wstring statusError(DWORD status, std::string_view code = {}) {
    if (code == "chart_unknown") return L"BMS-IR과 BMS Search에도 없는 채보라 자동 등록할 수 없습니다. 운영자에게 등록을 요청하세요.";
    if (code == "notes_mismatch") return L"BMS-IR·BMS Search의 노트 수와 달라 자동 등록할 수 없습니다. 운영자에게 등록을 요청하세요.";
    if (code == "notes_conflict") return L"서버에 등록된 노트 수와 달라 등록할 수 없습니다.";
    if (code == "chart_too_large") return L"채보 파일이 커서 자동 등록할 수 없습니다. 운영자에게 등록을 요청하세요.";
    if (code == "file_mismatch") return L"채보 파일이 플레이한 파일과 다릅니다.";
    if (code == "retry_later") return L"BMS-IR과 BMS Search에서 채보 정보를 확인하지 못했습니다. 잠시 후 다시 시도하세요.";
    if (code == "quota_exceeded") return L"오늘 자동 등록 한도에 도달했습니다. 내일 다시 시도하세요.";
    if (code == "auto_registration_unavailable") return L"서버가 자동 등록을 쓸 수 없는 상태입니다. 운영자에게 등록을 요청하세요.";
    if (status == 401) return L"로그인 정보 또는 세션 만료를 확인하세요.";
    if (status == 404) return L"서버 주소와 Soluthm IR 서버 버전을 확인하세요.";
    if (status == 400) return L"서버에서 채보 또는 점수 형식을 거부했습니다.";
    if (status == 422) return L"운영자가 이 채보를 IR에 등록해야 합니다.";
    if (status == 429) return L"요청 횟수 제한에 도달했습니다. 잠시 후 다시 시도하세요.";
    if (status == 409) return L"이미 사용 중인 이름이거나 등록 제한에 도달했습니다.";
    return L"IR 서버 응답 오류 (HTTP " + std::to_wstring(status) + L").";
}

// The reason a server gave for refusing a request: the "error" word of its JSON answer.
inline std::string errorCode(const std::string& bytes) {
    constexpr std::string_view key = "\"error\":\"";
    const auto start = bytes.find(key);
    if (start == std::string::npos) return {};
    const auto end = bytes.find('"', start + key.size());
    if (end == std::string::npos || end - start - key.size() > 40) return {};
    auto code = bytes.substr(start + key.size(), end - start - key.size());
    const bool word = std::all_of(code.begin(), code.end(), [](char ch) { return (ch >= 'a' && ch <= 'z') || ch == '_'; });
    return word ? code : std::string{};
}

inline JsonValue requestJson(const ServerAddress& server, const std::wstring& token,
        const std::wstring& route, const wchar_t* method, std::string body = {},
        const wchar_t* contentType = L"application/json") {
    const auto connectionError = [] { return std::wstring(L"IR 서버에 연결하지 못했습니다."); };
    const auto responseError = [] { return std::wstring(L"IR 서버 응답을 읽지 못했습니다."); };
    struct Handle {
        HINTERNET value{};
        ~Handle() { if (value) WinHttpCloseHandle(value); }
    };
    Handle session{WinHttpOpen(L"Soluthm-IR/1.0", server.secure ? WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY :
        WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0)};
    if (!session.value || !WinHttpSetTimeouts(session.value, 3500, 3500, 3500, 5000)) throw connectionError();
    Handle connection{WinHttpConnect(session.value, server.host.c_str(), server.port, 0)};
    if (!connection.value) throw connectionError();
    const auto path = server.path + route;
    Handle http{WinHttpOpenRequest(connection.value, method, path.c_str(),
        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, server.secure ? WINHTTP_FLAG_SECURE : 0)};
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    if (!http.value || !WinHttpSetOption(http.value, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled)))
        throw connectionError();

    std::wstring headers = L"Accept: application/json\r\n";
    if (!token.empty()) headers += L"Authorization: Bearer " + token + L"\r\n";
    if (!body.empty()) headers += std::wstring(L"Content-Type: ") + contentType + L"\r\n";
    const auto length = static_cast<DWORD>(body.size());
    if (!WinHttpSendRequest(http.value, headers.c_str(), DWORD(-1), body.empty() ? nullptr : body.data(), length, length, 0)
        || !WinHttpReceiveResponse(http.value, nullptr)) throw connectionError();
    DWORD status{}, statusSize = sizeof(status);
    if (!WinHttpQueryHeaders(http.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX)) throw responseError();

    std::string bytes;
    char buffer[4096];
    bool complete = true;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
    for (;;) {
        DWORD read{};
        if (std::chrono::steady_clock::now() > deadline || !WinHttpReadData(http.value, buffer, sizeof(buffer), &read) ||
                bytes.size() + read > sizeof(buffer) * 4) { complete = false; break; }
        if (!read) break;
        bytes.append(buffer, read);
    }
    if (status != 200) throw statusError(status, complete ? errorCode(bytes) : std::string{});
    if (!complete) throw responseError();
    const auto size = static_cast<int>(bytes.size());
    const int chars = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), size, nullptr, 0);
    if (!chars) throw responseError();
    std::wstring payload(static_cast<size_t>(chars), L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), size, payload.data(), chars))
        throw responseError();
    return JsonReaderCpp(payload).read();
}

inline Reply request(const ServerAddress& server, const std::wstring& token,
        const ChartKey& chart, const std::optional<Score>& score, bool legacy) {
    std::string body;
    if (score) {
        body = "{\"ex_score\":" + std::to_string(score->ex) +
            ",\"accuracy_score\":" + std::to_string(score->accuracy);
        if (!legacy) {
            body += ",\"lamp\":" + std::to_string(score->lamp) + ",\"combo\":" + std::to_string(score->combo) +
                ",\"attempt\":\"";
            for (const auto ch : score->attempt) body += static_cast<char>(ch);
            body += "\",\"units\":[";
            for (size_t i = 0; i < score->units.size(); ++i) {
                if (i) body += ',';
                body += std::to_string(score->units[i]);
            }
            body += ']';
        }
        body += '}';
    }
    const auto responseError = [] { return Reply{{}, {}, L"IR 서버 응답을 읽지 못했습니다."}; };
    try {
        const auto route = std::wstring(legacy ? L"/v1/leaderboard/" : L"/v2/leaderboard/") +
            chart.id + L"/" + std::to_wstring(chart.notes);
        const auto parsed = requestJson(server, token, route, score ? L"POST" : L"GET", std::move(body));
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
    } catch (const std::wstring& error) {
        return Reply{{}, {}, error};
    } catch (const std::exception&) {
        return responseError();
    }
}

// Asks the server to register a chart it does not know: it hashes these exact bytes itself and has BMS-IR confirm
// the note count. Returns what to tell the player, empty once the chart is registered.
inline std::wstring registerChart(const ServerAddress& server, const std::wstring& token,
        const ChartKey& chart, std::string bytes) {
    try {
        const auto route = L"/v2/charts/" + chart.id + L"/" + std::to_wstring(chart.notes);
        const auto answer = requestJson(server, token, route, L"PUT", std::move(bytes), L"application/octet-stream");
        if (answer[L"registered"].type == JsonValue::Type::Boolean && answer[L"registered"].boolean) return {};
        return L"IR 서버 응답을 읽지 못했습니다.";
    } catch (const std::wstring& error) {
        return error;
    } catch (const std::exception&) {
        return L"IR 서버 응답을 읽지 못했습니다.";
    }
}
} // namespace bms::ir
