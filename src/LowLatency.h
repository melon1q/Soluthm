#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <utility>

namespace latency {
enum class Mode { Off, Reflex, AntiLag2 };
enum class Status { Off, SdkMissing, Unsupported, Ready, SessionDisabled };
enum class WaitOwner { ExistingFramePacer };
struct Device {
    void* nativeDevice{}; // Borrowed; never dereferenced by the SDK-free layer.
    uint32_t vendorId{};
};
struct Capability {
    bool sdkLinked{}, supported{};
};
// Stage 2 only prepares availability/lifecycle boundaries. There are deliberately
// no SDK sleep calls, latency markers, Boost modes or driver-setting changes.
class Backend {
public:
    virtual ~Backend() = default;
    virtual Capability probe(Device) noexcept = 0;
    virtual void release() noexcept = 0; // Must be idempotent, including before probe.
};
class Controller {
    std::array<std::unique_ptr<Backend>, 2> backends_;
    std::array<Capability, 2> capabilities_{};
    std::array<bool, 2> failed_{};
    Mode requested_ = Mode::Off;
    Device device_{};
    static int index(Mode mode) noexcept { return static_cast<int>(mode) - 1; }
public:
    ~Controller() { detach(); }
    void install(Mode mode, std::unique_ptr<Backend> backend) noexcept {
        const int i = index(mode);
        if (i < 0 || i >= 2) return;
        if (backends_[i]) backends_[i]->release();
        backends_[i] = std::move(backend);
        capabilities_[i] = {};
    }
    void attach(Device device) noexcept {
        detach(); device_ = device;
        for (int i = 0; i < 2; ++i)
            if (backends_[i] && !failed_[i] && device_.nativeDevice)
                capabilities_[i] = backends_[i]->probe(device_);
    }
    void detach() noexcept {
        for (auto& backend : backends_) if (backend) backend->release();
        capabilities_ = {}; device_ = {}; requested_ = Mode::Off;
    }
    Status status(Mode mode) const noexcept {
        const int i = index(mode);
        if (mode == Mode::Off) return Status::Off;
        if (i < 0 || i >= 2) return Status::Unsupported;
        if (failed_[i]) return Status::SessionDisabled;
        if (!capabilities_[i].sdkLinked) return Status::SdkMissing;
        return capabilities_[i].supported ? Status::Ready : Status::Unsupported;
    }
    bool request(Mode mode) noexcept {
        requested_ = mode;
        return mode == Mode::Off; // Activation is intentionally deferred to SDK integration.
    }
    void failSession(Mode mode) noexcept {
        const int i = index(mode);
        if (i < 0 || i >= 2) return;
        failed_[i] = true; capabilities_[i] = {};
        if (backends_[i]) backends_[i]->release();
        requested_ = Mode::Off;
    }
    Mode requested() const noexcept { return requested_; }
    Mode active() const noexcept { return Mode::Off; }
    WaitOwner waitOwner() const noexcept { return WaitOwner::ExistingFramePacer; }
    bool selectable(Mode mode) const noexcept { return mode == Mode::Off; }
};
}
