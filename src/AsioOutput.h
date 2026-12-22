#pragma once
// ASIO playback of the engine's mix. The driver is a COM object that wants a single-threaded apartment,
// while the player starts and stops audio from several threads, so every driver call but the buffer
// callback's runs on one host thread. ASIO callbacks carry no context: one output at a time.
#include <windows.h>
#include <objbase.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include "../third_party/asio/common/asiosys.h"
#include "../third_party/asio/common/asio.h"
#include "../third_party/asio/common/iasiodrv.h"

namespace asio_output {

struct Driver { std::wstring name; CLSID clsid{}; };

inline std::vector<Driver> drivers() {
    std::vector<Driver> found;
    HKEY root{};
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\ASIO", 0, KEY_READ, &root) != ERROR_SUCCESS) return found;
    for (DWORD index = 0; index < 64; ++index) {
        wchar_t name[256]{};
        DWORD length = 256;
        if (RegEnumKeyExW(root, index, name, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        wchar_t text[64]{};
        DWORD bytes = sizeof(text) - sizeof(wchar_t);
        Driver driver{name, {}};
        if (RegGetValueW(root, name, L"CLSID", RRF_RT_REG_SZ, nullptr, text, &bytes) == ERROR_SUCCESS &&
            SUCCEEDED(CLSIDFromString(text, &driver.clsid))) found.push_back(std::move(driver));
    }
    RegCloseKey(root);
    return found;
}

// The allowed size nearest the request from above; a driver with one size keeps its preferred one.
inline long chooseBufferFrames(long requested, long minimum, long maximum, long preferred, long granularity) noexcept {
    if (!requested || minimum <= 0 || maximum < minimum) return preferred;
    if (granularity == -1) { // powers of two
        for (long size = 1; size > 0 && size <= maximum; size *= 2)
            if (size >= minimum && size >= requested) return size;
        return maximum;
    }
    if (granularity <= 0) return preferred;
    const long wanted = std::clamp(requested, minimum, maximum);
    return std::min(maximum, minimum + (wanted - minimum + granularity - 1) / granularity * granularity);
}

inline bool supportedSample(ASIOSampleType type) noexcept {
    return type == ASIOSTInt16LSB || type == ASIOSTInt24LSB || type == ASIOSTInt32LSB || type == ASIOSTFloat32LSB ||
        type == ASIOSTFloat64LSB || (type >= ASIOSTInt32LSB16 && type <= ASIOSTInt32LSB24);
}

inline size_t sampleBytes(ASIOSampleType type) noexcept {
    return type == ASIOSTInt16LSB ? 2 : type == ASIOSTInt24LSB ? 3 : type == ASIOSTFloat64LSB ? 8 : 4;
}

// One device channel from the interleaved stereo mix (int16 scale). channel -1 writes the average.
inline void writeChannel(const float* mix, uint32_t frames, int channel, void* target, ASIOSampleType type) noexcept {
    for (uint32_t i = 0; i < frames; ++i) {
        const float source = channel < 0 ? (mix[i * 2] + mix[i * 2 + 1]) * 0.5f : mix[i * 2 + channel];
        const float value = std::clamp(source, -32768.0f, 32767.0f);
        switch (type) {
        case ASIOSTInt16LSB: static_cast<int16_t*>(target)[i] = static_cast<int16_t>(value); break;
        case ASIOSTInt24LSB: {
            const auto wide = static_cast<uint32_t>(static_cast<int32_t>(value * 256.0f));
            auto* out = static_cast<uint8_t*>(target) + i * 3;
            out[0] = static_cast<uint8_t>(wide); out[1] = static_cast<uint8_t>(wide >> 8); out[2] = static_cast<uint8_t>(wide >> 16);
            break;
        }
        case ASIOSTInt32LSB: static_cast<int32_t*>(target)[i] = static_cast<int32_t>(value * 65536.0f); break;
        // Right-aligned 16/18/20/24 bit samples in 32 bit words.
        case ASIOSTInt32LSB16: static_cast<int32_t*>(target)[i] = static_cast<int32_t>(value); break;
        case ASIOSTInt32LSB18: static_cast<int32_t*>(target)[i] = static_cast<int32_t>(value * 4.0f); break;
        case ASIOSTInt32LSB20: static_cast<int32_t*>(target)[i] = static_cast<int32_t>(value * 16.0f); break;
        case ASIOSTInt32LSB24: static_cast<int32_t*>(target)[i] = static_cast<int32_t>(value * 256.0f); break;
        case ASIOSTFloat32LSB: static_cast<float*>(target)[i] = value / 32768.0f; break;
        case ASIOSTFloat64LSB: static_cast<double*>(target)[i] = value / 32768.0; break;
        default: break;
        }
    }
}

// Lives for the whole process: engines stop their output during static destruction too.
class HostThread {
public:
    static HostThread& instance() { static HostThread* host = new HostThread; return *host; }
    void run(const std::function<void()>& work) const {
        if (window_) SendMessageW(window_, runMessage(), 0, reinterpret_cast<LPARAM>(&work));
    }
    HWND window() const noexcept { return window_; }
private:
    // Registered, so a driver posting its own messages to the window it got from init() cannot collide.
    static UINT runMessage() {
        static const UINT message = RegisterWindowMessageW(L"SoluthmAsioRun");
        return message;
    }
    HostThread() {
        const HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        std::thread([this, ready] {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
            const HWND window = CreateWindowExW(0, L"STATIC", L"Soluthm ASIO", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, nullptr, nullptr);
            if (window) SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&procedure));
            window_ = window;
            SetEvent(ready);
            for (MSG message; GetMessageW(&message, nullptr, 0, 0) > 0;) { TranslateMessage(&message); DispatchMessageW(&message); }
            if (SUCCEEDED(com)) CoUninitialize();
        }).detach();
        if (ready) { WaitForSingleObject(ready, INFINITE); CloseHandle(ready); }
    }
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (message != runMessage()) return DefWindowProcW(window, message, wParam, lParam);
        (*reinterpret_cast<const std::function<void()>*>(lParam))();
        return 0;
    }
    HWND window_{};
};

class Output {
public:
    // Fills interleaved stereo at int16 scale; called on the driver's thread.
    using Render = void (*)(void* context, float* mix, uint32_t frames);

    static std::unique_ptr<Output> open(const std::wstring& name, uint32_t sampleRate, uint32_t requestedFrames,
        Render render, void* context, std::wstring& error) {
        std::unique_ptr<Output> output(new Output(sampleRate, render, context));
        bool opened = false;
        HostThread::instance().run([&] { opened = output->openOnHost(name, requestedFrames, error); });
        if (!opened) output.reset();
        return output;
    }
    ~Output() { HostThread::instance().run([this] { closeOnHost(); }); }
    Output(const Output&) = delete;
    Output& operator=(const Output&) = delete;

    // Returns once the driver has asked for its first buffer and has had a moment to ask for a reset.
    // It plays silence until then, so the song does not run on while the start is still being judged.
    bool start(std::wstring& error) {
        ASIOError result = ASE_NotPresent;
        lastCallbackTick_ = GetTickCount64();
        paused_ = true;
        HostThread::instance().run([&] { result = driver_->start(); });
        if (result == ASE_OK) {
            started_ = true;
            for (int wait = 0; wait < 200; ++wait) {
                if (callbacks_.load()) {
                    Sleep(200);
                    if (failure_.load() != Failure::None) break;
                    paused_ = false;
                    return true;
                }
                Sleep(5);
            }
        }
        error = failure_.load() == Failure::None ? std::wstring(L"ASIO 드라이버가 재생을 시작하지 않았습니다.") :
            std::wstring(L"ASIO 드라이버가 시작을 거부했습니다: ") + failureText();
        return false;
    }
    void setPaused(bool paused) noexcept { paused_ = paused; }
    uint32_t bufferFrames() const noexcept { return frames_; }
    uint32_t latencyFrames() const noexcept { return latency_; }
    ASIOSampleType sampleType() const noexcept { return types_[0]; }
    // A reset request, a changed rate, or callbacks that stopped coming.
    bool failed() const noexcept {
        if (started_.load() && GetTickCount64() - lastCallbackTick_.load() > 1000) fail(Failure::Stalled);
        return failure_.load() != Failure::None;
    }
    const wchar_t* failureText() const noexcept {
        switch (failure_.load()) {
        case Failure::Reset: return L"드라이버의 재설정 요청";
        case Failure::BufferSize: return L"버퍼 크기 변경";
        case Failure::Rate: return L"샘플 레이트 변경";
        case Failure::Stalled: return L"버퍼 요청 중단";
        default: return L"";
        }
    }
    // What a driver's own control panel does when a setting changes; for tests.
    void simulateReset() noexcept { asioMessage(kAsioResetRequest, 0, nullptr, nullptr); }
    // Seconds of the mix that have reached the output, and how old that figure is.
    bool position(double& seconds, double& age) const noexcept {
        uint64_t frames{};
        int64_t stamp{};
        for (int attempt = 0; attempt < 8; ++attempt) {
            const uint32_t before = sequence_.load(std::memory_order_acquire);
            frames = publishedFrames_.load(std::memory_order_relaxed);
            stamp = publishedStamp_.load(std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_acquire);
            if (!(before & 1) && sequence_.load(std::memory_order_relaxed) == before) break;
        }
        if (!stamp) return false;
        LARGE_INTEGER now{}, frequency{};
        QueryPerformanceCounter(&now);
        QueryPerformanceFrequency(&frequency);
        seconds = (static_cast<double>(frames) - latency_) / sampleRate_;
        age = std::clamp(static_cast<double>(now.QuadPart - stamp) / frequency.QuadPart, 0.0,
            static_cast<double>(frames_) / sampleRate_);
        return true;
    }

private:
    enum class Failure { None, Reset, BufferSize, Rate, Stalled };
    void fail(Failure reason) const noexcept { // the first cause is the one kept
        Failure none = Failure::None;
        failure_.compare_exchange_strong(none, reason);
    }
    Output(uint32_t sampleRate, Render render, void* context) : sampleRate_(sampleRate), render_(render), context_(context) {}

    bool openOnHost(const std::wstring& name, uint32_t requestedFrames, std::wstring& error) {
        const auto list = drivers();
        const auto found = std::find_if(list.begin(), list.end(), [&](const Driver& driver) { return driver.name == name; });
        if (found == list.end()) { error = L"ASIO 드라이버를 찾을 수 없습니다: " + name; return false; }
        if (current_.load()) { error = L"ASIO 출력이 이미 사용 중입니다."; return false; }
        if (FAILED(CoCreateInstance(found->clsid, nullptr, CLSCTX_INPROC_SERVER, found->clsid,
                reinterpret_cast<void**>(&driver_))) || !driver_) {
            error = L"ASIO 드라이버를 불러오지 못했습니다: " + name;
            return false;
        }
        if (!driver_->init(HostThread::instance().window())) {
            char message[256]{};
            driver_->getErrorMessage(message);
            wchar_t wide[256]{};
            MultiByteToWideChar(CP_ACP, 0, message, -1, wide, 255);
            error = L"ASIO 드라이버를 초기화하지 못했습니다: " + std::wstring(wide);
            return false;
        }
        const double rate = sampleRate_;
        double active{};
        if (driver_->canSampleRate(rate) != ASE_OK ||
            ((driver_->getSampleRate(&active) != ASE_OK || std::abs(active - rate) > 0.5) && driver_->setSampleRate(rate) != ASE_OK)) {
            error = L"ASIO 드라이버가 " + std::to_wstring(sampleRate_) + L"Hz를 지원하지 않습니다.";
            return false;
        }
        ASIOInt32 inputs{}, outputs{}, minimum{}, maximum{}, preferred{}, granularity{};
        if (driver_->getChannels(&inputs, &outputs) != ASE_OK || outputs < 1 ||
            driver_->getBufferSize(&minimum, &maximum, &preferred, &granularity) != ASE_OK || preferred <= 0) {
            error = L"ASIO 출력 채널이나 버퍼 크기를 읽지 못했습니다.";
            return false;
        }
        channels_ = outputs >= 2 ? 2 : 1;
        for (long channel = 0; channel < channels_; ++channel) {
            ASIOChannelInfo info{};
            info.channel = channel;
            info.isInput = ASIOFalse;
            if (driver_->getChannelInfo(&info) != ASE_OK || !supportedSample(info.type)) {
                error = L"ASIO 출력 샘플 형식을 지원하지 않습니다.";
                return false;
            }
            types_[channel] = info.type;
        }
        hostCallbacks_ = {&bufferSwitch, &sampleRateDidChange, &asioMessage, &bufferSwitchTimeInfo};
        current_ = this;
        long frames = chooseBufferFrames(static_cast<long>(requestedFrames), minimum, maximum, preferred, granularity);
        if (!createBuffers(frames) && (frames == preferred || !createBuffers(frames = preferred))) {
            error = L"ASIO 버퍼를 만들지 못했습니다.";
            return false;
        }
        frames_ = static_cast<uint32_t>(frames);
        for (long channel = 0; channel < channels_; ++channel) // some drivers play both halves before the first fill
            for (void* half : buffers_[channel].buffers)
                if (half) std::memset(half, 0, frames_ * sampleBytes(types_[channel]));
        mix_.assign(static_cast<size_t>(frames_) * 2, 0.0f);
        ASIOInt32 inputLatency{}, outputLatency{};
        latency_ = driver_->getLatencies(&inputLatency, &outputLatency) == ASE_OK && outputLatency > 0 ?
            static_cast<uint32_t>(outputLatency) : frames_;
        outputReady_ = driver_->outputReady() == ASE_OK;
        ready_ = true;
        return true;
    }
    bool createBuffers(long frames) {
        for (long channel = 0; channel < channels_; ++channel) buffers_[channel] = {ASIOFalse, channel, {nullptr, nullptr}};
        created_ = driver_->createBuffers(buffers_, channels_, frames, &hostCallbacks_) == ASE_OK;
        return created_;
    }
    void closeOnHost() {
        ready_ = false;
        if (driver_ && started_.load()) driver_->stop();
        started_ = false;
        AcquireSRWLockExclusive(&lock_); // a late callback finishes first
        if (current_.load() == this) current_ = nullptr;
        ReleaseSRWLockExclusive(&lock_);
        if (driver_ && created_) driver_->disposeBuffers();
        if (driver_) driver_->Release();
        driver_ = nullptr;
        created_ = false;
    }
    void process(long index) noexcept {
        if (!ready_.load() || index < 0 || index > 1) return;
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        const uint64_t before = submitted_;
        if (!paused_.load()) {
            render_(context_, mix_.data(), frames_);
            submitted_ += frames_;
        } else std::fill(mix_.begin(), mix_.end(), 0.0f);
        sequence_.fetch_add(1, std::memory_order_acq_rel);
        publishedFrames_.store(before, std::memory_order_relaxed);
        publishedStamp_.store(now.QuadPart, std::memory_order_relaxed);
        sequence_.fetch_add(1, std::memory_order_release);
        for (long channel = 0; channel < channels_; ++channel)
            if (void* target = buffers_[channel].buffers[index])
                writeChannel(mix_.data(), frames_, channels_ == 1 ? -1 : static_cast<int>(channel), target, types_[channel]);
        if (outputReady_) driver_->outputReady();
        lastCallbackTick_ = GetTickCount64();
        callbacks_.fetch_add(1);
    }

    static void bufferSwitch(ASIOInt32 index, ASIOBool) {
        AcquireSRWLockShared(&lock_);
        if (Output* output = current_.load()) output->process(index);
        ReleaseSRWLockShared(&lock_);
    }
    static ASIOTime* bufferSwitchTimeInfo(ASIOTime* time, ASIOInt32 index, ASIOBool now) { bufferSwitch(index, now); return time; }
    static void sampleRateDidChange(ASIOSampleRate rate) {
        Output* output = current_.load();
        if (output && rate > 0 && std::abs(rate - output->sampleRate_) > 0.5) output->fail(Failure::Rate);
    }
    static ASIOInt32 asioMessage(ASIOInt32 selector, ASIOInt32 value, void*, double*) {
        switch (selector) {
        case kAsioSelectorSupported:
            return value == kAsioEngineVersion || value == kAsioResetRequest || value == kAsioBufferSizeChange ||
                value == kAsioResyncRequest || value == kAsioLatenciesChanged;
        case kAsioEngineVersion: return 2;
        case kAsioResetRequest: case kAsioBufferSizeChange:
            // The driver must be opened again; the game does that as it does for a lost device.
            if (Output* output = current_.load())
                output->fail(selector == kAsioResetRequest ? Failure::Reset : Failure::BufferSize);
            return 1;
        case kAsioResyncRequest: case kAsioLatenciesChanged: return 1;
        default: return 0;
        }
    }

    inline static std::atomic<Output*> current_{};
    inline static SRWLOCK lock_ = SRWLOCK_INIT;
    uint32_t sampleRate_{};
    Render render_{};
    void* context_{};
    IASIO* driver_{};
    ASIOCallbacks hostCallbacks_{};
    ASIOBufferInfo buffers_[2]{};
    ASIOSampleType types_[2]{};
    long channels_{};
    uint32_t frames_{}, latency_{};
    bool outputReady_{}, created_{};
    std::atomic_bool ready_{}, started_{}, paused_{};
    mutable std::atomic<Failure> failure_{Failure::None};
    std::vector<float> mix_;
    uint64_t submitted_{};
    std::atomic<uint32_t> sequence_{}, callbacks_{};
    std::atomic<uint64_t> publishedFrames_{}, lastCallbackTick_{};
    std::atomic<int64_t> publishedStamp_{};
};

} // namespace asio_output
