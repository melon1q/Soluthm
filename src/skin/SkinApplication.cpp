#include "SkinApplication.h"
#include "SelectionSlotLayout.h"
#include "HudFrameProbe.h"
#include "FrameProfiler.h"
#include "SkinInternal.h"
#include "SkinAnchors.h"
#include "beatoraja/BeatorajaSkin.h"
#include <d3d11.h>
#include <d2d1_1.h>
#include <wrl/client.h>
#include <array>
#include <map>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace soluthm::skin {
using Microsoft::WRL::ComPtr;
namespace {
// Every valid image in the folder is a candidate; the first by case-insensitive file name wins, so
// extra files no longer disable the whole part. Decoding is by content, so the extension is immaterial.
std::optional<SkinResource> externalGearImage(const std::filesystem::path& folder, const std::string& id) {
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->is_regular_file(ec)) files.push_back(it->path());
        if (ec) return {};
    }
    if (ec) return {};
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) {
        return _wcsicmp(a.filename().c_str(), b.filename().c_str()) < 0;
    });
    for (const auto& path : files) {
        const auto size = std::filesystem::file_size(path, ec);
        if (ec || !size || size > 16u * 1024 * 1024) continue;
        auto bytes = std::make_shared<Bytes>(static_cast<size_t>(size));
        std::ifstream file(path, std::ios::binary);
        if (!file.read(reinterpret_cast<char*>(bytes->data()), static_cast<std::streamsize>(size))) continue;
        const bool png = bytes->size() >= 8 && (*bytes)[0] == 0x89 && (*bytes)[1] == 'P';
        SkinResource image{id, "assets/images/" + id + (png ? ".png" : ".jpg"), {}, std::move(bytes)};
        try {
            detail::imageInfo(image, Limits{});
            detail::verifyRenderableImage(image);
        } catch (const detail::Failure&) { continue; }
        return image;
    }
    return std::nullopt;
}

bool applyExternalGear(SkinPackage& package, const std::filesystem::path& root, std::vector<std::wstring>& warnings) {
    if (!package.screens.contains(ScreenKind::Play)) return false;
    bool applied = false;
    for (const auto& [role, directory] : {
        std::pair{"black-key", L"Buttons-Black"}, {"white-key", L"Buttons-White"}, {"disc", L"Scratch"}}) {
        std::string id = std::string("external-") + role;
        while (package.manifest.resourcePaths.contains(id)) id += "-override";
        auto image = externalGearImage(root / L"Gear" / directory, id);
        if (!image) continue;
        auto candidate = package;
        bool changed = false;
        for (auto& element : candidate.screens.at(ScreenKind::Play).elements) {
            if (element.kind != ElementKind::Image || !element.extensions[L"nativeGearPart"].boolean) continue;
            const bool scratch = std::string_view(role) == "disc" &&
                (element.id == "gear-scratch-disc" || element.id == "gear-scratch-disc-p2");
            if (element.resource != role && !scratch) continue;
            element.resource = id;
            element.source.reset();
            element.sprite.reset();
            changed = true;
        }
        if (!changed) {
            warnings.push_back(L"Gear/" + std::wstring(directory) + L" was ignored: the skin's play screen has no "
                L"nativeGearPart image element for '" + std::wstring(role, role + std::strlen(role)) + L"'.");
            continue;
        }
        candidate.manifest.resourcePaths.emplace(id, ResourcePath{image->path});
        candidate.resources.emplace(id, std::move(*image));
        if (auto valid = SkinLoader{}.prepare(std::move(candidate)); valid) {
            package = *valid.package;
            applied = true;
        }
    }
    return applied;
}
void ensureSelectionRecordElements(SkinScreen& screen) {
    struct Definition { const char* id; const char* binding; const char* text; double y; };
    constexpr Definition definitions[]{
        {"record-best-score","select.record.bestScore","NO RECORD",540},
        {"record-best-rank","select.record.bestRank","",584},
        {"record-clear-type","select.record.clearType","",628},
        {"record-max-combo","select.record.maxCombo","",672}
    };
    for(const auto& definition:definitions) {
        const bool exists=std::any_of(screen.elements.begin(),screen.elements.end(),[&](const SkinElement& e){
            return e.id==definition.id||e.binding==definition.binding;
        });
        if(exists)continue;
        SkinElement e;e.id=definition.id;e.kind=ElementKind::Text;e.binding=definition.binding;e.text=definition.text;e.defaultValue=std::string(definition.text);
        e.x=24;e.y=definition.y;e.width=1212;e.height=40;e.z=100+static_cast<std::int32_t>(&definition-definitions);
        e.textStyle.fontSize=28;e.textStyle.align=TextAlign::Left;e.textStyle.verticalAlign=TextVerticalAlign::Center;e.tint={226,232,240,255};
        screen.elements.push_back(std::move(e));
    }
    std::stable_sort(screen.elements.begin(),screen.elements.end(),[](const SkinElement& a,const SkinElement& b){return a.z<b.z;});
}
void check(HRESULT value,const char* message) {
    if(FAILED(value))detail::fail(ErrorCode::InvalidImage,"skin application",message);
}
struct OverlayPixels {
    HDC dc{};HBITMAP bitmap{};HGDIOBJ original{};BYTE* pixels{};
    ~OverlayPixels(){if(dc&&original)SelectObject(dc,original);if(bitmap)DeleteObject(bitmap);if(dc)DeleteDC(dc);}
    void create(int w,int h) {
        dc=CreateCompatibleDC(nullptr);BITMAPINFO info{};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=w;info.bmiHeader.biHeight=-h;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;
        bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,reinterpret_cast<void**>(&pixels),nullptr,0);
        if(!dc||!bitmap||!pixels)detail::fail(ErrorCode::AllocationFailed,"skin application","Cannot allocate overlay bitmap");
        original=SelectObject(dc,bitmap);
    }
};
struct Surface {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Texture2D> texture,staging;
    ComPtr<ID2D1Factory> factory;ComPtr<ID2D1RenderTarget> target;
    int width{},height{};
    ~Surface(){GdiFlush();if(context){context->ClearState();context->Flush();}}
    static void validateSize(int w,int h) {
        if(w<=0||h<=0||w>8192||h>8192||std::uint64_t(w)*h>(16u<<20))
            detail::fail(ErrorCode::LimitExceeded,"skin application","Overlay viewport exceeds supported dimensions");
    }
    void create(int w,int h,bool modern) {
        validateSize(w,h);
        auto result=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context);
        if(FAILED(result))check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context),"Cannot create overlay device");
        D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=1;d.ArraySize=1;
        d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;d.SampleDesc.Count=1;d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        check(device->CreateTexture2D(&d,nullptr,&texture),"Cannot create overlay surface");
        d.BindFlags=0;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        check(device->CreateTexture2D(&d,nullptr,&staging),"Cannot create overlay staging surface");
        ComPtr<IDXGISurface> surface;check(texture.As(&surface),"Cannot get overlay DXGI surface");
        if(modern){
            ComPtr<IDXGIDevice> dxgi;ComPtr<ID2D1Device> graphics;
            ComPtr<ID2D1DeviceContext> drawing;ComPtr<ID2D1Bitmap1> bitmap;
            if(SUCCEEDED(device.As(&dxgi))&&SUCCEEDED(D2D1CreateDevice(dxgi.Get(),nullptr,&graphics))&&
               SUCCEEDED(graphics->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,&drawing))&&
               SUCCEEDED(drawing->CreateBitmapFromDxgiSurface(surface.Get(),
                D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                    D2D1::PixelFormat(d.Format,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96),&bitmap))){
                drawing->SetTarget(bitmap.Get());target=drawing;width=w;height=h;return;
            }
        }
        check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf()),"Cannot create overlay factory");
        check(factory->CreateDxgiSurfaceRenderTarget(surface.Get(),D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(d.Format,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96),&target),"Cannot create overlay target");
        width=w;height=h;
    }
    void readback(OverlayPixels& output) {
        HUD_SCOPE(Readback);HUD_COUNT(Readbacks);
        FRAME_STAGE(Readback);frameprof::note(frameprof::Counter::Readbacks);
        GdiFlush();context->CopyResource(staging.Get(),texture.Get());D3D11_MAPPED_SUBRESOURCE mapped{};
        check(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped),"Cannot read overlay surface");
        for(int y=0;y<height;++y)std::copy_n(static_cast<const BYTE*>(mapped.pData)+std::size_t(y)*mapped.RowPitch,std::size_t(width)*4,output.pixels+std::size_t(y)*width*4);
        context->Unmap(staging.Get(),0);
    }
};
}
struct SkinApplication::Impl {
    bool externalGear{};
    bool deferredDc{};
    int width{},height{};
    float pointerX=-1,pointerY=-1;
    std::shared_ptr<const SkinPackage> package,source;
    SkinGearState gear;
    std::unique_ptr<Surface> surface;
    std::array<std::unique_ptr<SkinRenderer>,6> renderers;
    SkinRenderer gpu;
    ComPtr<ID2D1RenderTarget> gpuTarget;
    ComPtr<ID2D1Bitmap1> gpuResult;
    float gpuWidth{},gpuHeight{};
    ScreenKind gpuScreen=ScreenKind::Play;
    bool gpuFailed{},gpuEntered{},cpuFailed{};
    std::array<bool,6> entered{};
    std::optional<ScreenKind> scene;
    // The renderer whose buttons are on screen. A result can also be drawn through GDI, by its own renderer.
    SkinRenderer* controls() noexcept {
        if(gpuEntered&&!gpuFailed)return &gpu;
        const auto result=static_cast<std::size_t>(ScreenKind::Result);
        if(scene==ScreenKind::Result&&entered[result]&&!cpuFailed)return renderers[result].get();
        return gpuFailed?nullptr:&gpu;
    }
    using Clock = std::chrono::steady_clock;
    Clock::time_point beatorajaPausedAt{};
    Clock::duration beatorajaPausedTotal{};
    std::array<std::optional<Clock::duration>,beatorajaTimerIds.size()> beatorajaTimers{};
    struct GpuBox {ScreenKind screen{};unsigned width{},height{};std::vector<std::uint32_t> pixels;};
    std::map<std::string,GpuBox,std::less<>> gpuBoxes; // beatoraja box images to give the GPU renderer after each prepare
    Clock::duration beatorajaNow() const noexcept {
        const auto now=beatorajaPausedAt==Clock::time_point{}?Clock::now():beatorajaPausedAt;
        return now.time_since_epoch()-beatorajaPausedTotal;
    }
    BeatorajaTimerAges beatorajaAges() const noexcept {
        BeatorajaTimerAges ages;
        const auto now=beatorajaNow();
        for(std::size_t i=0;i<ages.size();++i)
            ages[i]=beatorajaTimers[i]?std::chrono::duration<double>(now-*beatorajaTimers[i]).count():-1;
        return ages;
    }
    bool judgementRainbow{},needsText=true,imageHud{},playGraphs{};
    double judgementOffset{},anchorX{},anchorY{},anchorWidth{},anchorHeight{};
    struct CachedOverlay {
        std::unique_ptr<OverlayPixels> pixels;
        std::optional<ScreenKind> screen;
        std::size_t revision{};
    };
    std::array<CachedOverlay,3> overlays;
    void invalidateOverlays() noexcept {for(auto& overlay:overlays)overlay.screen.reset();}
    std::uint64_t readbacks{};
    std::vector<std::uint32_t> gaugeGraphColors;
    int attemptedWidth{},attemptedHeight{};
    void resize(int w,int h) {
        auto next=std::make_unique<Surface>();next->create(w,h,package->beatoraja);
        std::array<std::unique_ptr<SkinRenderer>,6> prepared;
        for(const auto& [kind,screen]:package->screens) {
            (void)screen;auto renderer=std::make_unique<SkinRenderer>();
            if(auto error=renderer->prepare(package,kind,next->target.Get()))throw detail::Failure{*error};
            renderer->setPointer(pointerX,pointerY);
            renderer->setAnimationPaused(beatorajaPausedAt!=Clock::time_point{});
            if(deferredDc)for(const auto& [mode,box]:gpuBoxes)
                if(box.screen==kind)renderer->updateBox(mode,box.pixels.data(),box.width,box.height);
            prepared[static_cast<std::size_t>(kind)]=std::move(renderer);
        }
        width=w;height=h;renderers=std::move(prepared);surface=std::move(next);
        GdiFlush();overlays={};cpuFailed=false;entered.fill(false);scene.reset();
    }
    // What the host asks of the package itself. Known before any renderer exists.
    void inspectPackage() {
        needsText=false;imageHud=false;playGraphs=false;
        const auto play=package->screens.find(ScreenKind::Play);
        gaugeGraphColors.clear();
        for(const auto kind:{ScreenKind::Play,ScreenKind::Result})
            if(const auto found=package->screens.find(kind);found!=package->screens.end())
                for(const auto& e:found->second.elements)
                    if(e.beatoraja&&e.beatoraja->kind==BeatorajaLayer::Kind::Distribution){
                        playGraphs=true;
                        if(e.beatoraja->ref==4&&gaugeGraphColors.empty())gaugeGraphColors=e.beatoraja->colors;
                    }
        if(play==package->screens.end())needsText=true;
        else for(const auto& e:play->second.elements)if(e.visible){if(e.binding=="play.judgement"||(e.binding=="play.judgementCombo"&&!e.hud.images()))needsText=true;if(e.binding=="play.judgementCombo"&&e.hud.images())imageHud=true;}
    }
};
SkinApplication::SkinApplication()=default;
SkinApplication::~SkinApplication()=default;
void SkinApplication::clear() noexcept {impl_.reset();error_.reset();}
void SkinApplication::setGearState(const SkinGearState& state) noexcept {
    if(!impl_)return;
    auto visual=state;
    if(playfieldPackage()&&!impl_->externalGear) {
        // Imported elements use the viewport and pass split. The native gear's
        // animated state does not affect their authored image and text layers.
        visual=SkinGearState{};
        visual.mode=state.mode;
        visual.active=state.active;
        visual.mirrorUi=state.mirrorUi;
        // beatoraja offset 1/2 layers turn with the turntable, so they still need its angle.
        if(const auto* screen=screenLayout(ScreenKind::Play))
            for(const auto& e:screen->elements)if(e.beatoraja&&e.beatoraja->turntable){visual.rotation=state.rotation;break;}
    }
    if(impl_->gear==visual)return;
    impl_->gear=std::move(visual);
    impl_->invalidateOverlays();
}
bool SkinApplication::hasKeyGuides() const noexcept {
    if(!impl_)return false;
    const auto& renderer=impl_->renderers[static_cast<size_t>(ScreenKind::Play)];
    return renderer&&renderer->hasKeyGuides();
}
bool SkinApplication::supportsGearMode(int mode) const noexcept {
    if(mode<=0)return impl_!=nullptr;
    if(!impl_)return false;
    const auto& renderer=impl_->renderers[static_cast<size_t>(ScreenKind::Play)];
    return renderer&&renderer->supportsGearMode(mode);
}
void SkinApplication::setAnimationPaused(bool paused) noexcept {
    if(!impl_)return;
    const auto now=Impl::Clock::now();
    if(paused&&impl_->beatorajaPausedAt==Impl::Clock::time_point{})impl_->beatorajaPausedAt=now;
    else if(!paused&&impl_->beatorajaPausedAt!=Impl::Clock::time_point{}){
        impl_->beatorajaPausedTotal+=now-impl_->beatorajaPausedAt;
        impl_->beatorajaPausedAt={};
    }
    for(auto& r:impl_->renderers)if(r)r->setAnimationPaused(paused);
    impl_->gpu.setAnimationPaused(paused);impl_->invalidateOverlays();
}
void SkinApplication::setPointer(float x,float y) noexcept {
    if(!impl_)return;
    impl_->pointerX=x;impl_->pointerY=y;
    for(auto& r:impl_->renderers)if(r)r->setPointer(x,y);
    impl_->gpu.setPointer(x,y);
}
void SkinApplication::emit(std::string_view event) noexcept {
    if(!impl_)return;
    if(event=="play.reset")impl_->beatorajaTimers={};
    else if(event=="play.ready")impl_->beatorajaTimers[0]=impl_->beatorajaNow();
    else if(event=="play.start")impl_->beatorajaTimers[1]=impl_->beatorajaNow();
    else if(event=="judgement")impl_->beatorajaTimers[2]=impl_->beatorajaNow();
    for(auto& r:impl_->renderers)if(r)r->emit(event);
    impl_->gpu.emit(event);
}
void SkinApplication::setBeatorajaTimer(int id,bool enabled,bool restart) noexcept {
    if(!isBeatoraja())return;
    const auto slot=beatorajaTimerIndex(id);
    if(slot>=beatorajaTimerIds.size())return;
    auto& timer=impl_->beatorajaTimers[slot];
    if(!enabled)timer.reset();
    else if(!timer||restart)timer=impl_->beatorajaNow();
}
bool SkinApplication::isBeatoraja() const noexcept {return impl_&&impl_->package->beatoraja;}
std::pair<int,int> SkinApplication::beatorajaSongBars() const noexcept {
    const auto* layout=isBeatoraja()?screenLayout(ScreenKind::Select):nullptr;
    if(!layout)return {0,0};
    return {static_cast<int>(layout->extensions[L"beatorajaBarSlots"].num(0)),static_cast<int>(layout->extensions[L"beatorajaBarCenter"].num(0))};
}
SkinApplication::BeatorajaSceneTimes SkinApplication::beatorajaSceneTimes(ScreenKind screen) const noexcept {
    const auto* layout=isBeatoraja()?screenLayout(screen):nullptr;
    if(!layout)return {};
    const auto ms=[&](const wchar_t* name){return static_cast<int>(layout->extensions[name].num(0));};
    return {ms(L"beatorajaScene"),ms(L"beatorajaInput"),ms(L"beatorajaFadeout")};
}
int SkinApplication::bmzBpmChangePreviewLeadMs() const noexcept {
    const auto* layout=isBeatoraja()?screenLayout(ScreenKind::Play):nullptr;
    return layout?static_cast<int>(layout->extensions[L"bmzBpmChangePreviewLeadMs"].num(0)):0;
}
int SkinApplication::beatorajaEndingMilliseconds(bool failed) const noexcept {
    const auto* layout=isBeatoraja()?screenLayout(ScreenKind::Play):nullptr;
    if(!layout)return 0;
    return static_cast<int>(layout->extensions[failed?L"beatorajaClose":L"beatorajaFadeout"].num(0));
}
bool SkinApplication::hasBeatorajaHiddenCover() const noexcept {
    const auto* layout=isBeatoraja()?screenLayout(ScreenKind::Play):nullptr;
    return layout&&std::any_of(layout->elements.begin(),layout->elements.end(),
        [](const auto& element){return element.beatoraja&&element.beatoraja->cover==1;});
}
bool SkinApplication::hasBeatorajaLaneCover() const noexcept {
    const auto* layout=isBeatoraja()?screenLayout(ScreenKind::Play):nullptr;
    return layout&&std::any_of(layout->elements.begin(),layout->elements.end(),[](const auto& element){
        const auto* layer=element.beatoraja.get();
        return layer&&layer->kind==BeatorajaLayer::Kind::Slider&&
            (layer->ref==4||layer->ref==5||(element.lua&&element.lua->value&&layer->direction==2));
    });
}
bool SkinApplication::usesBeatorajaGraphs() const noexcept {return impl_&&impl_->playGraphs;}
std::vector<std::uint32_t> SkinApplication::beatorajaGaugeGraphColors() const {return impl_?impl_->gaugeGraphColors:std::vector<std::uint32_t>{};}
bool SkinApplication::animating() const noexcept {
    if(!impl_)return false;
    if(impl_->deferredDc&&impl_->gpu.animating())return true;
    for(auto& r:impl_->renderers)if(r&&r->animating())return true;
    return false;
}
void SkinApplication::setJudgementRainbow(bool enabled) noexcept {if(impl_)impl_->judgementRainbow=enabled;}
void SkinApplication::setJudgementAnchor(double x,double y,double w,double h) noexcept {if(impl_&&(impl_->anchorX!=x||impl_->anchorY!=y||impl_->anchorWidth!=w||impl_->anchorHeight!=h)){impl_->anchorX=x;impl_->anchorY=y;impl_->anchorWidth=w;impl_->anchorHeight=h;impl_->invalidateOverlays();}}
void SkinApplication::redrawOverlays() noexcept {if(impl_)impl_->invalidateOverlays();}
void SkinApplication::setJudgementOffset(double offset) noexcept {if(impl_&&impl_->judgementOffset!=offset){impl_->judgementOffset=offset;impl_->invalidateOverlays();}}
bool SkinApplication::scrolling() const noexcept {return impl_&&impl_->renderers[0]&&impl_->renderers[0]->scrolling();}
bool SkinApplication::hasBox(std::string_view mode,ScreenKind screen) const noexcept {
    const auto* layout=screenLayout(screen);
    if(!layout)return false;
    if(const auto& renderer=impl_->renderers[static_cast<std::size_t>(screen)])return renderer->hasBox(mode);
    return std::any_of(layout->elements.begin(),layout->elements.end(),[&](const auto& e){
        return e.kind==ElementKind::Box&&e.boxMode==mode&&e.visible&&e.opacity!=0&&e.tint.a!=0;
    });
}
void SkinApplication::updateBox(std::string_view mode,const std::uint32_t* pixels,unsigned width,unsigned height,ScreenKind screen) noexcept {
    if(!supports(screen))return;
    if(const auto& renderer=impl_->renderers[static_cast<std::size_t>(screen)];
       renderer&&renderer->updateBox(mode,pixels,width,height))impl_->invalidateOverlays();
    // Beatoraja screens other than Play draw on the GPU renderer, which is prepared later and again on a new target.
    if(!isBeatoraja()||screen==ScreenKind::Play||!pixels||!width||!height)return;
    try {
        auto& box=impl_->gpuBoxes[std::string(mode)];
        box.screen=screen;box.width=width;box.height=height;
        box.pixels.assign(pixels,pixels+std::size_t(width)*height);
    } catch(...) {impl_->gpuBoxes.erase(std::string(mode));return;}
    if(impl_->gpuTarget&&impl_->gpuScreen==screen&&!impl_->gpuFailed)impl_->gpu.updateBox(mode,pixels,width,height);
}
void SkinApplication::enterScreen(ScreenKind screen) noexcept {
    if(!supports(screen))return;
    const auto index=static_cast<std::size_t>(screen);
    if(const auto& renderer=impl_->renderers[index])renderer->emit("screen.enter");
    impl_->entered[index]=true;impl_->invalidateOverlays();
    if(screen==ScreenKind::Play&&impl_->gpuTarget){impl_->gpu.emit("screen.enter");impl_->gpuEntered=true;}
    else if(screen!=ScreenKind::SongInformation&&screen!=ScreenKind::SettingsSummary)impl_->gpuEntered=false;
    if(screen!=ScreenKind::SongInformation&&screen!=ScreenKind::SettingsSummary)impl_->scene=screen;
}
bool SkinApplication::active() const noexcept {return impl_!=nullptr;}
const SkinManifest* SkinApplication::manifest() const noexcept {return impl_?&impl_->package->manifest:nullptr;}
std::shared_ptr<const Bytes> SkinApplication::hitSplash() const noexcept {
    return impl_ ? impl_->package->hitSplash : nullptr;
}
bool SkinApplication::hasExternalGear() const noexcept { return impl_ && impl_->externalGear; }
bool SkinApplication::ownsJudgement() const noexcept {
    if(!impl_||impl_->gpuFailed||impl_->cpuFailed)return false;
    const auto screen=impl_->package->screens.find(ScreenKind::Play);if(screen==impl_->package->screens.end())return false;
    return std::any_of(screen->second.elements.begin(),screen->second.elements.end(),[](const SkinElement& e){
        return (e.beatoraja&&e.beatoraja->judge>=0&&(e.kind==ElementKind::Image||e.kind==ElementKind::Sprite))||
            (e.kind==ElementKind::Text&&(e.binding=="play.judgement"||e.binding=="play.judgementCombo")&&
             (e.hud.images()||(e.visible&&e.opacity>0&&e.tint.a>0)));
    });
}
int SkinApplication::selectShortcutAt(double x,double y,int width,int height) const noexcept {
    if(!impl_||width<=0||height<=0)return -1;
    const auto found=impl_->package->screens.find(ScreenKind::Select);if(found==impl_->package->screens.end())return -1;
    const auto& screen=found->second;
    // Same height-based scale and anchors as the renderer, undone per element.
    const auto view=bms::ui::viewport(width,height,screen.resolution.width,screen.resolution.height);
    const auto anchors=computeAnchors(screen.elements,screen.resolution);
    const double windowX=x,windowY=y;
    for(std::size_t index=screen.elements.size();index-->0;){const auto& e=screen.elements[index];
        const int slot=e.id=="slot-0"?0:e.id=="slot-1"?1:e.id=="slot-2"?2:e.id=="select-settings"?3:e.id=="select-info"?4:-1;
        if(slot<0||!e.visible||e.opacity<=0||e.tint.a==0)continue;
        x=windowX;y=windowY;bms::ui::unmapPoint(view,{e.x,e.y,e.width,e.height},anchors[index],x,y);
        if(e.clip&&(x<e.clip->x||x>=e.clip->x+e.clip->width||y<e.clip->y||y>=e.clip->y+e.clip->height))continue;
        // Undo the element's centre rotation, just as the renderer applies it.
        const double angle=-e.rotation*3.141592653589793/180,dx=x-e.x-e.width/2,dy=y-e.y-e.height/2;
        const double px=dx*std::cos(angle)-dy*std::sin(angle)+e.width/2,py=dx*std::sin(angle)+dy*std::cos(angle)+e.height/2;
        if(px>=0&&px<e.width&&py>=0&&py<e.height)return slot;
    }
    return -1;
}
bool SkinApplication::needsJudgementText() const noexcept {return !impl_||impl_->needsText;}
bool SkinApplication::hasImageHud() const noexcept {return impl_&&impl_->imageHud;}
bool SkinApplication::coversLegacySlots(double left,double top,double right,double bottom) const noexcept {
    if(!impl_||!impl_->gear.active||impl_->gpuFailed||impl_->cpuFailed)return false;
    if(impl_->anchorWidth<=0||impl_->anchorHeight<=0)return false;
    const auto found=impl_->package->screens.find(ScreenKind::Play);
    if(found==impl_->package->screens.end())return false;
    (void)found;
    if(left<0||top<0||right>impl_->anchorWidth||bottom>impl_->anchorHeight)return false;
    const auto& renderer=impl_->renderers[static_cast<size_t>(ScreenKind::Play)];
    // Panel bounds are gear design pixels around the gear anchor; the engine slots are window pixels.
    const double s=impl_->gear.scale>0?impl_->gear.scale:1.0;
    return renderer&&renderer->coversLegacySlots(impl_->gear.position,(left-impl_->gear.centerX)/s,(top-impl_->gear.lineY)/s,(right-impl_->gear.centerX)/s,(bottom-impl_->gear.lineY)/s);
}
SkinRenderStats SkinApplication::gpuStats() const noexcept {return impl_?impl_->gpu.stats():SkinRenderStats{};}
std::span<const BindingDiagnostic> SkinApplication::diagnostics() const noexcept {
    if(impl_&&impl_->renderers[static_cast<size_t>(ScreenKind::Play)])return impl_->renderers[static_cast<size_t>(ScreenKind::Play)]->diagnostics();return {};
}
std::optional<SkinError> SkinApplication::setHudModes(int judgement,int combo) noexcept {
    try {
        if(judgement < -1||judgement>1||combo < -1||combo>1)detail::fail(ErrorCode::InvalidModel,"HUD modes","Invalid mode override");
        if(judgement==judgementMode_&&combo==comboMode_)return {};
        if(impl_){
            auto package=std::make_shared<SkinPackage>(*impl_->source);
            for(auto& [kind,screen]:package->screens)if(kind==ScreenKind::Play)for(auto& e:screen.elements)if(e.binding=="play.judgementCombo"){
                if(judgement>=0)e.hud.judgementMode=judgement?"image":"font";if(combo>=0)e.hud.comboMode=combo?"image":"font";}
            auto next=std::make_unique<Impl>();next->source=impl_->source;next->package=std::move(package);next->gear=impl_->gear;
            next->judgementOffset=impl_->judgementOffset;next->judgementRainbow=impl_->judgementRainbow;next->anchorX=impl_->anchorX;next->anchorY=impl_->anchorY;next->anchorWidth=impl_->anchorWidth;next->anchorHeight=impl_->anchorHeight;
            next->deferredDc=impl_->deferredDc;next->width=impl_->width;next->height=impl_->height;
            next->inspectPackage();
            if(impl_->surface)next->resize(next->width,next->height);
            impl_=std::move(next);
        }
        judgementMode_=judgement;comboMode_=combo;return {};
    }catch(const detail::Failure& e){return e.error;}catch(...){return SkinError{ErrorCode::AllocationFailed,"HUD modes","Cannot prepare HUD mode"};}
}
const SkinScreen* SkinApplication::screenLayout(ScreenKind screen) const noexcept {if(!supports(screen))return nullptr;return &impl_->package->screens.at(screen);}
const SkinPackage* SkinApplication::playfieldPackage() const noexcept {
    const auto* screen=screenLayout(ScreenKind::Play);
    return screen&&screen->playfield?impl_->package.get():nullptr;
}
bool SkinApplication::supports(ScreenKind screen) const noexcept {return impl_&&impl_->package->screens.contains(screen);}
std::uint64_t SkinApplication::readbacks() const noexcept {return impl_?impl_->readbacks:0;}
bool SkinApplication::hasDcSurface() const noexcept {return impl_&&impl_->surface;}
std::optional<SkinError> SkinApplication::load(const std::filesystem::path& file,int width,int height,ScreenKind beatorajaTarget) noexcept {
    try {
        Surface::validateSize(width,height);
        // Beatoraja JSON and declarative Lua share the package model (docs/BeatorajaSkinSupport.md).
        std::vector<std::string> convertNotes;
        LoadResult loaded;
        if(beatoraja::isBeatorajaSkin(file)){auto converted=beatoraja::convert(file,{},beatorajaTarget);loaded=std::move(converted.loaded);convertNotes=std::move(converted.notes);}
        else if(beatorajaTarget!=ScreenKind::Play){error_=SkinError{ErrorCode::UnsupportedResource,"","Expected a Beatoraja result skin (.json or .luaskin)"};return error_;}
        else loaded=SkinLoader{}.load(file);
        if(!loaded){error_=loaded.error;return error_;}
        // Editing references are displayed by the editor only; the live engine owns notes and key input.
        auto runtime=std::make_shared<SkinPackage>(*loaded.package);
        for(auto& [kind,screen]:runtime->screens){(void)kind;std::erase_if(screen.elements,[](const auto& element){return element.extensions[L"editorOnly"].boolean;});}
        warnings_.clear();
        for(const auto& note:convertNotes)if(warnings_.size()<64)warnings_.push_back(L"beatoraja: "+detail::wide(note,"beatoraja"));
        const bool externalGear = applyExternalGear(*runtime, file.parent_path(), warnings_);
        if(auto select=runtime->screens.find(ScreenKind::Select);!runtime->beatoraja&&select!=runtime->screens.end())
            ensureSelectionRecordElements(select->second);
        // Upgrade only the original reference controls in memory. Never rewrite a user's skin.
        if(auto select=runtime->screens.find(ScreenKind::Select);select!=runtime->screens.end())for(auto& e:select->second.elements){
            if(e.binding.empty()){
                if(e.id=="slot-value-0")e.binding="select.speedText";
                else if(e.id=="slot-value-1")e.binding="select.judgementText";
                else if(e.id=="slot-value-2")e.binding="select.gaugeMode";
            }
            const auto resource=e.id=="slot-0"?"hi-speed-slot":e.id=="slot-2"?"gauge-mode-slot":"";
            if(*resource&&e.resource=="slot"&&runtime->resources.contains(resource))e.resource=resource;
            if(e.id=="slot-label-0"&&runtime->resources.contains("hi-speed-slot"))e.visible=false;
            if(e.id=="slot-label-2"&&runtime->resources.contains("gauge-mode-slot"))e.visible=false;
        }
        synchronizeSelectionSlots(*runtime);
        auto source=std::make_shared<const SkinPackage>(*runtime);
        for(auto& [kind,screen]:runtime->screens)if(kind==ScreenKind::Play)for(auto& e:screen.elements)if(e.binding=="play.judgementCombo"){
            if(judgementMode_>=0)e.hud.judgementMode=judgementMode_?"image":"font";if(comboMode_>=0)e.hud.comboMode=comboMode_?"image":"font";}
        auto next=std::make_unique<Impl>();next->externalGear=externalGear;next->source=std::move(source);next->package=std::move(runtime);
        next->width=width;next->height=height;
        next->inspectPackage();
        // These screens are drawn on the GPU; the GDI renderers are built only if a GDI frame is needed.
        next->deferredDc=next->package->beatoraja&&(beatorajaTarget==ScreenKind::Select||beatorajaTarget==ScreenKind::SongIntro||
            beatorajaTarget==ScreenKind::Result);
        if(!next->deferredDc)next->resize(width,height);
        impl_=std::move(next);error_.reset();return {};
    }catch(const detail::Failure& e){error_=e.error;}
     catch(const std::bad_alloc&){error_=SkinError{ErrorCode::AllocationFailed,"skin application","Skin allocation failed"};}
     catch(...){error_=SkinError{ErrorCode::InvalidModel,"skin application","Skin setup failed"};}
    return error_;
}
void SkinApplication::releaseGpu() noexcept {if(impl_){impl_->gpu.unload();impl_->gpuResult.Reset();impl_->gpuTarget.Reset();impl_->gpuFailed=false;impl_->gpuEntered=false;}}
bool SkinApplication::drawDc(HDC destination,int width,int height,const SkinDataSnapshot& snapshot,SkinDrawPass pass) noexcept {
    return destination&&snapshot.active()&&drawDcPass(destination,width,height,snapshot.screen(),&snapshot,pass);
}
bool SkinApplication::drawPreparedPlayDc(HDC destination,int width,int height) noexcept {
    return destination&&drawDcPass(destination,width,height,ScreenKind::Play,nullptr,SkinDrawPass::AfterNotes);
}
bool SkinApplication::drawDcPass(HDC destination,int width,int height,ScreenKind screen,
                                 const SkinDataSnapshot* snapshot,SkinDrawPass pass) noexcept {
    if(!supports(screen))return false;
    const bool resized=!impl_->surface||impl_->surface->width!=width||impl_->surface->height!=height;
    const auto index=static_cast<std::size_t>(screen);
    if(!snapshot&&(resized||impl_->cpuFailed||impl_->scene!=screen||!impl_->entered[index]))return false;
    if(impl_->cpuFailed&&impl_->attemptedWidth==width&&impl_->attemptedHeight==height)return false;
    if(impl_->cpuFailed){impl_->cpuFailed=false;impl_->invalidateOverlays();}
    impl_->attemptedWidth=width;impl_->attemptedHeight=height;
    try {
        const bool inheritGpuScene=resized&&impl_->deferredDc&&impl_->gpuEntered&&impl_->gpuScreen==screen;
        if(resized)impl_->resize(width,height);
        if(impl_->cpuFailed)return false;
        auto& renderer=*impl_->renderers[index];
        if(snapshot){
            const bool overlay=screen==ScreenKind::SongInformation||screen==ScreenKind::SettingsSummary;
            if(!impl_->entered[index]||(!overlay&&impl_->scene!=screen))enterScreen(screen);
            if(inheritGpuScene){renderer.inheritSceneTime(impl_->gpu);impl_->gpuEntered=true;}
            renderer.setGearState(impl_->gear);
            renderer.setPointer(impl_->pointerX,impl_->pointerY);
            renderer.setBeatorajaTimerAges(impl_->beatorajaAges());
            renderer.setJudgementRainbow(impl_->judgementRainbow);
            renderer.setJudgementOffset(impl_->judgementOffset);
            renderer.setJudgementAnchor(impl_->anchorX,impl_->anchorY,impl_->anchorWidth,impl_->anchorHeight);
            if(auto error=renderer.update(snapshot))throw detail::Failure{*error};
        }
        if(!destination)return true;
        const bool after=pass==SkinDrawPass::AfterNotes,before=pass==SkinDrawPass::BeforeNotes;
        const auto revision=renderer.contentRevision(after,before);
        auto& cache=impl_->overlays[static_cast<std::size_t>(pass)];
        if(cache.screen!=screen||cache.revision!=revision||renderer.overlayAnimating(after,before)) {
            if(!cache.pixels){auto pixels=std::make_unique<OverlayPixels>();pixels->create(width,height);cache.pixels=std::move(pixels);}
            auto* target=impl_->surface->target.Get();target->BeginDraw();target->Clear(D2D1::ColorF(0,0,0,0));
            const bool drawn=renderer.draw(float(width),float(height),after,before);
            const auto result=target->EndDraw();
            check(result,"Cannot draw overlay");if(!drawn)detail::fail(ErrorCode::InvalidModel,"skin application","Invalid overlay viewport");
            impl_->surface->readback(*cache.pixels);++impl_->readbacks;cache.screen=screen;cache.revision=revision;
        }
        FRAME_STAGE(GdiPaint);
        return AlphaBlend(destination,0,0,width,height,cache.pixels->dc,0,0,width,height,{AC_SRC_OVER,0,255,AC_SRC_ALPHA})!=0;
    }catch(const detail::Failure& e){error_=e.error;}
     catch(...){error_=SkinError{ErrorCode::InvalidModel,"skin application","Overlay update failed"};}
    impl_->cpuFailed=true;return false;
}
void SkinApplication::deferFontPages() noexcept {if(impl_)impl_->gpu.deferFontPages();}
bool SkinApplication::prepareGpu(ID2D1RenderTarget* target,const SkinDataSnapshot& snapshot) noexcept {
    HUD_SCOPE(PrepareCheck);FRAME_STAGE(Prepare);
    const auto screen=snapshot.screen();
    const bool gpuScreen=screen==ScreenKind::Play||
        (isBeatoraja()&&(screen==ScreenKind::Select||screen==ScreenKind::SongIntro||screen==ScreenKind::Result));
    if(!target||!snapshot.active()||!gpuScreen||!supports(screen))return false;
    const auto targetSize=target->GetSize();
    if(impl_->gpuTarget.Get()!=target||impl_->gpuWidth!=targetSize.width||impl_->gpuHeight!=targetSize.height||impl_->gpuScreen!=screen) {
        impl_->gpuWidth=targetSize.width;impl_->gpuHeight=targetSize.height;impl_->gpuScreen=screen;
        HUD_COUNT(PrepareTargetChanges);
        // A new target in the middle of a result (a resized window) goes on where the old one was.
        const bool sameScene=impl_->deferredDc&&screen==ScreenKind::Result&&impl_->gpuEntered;
        SkinRenderer previous;
        if(sameScene)previous.swapPrepared(impl_->gpu);
        releaseGpu();impl_->gpuTarget=target;
        if(screen==ScreenKind::Result){
            // Match the transparent target used by drawDc, including destination-dependent blends.
            ComPtr<ID2D1DeviceContext> context;
            const auto properties=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
            if(FAILED(target->QueryInterface(IID_PPV_ARGS(&context)))||FAILED(context->CreateBitmap(
                target->GetPixelSize(),nullptr,0,&properties,&impl_->gpuResult))){impl_->gpuFailed=true;return false;}
        }
        if(auto error=impl_->gpu.prepare(impl_->package,screen,target)){error_=*error;impl_->gpuFailed=true;}
        else {
            impl_->gpu.prewarmText();
            for(const auto& [mode,box]:impl_->gpuBoxes)
                if(box.screen==screen)impl_->gpu.updateBox(mode,box.pixels.data(),box.width,box.height);
            if(sameScene){impl_->gpu.inheritSceneTime(previous);impl_->gpuEntered=true;}
        }
    }
    if(impl_->gpuFailed)return false;
    impl_->gpu.setPointer(impl_->pointerX,impl_->pointerY);
    impl_->gpu.setAnimationPaused(impl_->beatorajaPausedAt!=Impl::Clock::time_point{});
    if(!impl_->gpuEntered){
        impl_->gpu.emit("screen.enter");
        if(screen==ScreenKind::Result){
            const auto index=static_cast<std::size_t>(screen);
            if(!impl_->entered[index]||impl_->scene!=screen)enterScreen(screen);
            if(const auto& renderer=impl_->renderers[index])impl_->gpu.inheritSceneTime(*renderer);
        }
        impl_->gpuEntered=true;
    }
    impl_->gpu.setGearState(impl_->gear);
    impl_->gpu.setBeatorajaTimerAges(impl_->beatorajaAges());
    impl_->gpu.setJudgementRainbow(impl_->judgementRainbow);
    impl_->gpu.setJudgementOffset(impl_->judgementOffset);
    impl_->gpu.setJudgementAnchor(impl_->anchorX,impl_->anchorY,impl_->anchorWidth,impl_->anchorHeight);
    if(auto error=impl_->gpu.update(&snapshot)){error_=*error;impl_->gpuFailed=true;return false;}
    return true;
}
bool SkinApplication::drawGpuForeground(float width,float height) const noexcept {return impl_&&!impl_->gpuFailed&&impl_->gpu.draw(width,height,true,false);}
bool SkinApplication::drawGpu(float width,float height) const noexcept {return impl_&&!impl_->gpuFailed&&impl_->gpu.draw(width,height,false,true);}
bool SkinApplication::drawGpuAll(float width,float height) const noexcept {return impl_&&!impl_->gpuFailed&&impl_->gpu.draw(width,height);}
bool SkinApplication::drawGpuResult(int width,int height) const noexcept {
    if(!impl_||impl_->gpuFailed||!impl_->gpuResult||width<=0||height<=0)return false;
    auto* target=static_cast<ID2D1DeviceContext*>(impl_->gpuTarget.Get());
    ComPtr<ID2D1Image> output;target->GetTarget(&output);
    frameprof::note(frameprof::Counter::TargetSwitches,2);
    target->SetTarget(impl_->gpuResult.Get());
    target->Clear(D2D1::ColorF(0,0,0,0));
    const bool drawn=impl_->gpu.draw(float(width),float(height));
    target->SetTarget(output.Get());
    if(drawn&&frameprof::draws())target->DrawBitmap(impl_->gpuResult.Get(),D2D1::RectF(0,0,float(width),float(height)),1.f,
        D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    return drawn;
}
std::optional<BeatorajaSelectControl> SkinApplication::beatorajaSelectControlAt(float x,float y) const noexcept {
    const auto* renderer=impl_?impl_->controls():nullptr;
    return renderer?renderer->beatorajaSelectControlAt(x,y):std::nullopt;
}
std::array<std::optional<double>,3> SkinApplication::activateBeatorajaSelect(int callback,int direction,const SkinDataSnapshot& snapshot) noexcept {
    auto* renderer=impl_?impl_->controls():nullptr;
    return renderer?renderer->activateBeatorajaSelect(callback,direction,snapshot):std::array<std::optional<double>,3>{};
}
}
