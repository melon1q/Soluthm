#pragma once

#include "InternetRanking.h"
#include <wincrypt.h>
#include <filesystem>
#pragma comment(lib, "crypt32.lib")

// The IR account kept with the player's settings, as beatoraja keeps one in its player config: the game
// signs in with it again at every start. The password is encrypted for this Windows user (DPAPI) and bound
// to its server and name, so editing either in the file does not send it anywhere else.
namespace bms::ir {

struct SavedAccount {
    std::wstring server, alias;
    std::wstring sealed; // the encrypted password; empty once signed out
};

namespace account_detail {
inline DATA_BLOB blob(void* data, std::size_t bytes) {
    return {static_cast<DWORD>(bytes), static_cast<BYTE*>(data)};
}
inline std::wstring read(const std::filesystem::path& file, const wchar_t* key) {
    std::array<wchar_t, 4096> value{};
    GetPrivateProfileStringW(L"InternetRanking", key, L"", value.data(), static_cast<DWORD>(value.size()), file.c_str());
    return value.data();
}
inline void write(const std::filesystem::path& file, const wchar_t* key, const wchar_t* value) {
    WritePrivateProfileStringW(L"InternetRanking", key, value, file.c_str());
}
} // namespace account_detail

// Base64 of the encrypted password, or empty when Windows cannot encrypt it.
inline std::wstring sealPassword(const std::wstring& server, const std::wstring& alias, std::wstring_view password) {
    auto binding = server + L'\n' + alias;
    auto entropy = account_detail::blob(binding.data(), binding.size() * sizeof(wchar_t));
    auto plain = account_detail::blob(const_cast<wchar_t*>(password.data()), password.size() * sizeof(wchar_t));
    DATA_BLOB sealed{};
    if (!CryptProtectData(&plain, L"Soluthm IR", &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &sealed))
        return {};
    constexpr DWORD format = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF;
    std::wstring text;
    DWORD length{};
    if (CryptBinaryToStringW(sealed.pbData, sealed.cbData, format, nullptr, &length)) {
        text.resize(length); // counts the terminator here, but not after the second call
        if (CryptBinaryToStringW(sealed.pbData, sealed.cbData, format, text.data(), &length)) text.resize(length);
        else text.clear();
    }
    LocalFree(sealed.pbData);
    return text;
}

// Empty for another Windows user or PC, a changed server or name, or no saved password.
inline std::wstring openPassword(const SavedAccount& account) {
    DWORD size{};
    if (account.sealed.empty() || !CryptStringToBinaryW(account.sealed.c_str(), 0, CRYPT_STRING_BASE64,
            nullptr, &size, nullptr, nullptr) || !size) return {};
    std::vector<BYTE> bytes(size);
    if (!CryptStringToBinaryW(account.sealed.c_str(), 0, CRYPT_STRING_BASE64, bytes.data(), &size, nullptr, nullptr))
        return {};
    auto binding = account.server + L'\n' + account.alias;
    auto entropy = account_detail::blob(binding.data(), binding.size() * sizeof(wchar_t));
    auto sealed = account_detail::blob(bytes.data(), size);
    DATA_BLOB plain{};
    if (!CryptUnprotectData(&sealed, nullptr, &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &plain))
        return {};
    std::wstring password(reinterpret_cast<const wchar_t*>(plain.pbData), plain.cbData / sizeof(wchar_t));
    SecureZeroMemory(plain.pbData, plain.cbData);
    LocalFree(plain.pbData);
    return password;
}

inline std::optional<SavedAccount> loadAccount(const std::filesystem::path& file) {
    if (file.empty()) return {};
    SavedAccount account{account_detail::read(file, L"LoginServer"), account_detail::read(file, L"Alias"),
        account_detail::read(file, L"Password")};
    if (account.server.empty() || !validAlias(account.alias)) return {};
    return account;
}

// Signing out keeps the name for the next sign-in, never the password.
inline void forgetPassword(const std::filesystem::path& file) {
    if (!file.empty()) account_detail::write(file, L"Password", nullptr);
}

// Replaces the saved account. One that could not be encrypted must not leave an earlier one signing in.
inline void saveAccount(const std::filesystem::path& file, const SavedAccount& account) {
    if (file.empty()) return;
    if (account.sealed.empty()) { forgetPassword(file); return; }
    account_detail::write(file, L"LoginServer", account.server.c_str());
    account_detail::write(file, L"Alias", account.alias.c_str());
    account_detail::write(file, L"Password", account.sealed.c_str());
}

} // namespace bms::ir
