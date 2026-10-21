#include "LowLatency.h"
#include <iostream>
#include <stdexcept>

void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
struct State { int probes{}, releases{}; };
class ProbeBackend final : public latency::Backend {
    State& state_;
    bool supported_;
public:
    ProbeBackend(State& state, bool supported) : state_(state), supported_(supported) {}
    latency::Capability probe(latency::Device) noexcept override { ++state_.probes; return {true, supported_}; }
    void release() noexcept override { ++state_.releases; }
};
int main() {
    using namespace latency;
    try {
        State nvidia, amd;
        Controller control;
        require(control.active() == Mode::Off && control.waitOwner() == WaitOwner::ExistingFramePacer, "SDK-free default changed pacing");
        for (const auto mode : {Mode::Reflex, Mode::AntiLag2}) {
            require(control.status(mode) == Status::SdkMissing && !control.selectable(mode), "missing SDK advertised as supported");
            require(!control.request(mode) && control.active() == Mode::Off, "missing SDK activated");
        }
        control.install(Mode::Reflex, std::make_unique<ProbeBackend>(nvidia, true));
        control.install(Mode::AntiLag2, std::make_unique<ProbeBackend>(amd, false));
        int fakeDevice{};
        control.attach({&fakeDevice, 0x10de});
        require(control.status(Mode::Reflex) == Status::Ready && control.status(Mode::AntiLag2) == Status::Unsupported, "backend availability was shared across vendors");
        require(!control.request(Mode::Reflex) && control.active() == Mode::Off, "stage 2 enabled SDK control before marker integration");
        control.failSession(Mode::Reflex);
        const int probes = nvidia.probes;
        control.attach({&fakeDevice, 0x10de});
        require(nvidia.probes == probes && control.status(Mode::Reflex) == Status::SessionDisabled, "failed backend retried within the session");
        require(amd.probes == 2 && control.waitOwner() == WaitOwner::ExistingFramePacer, "one backend failure changed another backend or wait owner");
        control.detach();
        require(control.active() == Mode::Off && nvidia.releases > 0 && amd.releases > 0, "device detach did not restore default path");
        require(control.request(Mode::Off), "feature could not be switched off");
        std::cout << "SDK-free fallback, independent capability probes, session disable and single wait owner passed.\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
