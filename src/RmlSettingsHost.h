#pragma once
#include <windows.h>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace bms::ui {
class RmlSettingsHost {
public:
    using Change = std::function<void(const std::string&, const std::string&)>;
    struct Metrics { unsigned frames{}; double renderMilliseconds{}; };
    RmlSettingsHost();
    ~RmlSettingsHost();
    bool open(HWND owner, const std::filesystem::path& document, Change change = {}, bool visible = true);
    void close();
    HWND window() const noexcept;
    bool owns(HWND window) const noexcept;
    bool focus(const std::string& id);
    std::string focused() const;
    RECT bounds(const std::string& id) const;
    std::string value(const std::string& id) const;
    Metrics metrics() const noexcept;
    const std::wstring& error() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::wstring error_;
};
}
