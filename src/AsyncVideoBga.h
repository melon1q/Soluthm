#pragma once
#include "VideoBga.h"
#include "BgaFsr1Upscaler.h"
#include "BgaVideoCadence.h"
#include "BgaRaster.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>
#include <array>
#include "HudFrameProbe.h"

#ifdef BMS_HUD_FRAME_PROBE
// Cross-thread totals only; the per-frame recorder belongs to the UI thread.
struct VideoFrameMetrics {
    inline static std::atomic<uint64_t> created{}, reused{}, overflow{}, pixelAllocations{}, liveBytes{}, peakBytes{}, destroyed{};
    inline static std::atomic<DWORD> uiThread{};
    static void capacity(size_t before, size_t after) {
        if (after <= before) return;
        ++pixelAllocations;
        const auto bytes=liveBytes.fetch_add((after-before)*4)+(after-before)*4;
        auto peak=peakBytes.load();while(peak<bytes&&!peakBytes.compare_exchange_weak(peak,bytes)){}
    }
};
#endif

// Decode and scale off the UI thread. Only the latest completed frame is kept,
// so video cannot build an unbounded queue or block the note/input loop.
class AsyncVideoBga {
public:
    using Regions = std::vector<VideoFrameScaler::Region>;
    struct CpuPlan {
        std::mutex mutex;
        int width{}, height{};
        Regions regions;
    };
    struct Frame {
        int width{}, height{}, sourceWidth{}, sourceHeight{}, nativeWidth{}, nativeHeight{}; uint64_t generation{}; double timeSeconds{},requestedSeconds{}; std::vector<uint32_t> pixels;
        std::shared_ptr<const std::vector<uint8_t>> plane;
        nv12::Matrix nv12Matrix{nv12::Matrix::Bt709};
        bool nv12FullRange{};
        std::shared_ptr<CpuPlan> plan;
        bool partial{};
        Regions prepared;
        mutable std::mutex fallbackMutex;
        mutable std::vector<uint32_t> fallback;
        // Published lazily by the renderer. Never inspect a live fallback vector
        // from the worker or wait for the renderer's conversion lock.
        mutable std::atomic<size_t> fallbackCapacity{};


        // A prediction for subsequent frames only. Always check the published
        // coverage before reading, since layout and GPU availability can change.
        void predict(const Regions* regions) const {
            if (!plan) return;
            std::lock_guard lock(plan->mutex);
            plan->width = regions ? width : 0;
            plan->height = height;
            if (regions) plan->regions = *regions;
        }
        const uint32_t* cpuPixels(const Regions* needed = nullptr) const {
            if (needed) {
                for (const auto& r : *needed) {
                    if (r.left < 0 || r.top < 0 || r.right > width || r.bottom > height ||
                        r.left >= r.right || r.top >= r.bottom) {
                        needed = nullptr;
                        break;
                    }
                }
            }
            predict(needed);
            if (!partial || (needed && prepared == *needed)) return pixels.data();
            std::lock_guard lock(fallbackMutex);
            if (fallback.empty()) {
                VideoFrameScaler scaler;
                std::vector<uint32_t> complete;
                scaler.scaleNv12(plane->data(),sourceWidth,sourceHeight,nv12Matrix,nv12FullRange,
                                 width,height,complete);
                fallback.swap(complete);
                fallbackCapacity.store(fallback.capacity());
            }
            return fallback.data();
        }
#ifdef BMS_HUD_FRAME_PROBE
        Frame(){++VideoFrameMetrics::created;}
        ~Frame(){
            const auto bytes=pixels.capacity()*4;
            if(GetCurrentThreadId()==VideoFrameMetrics::uiThread.load()){
                HUD_SCOPE(VideoFrameFree);
                hudprobe::recorder.count(hudprobe::VideoFrameFrees);
                hudprobe::recorder.count(hudprobe::VideoFrameFreedBytes,unsigned(bytes));
                std::vector<uint32_t>().swap(pixels); // Measure the actual vector deallocation, not only refcount decrement.
            }
            VideoFrameMetrics::liveBytes.fetch_sub(bytes);++VideoFrameMetrics::destroyed;
        }
#endif
    };
private:
    using Pool = std::array<std::shared_ptr<Frame>, VideoBga::slotCount>;
    static void trimCache(VideoBga& video, Pool& frames) {
        size_t remaining = VideoBga::cacheBytes;
        std::array<const VideoBga::Plane*, VideoBga::slotCount> charged{};
        size_t count = 0;
        for (auto& slot : frames) {
            if (!slot) continue;
            const auto pixels = uint64_t(slot->pixels.capacity()) + slot->fallbackCapacity.load();
            const auto* plane = slot->plane.get();
            if (!VideoBga::fitsSlot(pixels, plane ? plane->capacity() : 0)) {
                slot.reset();
                continue;
            }
            remaining -= size_t(pixels) * sizeof(uint32_t);
            if (plane && std::find(charged.begin(),charged.end(),plane) == charged.end()) {
                charged[count++] = plane;
                remaining -= plane->capacity();
            }
        }
        video.trimPlaneCache(remaining, charged);
    }
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::thread worker_;
    bool stopping_{true}, finished_{};
    double desiredTime_{};
    int desiredWidth_{}, desiredHeight_{};
    bms::BgaVideoCadence cadence_;
    uint64_t request_{}, completed_{}, observed_{};
    std::shared_ptr<const Frame> latest_;

    bool enqueue(double time, int width, int height, bool force) {
        const bool urgent = force || width != desiredWidth_ || height != desiredHeight_;
        if (!cadence_.shouldRequest(time, bms::BgaVideoCadence::Clock::now(), urgent)) return false;
        desiredTime_ = time;
        desiredWidth_ = width;
        desiredHeight_ = height;
        ++request_;
        return true;
    }
public:
    ~AsyncVideoBga() { reset(); }
    void reset() {
        { std::lock_guard lock(mutex_); stopping_ = true; }
        changed_.notify_all();
        if (worker_.joinable()) worker_.join();
        std::lock_guard lock(mutex_);
        latest_.reset(); desiredTime_ = 0; desiredWidth_ = desiredHeight_ = 0; request_ = completed_ = observed_ = 0;
        finished_ = false;
    }
    bool open(const std::filesystem::path& path, int width = 1280, int height = 720, bool loop = true,
              double overrideFps = 0, double initialTime = 0, int scalePercent = 100, int sharpening = 0, int fpsLimit = 0) {
        reset();
        {
            std::lock_guard lock(mutex_);
            stopping_ = false;
            cadence_ = bms::BgaVideoCadence(fpsLimit);
            enqueue(initialTime, width, height, true);
        }
        worker_ = std::thread([this, path, loop, overrideFps, scalePercent, sharpening] {
            const HRESULT initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            if (SUCCEEDED(initialized)) try {
                VideoBga video;
                VideoFrameScaler scaler;
                auto plan = std::make_shared<CpuPlan>();
                if (video.open(path, scalePercent)) {
                    const bms::VideoFrameSize native{video.width(), video.height()};
                    const auto rgbSize = bms::scaleBgaVideoSize(native.width, native.height, scalePercent, false);
                    const bool enlarge = scalePercent > 100 && rgbSize != native;
                    BgaFsr1Upscaler fsr1(sharpening);
                    VideoFrameScaler rgbResampler;
                    std::vector<uint32_t> resampledRgb;
                    // Worker-owned strong references keep normal frame destruction
                    // off the rendering thread. Never write into a published frame:
                    // use_count==1 means this worker's pool is the only owner.
                    // Three slots, at most 8MiB each. Larger frames and exhausted
                    // slots retain the old allocation path; no wait or stale frame.
                    Pool frames;
#ifdef BMS_HUD_FRAME_PROBE
                    const bool legacyFrames=GetEnvironmentVariableW(L"BMS_PROBE_LEGACY_VIDEO_FRAMES",nullptr,0)!=0;
#else
                    constexpr bool legacyFrames=false;
#endif
                    uint64_t consumed = 0, generation = 0;
                    int scaledWidth = 0, scaledHeight = 0;
                    for (;;) {
                        double time; int width, height;
                        {
                            std::unique_lock lock(mutex_);
                            changed_.wait(lock, [&] { return stopping_ || request_ != consumed; });
                            if (stopping_) break;
                            consumed = request_; time = desiredTime_; width = desiredWidth_; height = desiredHeight_;
                        }
                        const bool updated = video.update(time*(overrideFps>0?overrideFps/video.frameRate():1),loop);
                        std::shared_ptr<Frame> frame;
                        if (video.ready() && (updated || width != scaledWidth || height != scaledHeight)) {
                            auto plane = enlarge ? nullptr : video.sharedNv12();
                            if (!legacyFrames && width > 0 && height > 0 &&
                                VideoBga::fitsSlot(uint64_t(width)*height, plane ? plane->capacity() : 0)) {
                                for(auto& slot:frames){
                                    if(slot&&slot.use_count()!=1)continue;
                                    // Pair the observed final consumer refcount
                                    // release with an acquire before overwriting.
                                    // MSVC's count read itself is not acquire.
                                    if(slot)std::atomic_thread_fence(std::memory_order_acquire);
                                    // Discard an exclusive old-size slot on this worker;
                                    // vector growth cannot inflate retained pool capacity.
                                    if(slot&&(slot->width!=width||slot->height!=height))slot.reset();
#ifdef BMS_HUD_FRAME_PROBE
                                    if(slot)++VideoFrameMetrics::reused;
#endif
                                    if(!slot)slot=std::make_shared<Frame>();
                                    frame=slot;break;
                                }
                            }
                            if(!frame){
#ifdef BMS_HUD_FRAME_PROBE
                                if(!legacyFrames)++VideoFrameMetrics::overflow;
#endif
                                frame=std::make_shared<Frame>();
                            }
                            frame->width=width;frame->height=height;frame->nativeWidth=native.width;frame->nativeHeight=native.height;frame->timeSeconds=video.positionSeconds()/(overrideFps>0?overrideFps/video.frameRate():1);frame->requestedSeconds=time;
#ifdef BMS_HUD_FRAME_PROBE
                            const auto oldCapacity=frame->pixels.capacity();
#endif
                            const auto source = plane ? video.nv12Size() : rgbSize;
                            frame->sourceWidth = source.width;
                            frame->sourceHeight = source.height;
                            frame->plane = std::move(plane);
                            frame->nv12Matrix = video.nv12Matrix();
                            frame->nv12FullRange = video.nv12FullRange();
                            frame->plan = frame->plane ? plan : nullptr;
                            frame->partial = false;
                            frame->prepared.clear();
                            std::vector<uint32_t>().swap(frame->fallback);
                            frame->fallbackCapacity.store(0);
                            if (frame->plane) {
                                std::lock_guard lock(plan->mutex);
                                if (width > 0 && plan->width == width && plan->height == height) {
                                    frame->partial = true;
                                    frame->prepared = plan->regions;
                                }
                            }
                            bool scaled = true;
                            if (frame->plane) {
                                scaled = width > 0 && height > 0 && uint64_t(width) * height * 4 <= 256ull * 1024 * 1024;
                                if (scaled && frame->partial)
                                    scaler.scaleRegions(frame->plane->data(),source.width,source.height,
                                        frame->nv12Matrix,frame->nv12FullRange,width,height,frame->prepared,frame->pixels);
                                else if (scaled)
                                    scaler.scaleNv12(frame->plane->data(),source.width,source.height,
                                        frame->nv12Matrix,frame->nv12FullRange,width,height,frame->pixels);
                            } else {
                                const auto& pixels = video.pixels();
                                if (enlarge) {
                                    // A canvas resize can reuse the same enlarged source frame.
                                    if (updated || resampledRgb.empty()) {
                                        scaled = fsr1.scale(native, rgbSize, pixels, resampledRgb) ||
                                                 rgbResampler.scale(native.width, native.height, pixels,
                                                                    rgbSize.width, rgbSize.height, resampledRgb);
                                        if (!scaled) resampledRgb.clear();
                                    }
                                    if (scaled)
                                        scaled = scaler.scale(source.width, source.height, resampledRgb, width, height, frame->pixels);
                                } else if (rgbSize != native && bms::VideoFrameSize{width, height} != rgbSize) {
                                    scaled = rgbResampler.scale(native.width, native.height, pixels,
                                                                 rgbSize.width, rgbSize.height, resampledRgb) &&
                                             scaler.scale(source.width, source.height, resampledRgb, width, height, frame->pixels);
                                } else {
                                    scaled = scaler.scale(native.width, native.height, pixels, width, height, frame->pixels);
                                }
                            }
#ifdef BMS_HUD_FRAME_PROBE
                            VideoFrameMetrics::capacity(oldCapacity,frame->pixels.capacity());
#endif
                            if (scaled) {
                                frame->generation = ++generation;
                                scaledWidth = width; scaledHeight = height;
                            } else frame.reset();
                        }
                        // Also recheck late RGB fallbacks on requests with no new frame.
                        trimCache(video, frames);
                        {
                            std::lock_guard lock(mutex_);
                            if (stopping_) break;
                            if (frame) latest_ = std::move(frame);
                            completed_ = consumed;
                        }
                        changed_.notify_all();
                    }
                }
            } catch (...) { /* An optional broken video must not abort song loading. */ }
            if (SUCCEEDED(initialized)) CoUninitialize();
            { std::lock_guard lock(mutex_); finished_ = true; }
            changed_.notify_all();
        });
        return true;
    }
    void request(double time, int width, int height, bool force = false) {
        bool queued;
        { std::lock_guard lock(mutex_); queued = enqueue(time, width, height, force); }
        if (queued) changed_.notify_all();
    }
    bool update(double time) {
        bool changed, queued;
        { std::lock_guard lock(mutex_); queued = enqueue(time, desiredWidth_, desiredHeight_, false);
          const uint64_t generation = latest_ ? latest_->generation : 0;
          changed = generation != observed_; observed_ = generation; }
        if (queued) changed_.notify_all();
        return changed;
    }
    // Called by the loading worker (or before restarting audio), never by the
    // gameplay frame loop. Opening the reader alone does not prepare a frame.
    bool waitUntilPrepared(const std::atomic_bool* cancelled = nullptr) {
        std::unique_lock lock(mutex_);
        const auto requested = request_;
        while (!stopping_ && !finished_ && completed_ < requested) {
            if (cancelled && cancelled->load()) return false;
            changed_.wait_for(lock, std::chrono::milliseconds(20));
        }
        return !stopping_ && latest_ && !(cancelled && cancelled->load());
    }
    std::shared_ptr<const Frame> frame() const { std::lock_guard lock(mutex_); return latest_; }
    bool ready() const { return static_cast<bool>(frame()); }
};
