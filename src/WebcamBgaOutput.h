#pragma once
#include "BgaSourceImage.h"
#include "VideoFrameScaler.h"
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

#pragma comment(lib, "mf.lib") // MFEnumDeviceSources

namespace bms {

// Camera frames never enter the recording or asset caches. Bound both the source
// and the presentation pool even for a device that advertises very large modes.
inline constexpr uint64_t webcamMaxSourcePixels = 1920ull * 1080;
inline constexpr int webcamMaxPreviewSide = 960;

inline bool copyWebcamRgb32(const BYTE* data, size_t length, size_t firstRow, LONG stride,
    int width, int height, std::vector<uint32_t>& pixels) noexcept {
    if (!data || width <= 0 || height <= 0 || uint64_t(width) * height > webcamMaxSourcePixels) return false;
    const size_t rowBytes = size_t(width) * 4;
    const uint64_t pitch = stride < 0 ? uint64_t(-int64_t(stride)) : uint64_t(stride);
    const uint64_t span = pitch * uint64_t(height - 1);
    if (pitch < rowBytes || firstRow > length || (stride < 0 ? span > firstRow : span > length - firstRow)) return false;
    const uint64_t bottom = stride < 0 ? firstRow : uint64_t(firstRow) + span;
    if (bottom > length || rowBytes > length - size_t(bottom)) return false;
    try { pixels.resize(size_t(width) * height); } catch (...) { return false; }
    for (int y = 0; y < height; ++y) {
        const size_t offset = stride < 0 ? firstRow - size_t(pitch * y) : firstRow + size_t(pitch * y);
        auto* row = pixels.data() + size_t(y) * width;
        std::memcpy(row, data + offset, rowBytes);
        for (int x = 0; x < width; ++x) row[x] |= 0xff000000u;
    }
    return true;
}

inline bool composeWebcamPreview(int sourceWidth, int sourceHeight, const std::vector<uint32_t>& source,
    int targetWidth, int targetHeight, VideoFrameScaler& scaler, std::vector<uint32_t>& scaled, BgaSourceImage& result) {
    if (sourceWidth <= 0 || sourceHeight <= 0 || targetWidth <= 0 || targetHeight <= 0) return false;
    const double previewScale = std::min(1.0, double(webcamMaxPreviewSide) / std::max(targetWidth, targetHeight));
    const int width = std::max(1, int(targetWidth * previewScale)), height = std::max(1, int(targetHeight * previewScale));
    const double fit = std::min(double(width) / sourceWidth, double(height) / sourceHeight);
    const int imageWidth = std::clamp(int(std::lround(sourceWidth * fit)), 1, width);
    const int imageHeight = std::clamp(int(std::lround(sourceHeight * fit)), 1, height);
    if (!scaler.scale(sourceWidth, sourceHeight, source, imageWidth, imageHeight, scaled)) return false;
    result.width = width; result.height = height;
    result.pixels.assign(size_t(width) * height, 0xff000000u);
    const int left = (width - imageWidth) / 2, top = (height - imageHeight) / 2;
    for (int y = 0; y < imageHeight; ++y)
        std::copy_n(scaled.data() + size_t(y) * imageWidth, imageWidth, result.pixels.data() + size_t(top + y) * width + left);
    return true;
}

class WebcamBgaOutput {
public:
    enum class Status { Idle, Opening, Live, Unavailable };
    struct Frame : BgaSourceImage { uint64_t generation{}; };
    struct Snapshot { Status status{Status::Idle}; std::shared_ptr<const Frame> frame; };
private:
    template<class T> using ComPtr = Microsoft::WRL::ComPtr<T>;
    static constexpr DWORD stream = static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
    struct Session {
        std::mutex mutex;
        std::condition_variable changed;
        bool stopped{}, sampleReady{};
        HRESULT sampleStatus{S_OK};
        DWORD flags{};
        ComPtr<IMFSample> sample;
        int width{}, height{};
        Status status{Status::Opening};
        std::shared_ptr<const Frame> latest;
    };
    class Callback final : public IMFSourceReaderCallback {
        std::atomic<ULONG> refs_{1};
        std::shared_ptr<Session> session_;
    public:
        explicit Callback(std::shared_ptr<Session> session) : session_(std::move(session)) {}
        STDMETHODIMP QueryInterface(REFIID iid, void** object) override {
            if (!object) return E_POINTER;
            *object = nullptr;
            if (iid != IID_IUnknown && iid != __uuidof(IMFSourceReaderCallback)) return E_NOINTERFACE;
            *object = static_cast<IMFSourceReaderCallback*>(this); AddRef(); return S_OK;
        }
        STDMETHODIMP_(ULONG) AddRef() override { return ++refs_; }
        STDMETHODIMP_(ULONG) Release() override { const auto left = --refs_; if (!left) delete this; return left; }
        STDMETHODIMP OnReadSample(HRESULT status, DWORD, DWORD flags, LONGLONG, IMFSample* sample) override {
            auto& s = *session_;
            { std::lock_guard lock(s.mutex); if (s.stopped) return S_OK;
              s.sampleStatus = status; s.flags = flags; s.sample = sample; s.sampleReady = true; }
            s.changed.notify_one(); return S_OK;
        }
        STDMETHODIMP OnEvent(DWORD, IMFMediaEvent*) override { return S_OK; }
        STDMETHODIMP OnFlush(DWORD) override { return S_OK; }
    };
    struct Devices {
        IMFActivate** items{}; UINT32 count{};
        ~Devices() { if(items)for (UINT32 i=0;i<count;++i) if(items[i])items[i]->Release(); CoTaskMemFree(items); }
    };
    struct Camera {
        ComPtr<IMFActivate> device;
        ComPtr<IMFMediaSource> source;
        ComPtr<IMFSourceReader> reader;
        ~Camera() {
            if (reader) reader->Flush(stream);
            if (source) source->Shutdown();
            reader.Reset();
            if (device) device->ShutdownObject();
        }
    };
    struct Format { UINT32 width{}, height{}; LONG stride{}; };
    static bool readFormat(IMFSourceReader* reader, Format& format) {
        ComPtr<IMFMediaType> type;
        GUID subtype{};
        if (FAILED(reader->GetCurrentMediaType(stream, &type)) || FAILED(type->GetGUID(MF_MT_SUBTYPE, &subtype)) || subtype != MFVideoFormat_RGB32 ||
            FAILED(MFGetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, &format.width, &format.height)) ||
            !format.width || !format.height || uint64_t(format.width)*format.height > webcamMaxSourcePixels) return false;
        UINT32 stride{};
        if (SUCCEEDED(type->GetUINT32(MF_MT_DEFAULT_STRIDE, &stride))) format.stride = static_cast<LONG>(stride);
        else if (FAILED(MFGetStrideForBitmapInfoHeader(MFVideoFormat_RGB32.Data1, format.width, &format.stride))) return false;
        return true;
    }
    static bool configureReader(IMFSourceReader* reader, Format& format) {
        if (FAILED(reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE)) ||
            FAILED(reader->SetStreamSelection(stream, TRUE))) return false;
        ComPtr<IMFMediaType> preferred;
        uint64_t best = (std::numeric_limits<uint64_t>::max)();
        for (DWORD i=0;i<256;++i) {
            ComPtr<IMFMediaType> type;
            if (FAILED(reader->GetNativeMediaType(stream, i, &type))) break;
            UINT32 w{},h{},num{},den{};
            if (FAILED(MFGetAttributeSize(type.Get(),MF_MT_FRAME_SIZE,&w,&h)) || !w || !h || uint64_t(w)*h>webcamMaxSourcePixels) continue;
            MFGetAttributeRatio(type.Get(),MF_MT_FRAME_RATE,&num,&den);
            const double fps=den?double(num)/den:30.0;
            const uint64_t score=uint64_t(std::abs(int(w)-640)+std::abs(int(h)-480))*100 + uint64_t(std::min(1000.0,std::abs(fps-30.0))*10);
            if (score<best) { best=score; preferred=type; }
        }
        if (preferred) reader->SetCurrentMediaType(stream,nullptr,preferred.Get());
        ComPtr<IMFMediaType> output;
        return SUCCEEDED(MFCreateMediaType(&output)) && SUCCEEDED(output->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video)) &&
            SUCCEEDED(output->SetGUID(MF_MT_SUBTYPE,MFVideoFormat_RGB32)) &&
            SUCCEEDED(reader->SetCurrentMediaType(stream,nullptr,output.Get())) && readFormat(reader,format);
    }
    static bool copySample(IMFSample* sample, const Format& format, std::vector<uint32_t>& pixels) {
        ComPtr<IMFMediaBuffer> buffer;
        if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) return false;
        ComPtr<IMF2DBuffer2> twoD;
        if (SUCCEEDED(buffer.As(&twoD))) {
            BYTE* top{},*base{}; LONG pitch{}; DWORD length{};
            if (SUCCEEDED(twoD->Lock2DSize(MF2DBuffer_LockFlags_Read,&top,&pitch,&base,&length))) {
                const auto first=reinterpret_cast<uintptr_t>(top), start=reinterpret_cast<uintptr_t>(base);
                const bool ok=first>=start&&copyWebcamRgb32(base,length,size_t(first-start),pitch,int(format.width),int(format.height),pixels);
                twoD->Unlock2D(); return ok;
            }
        }
        BYTE* bytes{}; DWORD length{};
        if (FAILED(buffer->Lock(&bytes,nullptr,&length))) return false;
        const size_t first=format.stride<0?size_t(-int64_t(format.stride))*size_t(format.height-1):0;
        const bool ok=copyWebcamRgb32(bytes,length,first,format.stride,int(format.width),int(format.height),pixels);
        buffer->Unlock(); return ok;
    }
    static bool stopped(const std::shared_ptr<Session>& session) {
        std::lock_guard lock(session->mutex); return session->stopped;
    }
    std::mutex mutex_;
    std::condition_variable changed_;
    std::thread worker_;
    std::shared_ptr<Session> pending_;
    std::shared_ptr<Session> current_; // UI thread only
    bool shutdown_{};
    uint64_t generation_{}; // worker only

    void capture(const std::shared_ptr<Session>& session, Camera& camera, Format format) {
        std::array<std::shared_ptr<Frame>,3> pool;
        std::vector<uint32_t> source,scaled;
        VideoFrameScaler scaler;
        auto nextFrame=std::chrono::steady_clock::time_point{};
        auto lastPublished=std::chrono::steady_clock::now();
        while (!stopped(session)) {
            if (FAILED(camera.reader->ReadSample(stream,0,nullptr,nullptr,nullptr,nullptr))) return;
            ComPtr<IMFSample> sample; DWORD flags{}; int width{},height{};
            {
                std::unique_lock lock(session->mutex);
                if (!session->changed.wait_for(lock,std::chrono::seconds(5),[&]{return session->stopped||session->sampleReady;}) || session->stopped) return;
                session->sampleReady=false;
                if (FAILED(session->sampleStatus)) return;
                flags=session->flags; sample=std::move(session->sample);width=session->width;height=session->height;
            }
            if (flags&(MF_SOURCE_READERF_ERROR|MF_SOURCE_READERF_ENDOFSTREAM)) return;
            if ((flags&MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) && !readFormat(camera.reader.Get(),format)) return;
            const auto now=std::chrono::steady_clock::now();
            if(now-lastPublished>std::chrono::seconds(5))return;
            if(!sample || now<nextFrame)continue;
            nextFrame=now+std::chrono::milliseconds(33);
            std::shared_ptr<Frame> frame;
            for(auto& slot:pool) {
                if(slot&&slot.use_count()!=1)continue;
                if(!slot)slot=std::make_shared<Frame>();
                frame=slot;break;
            }
            if(!frame)continue;
            if(!copySample(sample.Get(),format,source)||!composeWebcamPreview(int(format.width),int(format.height),source,width,height,scaler,scaled,*frame))continue;
            frame->generation=++generation_;
            {std::lock_guard lock(session->mutex);if(session->stopped)return;session->latest=frame;session->status=Status::Live;}
            lastPublished=now;
        }
    }
    void openCamera(const std::shared_ptr<Session>& session) {
        ComPtr<IMFAttributes> search;
        Devices devices;
        if (FAILED(MFCreateAttributes(&search,1)) || FAILED(search->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID)) ||
            FAILED(MFEnumDeviceSources(search.Get(),&devices.items,&devices.count))) return;
        for(UINT32 i=0;i<devices.count&&!stopped(session);++i) {
            Camera camera;
            camera.device=devices.items[i];
            if(FAILED(camera.device->ActivateObject(IID_PPV_ARGS(&camera.source)))||stopped(session))continue;
            ComPtr<IMFSourceReaderCallback> callback;callback.Attach(new Callback(session));
            ComPtr<IMFAttributes> options;
            if(FAILED(MFCreateAttributes(&options,2))||FAILED(options->SetUnknown(MF_SOURCE_READER_ASYNC_CALLBACK,callback.Get()))||
                FAILED(options->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING,TRUE))||
                FAILED(MFCreateSourceReaderFromMediaSource(camera.source.Get(),options.Get(),&camera.reader)))continue;
            Format format;
            if(!configureReader(camera.reader.Get(),format))continue;
            capture(session,camera,format);
            {std::lock_guard lock(session->mutex);session->latest.reset();if(!session->stopped)session->status=Status::Unavailable;}
            return;
        }
    }
    void run() noexcept {
        const HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        const bool initialized=SUCCEEDED(com)&&SUCCEEDED(MFStartup(MF_VERSION));
        for(;;) {
            std::shared_ptr<Session> session;
            {std::unique_lock lock(mutex_);changed_.wait(lock,[&]{return shutdown_||pending_;});if(shutdown_)break;session=std::exchange(pending_,{});}
            if(initialized&&!stopped(session))try{openCamera(session);}catch(...){}
            {std::lock_guard lock(session->mutex);session->latest.reset();if(!session->stopped)session->status=Status::Unavailable;}
        }
        if(initialized)MFShutdown();
        if(SUCCEEDED(com))CoUninitialize();
    }
public:
    ~WebcamBgaOutput(){shutdown();}
    bool active() const noexcept {return static_cast<bool>(current_);}
    void start(int width,int height) noexcept {
        if(current_)return;
        try {
            auto session=std::make_shared<Session>();session->width=width;session->height=height;
            if(!worker_.joinable())try{worker_=std::thread([this]{run();});}catch(...){session->status=Status::Unavailable;current_=std::move(session);return;}
            {std::lock_guard lock(mutex_);pending_=session;current_=std::move(session);}
            changed_.notify_one();
        } catch (...) {}
    }
    void stop() noexcept {
        if(!current_)return;
        auto session=std::exchange(current_,{});
        {std::lock_guard lock(session->mutex);session->stopped=true;session->latest.reset();}
        session->changed.notify_one();
        {std::lock_guard lock(mutex_);if(pending_==session)pending_.reset();}
    }
    void shutdown() noexcept {
        stop();
        {std::lock_guard lock(mutex_);shutdown_=true;}
        changed_.notify_one();
        if(worker_.joinable())worker_.join();
    }
    Snapshot snapshot(int width,int height) {
        if(!current_)return {};
        std::lock_guard lock(current_->mutex);
        current_->width=width;current_->height=height;
        return {current_->status,current_->latest};
    }
};

} // namespace bms
