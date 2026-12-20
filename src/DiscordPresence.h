#pragma once

#include "JsonValue.h"
#include <windows.h>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <thread>

namespace soluthm {
namespace discord_presence {

inline constexpr std::size_t textLimit = 128;

inline std::string quotedTitle(std::wstring_view title) {
    std::array<char, textLimit * 3> encoded{};
    const int length = WideCharToMultiByte(CP_UTF8, 0, title.data(), static_cast<int>(title.size()),
        encoded.data(), static_cast<int>(encoded.size()), nullptr, nullptr);
    std::string_view utf8(encoded.data(), length);
    if (utf8.size() > textLimit) {
        auto end = textLimit;
        while ((static_cast<unsigned char>(utf8[end]) & 0xc0) == 0x80) --end;
        utf8 = utf8.substr(0, end);
    }
    std::string quoted = "\"";
    for (const char ch : utf8) {
        if (static_cast<unsigned char>(ch) < 32) { quoted += ' '; continue; }
        if (ch == '"' || ch == '\\') quoted += '\\';
        quoted += ch;
    }
    return quoted + '"';
}

struct Activity {
    std::string_view scene; // static text owned by the player loop
    std::wstring title;
};

// Discord's Windows RPC uses a little-endian opcode and payload length, followed by UTF-8 JSON.
class Pipe {
public:
    Pipe() = default;
    Pipe(const Pipe&) = delete;
    Pipe& operator=(const Pipe&) = delete;
    ~Pipe() { close(); if (event_) CloseHandle(event_); }

    bool connect() {
        if (!event_) event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!event_) return false;
        wchar_t name[] = LR"(\\.\pipe\discord-ipc-0)";
        for (auto& suffix = name[std::size(name) - 2]; suffix <= L'9'; ++suffix) {
            handle_ = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
            if (handle_ != INVALID_HANDLE_VALUE) return true;
        }
        return false;
    }

    void close() {
        if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_);
        handle_ = INVALID_HANDLE_VALUE;
        headerPending_ = true;
    }

    bool send(std::uint32_t opcode, std::string_view payload) {
        const std::uint32_t header[]{opcode, static_cast<std::uint32_t>(payload.size())};
        std::string frame(reinterpret_cast<const char*>(header), sizeof header);
        frame.append(payload);
        return transfer(frame.data(), static_cast<DWORD>(frame.size()), true);
    }

    bool poll(bool& ready) {
        DWORD available{};
        if (!PeekNamedPipe(handle_, nullptr, 0, nullptr, &available, nullptr)) return false;
        if (headerPending_) {
            if (available < sizeof header_) return true;
            if (!transfer(header_.data(), sizeof header_, false)) return false;
            available -= sizeof header_;
            headerPending_ = false;
        }
        const auto [opcode, size] = header_;
        if (opcode == 2 || size > 64 * 1024) return false;
        if (available < size) return true;
        std::string payload(size, '\0');
        if (size && !transfer(payload.data(), size, false)) return false;
        headerPending_ = true;
        if (opcode == 3) return send(4, payload);
        if (opcode != 1 || ready) return true;
        const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, payload.data(),
            static_cast<int>(payload.size()), nullptr, 0);
        if (!length) return false;
        std::wstring json(length, L'\0');
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, payload.data(), static_cast<int>(payload.size()),
            json.data(), length);
        const auto response = bms::JsonReaderCpp(json).read();
        ready = response[L"cmd"].string == L"DISPATCH" && response[L"evt"].string == L"READY";
        return response[L"evt"].string != L"ERROR";
    }

    bool setActivity(const Activity* activity, std::uint64_t nonce) {
        std::string payload = "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(GetCurrentProcessId()) +
            ",\"activity\":";
        if (!activity) payload += "null";
        else {
            payload += "{\"type\":0,\"details\":\"";
            payload.append(activity->scene);
            payload += '"';
            if (!activity->title.empty()) payload += ",\"state\":" + quotedTitle(activity->title);
            payload += '}';
        }
        payload += "},\"nonce\":\"" + std::to_string(nonce) + "\"}";
        return send(1, payload);
    }

private:
    bool transfer(void* buffer, DWORD size, bool write) {
        ResetEvent(event_);
        OVERLAPPED operation{};
        operation.hEvent = event_;
        DWORD transferred{};
        const BOOL done = write ? WriteFile(handle_, buffer, size, &transferred, &operation) :
            ReadFile(handle_, buffer, size, &transferred, &operation);
        if (done) return transferred == size;
        if (GetLastError() != ERROR_IO_PENDING) return false;
        if (WaitForSingleObject(event_, 250) != WAIT_OBJECT_0) {
            CancelIoEx(handle_, &operation);
            // The OS still owns the stack OVERLAPPED and buffer until cancellation completes.
            GetOverlappedResult(handle_, &operation, &transferred, TRUE);
            return false;
        }
        return GetOverlappedResult(handle_, &operation, &transferred, FALSE) && transferred == size;
    }

    HANDLE handle_ = INVALID_HANDLE_VALUE;
    HANDLE event_{};
    std::array<std::uint32_t, 2> header_{};
    bool headerPending_ = true;
};
} // namespace discord_presence

class DiscordPresence {
public:
    // Called only for scene changes, from the UI thread. The worker owns all Discord I/O.
    void publish(std::string_view scene = {}, std::wstring_view title = {}) {
        {
            const std::lock_guard lock(mutex_);
            if (scene.empty()) {
                if (!desired_) return;
                desired_.reset();
            } else {
                desired_ = discord_presence::Activity{scene, std::wstring(title.substr(0, discord_presence::textLimit))};
                if (!worker_.joinable()) {
                    try { worker_ = std::jthread([this](std::stop_token stop) { run(stop); }); }
                    catch (const std::system_error&) { desired_.reset(); return; }
                }
            }
            ++revision_;
        }
        changed_.notify_one();
    }

private:
    void run(std::stop_token stop) {
        using namespace std::chrono_literals;
        using Clock = std::chrono::steady_clock;
        discord_presence::Pipe pipe;
        std::optional<discord_presence::Activity> activity;
        std::uint64_t revision{}, sent{}, nonce{};
        bool connected{}, ready{};
        Clock::time_point retryAt{}, handshakeDeadline{}, nextSend{};
        std::unique_lock lock(mutex_);
        while (!stop.stop_requested()) {
            if (revision != revision_) {
                revision = revision_;
                activity = desired_;
            }
            lock.unlock();
            const auto now = Clock::now();
            if (!activity) {
                if (sent) pipe.setActivity(nullptr, ++nonce);
                pipe.close();
                connected = ready = false;
                sent = 0;
                retryAt = {};
            } else if (!connected && now >= retryAt) {
                connected = pipe.connect() && pipe.send(0, R"({"v":1,"client_id":"1584151276277735436"})");
                if (!connected) pipe.close();
                retryAt = now + 5s;
                handshakeDeadline = now + 3s;
            } else if (connected) {
                try { connected = pipe.poll(ready); }
                catch (const std::exception&) { connected = false; }
                connected = connected && (ready || now < handshakeDeadline);
                if (connected && ready && sent != revision && now >= nextSend) {
                    connected = pipe.setActivity(&*activity, ++nonce);
                    if (connected) sent = revision;
                    nextSend = now + 2s;
                }
                if (!connected) {
                    pipe.close();
                    ready = false;
                    sent = 0;
                    retryAt = now + 5s;
                }
            }
            lock.lock();
            const auto changed = [&] { return revision != revision_; };
            if (activity) changed_.wait_until(lock, stop, connected ? now + 250ms : retryAt, changed);
            else changed_.wait(lock, stop, changed);
        }
        lock.unlock();
        if (sent) pipe.setActivity(nullptr, ++nonce);
    }

    std::mutex mutex_;
    std::condition_variable_any changed_;
    std::optional<discord_presence::Activity> desired_;
    std::uint64_t revision_{};
    std::jthread worker_; // joined before the shared state is destroyed
};
} // namespace soluthm
