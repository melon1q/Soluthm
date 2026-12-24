#pragma once
#include "FrameProfiler.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

// GPU time of one device's frames from timestamp queries under a disjoint query. The query objects are made once
// and reused in a ring; results are read frames later without flushing or waiting. A frame that finds its slot
// still in flight is simply not measured.
class GpuFrameTimer {
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    static constexpr std::size_t slots = 8, stamps = 10; // the start and up to nine spans
    struct Slot {
        Ptr<ID3D11Query> disjoint;
        std::array<Ptr<ID3D11Query>, stamps> stamp;
        std::array<frameprof::GpuSpan, stamps> span{}; // what ended at this stamp
        std::size_t used{};
        std::uint64_t frame{}, tag{};
        bool pending{};
    };
    std::array<Slot, slots> ring_{};
    std::size_t next_{};
    Slot* open_{};
    bool detailed_{};
public:
    struct Result {
        std::uint64_t frame{}, tag{};
        double milliseconds{};
        std::array<double, frameprof::count<frameprof::GpuSpan>> spans{};
    };
    bool create(ID3D11Device* device) {
        reset();
        for (auto& slot : ring_) {
            D3D11_QUERY_DESC description{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
            bool made = SUCCEEDED(device->CreateQuery(&description, &slot.disjoint));
            description.Query = D3D11_QUERY_TIMESTAMP;
            for (auto& stamp : slot.stamp) made = made && SUCCEEDED(device->CreateQuery(&description, &stamp));
            if (!made) { reset(); return false; }
        }
        return true;
    }
    void reset() { ring_ = {}; next_ = 0; open_ = nullptr; detailed_ = false; }
    bool ready() const { return ring_.front().disjoint != nullptr; }
    bool waiting() const { return std::any_of(ring_.begin(), ring_.end(), [](const Slot& slot) { return slot.pending; }); }
    // detailed: mark() splits the frame. Without it only the start and the end are stamped.
    void begin(ID3D11DeviceContext* context, std::uint64_t frame, bool detailed, std::uint64_t tag = 0) {
        open_ = nullptr;
        if (!context || !ready()) return;
        Slot& slot = ring_[next_++ % ring_.size()];
        if (slot.pending) return;
        slot.frame = frame; slot.tag = tag; slot.used = 1;
        context->Begin(slot.disjoint.Get());
        context->End(slot.stamp[0].Get());
        detailed_ = detailed;
        open_ = &slot;
    }
    // Ends a span that began at the previous mark. Only where Direct2D has handed its work to the device
    // (outside BeginDraw/EndDraw): in between, its commands are still batched and the stamp would lie.
    void mark(ID3D11DeviceContext* context, frameprof::GpuSpan span) {
        if (open_ && detailed_ && open_->used + 1 < stamps) stamp(context, span);
    }
    void end(ID3D11DeviceContext* context, frameprof::GpuSpan span) {
        if (!open_) return;
        stamp(context, span);
        context->End(open_->disjoint.Get());
        open_->pending = true;
        open_ = nullptr;
    }
    template<class Take> void collect(ID3D11DeviceContext* context, Take&& take) {
        if (!context) return;
        for (std::size_t i = 0; i < ring_.size(); ++i) {
            Slot& slot = ring_[(next_ + i) % ring_.size()]; // oldest first
            if (!slot.pending) continue;
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint{};
            const HRESULT ready = context->GetData(slot.disjoint.Get(), &disjoint, sizeof(disjoint), D3D11_ASYNC_GETDATA_DONOTFLUSH);
            if (ready == S_FALSE) continue;
            if (FAILED(ready) || disjoint.Disjoint || !disjoint.Frequency) { slot.pending = false; continue; }
            std::array<std::uint64_t, stamps> at{};
            HRESULT read = S_OK;
            for (std::size_t s = 0; s < slot.used && read == S_OK; ++s)
                read = context->GetData(slot.stamp[s].Get(), &at[s], sizeof(at[s]), D3D11_ASYNC_GETDATA_DONOTFLUSH);
            if (read == S_FALSE) continue;
            slot.pending = false;
            if (read != S_OK || !std::is_sorted(at.begin(), at.begin() + static_cast<std::ptrdiff_t>(slot.used))) continue;
            const double scale = 1000.0 / static_cast<double>(disjoint.Frequency);
            Result result{slot.frame, slot.tag, static_cast<double>(at[slot.used - 1] - at[0]) * scale};
            for (std::size_t s = 1; s < slot.used; ++s)
                result.spans[frameprof::slot(slot.span[s])] += static_cast<double>(at[s] - at[s - 1]) * scale;
            take(result);
        }
    }
private:
    void stamp(ID3D11DeviceContext* context, frameprof::GpuSpan span) {
        open_->span[open_->used] = span;
        context->End(open_->stamp[open_->used++].Get());
    }
};
