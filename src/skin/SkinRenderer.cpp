#include "SkinRenderer.h"
#include "BeatorajaTimingDistribution.h"
#include "DrawTransform.h"
#include "SpriteBatch.h"
#include "HudFrameProbe.h"
#include "FrameProfiler.h"
#include "SkinInternal.h"
#include "SkinAnimation.h"
#include "TextRasterCache.h"
#include "BeatorajaBitmapFont.h"
#include "AsyncVideoBga.h"
#include "TextMarquee.h"
#include "HudTextStyle.h"
#include "FontPolicy.h"
#include "SkinHudImages.h"
#include "SkinAnchors.h"
#include "beatoraja/BeatorajaSkin.h"
#include <d2d1_1.h>
#include <d2d1effects.h>
#include <charconv>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <future>
#include <thread>
#include <tuple>
#include <list>
#include <limits>
#include <unordered_map>
#include <zlib.h>

namespace soluthm::skin {
bool BeatorajaSelectControl::contains(float x,float y) const noexcept {
    const auto& matrix=windowToDesign;
    const float localX=x*matrix._11+y*matrix._21+matrix._31;
    const float localY=x*matrix._12+y*matrix._22+matrix._32;
    return localX>=region.x+std::min(0.f,dx)&&localX<region.x+region.width+std::max(0.f,dx)&&
        localY>=region.y+std::min(0.f,dy)&&localY<region.y+region.height+std::max(0.f,dy);
}
int BeatorajaSelectControl::direction(float x,float y,bool reverse) const noexcept {
    const auto& matrix=windowToDesign;
    if(clickMode==2)return x*matrix._11+y*matrix._21+matrix._31>=region.x+region.width/2?1:-1;
    if(clickMode==3)return x*matrix._12+y*matrix._22+matrix._32<region.y+region.height/2?1:-1;
    return (reverse!=(clickMode==1))?-1:1;
}
float BeatorajaSelectControl::sliderPosition(float x,float y) const noexcept {
    const auto& matrix=windowToDesign;
    const double position=dx!=0?(x*matrix._11+y*matrix._21+matrix._31-region.x-region.width/2)/dx:
        dy!=0?(x*matrix._12+y*matrix._22+matrix._32-region.y-region.height/2)/dy:0.;
    return static_cast<float>(std::clamp(position,0.,1.));
}
using Microsoft::WRL::ComPtr;
namespace {
// beatoraja timing / hit-error visualizer image (premultiplied BGRA), following SkinTimingVisualizer and
// SkinHitErrorVisualizer. Timing: width x 100, the judge bands with a 10 ms grid and one line per recent press
// (newest most opaque, shorter toward the centre when decaying); early presses sit right. Hit error:
// width x window*2, the last `window` presses (early left), centre line and EMA marker.
struct VisualizerImage {std::vector<std::uint32_t> pixels;unsigned width{},height{};};
void bakeVisualizer(const BeatorajaVisualizer& v,const BeatorajaRecentJudges& r,double& ema,VisualizerImage& out) {
    const bool hit=v.type==1;
    const int W=v.width,H=hit?v.window*2:100,c=v.judgeMs,lw=v.lineWidth;
    out.width=static_cast<unsigned>(W);out.height=static_cast<unsigned>(H);
    out.pixels.assign(std::size_t(W)*H,0u);
    const double rate=W/double(c*2+1);
    const auto blend=[&](int x,int y,std::uint32_t rgba,double alphaScale=1){
        if(x<0||y<0||x>=W||y>=H)return;
        const double a=std::clamp((rgba&0xff)/255.*alphaScale,0.,1.);
        if(a<=0)return;
        auto& d=out.pixels[std::size_t(y)*W+x];
        const double rr=(rgba>>24&0xff)*a,gg=(rgba>>16&0xff)*a,bb=(rgba>>8&0xff)*a;
        const double keep=1-a;
        const auto ch=[&](int shift,double add){return static_cast<std::uint32_t>(std::clamp((d>>shift&0xff)*keep+add,0.,255.))<<shift;};
        d=ch(24,a*255)|ch(16,rr)|ch(8,gg)|ch(0,bb);
    };
    const auto fill=[&](int x,int y,int w,int h,std::uint32_t rgba,double alphaScale=1){
        for(int yy=y;yy<y+h;++yy)for(int xx=x;xx<x+w;++xx)blend(xx,yy,rgba,alphaScale);
    };
    const auto& off=r.offsets;
    const int n=static_cast<int>(off.size());
    if(!hit){
        for(int x=0;x<W;++x){
            const double ms=(x+.5)/rate-c-.5;
            for(int band=0;band<5;++band)
                if(ms>=std::clamp(r.area[band*2],-c,c)-.5&&ms<=std::clamp(r.area[band*2+1],-c,c)+.5){fill(x,0,1,H,v.colors[2+band]);break;}
            if(std::abs(std::fmod(ms+c*10.,10.))<.5/rate+1e-9||std::abs(std::fmod(ms+c*10.,10.)-10)<.5/rate)fill(x,0,1,H,0x00000040u);
        }
        fill(static_cast<int>(c*rate),0,std::max(1,static_cast<int>(rate)),H,v.colors[1]);
        for(int i=0;i<n;++i){
            const int j=(r.index+i+1)%n;
            if(off[j]==INT32_MIN||off[j]<-c||off[j]>c)continue;
            const int x=static_cast<int>((W-lw)/2.+off[j]*rate);
            const double alpha=(i+1)/100.;
            if(v.decay)fill(x,H*(n-i)/n/2,lw,H*i/n,v.colors[0],alpha);
            else fill(x,0,lw,H,v.colors[0],alpha);
        }
        return;
    }
    if(v.hiterrorMode==1)for(int i=v.window;i>0;--i){
        const int j=-v.window+i+r.index,cycle=((j%n)+n)%n;
        const int judge=off[cycle];
        if(judge==INT32_MIN)continue;
        std::uint32_t color=v.colors[6];double alpha=1;
        if(v.colorMode==1){
            for(int band=0;band<4;++band)if(judge>r.area[band*2]&&judge<r.area[band*2+1]){color=v.colors[2+band];break;}
        } else {color=v.colors[0];alpha=i/(v.window/2.);}
        const int x=(W-lw)/2+static_cast<int>(std::clamp(judge,-c,c)*-rate);
        if(v.decay)fill(x,v.window-i,lw,i*2,color,alpha);
        else fill(x,0,lw,H,color,alpha);
    }
    fill((W-lw)/2,0,lw,H,v.colors[1]);
    if(v.emaMode!=0){
        const int last=off[static_cast<std::size_t>(((r.index%n)+n)%n)];
        if(last!=INT32_MIN&&last>r.area[6]&&last<r.area[7])ema+=std::trunc(v.alpha*(last-ema));
        int x=(W-lw)/2+static_cast<int>(std::clamp(static_cast<int>(ema),-c,c)*-rate);
        int w=static_cast<int>(W*.01);
        if(v.emaMode==1||v.emaMode==3)fill(x,0,lw,H,v.colors[7]);
        if(v.emaMode==2||v.emaMode==3){
            x+=lw/2;if(w%2!=0)++w;
            const int tip=H/3; // triangle from (x-w..x+w, 0) down to (x, tip)
            for(int y=0;y<=tip;++y){const int half=tip>0?w*(tip-y)/tip:w;fill(x-half,y,half*2+1,1,v.colors[7]);}
        }
    }
}

SkinRect sliderRegion(const BeatorajaLayer& style,SkinRect region,double rate) noexcept {
    const double offset=rate*style.range;
    if(style.direction==0)region.y-=offset;else if(style.direction==1)region.x+=offset;
    else if(style.direction==2)region.y+=offset;else region.x-=offset;
    return region;
}
void check(HRESULT hr,const std::string& path,const char* message) {
    if(FAILED(hr))detail::fail(ErrorCode::InvalidImage,path,message);
}
D2D1_RECT_F rect(const SkinRect& r) noexcept {
    return D2D1::RectF(float(r.x),float(r.y),float(r.x+r.width),float(r.y+r.height));
}
}
Bytes detail::decodeImage(IWICImagingFactory* factory,const SkinResource& r,bool* hasAlpha) {
    if(std::uint64_t(r.width)*r.height*4>std::numeric_limits<UINT>::max())
        detail::fail(ErrorCode::LimitExceeded,r.path,"Pixel buffer exceeds WIC addressable size");
    if(hasAlpha)*hasAlpha=false;
    if(r.kind==ResourceKind::Png) {
        // WIC can tolerate damaged PNG chunks; reject their CRC/bounds first.
        const auto& b=*r.bytes;
        const auto u32=[&](std::size_t i){return std::uint32_t(b[i])<<24|std::uint32_t(b[i+1])<<16|std::uint32_t(b[i+2])<<8|b[i+3];};
        std::size_t at=8;bool end=false,data=false;
        while(at<b.size()) {
            if(b.size()-at<12)detail::fail(ErrorCode::InvalidImage,r.path,"Truncated PNG chunk");
            const auto count=u32(at);
            if(count>b.size()-at-12)detail::fail(ErrorCode::InvalidImage,r.path,"PNG chunk exceeds resource");
            if(crc32(0,b.data()+at+4,count+4)!=u32(at+8+count))detail::fail(ErrorCode::InvalidImage,r.path,"PNG chunk CRC mismatch");
            const auto type=u32(at+4);at+=std::size_t(count)+12;
            if(hasAlpha&&type==0x74524e53)*hasAlpha=true; // PNG tRNS
            if(type==0x49444154)data=true;
            if(type==0x49454e44) {end=count==0&&at==b.size();break;}
        }
        if(!end||!data)detail::fail(ErrorCode::InvalidImage,r.path,"Missing PNG image data/end");
        if(hasAlpha)*hasAlpha=*hasAlpha||b[25]==4||b[25]==6;
    }
    ComPtr<IWICStream> stream;ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;ComPtr<IWICFormatConverter> converter;
    check(factory->CreateStream(&stream),r.path,"Cannot create image stream");
    check(stream->InitializeFromMemory(const_cast<BYTE*>(r.bytes->data()),static_cast<DWORD>(r.bytes->size())),r.path,"Cannot open image bytes");
    const auto& format=r.kind==ResourceKind::Dds?GUID_ContainerFormatDds:r.kind==ResourceKind::Bmp?GUID_ContainerFormatBmp:
        r.kind==ResourceKind::Png?GUID_ContainerFormatPng:GUID_ContainerFormatJpeg;
    check(factory->CreateDecoder(format,nullptr,&decoder),r.path,"Cannot create image decoder");
    check(decoder->Initialize(stream.Get(),WICDecodeMetadataCacheOnDemand),r.path,"Cannot decode image");
    check(decoder->GetFrame(0,&frame),r.path,"Cannot read image frame");
    if(hasAlpha&&r.kind==ResourceKind::Bmp) {
        WICPixelFormatGUID pixelFormat{};
        ComPtr<IWICComponentInfo> component;
        ComPtr<IWICPixelFormatInfo2> info;
        BOOL alpha{};
        check(frame->GetPixelFormat(&pixelFormat),r.path,"Cannot read BMP pixel format");
        check(factory->CreateComponentInfo(pixelFormat,&component),r.path,"Cannot inspect BMP pixel format");
        check(component.As(&info),r.path,"Cannot inspect BMP transparency");
        check(info->SupportsTransparency(&alpha),r.path,"Cannot read BMP alpha support");
        if(pixelFormat==GUID_WICPixelFormat1bppIndexed||pixelFormat==GUID_WICPixelFormat2bppIndexed||
           pixelFormat==GUID_WICPixelFormat4bppIndexed||pixelFormat==GUID_WICPixelFormat8bppIndexed) {
            ComPtr<IWICPalette> palette;
            check(factory->CreatePalette(&palette),r.path,"Cannot create BMP palette");
            check(frame->CopyPalette(palette.Get()),r.path,"Cannot read BMP palette");
            check(palette->HasAlpha(&alpha),r.path,"Cannot read BMP palette transparency");
        }
        *hasAlpha=alpha!=FALSE;
    }
    UINT w{},h{};check(frame->GetSize(&w,&h),r.path,"Cannot read image dimensions");
    if(w!=r.width||h!=r.height)detail::fail(ErrorCode::InvalidImage,r.path,"Image dimensions changed");
    check(factory->CreateFormatConverter(&converter),r.path,"Cannot create pixel converter");
    check(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom),r.path,"Cannot convert image pixels");
    Bytes pixels(std::size_t(w)*h*4);
    check(converter->CopyPixels(nullptr,w*4,static_cast<UINT>(pixels.size()),pixels.data()),r.path,"Invalid image pixel data");
    return pixels;
}
void detail::verifyRenderableImage(const SkinResource& resource) {
    ComPtr<IWICImagingFactory> factory;
    check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)),
        resource.path,"Cannot create WIC factory");
    (void)decodeImage(factory.Get(),resource);
}
struct SkinRenderer::Impl {
    EmbeddedHudFont bundledFonts;
    struct Font {HFONT handle{};~Font(){if(handle)DeleteObject(handle);}};
    struct MemoryFont {HANDLE handle{};std::shared_ptr<const Bytes> bytes;~MemoryFont(){if(handle)RemoveFontMemResourceEx(handle);}};
    struct Layer {
        ComPtr<ID2D1RoundedRectangleGeometry> rounded;ComPtr<ID2D1Layer> roundedLayer;double roundedWidth{},roundedHeight{};
        std::unique_ptr<HudImageAtlas> hud;
        SkinElement element;ComPtr<ID2D1Bitmap> bitmap,fillMask;D2D1_RECT_F source{};SkinRect destination;
        CompiledBinding binding;std::string display;std::wstring wide;std::shared_ptr<Font> font;
        std::vector<AnimationTrack> animations;bool text{},initialized{};
        std::size_t beatorajaTimer = beatorajaTimerIds.size();
        std::size_t spriteTimer = beatorajaTimerIds.size();
        double beatorajaFirstFrame{},beatorajaLastFrame{},beatorajaLoopStart{};
        bool luaVisible=true;
        // beatoraja movie image: decoded on its own thread at the requested size; only newer frames are uploaded.
        std::shared_ptr<AsyncVideoBga> video;int videoWidth{},videoHeight{};double videoStart=-1; // scene time of its first update
        bool videoUploadPending{};
        // beatoraja op conditions against the play state; refreshed in update() only when the state changes.
        bool conditionsMet=true;
        std::vector<std::size_t> optionSlots;
        // soluthm block conditions: bindings resolved in prepare, checked every update as their values are
        // not part of the play state above. Without a snapshot value they stay false.
        std::vector<std::pair<const BindingDefinition*,bool>> bindingConditions; // binding, negated
        bool bindingConditionsMet=true;
        // Number binding of an ImageSet/variant layer (screen is fixed per renderer), resolved once in prepare.
        const BindingDefinition* imageBinding=nullptr;
        double luaTimerAge=-1,luaSpriteAge=-1;
        SkinValue luaValue;
        const SkinValue* luaTextValue=nullptr; // consumed in the same update when an active snapshot is present
        std::vector<ComPtr<ID2D1Bitmap>> atlasBitmaps;
        int imageIndex{};
        double rate{}; // beatoraja graph/slider fraction 0..1
        std::uint64_t graphRevision{};
        double visualizerEma{};
        COLORREF displayColor{};int rainbowPhase=-1;double overflow{};std::chrono::steady_clock::time_point marqueeStart{};std::uint64_t bitmapBytes{};
        bms::ui::Anchors anchors;bool gearLayouts{};
        // Per-frame lookups resolved once in prepare (JSON extensions, binding names, sibling scans).
        std::array<const bms::JsonValue*,gearModeCount> modeGeometry{};
        bool nativeGearPart{},followGear{},judgementCombo{},keyGuide{},nativeForeground{},groupHasJudge6{};
        std::ptrdiff_t judgeDigits=-1; // index of the Digits sibling a shiftJudge layer centres on
    };
    ComPtr<ID2D1RenderTarget> target;
    ComPtr<ID2D1DeviceContext> modern;
    ComPtr<ID2D1Effect> colorMatrix;
    ComPtr<ID2D1Effect> blendCrop, blendPlacement, blendEffect;
    mutable ComPtr<ID2D1Bitmap1> blendBackdrop;
    Resolution resolution;
    // Text and HUD glyphs are rasterized at this multiple of their design size (window scale, quarter steps).
    double rasterDensity=1;
    SkinGearState gear;
    BeatorajaPlayState beatorajaState;
    bool conditionsReady=false;
    std::vector<int> optionIds;
    std::vector<signed char> optionValues;
    std::array<std::array<std::vector<std::size_t>,2>,2> playPassLayers;
    // beatoraja select songlist: this frame's bars, each slot's settled bar position, and the bar's drawn
    // top-left that the slot's other parts are placed from (reset at the start of every draw).
    std::shared_ptr<const BeatorajaSelectList> select;
    float selectScroll{};
    std::vector<BeatorajaSelectControl> selectControls;
    static constexpr int maxBarSlots=64;
    std::array<unsigned,maxBarSlots> barLabelMasks{};
    std::array<std::optional<D2D1_POINT_2F>,maxBarSlots> barRest,barOrigin;
    const BeatorajaSelectBar* selectBar(int slot) const noexcept {
        return select&&slot>=0&&std::size_t(slot)<select->bars.size()?&select->bars[std::size_t(slot)]:nullptr;
    }
    // beatoraja's title fallback: an undefined text index uses 0, except new song/folder (3/5), which try 1 first.
    static int barTextIndex(int type,unsigned mask) noexcept {
        if(type>=0&&type<11&&((mask>>type)&1u))return type;
        if((type==3||type==5)&&(mask&2u))return 1;
        return 0;
    }
    bool barPartVisible(const BeatorajaLayer& part) const noexcept {
        const auto* bar=selectBar(part.barSlot);
        if(!bar||bar->type<0)return false;
        using Part=BeatorajaLayer::BarPart;
        switch(part.barPart){
        case Part::Bar:return true;
        case Part::Text:return !bar->title.empty()&&barTextIndex(bar->text,part.barTextMask)==part.barIndex;
        case Part::Level:return bar->type==0&&bar->level>=0&&(bar->difficulty>=0&&bar->difficulty<=6?bar->difficulty:0)==part.barIndex;
        case Part::Lamp:return bar->lamp==part.barIndex;
        case Part::Label:{
            // Older skins only supply label 0 for all long notes.
            constexpr unsigned chargeLabels=(1u<<3)|(1u<<4);
            if(part.barSlot<0||part.barSlot>=maxBarSlots)return false;
            const unsigned missing=bar->labels & chargeLabels & ~barLabelMasks[part.barSlot];
            if(part.barIndex==0 && missing)return true;
            return part.barIndex>=0&&part.barIndex<16&&((bar->labels>>part.barIndex)&1);
        }
        case Part::Trophy:return bar->trophy==part.barIndex;
        case Part::Graph:return true;
        }
        return false;
    }
    std::optional<PlayfieldDesign> playfield;
    std::shared_ptr<beatoraja::LuaCallbacks> lua;
    double luaSceneStart{};
    BeatorajaTimerAges beatorajaTimerAges{-1, -1, -1};
    std::array<bool,3> legacySlotsCovered{};
    std::array<std::array<double,4>,3> legacyPanelBounds{};
    std::chrono::steady_clock::time_point animationStart=std::chrono::steady_clock::now();
    // Animation clock that freezes while the game is paused; resume continues from the frozen value.
    bool animPaused{};std::chrono::steady_clock::time_point animPausedAt{};std::chrono::steady_clock::duration animPausedTotal{};
    double animNow() const noexcept {const auto at=animPaused?animPausedAt:std::chrono::steady_clock::now();return std::chrono::duration<double>(at-animationStart-animPausedTotal).count();}
    void setAnimPaused(bool paused) noexcept {if(paused==animPaused)return;if(paused)animPausedAt=std::chrono::steady_clock::now();else animPausedTotal+=std::chrono::steady_clock::now()-animPausedAt;animPaused=paused;}
    std::vector<std::unique_ptr<MemoryFont>> memoryFonts;
    std::map<std::tuple<std::string,std::string,unsigned>,std::shared_ptr<Font>> fonts;
    std::vector<Layer> layers;
    std::vector<std::size_t> selectDrawLayers;
    bool hasSelectBars{};
    std::vector<std::size_t> luaLayers;
    std::vector<std::size_t> timerLayers;
    SkinRenderStats stats;
    VisualizerImage visualizerImage;
    std::vector<std::uint32_t> bitmapTextPixels;
    SpriteBatch spriteBatch;
    std::array<std::size_t,2> contentRevisions{};
    std::size_t revision{};
    bool foreground(const Layer& layer) const noexcept {
        const bool native=layer.nativeForeground;
        return screen==ScreenKind::Play&&(gear.mode==0?layer.element.afterPlayfield.value_or(native):native);
    }
    const auto& playPass(bool foregroundPass) const noexcept {return playPassLayers[gear.mode==0][foregroundPass];}
    static bool passesConditions(const Layer& layer) noexcept {
        return layer.luaVisible&&(!layer.element.beatoraja||(layer.conditionsMet&&layer.bindingConditionsMet));
    }
    void invalidateLayer(const Layer& layer) noexcept {contentRevisions[foreground(layer)]=++revision;}
    void contentChanged(const Layer& layer) noexcept {if(passesConditions(layer))invalidateLayer(layer);}
    bool layerAnimating(const Layer& layer) const noexcept {
        if(animPaused)return false;
        if(layer.element.lua||layer.video)return true;
        if(const auto* imported=layer.element.beatoraja.get();imported&&
           (imported->kind==BeatorajaLayer::Kind::Gauge||layer.beatorajaFirstFrame>0||layer.beatorajaLoopStart<0||
            std::any_of(imported->atlases.begin(),imported->atlases.end(),[](const auto& atlas){return atlas.cycle>0;})))return true;
        if(layer.element.spritePlayback)return true;
        if(layer.beatorajaTimer<beatorajaTimerIds.size()){
            const double age=beatorajaTimerAges[layer.beatorajaTimer];
            return age>=0&&(layer.beatorajaFirstFrame>0||layer.beatorajaLoopStart<0||!layer.animations.empty());
        }
        return std::any_of(layer.animations.begin(),layer.animations.end(),[](const auto& track){return track.active;});
    }
    float pointerX=-1,pointerY=-1; // window pixels, for beatoraja mouseRect
    bool drawBackdropBlend(const D2D1_RECT_F& crop,const D2D1::Matrix3x2F& placement,
                           D2D1_INTERPOLATION_MODE filter,int blend,const D2D1_RECT_F& clip) noexcept {
        if(!blendEffect)return false;
        ComPtr<ID2D1Image> current;
        ComPtr<ID2D1Bitmap1> rendered;
        modern->GetTarget(&current);
        if(!current||FAILED(current.As(&rendered)))return false;
        const auto size=rendered->GetPixelSize();
        auto bounds=D2D1::RectF(float(size.width),float(size.height),0,0);
        for(const auto corner:{D2D1::Point2F(crop.left,crop.top),D2D1::Point2F(crop.right,crop.top),
                               D2D1::Point2F(crop.left,crop.bottom),D2D1::Point2F(crop.right,crop.bottom)}){
            const auto point=placement.TransformPoint(corner);
            bounds.left=std::min(bounds.left,point.x);bounds.top=std::min(bounds.top,point.y);
            bounds.right=std::max(bounds.right,point.x);bounds.bottom=std::max(bounds.bottom,point.y);
        }
        // Keep a pixel beyond the clip for fractional edges and effect sampling.
        bounds.left=std::max(bounds.left,clip.left-1);
        bounds.top=std::max(bounds.top,clip.top-1);
        bounds.right=std::min(bounds.right,clip.right+1);
        bounds.bottom=std::min(bounds.bottom,clip.bottom+1);
        const auto clamp=[](float v,UINT32 max){return static_cast<UINT32>(std::clamp(v,0.f,float(max)));};
        const auto region=D2D1::RectU(clamp(std::floor(bounds.left),size.width),clamp(std::floor(bounds.top),size.height),
            clamp(std::ceil(bounds.right),size.width),clamp(std::ceil(bounds.bottom),size.height));
        if(region.left>=region.right||region.top>=region.bottom)return true;
        const auto extent=D2D1::SizeU(region.right-region.left,region.bottom-region.top);
        const auto capacity=blendBackdrop?blendBackdrop->GetPixelSize():D2D1::SizeU();
        if(!blendBackdrop||capacity.width<extent.width||capacity.height<extent.height){
            const auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,rendered->GetPixelFormat(),96,96);
            blendBackdrop.Reset();
            if(FAILED(modern->CreateBitmap(D2D1::SizeU(std::max(extent.width,capacity.width),std::max(extent.height,capacity.height)),
                nullptr,0,&props,&blendBackdrop)))return false;
        }
        const auto zero=D2D1::Point2U();
        frameprof::note(frameprof::Counter::Flushes);
        if(FAILED(modern->Flush())||FAILED(blendBackdrop->CopyFromBitmap(&zero,rendered.Get(),&region)))return false;
        stats.blendCopyPixels+=std::uint64_t(extent.width)*extent.height;
        blendCrop->SetValue(D2D1_CROP_PROP_RECT,D2D1::Vector4F(crop.left,crop.top,crop.right,crop.bottom));
        blendPlacement->SetValue(D2D1_2DAFFINETRANSFORM_PROP_TRANSFORM_MATRIX,
            static_cast<D2D1_MATRIX_3X2_F>(placement*D2D1::Matrix3x2F::Translation(-float(region.left),-float(region.top))));
        blendPlacement->SetValue(D2D1_2DAFFINETRANSFORM_PROP_INTERPOLATION_MODE,
            filter==D2D1_INTERPOLATION_MODE_LINEAR?D2D1_2DAFFINETRANSFORM_INTERPOLATION_MODE_LINEAR:
                D2D1_2DAFFINETRANSFORM_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        blendEffect->SetValue(D2D1_BLEND_PROP_MODE,blend==4?D2D1_BLEND_MODE_MULTIPLY:D2D1_BLEND_MODE_SUBTRACT);
        blendEffect->SetInput(0,blendBackdrop.Get());
        modern->SetTransform(D2D1::Matrix3x2F::Identity());
        const auto area=D2D1::RectF(0,0,float(extent.width),float(extent.height));
        const auto point=D2D1::Point2F(float(region.left),float(region.top));
        modern->DrawImage(blendEffect.Get(),&point,&area,D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR,D2D1_COMPOSITE_MODE_SOURCE_OVER);
        blendEffect->SetInput(0,nullptr);
        return true;
    }
    // What the profiler's switches call this layer.
    static frameprof::Content content(const Layer& layer) noexcept {
        using frameprof::Content;
        if(!frameprof::switchable())return Content::Sprite;
        if(layer.text||layer.hud)return Content::Text;
        if(layer.element.kind!=ElementKind::Box)return Content::Sprite;
        const auto& mode=layer.element.boxMode;
        return mode=="title"||mode=="backbmp"||mode=="banner"?Content::Artwork:mode=="bga"||mode=="hybrid"?Content::Bga:Content::Sprite;
    }
    void drawImported(const Layer& layer,SkinRect destination,D2D1_RECT_F source,
                      const D2D1::Matrix3x2F& transform,float opacity,double red,double green,double blue,
                      double sceneAge,const D2D1_RECT_F& clip) noexcept {
        const auto& element=layer.element;
        const auto& style=*element.beatoraja;
        const auto bitmapFilter=style.linear?D2D1_BITMAP_INTERPOLATION_MODE_LINEAR:D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR;
        const auto filter=style.linear?D2D1_INTERPOLATION_MODE_LINEAR:D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR;
        bool transformChanged=false;
        const auto drawn=content(layer);
        const bool canBatch=spriteBatch.available()&&!style.linear&&!style.flipX&&!style.flipY&&style.blend<=1&&
            red==1&&green==1&&blue==1&&transform._12==0&&transform._21==0&&transform._11>0&&transform._22>0&&
            (style.kind==BeatorajaLayer::Kind::Digits||style.kind==BeatorajaLayer::Kind::Gauge);
        std::array<BatchedSprite,32> sprites;
        std::size_t spriteCount=0;
        ID2D1Bitmap* batchBitmap=nullptr;
        const auto flush=[&]{
            if(!spriteCount)return;
            if(!frameprof::draws(drawn)){spriteCount=0;return;}
            if(spriteBatch.draw(batchBitmap,std::span(sprites).first(spriteCount),bitmapFilter)){
                stats.batchedSprites+=spriteCount;
            }else for(std::size_t index=0;index<spriteCount;++index){
                const auto& sprite=sprites[index];
                const auto& s=sprite.source;
                const auto crop=D2D1::RectF(float(s.left),float(s.top),float(s.right),float(s.bottom));
                target->DrawBitmap(batchBitmap,sprite.destination,1,bitmapFilter,&crop);
            }
            spriteCount=0;
        };
        const auto draw=[&](ID2D1Bitmap* bitmap,const SkinRect& region,const D2D1_RECT_F& crop,float alpha){
            if(!bitmap||alpha<=0)return;
            if(canBatch&&alpha==1){
                const auto dest=rect(region);
                const auto whole=[](float value){return std::floor(value)==value;};
                const auto first=transform.TransformPoint({dest.left,dest.top});
                const auto last=transform.TransformPoint({dest.right,dest.bottom});
                const auto size=bitmap->GetPixelSize();
                if(crop.left>=0&&crop.top>=0&&crop.right<=float(size.width)&&crop.bottom<=float(size.height)&&
                   crop.left<crop.right&&crop.top<crop.bottom&&whole(crop.left)&&whole(crop.top)&&
                   whole(crop.right)&&whole(crop.bottom)&&whole(first.x)&&whole(first.y)&&whole(last.x)&&whole(last.y)){
                    if(batchBitmap!=bitmap||spriteCount==sprites.size())flush();
                    batchBitmap=bitmap;
                    sprites[spriteCount++]={dest,{UINT32(crop.left),UINT32(crop.top),UINT32(crop.right),UINT32(crop.bottom)}};
                    return;
                }
            }
            flush();
            if(!frameprof::draws(drawn))return;
            const auto flip=[&]{
                return D2D1::Matrix3x2F::Scale(style.flipX?-1.f:1.f,style.flipY?-1.f:1.f,
                    D2D1::Point2F(float(region.x+region.width/2),float(region.y+region.height/2)));
            };
            const bool baked=layer.text&&style.kind==BeatorajaLayer::Kind::Plain&&!colorMatrix;
            const bool useEffect=modern&&colorMatrix&&(style.blend==2||style.blend==3||style.blend==4||style.blend==9||style.blend==10||
                (!baked&&(red!=1||green!=1||blue!=1)));
            if(!useEffect){
                if(style.flipX||style.flipY){
                    target->SetTransform(flip()*transform);
                    transformChanged=true;
                }
                target->DrawBitmap(bitmap,rect(region),alpha,bitmapFilter,&crop);
                return;
            }
            transformChanged=true;
            const auto clamp=[](double v){return static_cast<float>(std::clamp(v,0.,1.));};
            const D2D1_MATRIX_5X4_F matrix{baked?1.f:clamp(red),0,0,0, 0,baked?1.f:clamp(green),0,0,
                0,0,baked?1.f:clamp(blue),0, 0,0,0,alpha, 0,0,0,0};
            colorMatrix->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX,matrix);
            colorMatrix->SetInput(0,bitmap);
            const auto placement=D2D1::Matrix3x2F::Translation(-crop.left,-crop.top)*
                D2D1::Matrix3x2F::Scale(float(region.width)/(crop.right-crop.left),float(region.height)/(crop.bottom-crop.top))*
                D2D1::Matrix3x2F::Translation(float(region.x),float(region.y))*flip()*transform;
            if((style.blend!=3&&style.blend!=4)||!drawBackdropBlend(crop,placement,filter,style.blend,clip)){
                modern->SetTransform(D2D1::Matrix3x2F::Translation(crop.left,crop.top)*placement);
                const auto origin=D2D1::Point2F();
                modern->DrawImage(colorMatrix.Get(),&origin,&crop,filter,style.blend==2?D2D1_COMPOSITE_MODE_PLUS:
                    style.blend==9||style.blend==10?D2D1_COMPOSITE_MODE_MASK_INVERT:D2D1_COMPOSITE_MODE_SOURCE_OVER);
            }
            colorMatrix->SetInput(0,nullptr);
        };
        const auto animationFrame=[&](const SkinAtlas& atlas,unsigned count,double age){
            return age>0&&atlas.cycle>0&&count>1?
                std::min(count-1,static_cast<unsigned>(std::fmod(age,atlas.cycle)*count/atlas.cycle)):0u;
        };
        const auto cell=[&](std::size_t atlasIndex,const SkinRect& region,unsigned index,float alpha){
            const auto& atlas=style.atlases[atlasIndex];
            if(index>=atlas.columns*atlas.rows)return;
            auto crop=atlas.cell;
            crop.x+=(index%atlas.columns)*crop.width;crop.y+=(index/atlas.columns)*crop.height;
            draw(layer.atlasBitmaps[atlasIndex].Get(),region,rect(crop),alpha);
        };
        const auto atlasAge=[&](const SkinAtlas& atlas){
            return element.lua&&element.lua->spriteTimer?layer.luaSpriteAge:atlas.timer>0?
                beatorajaTimerAges.age(atlas.timer):sceneAge;
        };
        switch(style.kind){
        case BeatorajaLayer::Kind::Plain:
            draw(layer.bitmap.Get(),destination,source,opacity);
            break;
        case BeatorajaLayer::Kind::ImageSet: {
            if(layer.imageIndex<0||static_cast<std::size_t>(layer.imageIndex)>=style.atlases.size())break;
            const auto index=static_cast<std::size_t>(layer.imageIndex);
            const auto& atlas=style.atlases[index];
            cell(index,destination,animationFrame(atlas,atlas.columns*atlas.rows,atlasAge(atlas)),opacity);
            break;
        }
        case BeatorajaLayer::Kind::Distribution: {
            if(layer.atlasBitmaps.size()<3)break;
            if(style.background)draw(layer.atlasBitmaps[2].Get(),destination,D2D1::RectF(0,0,1,1),opacity*.8f);
            if(auto* image=layer.atlasBitmaps[0].Get()){
                const double reveal=style.cycle>0?std::clamp(sceneAge/style.cycle,0.,1.):1.;
                const auto size=image->GetSize();
                auto region=destination;region.width*=reveal;
                if(reveal>0)draw(image,region,D2D1::RectF(0,0,float(size.width*reveal),size.height),opacity);
            }
            if(style.ref<3&&layer.rate>0) // current play position
                draw(layer.atlasBitmaps[1].Get(),{destination.x+destination.width*layer.rate-1,destination.y,2,destination.height},
                     D2D1::RectF(0,0,1,1),opacity);
            break;
        }
        case BeatorajaLayer::Kind::Visualizer:
            if(!layer.atlasBitmaps.empty()&&layer.atlasBitmaps[0]){
                const auto size=layer.atlasBitmaps[0]->GetSize();
                draw(layer.atlasBitmaps[0].Get(),destination,D2D1::RectF(0,0,size.width,size.height),opacity);
            }
            break;
        case BeatorajaLayer::Kind::FolderLamps: {
            if(!select)break;
            const auto* bar=selectBar(style.barSlot);
            const auto& lamps=bar?bar->folderLamps:select->selectedFolderLamps;
            double total=0;
            for(const int count:lamps)total+=count;
            if(total<=0)break;
            const auto& atlas=style.atlases.front();
            const unsigned frames=atlas.columns*atlas.rows/static_cast<unsigned>(beatorajaLampCount);
            const unsigned frame=animationFrame(atlas,frames,atlasAge(atlas));
            double x=destination.x;
            for(std::size_t lamp=0;lamp<lamps.size();++lamp){
                if(!lamps[lamp])continue;
                const double width=destination.width*lamps[lamp]/total;
                cell(0,{x,destination.y,width,destination.height},
                    frame*static_cast<unsigned>(beatorajaLampCount)+static_cast<unsigned>(lamp),opacity);
                x+=width;
            }
            break;
        }
        case BeatorajaLayer::Kind::Graph:
        case BeatorajaLayer::Kind::Slider: {
            const auto& atlas=style.atlases.front();
            const unsigned index=animationFrame(atlas,atlas.columns*atlas.rows,atlasAge(atlas));
            auto crop=atlas.cell;
            crop.x+=(index%atlas.columns)*crop.width;crop.y+=(index/atlas.columns)*crop.height;
            auto region=destination;
            if(style.kind==BeatorajaLayer::Kind::Slider){
                // beatoraja angle 0 up, 1 right, 2 down, 3 left (screen y grows downward here).
                region=sliderRegion(style,destination,layer.rate);
            }else{
                if(layer.rate<=0)break;
                if(style.direction==1){ // grows upward from the bottom edge
                    const double cut=crop.height*(1-layer.rate);crop.y+=cut;crop.height-=cut;
                    const double height=region.height*layer.rate;region.y+=region.height-height;region.height=height;
                }else{crop.width*=layer.rate;region.width*=layer.rate;}
            }
            draw(layer.atlasBitmaps.front().Get(),region,rect(crop),opacity);
            break;
        }
        case BeatorajaLayer::Kind::Digits: {
            const auto& atlas=style.atlases.front();
            const unsigned frames=atlas.columns*atlas.rows;
            const bool decimal=element.numberFormat.decimals>0;
            const auto text=std::string_view(layer.display);
            if(text.empty())break;
            const bool negative=text.front()=='-';
            const unsigned set=decimal?(frames%26==0?26:frames%24==0?24:frames%22==0?22:frames%12==0?12:11):
                frames%24==0?24:frames%10==0?10:11;
            if(frames<set||frames%set)break;
            const auto signedSet=set>=22;
            const auto symbols=signedSet?set/2:set;
            const unsigned base=animationFrame(atlas,frames/set,atlasAge(atlas))*set+(signedSet&&negative?symbols:0);
            const auto magnitude=negative?text.substr(1):text;
            const auto dot=magnitude.find('.');
            auto whole=magnitude.substr(0,dot);
            // A signed integer set takes its sign from the digit cells: the first one with zeropadding, else the one
            // before the number, if it is free.
            const bool signCell=!decimal&&signedSet;
            const auto room=std::size_t(std::max(0,style.digits-(signCell&&style.padding>0?1:0)));
            if(whole.size()>room)whole.remove_prefix(whole.size()-room);
            const auto fraction=dot==std::string_view::npos?std::string_view{}:magnitude.substr(dot+1);
            const bool sign=signCell&&(style.padding>0||whole.size()<std::size_t(style.digits));
            const int padding=std::max(0,style.digits-static_cast<int>(whole.size())-(sign?1:0));
            const auto step=destination.width+style.spacing;
            // Leading positions, as beatoraja 0.8.8 draws them: an 11-symbol set always fills them with the last
            // symbol (skins draw a dim "back zero" there, or leave it blank); a signed integer set does so only for
            // zeropadding 2. Other sets fill with 0 for zeropadding 1; otherwise the positions stay empty and align
            // shifts the digits.
            const bool backZero=signCell?style.padding==2:
                symbols>10&&!(decimal&&symbols==11); // an 11-symbol decimal set uses 10 as its point
            const bool fill=backZero||style.padding==1;
            const unsigned fillSymbol=backZero?10u:0u;
            if(style.judgeGroup>=0){
                // A judgement combo is centred on its origin by the digits it actually shows, as LR2 does and as
                // the label's shift below assumes; centring the fixed digit count left a gap that grew with it.
                const int shown=fill?style.digits:static_cast<int>(whole.size())+(sign?1:0);
                destination.x-=shown*step/2.;
            }else if(!fill){
                if(style.align==0)destination.x+=padding*step;
                else if(style.align==2)destination.x+=padding*step/2.;
            }
            const auto digit=[&](unsigned symbol){cell(0,destination,base+symbol,opacity);destination.x+=step;};
            if(sign||(style.signedDigits&&symbols==13))digit(symbols-1);
            if(fill)for(int i=0;i<padding;++i)digit(fillSymbol);
            for(const char ch:whole)if(ch>='0'&&ch<='9')digit(ch-'0');
            if(decimal&&!fraction.empty()){
                digit(symbols==11?10:11);
                for(const char ch:fraction)if(ch>='0'&&ch<='9')digit(ch-'0');
            }
            break;
        }
        case BeatorajaLayer::Kind::Gauge: {
            const auto& state=beatorajaState;
            const int parts=style.segments;
            if(parts<=0)break;
            const auto tick=std::floor(sceneAge/style.cycle);
            const auto traveling=int(std::fmod(tick,style.range+1.));
            const int decay=style.gaugeAnimation==1?style.range-traveling:style.gaugeAnimation==2?traveling:
                style.gaugeAnimation==0?int(std::fmod(tick*13.,style.range+1.)):0;
            const int lit=state.gauge>0?std::max(1,int(state.gauge*parts/100.)):0;
            const int kind=std::clamp(state.gaugeType,0,5)*6;
            const auto width=destination.width/parts;
            // A negative width in the skin (flipX) runs the gauge right to left, as beatoraja does.
            const auto step=style.flipX?-width:width;
            if(style.flipX)destination.x+=destination.width-width;
            destination.width=width;
            std::array<unsigned,6> frames{};
            unsigned sampled=0;
            const auto segment=[&](int slot,float alpha) {
                const auto& atlas=style.atlases[slot];
                const unsigned bit=1u<<(slot-kind);
                auto& frame=frames[slot-kind];
                if(!(sampled&bit)){
                    frame=animationFrame(atlas,atlas.columns*atlas.rows,sceneAge);
                    sampled|=bit;
                }
                cell(static_cast<std::size_t>(slot),destination,frame,alpha);
            };
            for(int i=1;i<=parts;++i){
                const int below=i*100./parts<state.border?1:0;
                if(style.gaugeAnimation==3){
                    segment(kind+(i<=lit?0:2)+below,opacity);
                    if(i==lit)segment(kind+4+below,opacity*float(1-std::abs(std::fmod(sceneAge,style.cycle)*2/style.cycle-1)));
                }else segment(kind+(i==lit?4:i<lit-decay?0:2)+below,opacity);
                destination.x+=step;
            }
            break;
        }
        }
        flush();
        if(transformChanged)target->SetTransform(transform);
    }
    ScreenKind screen{};
    bool judgementRainbow{};
    double judgementOffset{}, anchorX{}, anchorY{}, anchorWidth{}, anchorHeight{};
    std::vector<BindingDiagnostic> diagnostics;
    TextRasterCache textCache,maskCache;
    // The texture is immutable and the geometry is relative to the song list slot.
    struct SongTitleKey {
        std::string text;
        HFONT systemFont{};
        const BitmapFont* bitmapFont{};
        double bitmapFontSize{};
        COLORREF color{};
        double width{},height{};
        TextAlign align{};
        TextVerticalAlign verticalAlign{};
        bool clip{},marquee{};
        bool operator==(const SongTitleKey&) const = default;
    };
    struct SongTitleTexture {
        SongTitleKey key;
        ComPtr<ID2D1Bitmap> bitmap;
        D2D1_RECT_F source{};
        SkinRect destination;
        double overflow{};
        std::uint64_t bytes{};
    };
    struct SongTitleHash {
        std::size_t operator()(const SongTitleKey& key) const noexcept {
            return std::hash<std::string>{}(key.text) ^ (std::hash<HFONT>{}(key.systemFont) << 1) ^
                (std::hash<const BitmapFont*>{}(key.bitmapFont) << 2) ^ std::hash<COLORREF>{}(key.color);
        }
    };
    std::list<SongTitleTexture> songTitleTextures;
    std::unordered_map<SongTitleKey, std::list<SongTitleTexture>::iterator, SongTitleHash> songTitleIndex;
    std::uint64_t songTitleTextureBytes{};

    void rememberSongTitle(SongTitleKey key,const Layer& layer,const Limits& limits) {
        constexpr std::uint64_t maxBytes=8*1024*1024;
        constexpr std::size_t maxEntries=256;
        const auto budget=std::min<std::uint64_t>(maxBytes,limits.totalDecodedImageBytes-stats.bitmapBytes);
        if(layer.bitmapBytes>budget||!layer.bitmap||songTitleIndex.contains(key))return;
        while(!songTitleTextures.empty()&&(songTitleTextures.size()>=maxEntries||
            songTitleTextureBytes+layer.bitmapBytes>budget)){
            songTitleTextureBytes-=songTitleTextures.back().bytes;
            songTitleIndex.erase(songTitleTextures.back().key);
            songTitleTextures.pop_back();
        }
        auto destination=layer.destination;
        destination.x-=layer.element.x;
        destination.y-=layer.element.y;
        songTitleTextures.push_front({std::move(key),layer.bitmap,layer.source,destination,layer.overflow,layer.bitmapBytes});
        try {
            songTitleIndex.emplace(songTitleTextures.front().key, songTitleTextures.begin());
        } catch (...) {
            songTitleTextures.pop_front();
            throw;
        }
        songTitleTextureBytes+=layer.bitmapBytes;
    }

    std::shared_ptr<BitmapFontCache> bitmapFonts;
    bool deferFontPages{};
    ComPtr<ID2D1SolidColorBrush> textBrush;
    // beatoraja play skins: layers placed before the BGA are drawn with the BGA area cut out, because the BGA is
    // drawn beneath the whole skin (beatoraja draws it over them). bgaZ < 0: no BGA destination.
    // The cut is drawn as up to four axis-aligned clipped bands around the BGA rectangle (design units), not as a
    // geometric-mask layer: a mask layer renders into a transparent intermediate, so beatoraja ADD/blend layers
    // (black-backed hit effects) came out as opaque black boxes, and a layer per element made the GPU the bottleneck.
    int bgaZ=-1;
    D2D1_RECT_F bgaHole{};
    std::string scratch;
    HDC measure{};
    ~Impl(){if(measure)DeleteDC(measure);}
    void prewarmText() {
        static constexpr const wchar_t* words[]{L"GREAT",L"GOOD",L"BAD",L"POOR",L"MINE"};
        for(auto& layer:layers) {
            if(!layer.text||!layer.font||!layer.font->handle)continue;
            const auto& e=layer.element;const HFONT font=layer.font->handle;
            if(e.binding=="play.judgementCombo") {
                for(const auto* word:words) {
                    const std::wstring text=std::wstring(word)+L" 0123456789";
                    for(const int phase:{-1,0}) {
                        const auto raster=[phase](HDC dc,const std::wstring& body,RECT bounds,HFONT face,COLORREF){drawHudTextBody(dc,body,bounds,face,RGB(0,0,0),phase);};
                        textCache.prewarm(text,font,phase<0?RGB(0,0,0):RGB(0,0,1),raster,false,true);
                    }
                    maskCache.prewarm(text,font,RGB(255,255,255),drawHudGlyphMask,false,true);
                }
                continue;
            }
            const auto raster=[](HDC dc,const std::wstring& text,RECT bounds,HFONT face,COLORREF color) {
                const auto oldFont=SelectObject(dc,face);const int mode=SetBkMode(dc,TRANSPARENT);const auto oldColor=SetTextColor(dc,color);
                DrawTextW(dc,text.c_str(),static_cast<int>(text.size()),&bounds,DT_LEFT|DT_TOP|DT_SINGLELINE|DT_NOPREFIX);
                SetTextColor(dc,oldColor);SetBkMode(dc,mode);if(oldFont)SelectObject(dc,oldFont);
            };
            textCache.prewarm(L"0123456789.,:%x+-/ ",font,RGB(e.tint.r,e.tint.g,e.tint.b),raster,false,true);
        }
    }
    void updateLua(const SkinDataSnapshot& snapshot) {
        struct EndFrame {beatoraja::LuaCallbacks& lua;~EndFrame(){lua.endFrame();}} endFrame{*lua};
        const auto sceneSeconds=std::max(0.0,animNow()-luaSceneStart);
        lua->beginFrame(&snapshot,sceneSeconds,beatorajaTimerAges);
        const auto timerAge=[&](int ref){
            const auto& value=lua->evaluate(ref);
            double time;
            if(const auto* integer=std::get_if<std::int64_t>(&value))time=double(*integer);
            else if(const auto* real=std::get_if<double>(&value))time=*real;
            else return -1.0;
            if(time<=double(INT64_MIN))return -1.0;
            return std::max(-1.0,sceneSeconds-time/1e6);
        };
        for(const auto index:luaLayers) {
            auto& layer=layers[index];
            layer.luaTextValue=nullptr;
            const auto& e=layer.element;
            const auto& properties=*e.lua;
            // beatoraja reads a number before it asks whether the number is drawn, and skins keep their state in such
            // functions: Luxez-Flat's SCORE window compares a rate only a hidden number sets. Play stays lazy.
            if(e.kind==ElementKind::Number&&properties.value&&(screen==ScreenKind::Select||screen==ScreenKind::Result)&&
               lua->spareBudget())lua->evaluate(properties.value);
            const bool visible=std::all_of(properties.conditions.begin(),properties.conditions.end(),[&](int ref){
                const auto& value=lua->evaluate(ref);
                const auto* flag=std::get_if<bool>(&value);
                return flag&&*flag;
            });
            const bool wasVisible=passesConditions(layer);
            layer.luaVisible=visible;
            if(wasVisible!=passesConditions(layer))invalidateLayer(layer);
            if(!visible)continue;
            if(properties.timer){
                const auto age=timerAge(properties.timer);
                if(std::exchange(layer.luaTimerAge,age)!=age)contentChanged(layer);
            }
            if(properties.spriteTimer){
                const auto age=timerAge(properties.spriteTimer);
                if(std::exchange(layer.luaSpriteAge,age)!=age)contentChanged(layer);
            }
            if(properties.value){
                const auto& value=lua->evaluate(properties.value);
                if(e.kind==ElementKind::Text)layer.luaTextValue=&value;
                else if(!std::holds_alternative<std::string>(value))layer.luaValue=value;
                else layer.luaValue=std::monostate{};
            }
        }
    }
    void updateMovie(Layer& layer) {
        if(frameprof::off(frameprof::Feature::Animation))return;
        const double now=animNow();
        if(layer.videoStart<0)layer.videoStart=now;
        // Keep the authored clock advancing and upload the newest decoded frame on reveal.
        layer.videoUploadPending|=layer.video->update(now-layer.videoStart);
        if(!layer.videoUploadPending||!passesConditions(layer))return;
        const auto frame=layer.video->frame();
        const auto w=unsigned(layer.videoWidth),h=unsigned(layer.videoHeight);
        if(!frame||unsigned(frame->width)!=w||unsigned(frame->height)!=h||frame->pixels.size()!=std::size_t(w)*h)return;
        const auto size=layer.bitmap->GetPixelSize();
        FRAME_STAGE(Upload);frameprof::noteUpload(std::uint64_t(w)*h*4);
        if(size.width!=w||size.height!=h){
            frameprof::noteTexture();
            ComPtr<ID2D1Bitmap> bitmap;
            if(FAILED(target->CreateBitmap(D2D1::SizeU(w,h),frame->pixels.data(),w*4,
                D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96),&bitmap)))return;
            layer.bitmap=std::move(bitmap);layer.source=D2D1::RectF(0,0,float(w),float(h));
        }else if(FAILED(layer.bitmap->CopyFromMemory(nullptr,frame->pixels.data(),w*4)))return;
        layer.videoUploadPending=false;
        ++stats.movieUploads;
        contentChanged(layer);
    }
    void update(const SkinDataSnapshot* snapshot,const Limits& limits) {
        FRAME_STAGE(Prepare);
        if(snapshot&&(!snapshot->active()||snapshot->screen()!=screen))snapshot=nullptr;
        if(snapshot&&lua&&!luaLayers.empty())updateLua(*snapshot);
        if(deferFontPages)bitmapFonts->collect();
        const auto prior=beatorajaState;
        if(snapshot)beatorajaState=snapshot->beatorajaPlay();
        const bool stateChanged=prior!=beatorajaState;
        const bool firstUpdate = !conditionsReady;
        const bool refreshConditions = stateChanged || firstUpdate;
        if(refreshConditions)std::fill(optionValues.begin(),optionValues.end(),static_cast<signed char>(-1));
        conditionsReady = false;
        bool selectBarsChanged = false;
        if(screen==ScreenKind::Select){
            auto next = snapshot ? snapshot->beatorajaSelect() : nullptr;
            selectBarsChanged = firstUpdate || next != select;
            select = std::move(next);
            const float scroll=snapshot?snapshot->beatorajaSelectScroll():0.f;
            const bool scrollChanged=std::exchange(selectScroll,scroll)!=scroll;
            if(hasSelectBars&&(selectBarsChanged||scrollChanged))contentRevisions[0]=++revision;
            if (hasSelectBars && selectBarsChanged) {
                selectDrawLayers.clear();
                selectDrawLayers.reserve(layers.size());
            }
        }
        for(std::size_t layerIndex = 0; layerIndex < layers.size(); ++layerIndex) {
            auto& layer = layers[layerIndex];
            const auto& e=layer.element;
            const bool barLayer = e.beatoraja && e.beatoraja->barSlot >= 0;
            if (hasSelectBars && selectBarsChanged && (!barLayer || barPartVisible(*e.beatoraja)))
                selectDrawLayers.push_back(layerIndex);
            if(e.beatoraja){
                const auto& imported=*e.beatoraja;
                const bool wasVisible=passesConditions(layer);
                if(refreshConditions)layer.conditionsMet=std::all_of(layer.optionSlots.begin(),layer.optionSlots.end(),[&](std::size_t slot){
                    auto& value=optionValues[slot];
                    if(value<0){
                        value=beatorajaOption(beatorajaState,optionIds[slot]).value_or(true);
                        ++stats.optionEvaluations;
                    }
                    return value!=0;
                });
                if(!layer.bindingConditions.empty()){
                    layer.bindingConditionsMet=snapshot&&std::all_of(layer.bindingConditions.begin(),layer.bindingConditions.end(),
                        [&](const auto& condition){
                            const auto* flag=std::get_if<bool>(&snapshot->value(condition.first->id));
                            return flag&&*flag!=condition.second;
                        });
                }
                if(wasVisible!=passesConditions(layer))invalidateLayer(layer);
                if(stateChanged&&(imported.judge>=0||imported.cover||imported.kind==BeatorajaLayer::Kind::Gauge))contentChanged(layer);
                if(layer.video)updateMovie(layer);
                if(imported.barSlot>=0&&imported.barPart==BeatorajaLayer::BarPart::Bar){
                    const auto* bar=selectBar(imported.barSlot);
                    const int index=bar?bar->type:-1;
                    if(std::exchange(layer.imageIndex,index)!=index)contentChanged(layer);
                } else if(imported.kind==BeatorajaLayer::Kind::ImageSet||imported.variantFrames){
                    int index=0;
                    const SkinValue* value=&layer.luaValue;
                    if(!e.lua||!e.lua->value) {
                        if(const auto* name=layer.imageBinding;snapshot&&name)
                            value=&snapshot->value(name->id);
                        if(imported.ref==520)index=beatorajaState.judgement+1;
                    }
                    if(const auto* n=std::get_if<std::int64_t>(value))
                        index=static_cast<int>(std::clamp(*n,std::int64_t(-1),std::int64_t(INT32_MAX)));
                    else if(const auto* flag=std::get_if<bool>(value))index=*flag?1:0;
                    if(snapshot&&(screen==ScreenKind::Select||beatorajaEventOnEveryScreen(imported.ref))&&(!e.lua||!e.lua->value)){
                        if(const auto event=snapshot->beatorajaSelectEventIndex(imported.ref))index=*event;
                    }
                    if(snapshot&&(!e.lua||!e.lua->value)&&beatorajaHostNumberSlot(imported.ref,screen)>=0){
                        index=static_cast<int>(std::clamp<std::int64_t>(snapshot->beatorajaHostNumber(imported.ref).value_or(index),-1,INT32_MAX));
                        // beatoraja shows the first image when the set has none for the value (a beam with only a PGREAT cell).
                        const auto cells=imported.kind==BeatorajaLayer::Kind::ImageSet?imported.atlases.size():
                            std::size_t(e.sprite?e.sprite->columns*e.sprite->rows:0)/std::size_t(std::max(1,imported.variantFrames));
                        if(beatorajaKeyJudgeRef(imported.ref)&&std::size_t(std::max(0,index))>=cells)index=0;
                    }
                    if((screen==ScreenKind::Select||screen==ScreenKind::Result)&&(!e.lua||!e.lua->value)&&
                       IrRankingView::isBeatorajaClearImage(imported.ref)){
                        const auto* ir=snapshot?snapshot->internetRanking():nullptr;
                        index=ir?ir->beatorajaClearImage(imported.ref):-1;
                    }
                    if(std::exchange(layer.imageIndex,index)!=index)contentChanged(layer);
                }
                if(imported.kind==BeatorajaLayer::Kind::Visualizer&&snapshot&&!layer.atlasBitmaps.empty()){
                    const auto& recent=snapshot->beatorajaRecentJudges();
                    const auto& timing=snapshot->beatorajaTimingDistribution();
                    const bool distribution=imported.visualizer.type==2;
                    const bool available=distribution?bool(timing):bool(recent);
                    const std::uint64_t recentRevision=!available?0:distribution?timing->revision:recent->revision;
                    if(recentRevision!=layer.graphRevision){
                        if(recentRevision<layer.graphRevision||!available)layer.visualizerEma=0; // a new play
                        layer.graphRevision=recentRevision;
                        auto& current=layer.atlasBitmaps[0];
                        if(available){
                            if(distribution)bakeTimingDistribution(imported.visualizer,*timing,visualizerImage.pixels,visualizerImage.width,visualizerImage.height);
                            else bakeVisualizer(imported.visualizer,*recent,layer.visualizerEma,visualizerImage);
                            const auto& image=visualizerImage;
                            FRAME_STAGE(Upload);frameprof::noteUpload(std::uint64_t(image.width)*image.height*4);
                            const bool reused=current&&current->GetPixelSize().width==image.width&&
                                current->GetPixelSize().height==image.height&&
                                SUCCEEDED(current->CopyFromMemory(nullptr,image.pixels.data(),image.width*4));
                            if(!reused){
                                current.Reset();
                                if(SUCCEEDED(target->CreateBitmap(D2D1::SizeU(image.width,image.height),image.pixels.data(),image.width*4,
                                    D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96),
                                    &current))){++stats.visualizerBitmaps;frameprof::noteTexture();}
                            }
                        }else current.Reset();
                        contentChanged(layer);
                    }
                }
                if(imported.kind==BeatorajaLayer::Kind::Distribution&&snapshot&&layer.atlasBitmaps.size()==3){
                    const auto& image=snapshot->beatorajaGraph(imported.ref);
                    if(image.revision!=layer.graphRevision){
                        layer.graphRevision=image.revision;
                        const auto limit=target->GetMaximumBitmapSize();
                        const bool valid=image.pixels&&image.width&&image.height&&image.width<=limit&&image.height<=limit&&
                           image.pixels->size()>=std::size_t(image.width)*image.height;
                        // Judge graphs are re-baked during play at the same size; refill the existing bitmap
                        // instead of allocating a new GPU texture each time.
                        auto& current=layer.atlasBitmaps[0];
                        FRAME_STAGE(Upload);
                        if(valid)frameprof::noteUpload(std::uint64_t(image.width)*image.height*4);
                        const bool reuse=valid&&current&&current->GetPixelSize().width==image.width&&current->GetPixelSize().height==image.height&&
                            SUCCEEDED(current->CopyFromMemory(nullptr,image.pixels->data(),image.width*4));
                        if(!reuse)current.Reset();
                        if(valid&&!reuse)frameprof::noteTexture();
                        if(valid&&!reuse)
                            (void)target->CreateBitmap(D2D1::SizeU(image.width,image.height),image.pixels->data(),image.width*4,
                                D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96),
                                &layer.atlasBitmaps[0]);
                        contentChanged(layer);
                    }
                    const double progress=imported.ref<3&&screen!=ScreenKind::Result?snapshot->beatorajaRate(101,false).value_or(0.):0.;
                    if(std::abs(std::exchange(layer.rate,progress)-progress)>1e-4)contentChanged(layer);
                }
                if(imported.kind==BeatorajaLayer::Kind::Graph||imported.kind==BeatorajaLayer::Kind::Slider){
                    double rate=0;
                    if(e.lua&&e.lua->value){
                        if(const auto* real=std::get_if<double>(&layer.luaValue))rate=*real;
                        else if(const auto* n=std::get_if<std::int64_t>(&layer.luaValue))rate=double(*n);
                    }else if(snapshot)
                        rate=snapshot->beatorajaRate(imported.ref,imported.kind==BeatorajaLayer::Kind::Slider).value_or(0.);
                    rate=std::isfinite(rate)?std::clamp(rate,0.,1.):0.;
                    if(std::abs(std::exchange(layer.rate,rate)-rate)>1e-6)contentChanged(layer);
                }
            }
            HUD_SCOPE_IF(HudUpdate,layer.judgementCombo);
            if(layer.hud){if(layer.hud->update(snapshot,layer.element.hud)){++stats.hudUpdates;++stats.textChanges;contentChanged(layer);}continue;}
            if(!layer.text)continue;
            HUD_SCOPE_IF(ScoreUpdate,layer.element.binding=="play.score");
            HUD_SCOPE_IF(GaugeUpdate,layer.element.binding=="play.gauge");
            if (barLayer) {
                // Scrolling offsets change between row snapshots. The title and level
                // in each slot remain the same until its row changes.
                if (screen == ScreenKind::Select && !selectBarsChanged && layer.initialized &&
                    !layer.judgementCombo && !gear.active && e.binding != "chart.levelText")
                    continue;
                scratch.clear();
                if (const auto* bar = selectBar(e.beatoraja->barSlot); bar && barPartVisible(*e.beatoraja)) {
                    if (e.beatoraja->barPart == BeatorajaLayer::BarPart::Text) scratch = bar->title;
                    else if (e.beatoraja->barPart == BeatorajaLayer::BarPart::Level) scratch = std::to_string(bar->level);
                }
            } else {
                SkinBindingResolver::resolve(e,layer.binding,snapshot,scratch);
                if(e.beatoraja&&snapshot&&screen==ScreenKind::Select){
                    if(e.beatoraja->selectNumber>=0){
                        scratch.clear();
                        if(const auto value=snapshot->beatorajaSelectNumber(e.beatoraja->selectNumber))
                            SkinBindingResolver::formatValue(e,*value,scratch);
                    }else if(e.beatoraja->selectText>=0)scratch=snapshot->beatorajaSelectText(e.beatoraja->selectText);
                }
                if(e.beatoraja&&(e.beatoraja->hostNumber>=0||e.beatoraja->hostText>=0)){
                    scratch.clear();
                    if(snapshot&&e.beatoraja->hostText>=0)scratch=snapshot->beatorajaHostText(e.beatoraja->hostText);
                    else if(snapshot)
                        if(const auto value=snapshot->beatorajaHostNumber(e.beatoraja->hostNumber))
                            SkinBindingResolver::formatValue(e,*value,scratch);
                }
                if(e.beatoraja&&(e.beatoraja->irNumber>=0||e.beatoraja->irText>=0)){
                    scratch.clear();
                    if(const auto* ir=snapshot?snapshot->internetRanking():nullptr){
                        if(e.beatoraja->irText>=0)scratch=detail::utf8(ir->beatorajaText(e.beatoraja->irText));
                        else if(const auto value=ir->beatorajaNumber(e.beatoraja->irNumber))
                            SkinBindingResolver::formatValue(e,std::int64_t{*value},scratch);
                    }
                }
                if(snapshot&&e.lua&&e.lua->value&&layer.luaVisible){
                    const auto& value=layer.luaTextValue?*layer.luaTextValue:layer.luaValue;
                    // Integer.MIN_VALUE is beatoraja's "no value": nothing is drawn.
                    if(const auto* n=std::get_if<std::int64_t>(&value);n&&*n==INT32_MIN)scratch.clear();
                    else if((e.kind==ElementKind::Number&&(std::holds_alternative<std::int64_t>(value)||std::holds_alternative<double>(value)))||
                       (e.kind==ElementKind::Text&&std::holds_alternative<std::string>(value)))
                        SkinBindingResolver::formatValue(e,value,scratch);
                }
            }
            if(e.binding=="play.keyGuide")scratch=e.text;   // key guides keep their own text (the lane's key name below)
            if(gear.active&&e.id=="gear-speed-reference"){char value[64];std::snprintf(value,sizeof(value),"%.2fx",gear.speed);scratch=value;}
            else if(gear.active&&gear.keyLabels&&e.id.starts_with("gear-key-guide-")){const int lane=gearGuideLane(e.id,gear.mode);if(lane>=0&&lane<16)scratch=(*gear.keyLabels)[static_cast<size_t>(lane)];}
            const bool rainbow=layer.judgementCombo&&judgementRainbow&&!scratch.empty();
            if(e.beatoraja&&e.beatoraja->kind==BeatorajaLayer::Kind::Digits){
                if(e.beatoraja->gain!=1){
                    double value{};
                    if(std::from_chars(scratch.data(),scratch.data()+scratch.size(),value).ec==std::errc{})
                        SkinBindingResolver::formatValue(e,value*e.beatoraja->gain,scratch);
                }
                if(layer.display!=scratch){layer.display=scratch;++stats.textChanges;contentChanged(layer);}
                continue;
            }
            const int phase=rainbow?0:-1;
            COLORREF displayColor=e.beatoraja&&colorMatrix?RGB(255,255,255):RGB(e.tint.r,e.tint.g,e.tint.b);
            if(screen==ScreenKind::Select&&e.binding=="chart.levelText"&&snapshot){if(const auto* color=std::get_if<std::int64_t>(&snapshot->value(BindingId::ChartDifficultyColor));color&&*color>=0&&*color<=0xffffff)displayColor=static_cast<COLORREF>(*color);}
            if(layer.initialized&&layer.display==scratch&&(layer.rainbowPhase==phase&&(layer.judgementCombo||layer.displayColor==displayColor)))continue;
            layer.displayColor=displayColor;
            layer.rainbowPhase=phase;
            std::optional<SongTitleKey> titleKey;
            if(!scratch.empty()&&e.beatoraja&&e.beatoraja->barSlot>=0&&
                e.beatoraja->barPart==BeatorajaLayer::BarPart::Text&&!layer.judgementCombo){
                titleKey.emplace(scratch,layer.font->handle,e.beatoraja->bitmapFont.get(),e.beatoraja->bitmapFontSize,
                    displayColor,e.width,e.height,e.textStyle.align,e.textStyle.verticalAlign,e.textStyle.clip,
                    e.binding=="song.title");
                const auto entry = songTitleIndex.find(*titleKey);
                if (entry != songTitleIndex.end() &&
                    stats.bitmapBytes-layer.bitmapBytes+entry->second->bytes<=limits.totalDecodedImageBytes) {
                    const auto cached = entry->second;
                    stats.bitmapBytes=stats.bitmapBytes-layer.bitmapBytes+cached->bytes;
                    layer.bitmapBytes=cached->bytes;
                    layer.bitmap=cached->bitmap;
                    layer.source=cached->source;
                    layer.destination=cached->destination;
                    layer.destination.x+=e.x;
                    layer.destination.y+=e.y;
                    layer.overflow=cached->overflow;
                    layer.marqueeStart=std::chrono::steady_clock::now();
                    layer.display.assign(scratch);
                    layer.initialized=true;
                    ++stats.textChanges;
                    contentChanged(layer);
                    songTitleTextures.splice(songTitleTextures.begin(),songTitleTextures,cached);
                    continue;
                }
            }
            FRAME_STAGE(Text); // rasterizing a text that changed
            const int count=scratch.empty()?0:MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,scratch.data(),static_cast<int>(scratch.size()),nullptr,0);
            if(!scratch.empty()&&!count)detail::fail(ErrorCode::InvalidModel,e.id,"Invalid UTF-8 snapshot value");
            if(count>4096)detail::fail(ErrorCode::LimitExceeded,e.id,"Snapshot text too long");
            layer.wide.resize(static_cast<std::size_t>(count));
            if(count)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,scratch.data(),static_cast<int>(scratch.size()),layer.wide.data(),count);
            if(const auto* font=e.beatoraja?e.beatoraja->bitmapFont.get():nullptr;font&&!layer.wide.empty()&&!layer.judgementCombo){
                // beatoraja bitmap font: glyphs from the skin's own pages, scaled from the font's size to the text's.
                // A string with a character the font lacks falls through to the system font below.
                auto& pixels=bitmapTextPixels;
                struct TrimScratch {
                    std::vector<std::uint32_t>& pixels;
                    ~TrimScratch(){if(pixels.capacity()>(1u<<20))std::vector<std::uint32_t>{}.swap(pixels);}
                } trim{pixels};
                int w{},h{};
                const auto text=font->codepoints(layer.wide);
                if(text&&deferFontPages&&!bitmapFonts->ready(*font,*text)){
                    // The slot may still hold another chart's title: blank until the next update finds the pages.
                    if(layer.bitmap){
                        stats.bitmapBytes-=layer.bitmapBytes;layer.bitmapBytes=0;layer.bitmap.Reset();
                        layer.fillMask.Reset();layer.overflow=0;contentChanged(layer);
                    }
                    layer.display.clear();layer.initialized=false;
                    continue;
                }
                if(text&&bitmapFonts->compose(*font,*text,pixels,w,h,screen==ScreenKind::Select)){
                    const auto bytes=std::uint64_t(w)*h*4;
                    if(stats.bitmapBytes-layer.bitmapBytes+bytes>limits.totalDecodedImageBytes)detail::fail(ErrorCode::LimitExceeded,e.id,"Text bitmap budget exceeded");
                    const auto existing=layer.bitmap?layer.bitmap->GetPixelSize():D2D1::SizeU(0,0);
                    FRAME_STAGE(Upload);frameprof::noteUpload(bytes);
                    if(titleKey||existing.width!=UINT(w)||existing.height!=UINT(h))frameprof::noteTexture();
                    if(!titleKey&&existing.width==UINT(w)&&existing.height==UINT(h))
                        check(layer.bitmap->CopyFromMemory(nullptr,pixels.data(),UINT(w)*4),e.id,"Cannot update text bitmap");
                    else {
                        ComPtr<ID2D1Bitmap> next;
                        check(target->CreateBitmap(D2D1::SizeU(w,h),pixels.data(),UINT(w)*4,
                            D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96),&next),e.id,"Cannot upload text bitmap");
                        layer.bitmap=std::move(next);
                    }
                    stats.bitmapBytes=stats.bitmapBytes-layer.bitmapBytes+bytes;layer.bitmapBytes=bytes;++stats.textUploads;
                    layer.fillMask.Reset();layer.overflow=0;
                    const double scale=e.beatoraja->bitmapFontSize>0?double(e.beatoraja->bitmapFontSize)/font->size:e.height>0?e.height/font->lineHeight:1.;
                    double dw=w*scale;const double dh=h*scale;
                    if(e.textStyle.clip&&e.width>0&&dw>e.width)dw=e.width; // overflow 1/2: fit the box width
                    const double dx=e.textStyle.align==TextAlign::Left?0:e.textStyle.align==TextAlign::Center?(e.width-dw)/2:e.width-dw;
                    const double dy=e.textStyle.verticalAlign==TextVerticalAlign::Top?0:e.textStyle.verticalAlign==TextVerticalAlign::Center?(e.height-dh)/2:e.height-dh;
                    layer.destination={e.x+dx,e.y+dy,dw,dh};
                    layer.source=D2D1::RectF(0,0,float(w),float(h));
                    ++stats.textLayouts;
                    if(titleKey)rememberSongTitle(std::move(*titleKey),layer,limits);
                    layer.display.assign(scratch);layer.initialized=true;++stats.textChanges;contentChanged(layer);
                    continue;
                }
            }
            if(!measure)detail::fail(ErrorCode::AllocationFailed,e.id,"Cannot create text measure DC");
            const auto old=SelectObject(measure,layer.font->handle);SIZE size{};int fit{};
            const bool measured=GetTextExtentExPointW(measure,layer.wide.data(),count,4080,&fit,nullptr,&size)!=0;
            if(old)SelectObject(measure,old);
            if(!measured&&!layer.wide.empty())detail::fail(ErrorCode::InvalidModel,e.id,"Cannot measure text");
            if(fit<count) {
                if(fit>0&&layer.wide[static_cast<std::size_t>(fit)-1]>=0xd800&&layer.wide[static_cast<std::size_t>(fit)-1]<=0xdbff)--fit;
                layer.wide.resize(static_cast<std::size_t>(fit));
            }
            const auto raster=[&](HDC dc,const std::wstring& text,RECT bounds,HFONT font,COLORREF color) {
                if(layer.judgementCombo){drawHudTextBody(dc,text,bounds,font,RGB(0,0,0),phase);return;}
                const auto oldFont=SelectObject(dc,font);const int mode=SetBkMode(dc,TRANSPARENT);const auto oldColor=SetTextColor(dc,color);
                DrawTextW(dc,text.c_str(),static_cast<int>(text.size()),&bounds,DT_LEFT|DT_TOP|DT_SINGLELINE|DT_NOPREFIX);
                SetTextColor(dc,oldColor);SetBkMode(dc,mode);if(oldFont)SelectObject(dc,oldFont);
            };
            if(layer.wide.empty()) {
                stats.bitmapBytes-=layer.bitmapBytes;layer.bitmapBytes=0;layer.bitmap.Reset();layer.fillMask.Reset();layer.overflow=0;
            } else {
                const TextRasterCache::GpuDraw upload=[&](const std::uint32_t* pixels,int w,int h,int,int,int,int,std::uint64_t) {
                    const auto bytes=std::uint64_t(w)*h*4*(layer.judgementCombo?2:1);
                    if(stats.bitmapBytes-layer.bitmapBytes+bytes>limits.totalDecodedImageBytes)detail::fail(ErrorCode::LimitExceeded,e.id,"Text bitmap budget exceeded");
                    const auto existing=layer.bitmap?layer.bitmap->GetPixelSize():D2D1::SizeU(0,0);
                    FRAME_STAGE(Upload);frameprof::noteUpload(std::uint64_t(w)*h*4);
                    if(titleKey||existing.width!=static_cast<UINT>(w)||existing.height!=static_cast<UINT>(h))frameprof::noteTexture();
                    if(!titleKey&&existing.width==static_cast<UINT>(w)&&existing.height==static_cast<UINT>(h)) {
                        check(layer.bitmap->CopyFromMemory(nullptr,pixels,static_cast<UINT>(w)*4),e.id,"Cannot update text bitmap");
                    } else {
                        ComPtr<ID2D1Bitmap> next;
                        check(target->CreateBitmap(D2D1::SizeU(w,h),pixels,static_cast<UINT>(w)*4,
                            D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96),&next),e.id,"Cannot upload text bitmap");
                        layer.bitmap=std::move(next);
                    }
                    stats.bitmapBytes=stats.bitmapBytes-layer.bitmapBytes+bytes;layer.bitmapBytes=bytes;++stats.textUploads;HUD_COUNT(TextUploads);if(layer.judgementCombo)HUD_COUNT(HudTextUploads);
                    // The raster is `raster` times the design size; place it in design units. The 8px raster
                    // padding keeps its design-unit position so glyphs land where they did at 1:1.
                    const double r=rasterDensity,dw=w/r,dh=h/r,pad=8-8/r;
                    layer.overflow=screen==ScreenKind::Select&&e.binding=="song.title"&&e.textStyle.clip?std::max(0.0,(w-16)/r-e.width):0;
                    layer.marqueeStart=std::chrono::steady_clock::now();
                    const double dx=layer.overflow>0?0:e.textStyle.align==TextAlign::Left?0:e.textStyle.align==TextAlign::Center?(e.width-(w-16)/r)/2:e.width-(w-16)/r;
                    const double dy=e.textStyle.verticalAlign==TextVerticalAlign::Top?0:e.textStyle.verticalAlign==TextVerticalAlign::Center?(e.height-(h-16)/r)/2:e.height-(h-16)/r;
                    layer.destination={e.x+dx+pad,e.y+dy+pad,dw,dh};
                    layer.source=D2D1::RectF(0,0,float(w),float(h));return true;
                };
                const auto color=layer.judgementCombo?(rainbow?RGB(0,0,1):RGB(0,0,0)):displayColor;
                if(!textCache.draw(nullptr,4096,512,layer.wide,{0,0,4096,512},layer.font->handle,color,1,raster,false,upload,true))
                    detail::fail(ErrorCode::InvalidModel,e.id,"Cannot rasterize bounded text");
                if(rainbow)layer.fillMask.Reset();
                if(layer.judgementCombo&&!rainbow) {
                    const TextRasterCache::GpuDraw maskUpload=[&](const std::uint32_t* pixels,int w,int h,int,int,int,int,std::uint64_t) {
                        const auto size=layer.fillMask?layer.fillMask->GetPixelSize():D2D1::SizeU(0,0);
                        FRAME_STAGE(Upload);frameprof::noteUpload(std::uint64_t(w)*h*4);
                        if(size.width!=UINT(w)||size.height!=UINT(h))frameprof::noteTexture();
                        if(size.width==UINT(w)&&size.height==UINT(h))check(layer.fillMask->CopyFromMemory(nullptr,pixels,w*4),e.id,"Cannot update glyph mask");
                        else {layer.fillMask.Reset();check(target->CreateBitmap(D2D1::SizeU(w,h),pixels,w*4,D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED)),&layer.fillMask),e.id,"Cannot upload glyph mask");}
                        ++stats.textUploads;HUD_COUNT(TextUploads);if(layer.judgementCombo)HUD_COUNT(HudTextUploads);return true;
                    };
                    if(!maskCache.draw(nullptr,4096,512,layer.wide,{0,0,4096,512},layer.font->handle,RGB(255,255,255),1,drawHudGlyphMask,false,maskUpload,true))
                        detail::fail(ErrorCode::InvalidModel,e.id,"Cannot rasterize glyph mask");
                }
                ++stats.textLayouts;
            }
            if(titleKey)rememberSongTitle(std::move(*titleKey),layer,limits);
            layer.display.assign(scratch);layer.initialized=true;++stats.textChanges;contentChanged(layer);
        }
        conditionsReady=true;
    }
};
namespace {
struct DecodedImage {std::shared_ptr<const Bytes> encoded;Bytes pixels;bool used{};};
// Decoding the big atlases one after another is most of what preparing a screen costs, and the screen change
// waits for it. This decodes them side by side; the caller's thread takes its share. An image that fails is
// left out: getPixels meets it again and reports the error in the usual order.
void decodeAtlases(const SkinPackage& package,const SkinScreen& layout,unsigned largestSide,std::uint64_t budget,
                   std::vector<DecodedImage>& output) {
    std::vector<const SkinResource*> images;
    std::uint64_t total=0;
    const auto add=[&](const std::string& id){
        const auto found=package.resources.find(id);
        if(found==package.resources.end())return;
        const auto& image=found->second;
        const auto pixels=std::uint64_t(image.width)*image.height;
        if(pixels<512*512||image.width>largestSide||image.height>largestSide||total+pixels*4>budget||
           std::any_of(images.begin(),images.end(),[&](const auto* other){return other->bytes==image.bytes||*other->bytes==*image.bytes;}))return;
        total+=pixels*4;images.push_back(&image);
    };
    for(const auto& e:layout.elements) {
        if(!e.beatoraja)continue;
        if(e.beatoraja->kind!=BeatorajaLayer::Kind::Plain)for(const auto& atlas:e.beatoraja->atlases)add(atlas.resource);
        else if((e.kind==ElementKind::Image||e.kind==ElementKind::Sprite)&&e.visible&&e.opacity!=0&&e.tint.a!=0)add(e.resource);
    }
    if(images.size()<2)return;
    std::vector<Bytes> pixels(images.size());
    std::atomic_size_t next{};
    const auto work=[&]() noexcept {
        const HRESULT initialized=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        {
            ComPtr<IWICImagingFactory> factory;
            if(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))
                for(std::size_t i;(i=next++)<images.size();)
                    try {pixels[i]=detail::decodeImage(factory.Get(),*images[i]);} catch(...) {pixels[i].clear();}
        }
        if(SUCCEEDED(initialized))CoUninitialize();
    };
    {
        const auto helpers=std::min<std::size_t>(images.size(),std::clamp(std::thread::hardware_concurrency()/2,1u,4u))-1;
        std::vector<std::future<void>> workers; // joined by their destructors
        try {for(std::size_t i=0;i<helpers;++i)workers.push_back(std::async(std::launch::async,work));} catch(...) {} // fewer threads
        work();
    }
    for(std::size_t i=0;i<images.size();++i)if(!pixels[i].empty())output.push_back({images[i]->bytes,std::move(pixels[i])});
}
}
SkinRenderer::SkinRenderer(Limits limits):limits_(limits){}
SkinRenderer::~SkinRenderer()=default;
void SkinRenderer::unload() noexcept {impl_.reset();}
SkinRenderStats SkinRenderer::stats() const noexcept {return impl_?impl_->stats:SkinRenderStats{};}
std::optional<SkinError> SkinRenderer::prepare(std::shared_ptr<const SkinPackage> package,ScreenKind screen,ID2D1RenderTarget* target) noexcept {
    HUD_SCOPE(ResourcePrepare);HUD_COUNT(SkinPrepares);
    try {
        if(!package||!target)detail::fail(ErrorCode::InvalidModel,"renderer","Package and target are required");
        // Also validates models constructed directly by future converters/callers.
        auto valid=SkinLoader(limits_).prepare(*package);
        if(!valid)return valid.error;
        package=std::move(valid.package);
        if(!package->screens.contains(screen))detail::fail(ErrorCode::NotFound,"renderer","Skin does not support this screen");
        auto next=std::make_unique<Impl>();next->target=target;next->lua=package->lua;
        if(package->beatoraja)next->spriteBatch.setTarget(target);
        if(package->beatoraja&&SUCCEEDED(target->QueryInterface(IID_PPV_ARGS(&next->modern))))
            next->modern->CreateEffect(CLSID_D2D1ColorMatrix,&next->colorMatrix);
        const auto& layout=package->screens.at(screen);next->resolution=layout.resolution;next->screen=screen;next->scratch.reserve(16384);
        next->playfield=layout.playfield;
        {
            BitmapFontCache::Fonts fonts;
            for(const auto& e:layout.elements)
                if(e.beatoraja&&e.beatoraja->bitmapFont&&std::find(fonts.begin(),fonts.end(),e.beatoraja->bitmapFont)==fonts.end())
                    fonts.push_back(e.beatoraja->bitmapFont);
            next->deferFontPages=deferFontPages_&&screen==ScreenKind::Select;
            if(screen==ScreenKind::Select&&selectFonts_&&selectFonts_->holds(fonts))next->bitmapFonts=selectFonts_;
            else {
                next->bitmapFonts=std::make_shared<BitmapFontCache>();
                next->bitmapFonts->hold(std::move(fonts));
            }
            if(next->deferFontPages)next->bitmapFonts->preload();
        }
        if(next->colorMatrix&&std::any_of(layout.elements.begin(),layout.elements.end(),[](const auto& e){
            return e.beatoraja&&(e.beatoraja->blend==3||e.beatoraja->blend==4);
        })){
            if(SUCCEEDED(next->modern->CreateEffect(CLSID_D2D1Crop,&next->blendCrop))&&
               SUCCEEDED(next->modern->CreateEffect(CLSID_D2D12DAffineTransform,&next->blendPlacement))&&
               SUCCEEDED(next->modern->CreateEffect(CLSID_D2D1Blend,&next->blendEffect))){
                next->blendCrop->SetInputEffect(0,next->colorMatrix.Get());
                next->blendPlacement->SetInputEffect(0,next->blendCrop.Get());
                next->blendEffect->SetInputEffect(1,next->blendPlacement.Get());
            }
        }
        {const auto size=target->GetSize();next->rasterDensity=bms::ui::rasterScale(bms::ui::viewport(size.width,size.height,layout.resolution.width,layout.resolution.height).scale);
         // Keep the largest glyph inside the bounded 512px text raster.
         unsigned largest=1;for(const auto& e:layout.elements)largest=std::max(largest,e.textStyle.fontSize);
         next->rasterDensity=std::min(next->rasterDensity,std::max(0.5,std::floor(400.0/largest*4)/4));}
        const auto anchors=computeAnchors(layout.elements,layout.resolution);
        const HRESULT initialized=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        check(initialized==RPC_E_CHANGED_MODE?S_OK:initialized,"renderer","Cannot initialize image apartment");
        struct Apartment {bool own;~Apartment(){if(own)CoUninitialize();}} apartment{SUCCEEDED(initialized)};
        ComPtr<IWICImagingFactory> factory;
        check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)),"renderer","Cannot create WIC factory");
        std::vector<DecodedImage> decoded;decoded.reserve(package->resources.size()); // Keep atlas pixel references stable during preparation.
        using Key=std::tuple<std::size_t,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned>;
        std::map<Key,ComPtr<ID2D1Bitmap>> bitmaps;
        std::uint64_t decodedBytes=0;
        decodeAtlases(*package,layout,target->GetMaximumBitmapSize(),limits_.totalDecodedImageBytes,decoded);
        const auto getPixels=[&](const SkinResource& r)->const Bytes& {
            auto found=std::find_if(decoded.begin(),decoded.end(),[&](const auto& d){return d.encoded==r.bytes||*d.encoded==*r.bytes;});
            if(found!=decoded.end()&&found->used)return found->pixels;
            const auto bytes=std::uint64_t(r.width)*r.height*4;if(bytes>limits_.totalDecodedImageBytes-decodedBytes)detail::fail(ErrorCode::LimitExceeded,r.path,"Decoded image budget exceeded");
            if(found!=decoded.end()){found->used=true;decodedBytes+=bytes;++next->stats.decodedImages;return found->pixels;}
            auto pixels=detail::decodeImage(factory.Get(),r);decodedBytes+=bytes;decoded.push_back({r.bytes,std::move(pixels),true});++next->stats.decodedImages;return decoded.back().pixels;
        };
        std::map<std::string,ComPtr<ID2D1Bitmap>> atlasTextures;
        const auto atlasBitmap=[&](const SkinAtlas& atlas)->ComPtr<ID2D1Bitmap>{
            if(atlas.resource.empty())return {};
            if(const auto found=atlasTextures.find(atlas.resource);found!=atlasTextures.end())return found->second;
            const auto& r=package->resources.at(atlas.resource);
            // Larger than this GPU's biggest texture (the loader allows up to 16384 px): not drawn.
            if(r.width>target->GetMaximumBitmapSize()||r.height>target->GetMaximumBitmapSize())return {};
            const auto bytes=std::uint64_t(r.width)*r.height*4;
            if(bytes>limits_.totalDecodedImageBytes-next->stats.bitmapBytes)
                detail::fail(ErrorCode::LimitExceeded,r.path,"Atlas bitmap budget exceeded");
            const auto& pixels=getPixels(r);
            ComPtr<ID2D1Bitmap> bitmap;
            check(target->CreateBitmap(D2D1::SizeU(r.width,r.height),pixels.data(),r.width*4,
                D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96),&bitmap),
                r.path,"Cannot upload imported atlas");
            next->stats.bitmapBytes+=bytes;++next->stats.uploadedBitmaps;
            atlasTextures.emplace(atlas.resource,bitmap);
            return bitmap;
        };
        for(std::size_t elementIndex=0;elementIndex<layout.elements.size();++elementIndex) {
            auto e=layout.elements[elementIndex];
            if(screen==ScreenKind::Play&&e.id=="play-bga-viewport"){
                if(package->beatoraja&&e.width>0&&e.height>0){
                    next->bgaHole=D2D1::RectF(float(e.x),float(e.y),float(e.x+e.width),float(e.y+e.height));
                    next->bgaZ=e.z;
                }
                continue;
            }
            // Native skins only: imported (beatoraja) layouts are absolute and never follow the engine gear.
            if(screen==ScreenKind::Play&&!e.beatoraja&&e.binding!="play.judgementCombo"&&(e.kind==ElementKind::Text||e.kind==ElementKind::Number)){
                const auto& center=e.extensions[L"gearLayouts"][L"center"];
                const double x=center[L"x"].num(e.x)+e.width/2,y=center[L"y"].num(e.y);
                if(x>=682&&x<=1238&&y>=0&&y<1080){e.extensions.type=bms::JsonValue::Type::Object;auto& follow=e.extensions.object[L"followGear"];follow.type=bms::JsonValue::Type::Boolean;follow.boolean=true;}
            }
            if(e.binding=="play.judgementCombo"&&!e.hud.images()){e.width=600;e.height=100;e.x=660;e.y=520;e.rotation=0;e.opacity=1;e.tint={255,255,255,255};e.textStyle.fontSize=80;e.textStyle.align=TextAlign::Center;e.textStyle.verticalAlign=TextVerticalAlign::Center;e.textStyle.clip=true;}
            if(e.beatoraja&&e.beatoraja->kind!=BeatorajaLayer::Kind::Plain){
                Impl::Layer layer;layer.element=e;layer.destination={e.x,e.y,e.width,e.height};
                layer.text=e.beatoraja->kind==BeatorajaLayer::Kind::Digits;
                if(layer.text)layer.binding=SkinBindingResolver::compile(e,screen,next->diagnostics);
                for(const auto& atlas:e.beatoraja->atlases)layer.atlasBitmaps.push_back(atlasBitmap(atlas));
                if(e.beatoraja->kind==BeatorajaLayer::Kind::Visualizer)layer.atlasBitmaps.resize(1);
                if(e.beatoraja->kind==BeatorajaLayer::Kind::Distribution){
                    // [0] chart image (uploaded on revision change), [1] white position line, [2] black backdrop.
                    layer.atlasBitmaps.resize(3);
                    const auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
                    const std::uint32_t white=0xffffffffu,black=0xff000000u;
                    check(target->CreateBitmap(D2D1::SizeU(1,1),&white,4,props,&layer.atlasBitmaps[1]),e.id,"Cannot create graph line");
                    check(target->CreateBitmap(D2D1::SizeU(1,1),&black,4,props,&layer.atlasBitmaps[2]),e.id,"Cannot create graph backdrop");
                }
                next->layers.push_back(std::move(layer));++next->stats.imageLayers;continue;
            }
            const bool isText=e.kind==ElementKind::Text||e.kind==ElementKind::Number;
            const auto binding=isText?SkinBindingResolver::compile(e,screen,next->diagnostics):CompiledBinding{};
            if((!e.visible||e.opacity==0||e.tint.a==0)&&e.extensions[L"gearModes"].type!=bms::JsonValue::Type::Object) {++next->stats.skippedLayers;continue;}
            if(e.binding=="play.judgementCombo"&&e.hud.images()){
                Impl::Layer layer;layer.element=e;layer.destination={e.x,e.y,e.width,e.height};layer.hud=std::make_unique<HudImageAtlas>();
                layer.hud->prepare(*package,e,target,getPixels,limits_,next->stats,next->diagnostics,next->rasterDensity);next->layers.push_back(std::move(layer));++next->stats.imageLayers;continue;
            }
            if(isText) {
                if(!next->bundledFonts.load())detail::fail(ErrorCode::UnsupportedResource,"fonts","Cannot register bundled fonts");
                if(!next->measure)next->measure=CreateCompatibleDC(nullptr);
                if(e.binding=="play.judgementCombo"&&!next->textBrush)check(target->CreateSolidColorBrush(D2D1::ColorF(1,1,1),&next->textBrush),e.id,"Cannot create glyph brush");
                if(!e.resource.empty()) {
                    const auto& resource=package->resources.at(e.resource);
                    const bool registered=std::any_of(next->memoryFonts.begin(),next->memoryFonts.end(),[&](const auto& f){return *f->bytes==*resource.bytes;});
                    if(!registered) {
                        auto font=std::make_unique<Impl::MemoryFont>();font->bytes=resource.bytes;DWORD count{};
                        font->handle=AddFontMemResourceEx(const_cast<BYTE*>(resource.bytes->data()),static_cast<DWORD>(resource.bytes->size()),nullptr,&count);
                        if(!font->handle||!count)detail::fail(ErrorCode::UnsupportedResource,resource.path,"Cannot register private package font");
                        next->memoryFonts.push_back(std::move(font));
                    }
                }
                const unsigned physicalSize=std::max(1u,unsigned(std::lround(e.textStyle.fontSize*next->rasterDensity)));
                const auto key=std::tuple{e.textStyle.font,e.resource,physicalSize};
                if(!next->fonts.contains(key)) {
                    auto font=std::make_shared<Impl::Font>();
                    const bool oxaniumBold=e.textStyle.font=="Oxanium Bold";
                    const auto family=detail::wide(oxaniumBold?"Oxanium":e.textStyle.font,e.id);
                    font->handle=CreateFontW(-static_cast<int>(physicalSize),0,0,0,oxaniumBold?FW_BOLD:FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
                        OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH|FF_DONTCARE,family.c_str());
                    if(!font->handle)detail::fail(ErrorCode::AllocationFailed,e.id,"Cannot create GDI font");
                    next->fonts.emplace(key,std::move(font));
                }
                Impl::Layer layer;layer.element=e;layer.binding=binding;layer.text=true;layer.font=next->fonts.at(key);
                layer.display.reserve(512);layer.wide.reserve(512);
                next->layers.push_back(std::move(layer));++next->stats.textLayers;continue;
            }
            if(e.kind==ElementKind::Box) {
                // beatoraja reserved boxes are tinted at draw time, so their pixel stays pure black or white.
                const int fill=e.beatoraja?e.beatoraja->fill:0;
                const auto premultiplied=[](std::uint32_t argb){
                    const std::uint32_t a=argb>>24;
                    const auto channel=[&](int shift){return ((((argb>>shift)&255u)*a+127u)/255u)<<shift;};
                    return (a<<24)|channel(16)|channel(8)|channel(0);
                };
                const std::uint32_t pixel=fill==1?0xff000000u:fill==2?0xffffffffu:fill==3?0u:fill==4?premultiplied(e.beatoraja->panelColor):
                    0xff000000u|(unsigned(e.tint.r)<<16)|(unsigned(e.tint.g)<<8)|e.tint.b;
                Impl::Layer layer;layer.element=e;layer.destination={e.x,e.y,e.width,e.height};layer.source=D2D1::RectF(0,0,1,1);
                check(target->CreateBitmap(D2D1::SizeU(1,1),&pixel,4,D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96),&layer.bitmap),e.id,"Cannot create box");
                if(fill==3&&e.boxMode=="movie"&&!e.beatoraja->video.empty()){
                    // Frames are scaled to the drawn size (at most 1920x1080) on the decoder thread; until the first
                    // one arrives the box stays clear. The game starts Media Foundation at launch; tools may not have,
                    // and MFStartup is reference counted.
                    static const bool mediaFoundation=SUCCEEDED(MFStartup(MF_VERSION,MFSTARTUP_LITE));(void)mediaFoundation;
                    const double fit=std::min({1.0,1920/std::max(1.0,e.width),1080/std::max(1.0,e.height)});
                    layer.videoWidth=std::max(2,int(std::lround(e.width*fit)));layer.videoHeight=std::max(2,int(std::lround(e.height*fit)));
                    layer.video=std::make_shared<AsyncVideoBga>();
                    layer.video->open(e.beatoraja->video,layer.videoWidth,layer.videoHeight,true);
                }
                next->layers.push_back(std::move(layer));continue;
            }
            const auto& r=package->resources.at(e.resource);
            if(r.width>target->GetMaximumBitmapSize()||r.height>target->GetMaximumBitmapSize())continue; // see atlasBitmap
            (void)getPixels(r);
            const auto found=std::find_if(decoded.begin(),decoded.end(),[&](const auto& d){return d.encoded==r.bytes||*d.encoded==*r.bytes;});
            const auto index=std::size_t(found-decoded.begin());
            // A uniform opaque native gear panel is composited after the CPU regions.
            // Prove coverage once; do not parse layout JSON or inspect pixels in the hot path.
            if(e.id=="gear-panel"&&e.extensions[L"nativeGearPart"].boolean&&e.opacity==1&&e.tint.a==255&&e.rotation==0&&e.cornerRadius==0&&!e.clip&&
               e.kind==ElementKind::Image&&!e.source&&r.width==1&&r.height==1&&decoded[index].pixels[3]==255&&e.extensions[L"animations"].type==bms::JsonValue::Type::Null){
                const double centers[]={342,960,1578};const wchar_t* names[]={L"left",L"center",L"right"};
                for(int position=0;position<3;++position){const auto& positionLayout=e.extensions[L"gearLayouts"][names[position]];const bool custom=positionLayout.type==bms::JsonValue::Type::Object;
                    const double x=custom?positionLayout[L"x"].num(e.x):e.x,y=custom?positionLayout[L"y"].num(e.y):e.y;
                    const double left=x-(custom?centers[position]:960),top=y-720;
                    next->legacyPanelBounds[position]={left,top,left+e.width,top+e.height};
                    next->legacySlotsCovered[position]=std::isfinite(left)&&std::isfinite(top)&&left<=-115&&left+e.width>=114&&top<=157&&top+e.height>=209;
                }
            }
            const bool icon=e.id.starts_with("gear-icon-")||(e.id.starts_with("slot-")&&e.kind==ElementKind::Image);
            const unsigned rasterScale=icon&&r.width<=target->GetMaximumBitmapSize()/2&&r.height<=target->GetMaximumBitmapSize()/2?2:1;
            const bool tinted=e.tint.r!=255||e.tint.g!=255||e.tint.b!=255;
            unsigned cropX=0,cropY=0,cropWidth=r.width,cropHeight=r.height;
            // Atlas cells use nearest-neighbour sampling. Bake only the used cells
            // for a tint, including every frame that this sprite can select.
            if(tinted&&e.source&&rasterScale==1) {
                const auto& source=*e.source;
                const auto right=std::ceil(source.x+(e.spritePlayback&&e.sprite?e.sprite->frameWidth*e.sprite->columns:source.width));
                const auto bottom=std::ceil(source.y+(e.spritePlayback&&e.sprite?e.sprite->frameHeight*e.sprite->rows:source.height));
                if(source.x>=0&&source.y>=0&&right<=r.width&&bottom<=r.height) {
                    cropX=static_cast<unsigned>(source.x);cropY=static_cast<unsigned>(source.y);
                    cropWidth=static_cast<unsigned>(right)-cropX;cropHeight=static_cast<unsigned>(bottom)-cropY;
                }
            }
            if(e.beatoraja&&next->colorMatrix){
                Impl::Layer layer;layer.element=e;layer.destination={e.x,e.y,e.width,e.height};
                layer.source=rect(e.source.value_or(SkinRect{0,0,double(r.width),double(r.height)}));
                layer.bitmap=atlasBitmap(SkinAtlas{e.resource});
                next->layers.push_back(std::move(layer));++next->stats.imageLayers;continue;
            }
            const Key key{index,e.tint.r,e.tint.g,e.tint.b,rasterScale,cropX,cropY,cropWidth,cropHeight};
            if(!bitmaps.contains(key)) {
                const unsigned pixelWidth=cropWidth*rasterScale,pixelHeight=cropHeight*rasterScale;
                next->stats.bitmapBytes+=std::uint64_t(pixelWidth)*pixelHeight*4;
                if(next->stats.bitmapBytes>limits_.totalDecodedImageBytes)detail::fail(ErrorCode::LimitExceeded,r.path,"Tint bitmap budget exceeded");
                const auto& original=decoded[index].pixels;
                Bytes adjusted;
                const auto* pixels=original.data();
                if(tinted||rasterScale==2) {
                    adjusted.resize(std::size_t(cropWidth)*cropHeight*4);
                    for(unsigned y=0;y<cropHeight;++y)
                        std::copy_n(original.data()+(std::size_t(cropY+y)*r.width+cropX)*4,
                            std::size_t(cropWidth)*4,adjusted.data()+std::size_t(y)*cropWidth*4);
                    for(std::size_t i=0;i<adjusted.size();i+=4) {
                        adjusted[i]=std::uint8_t((unsigned(adjusted[i])*e.tint.b+127)/255);
                        adjusted[i+1]=std::uint8_t((unsigned(adjusted[i+1])*e.tint.g+127)/255);
                        adjusted[i+2]=std::uint8_t((unsigned(adjusted[i+2])*e.tint.r+127)/255);
                    }
                    pixels=adjusted.data();
                }
                if(rasterScale==2){
                    ComPtr<IWICBitmap> sourceBitmap;ComPtr<IWICBitmapScaler> scaler;
                    check(factory->CreateBitmapFromMemory(r.width,r.height,GUID_WICPixelFormat32bppPBGRA,r.width*4,UINT(adjusted.size()),adjusted.data(),&sourceBitmap),r.path,"Cannot prepare icon raster");
                    check(factory->CreateBitmapScaler(&scaler),r.path,"Cannot create icon scaler");
                    check(scaler->Initialize(sourceBitmap.Get(),pixelWidth,pixelHeight,WICBitmapInterpolationModeCubic),r.path,"Cannot scale icon raster");
                    Bytes enlarged(std::size_t(pixelWidth)*pixelHeight*4);
                    check(scaler->CopyPixels(nullptr,pixelWidth*4,UINT(enlarged.size()),enlarged.data()),r.path,"Cannot read scaled icon raster");adjusted=std::move(enlarged);pixels=adjusted.data();
                }
                ComPtr<ID2D1Bitmap> bitmap;
                check(target->CreateBitmap(D2D1::SizeU(pixelWidth,pixelHeight),pixels,pixelWidth*4,
                    D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96.f*rasterScale,96.f*rasterScale),&bitmap),r.path,"Cannot upload skin bitmap");
                bitmaps.emplace(key,std::move(bitmap));++next->stats.uploadedBitmaps;
            }
            SkinRect source{0,0,double(r.width),double(r.height)};
            if(e.kind==ElementKind::Sprite)source={0,0,double(e.sprite->frameWidth),double(e.sprite->frameHeight)};
            if(e.source)source=*e.source;
            source.x-=cropX;source.y-=cropY;
            Impl::Layer layer;layer.element=e;layer.bitmap=bitmaps.at(key);layer.source=rect(source);layer.destination={e.x,e.y,e.width,e.height};
            next->layers.push_back(std::move(layer));++next->stats.imageLayers;
        }
        for(auto& layer:next->layers){
            for(std::size_t i=0;i<layout.elements.size();++i)if(layout.elements[i].id==layer.element.id){layer.anchors=anchors[i];break;}
            layer.gearLayouts=layer.element.extensions[L"gearLayouts"].type==bms::JsonValue::Type::Object;
            {
                const auto& x=layer.element.extensions;const auto& b=layer.element.binding;
                for(int mode=0;mode<gearModeCount;++mode)layer.modeGeometry[std::size_t(mode)]=&x[L"gearModes"][gearModeName(mode)];
                layer.nativeGearPart=x[L"nativeGearPart"].boolean;layer.followGear=x[L"followGear"].boolean;
                layer.judgementCombo=b=="play.judgementCombo";layer.keyGuide=b=="play.keyGuide";
                layer.nativeForeground=b=="play.judgement"||layer.judgementCombo||b=="play.combo";
            }
            if(layer.element.binding=="play.judgementCombo")layer.anchors={bms::ui::Anchor::Center,bms::ui::Anchor::Center};
            layer.animations=parseAnimations(layer.element.extensions);
            const auto timerId=layer.element.extensions[L"beatorajaTimer"].num(-1);
            layer.beatorajaTimer=std::find(beatorajaTimerIds.begin(),beatorajaTimerIds.end(),timerId)-beatorajaTimerIds.begin();
            if(layer.element.spritePlayback){
                const auto timer=layer.element.spritePlayback->timer;
                layer.spriteTimer=std::find(beatorajaTimerIds.begin(),beatorajaTimerIds.end(),timer)-beatorajaTimerIds.begin();
            }
            layer.beatorajaFirstFrame=layer.element.extensions[L"beatorajaFirstFrame"].num(0);
            layer.beatorajaLastFrame=layer.element.extensions[L"beatorajaLastFrame"].num(0);
            layer.beatorajaLoopStart=layer.element.extensions[L"beatorajaLoopStart"].num(0);
            const auto& e=layer.element;
            if(e.cornerRadius>0&&layer.bitmap&&(e.kind==ElementKind::Image||e.kind==ElementKind::Box)){
                ComPtr<ID2D1Factory> geometryFactory;target->GetFactory(&geometryFactory);
                const float radius=float(std::min({e.cornerRadius,e.width/2,e.height/2}));
                check(geometryFactory->CreateRoundedRectangleGeometry(D2D1::RoundedRect(D2D1::RectF(0,0,float(e.width),float(e.height)),radius,radius),&layer.rounded),e.id,"Cannot create rounded corners");
                check(target->CreateLayer(nullptr,&layer.roundedLayer),e.id,"Cannot create rounded clipping layer");layer.roundedWidth=e.width;layer.roundedHeight=e.height;
            }
        }
        std::unordered_map<int,std::size_t> optionSlots;
        for(std::size_t index=0;index<next->layers.size();++index){
            auto& layer=next->layers[index];
            if(screen==ScreenKind::Play){
                next->playPassLayers[0][layer.nativeForeground].push_back(index);
                next->playPassLayers[1][layer.element.afterPlayfield.value_or(layer.nativeForeground)].push_back(index);
            }
            if(layer.element.lua)next->luaLayers.push_back(index);
            if(layer.beatorajaTimer<beatorajaTimerIds.size()||layer.spriteTimer<beatorajaTimerIds.size())
                next->timerLayers.push_back(index);
            const auto* imported=layer.element.beatoraja.get();
            if(!imported)continue;
            for(const int option:imported->conditions){
                const auto [slot,inserted]=optionSlots.try_emplace(option,next->optionIds.size());
                if(inserted)next->optionIds.push_back(option);
                layer.optionSlots.push_back(slot->second);
            }
            for(const auto& condition:imported->bindingConditions){
                const bool negated=condition.starts_with('!');
                if(const auto* binding=SkinBindingRegistry::find(std::string_view(condition).substr(negated?1:0)))
                    layer.bindingConditions.push_back({binding,negated});
            }
            layer.bindingConditionsMet=layer.bindingConditions.empty();
            if(imported->kind==BeatorajaLayer::Kind::ImageSet||imported->variantFrames)
                layer.imageBinding=SkinBindingRegistry::find(imported->imageBinding.empty()?
                    std::string_view(beatoraja::numberBinding(imported->ref,screen)):std::string_view(imported->imageBinding));
            if(imported->barSlot>=0&&imported->barSlot<Impl::maxBarSlots&&imported->barPart==BeatorajaLayer::BarPart::Label
               &&imported->barIndex>=0&&imported->barIndex<16)
                next->barLabelMasks[imported->barSlot]|=1u<<imported->barIndex;
            if(imported->barSlot>=0&&imported->barSlot<Impl::maxBarSlots&&imported->barPart==BeatorajaLayer::BarPart::Bar)
                next->barRest[std::size_t(imported->barSlot)]=D2D1::Point2F(float(imported->barRestX),float(imported->barRestY));
            const auto& all=next->layers;
            if(imported->judge>=0)layer.groupHasJudge6=std::any_of(all.begin(),all.end(),[&](const auto& item){
                return item.element.beatoraja&&item.element.beatoraja->judge==6&&item.element.beatoraja->judgeGroup==imported->judgeGroup&&!item.text;});
            if(imported->shiftJudge){
                const auto found=std::find_if(all.begin(),all.end(),[&](const auto& item){
                    const auto* sibling=item.element.beatoraja.get();
                    return sibling&&sibling->judgeGroup==imported->judgeGroup&&sibling->judge==imported->judge&&
                        sibling->kind==BeatorajaLayer::Kind::Digits;});
                if(found!=all.end())layer.judgeDigits=found-all.begin();
            }
        }
        if (screen == ScreenKind::Select) {
            next->selectControls.reserve(next->layers.size());
            next->hasSelectBars = std::any_of(next->layers.begin(), next->layers.end(), [](const auto& layer) {
                return layer.element.beatoraja && layer.element.beatoraja->barSlot >= 0;
            });
        }
        next->optionValues.resize(next->optionIds.size());
        next->update(nullptr,limits_);impl_=std::move(next);
        selectFonts_=screen==ScreenKind::Select?impl_->bitmapFonts:nullptr;return {};
    } catch(const detail::Failure& e){return e.error;}
      catch(const std::bad_alloc&){return SkinError{ErrorCode::AllocationFailed,"renderer","Skin render allocation failed"};}
      catch(const std::exception& e){return SkinError{ErrorCode::InvalidModel,"renderer",e.what()};}
      catch(...){return SkinError{ErrorCode::InvalidModel,"renderer","Unknown skin render failure"};}
}
std::optional<SkinError> SkinRenderer::update(const SkinDataSnapshot* snapshot) noexcept {
    if(!impl_)return SkinError{ErrorCode::InvalidModel,"renderer","Renderer is not prepared"};
    try {impl_->update(snapshot,limits_);return {};}
    catch(const detail::Failure& e){return e.error;}
    catch(const std::bad_alloc&){return SkinError{ErrorCode::AllocationFailed,"renderer","Text update allocation failed"};}
    catch(...){return SkinError{ErrorCode::InvalidModel,"renderer","Text update failed"};}
}
std::span<const BindingDiagnostic> SkinRenderer::diagnostics() const noexcept {
    return impl_?std::span<const BindingDiagnostic>(impl_->diagnostics):std::span<const BindingDiagnostic>{};
}
std::string_view SkinRenderer::displayText(std::string_view id) const noexcept {
    if(impl_)for(const auto& layer:impl_->layers)if(layer.text&&layer.element.id==id)return layer.display;
    return {};
}
bool SkinRenderer::draw(float width,float height,bool foregroundOnly,bool skipForeground) const noexcept {
    HUD_SCOPE(SkinDraw);FRAME_STAGE(Skin);
    if(impl_&&!foregroundOnly)impl_->selectControls.clear(); // a foreground pass adds to the frame's own
    if(!impl_||!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)return false;
    const auto size=impl_->target->GetSize();
    if(width>size.width||height>size.height)return false;
    auto* t=impl_->target.Get();D2D1_MATRIX_3X2_F old{};t->GetTransform(&old);
    // Height-based scale; leftover window space is distributed by each layer's anchors (ResolutionScale.h).
    const auto view=bms::ui::viewport(width,height,impl_->resolution.width,impl_->resolution.height);
    const float scale=float(view.scale);
    const std::array<float,3> anchorX{0,float(view.extraX/2),float(view.extraX)};
    const std::array<float,3> anchorY{0,float(view.extraY/2),float(view.extraY)};
    // Design -> window transform of one layer, plus the window clip a cover-stretched layer needs.
    const auto layerBase=[&](const Impl::Layer& layer,bms::ui::Anchors anchors,std::optional<D2D1_RECT_F>& cover){
        using bms::ui::Anchor;
        if(anchors.x!=Anchor::Stretch&&anchors.y!=Anchor::Stretch)
            return D2D1::Matrix3x2F(scale,0,0,scale,anchorX[std::size_t(anchors.x)],anchorY[std::size_t(anchors.y)]);
        const auto& e=layer.element;const bms::ui::Rect design{e.x,e.y,std::max(1e-6,e.width),std::max(1e-6,e.height)};
        const auto mapped=bms::ui::mapRect(view,design,anchors);
        const double sx=mapped.width/design.width,sy=mapped.height/design.height;
        if(anchors.x==Anchor::Stretch&&anchors.y==Anchor::Stretch){
            // Full-screen art keeps its aspect: cover the stretched rectangle and clip the overflow.
            const double u=std::max(sx,sy);cover=D2D1::RectF(float(mapped.x),float(mapped.y),float(mapped.x+mapped.width),float(mapped.y+mapped.height));
            return D2D1::Matrix3x2F::Translation(float(-(design.x+design.width/2)),float(-(design.y+design.height/2)))*D2D1::Matrix3x2F::Scale(float(u),float(u))*
                D2D1::Matrix3x2F::Translation(float(mapped.x+mapped.width/2),float(mapped.y+mapped.height/2));
        }
        return D2D1::Matrix3x2F::Translation(float(-design.x),float(-design.y))*D2D1::Matrix3x2F::Scale(float(sx),float(sy))*D2D1::Matrix3x2F::Translation(float(mapped.x),float(mapped.y));
    };
    DrawTransform drawTransform(*t, old);
    drawTransform.set(D2D1::Matrix3x2F::Identity());
    t->PushAxisAlignedClip(D2D1::RectF(0,0,width,height),D2D1_ANTIALIAS_MODE_ALIASED);
    impl_->stats.hudDrawCalls=0;
    const double now=impl_->animNow();
    impl_->barOrigin.fill(std::nullopt);
    const bool select = impl_->hasSelectBars;
    const auto* drawLayers=select?&impl_->selectDrawLayers:
        impl_->screen==ScreenKind::Play&&(foregroundOnly!=skipForeground)?&impl_->playPass(foregroundOnly):nullptr;
    const auto layerCount=drawLayers?drawLayers->size():impl_->layers.size();
    for (std::size_t index = 0; index < layerCount; ++index) {
        const auto& layer = impl_->layers[drawLayers?(*drawLayers)[index]:index];
        const auto& e=layer.element;
        const auto* imported=e.beatoraja.get();
        const auto& state=impl_->beatorajaState;
        const bool foreground=impl_->foreground(layer);
        if((foregroundOnly&&!foreground)||(skipForeground&&foreground)||
           (!layer.bitmap&&!layer.hud&&layer.atlasBitmaps.empty()&&!(imported&&imported->selectSearch))||!Impl::passesConditions(layer))continue;
        if(imported){
            if(imported->judge>=0){
                if(state.judgement<0||impl_->beatorajaTimerAges.age(46)<0)continue;
                const auto grade=state.judgement==0&&state.gauge>=100&&layer.groupHasJudge6?6:state.judgement;
                if(grade!=imported->judge)continue;
            }
            if(imported->cover==1&&state.hidden<=0)continue;
            if(!select&&imported->barSlot>=0&&!impl_->barPartVisible(*imported))continue;
        }
        auto source=layer.source;
        if(e.spritePlayback&&e.sprite){
            const double age=frameprof::settled(e.lua&&e.lua->spriteTimer?layer.luaSpriteAge:
                layer.spriteTimer<beatorajaTimerIds.size()?impl_->beatorajaTimerAges[layer.spriteTimer]:now);
            if(age>0||(imported&&imported->variantFrames)){
                const auto& grid=*e.sprite;
                const double cycle=e.spritePlayback->cycleSeconds;
                const auto count=grid.columns*grid.rows;
                const auto span=imported&&imported->variantFrames?static_cast<unsigned>(imported->variantFrames):count;
                const auto variant=imported&&imported->variantFrames?
                    std::clamp(layer.imageIndex,0,static_cast<int>(count/span)-1):0;
                const auto offset=age>0&&(!imported||imported->cycle>0)?
                    std::min(span-1,static_cast<unsigned>(std::fmod(age,cycle)*span/cycle)):0;
                const auto frame=unsigned(variant)*span+offset;
                const float dx=float((frame%grid.columns)*grid.frameWidth);
                const float dy=float((frame/grid.columns)*grid.frameHeight);
                source.left+=dx;source.right+=dx;
                source.top+=dy;source.bottom+=dy;
            }
        }
        const auto drawBitmap=[&](const SkinRect& destination,float opacity,D2D1_BITMAP_INTERPOLATION_MODE interpolation){
            if(!layer.bitmap||opacity<=0||!frameprof::draws(Impl::content(layer)))return;
            if(layer.rounded){auto params=D2D1::LayerParameters();params.geometricMask=layer.rounded.Get();params.maskTransform=D2D1::Matrix3x2F::Scale(float(destination.width/layer.roundedWidth),float(destination.height/layer.roundedHeight))*D2D1::Matrix3x2F::Translation(float(destination.x),float(destination.y));t->PushLayer(params,layer.roundedLayer.Get());}
            t->DrawBitmap(layer.bitmap.Get(),rect(destination),opacity,interpolation,&source);
            if(layer.rounded)t->PopLayer();
        };
        const bool luaTimer=e.lua&&e.lua->timer;
        const bool usesBeatorajaTimer=imported||luaTimer||layer.beatorajaTimer<beatorajaTimerIds.size();
        double animationTime=now;
        if(usesBeatorajaTimer){
            animationTime=frameprof::settled(luaTimer?layer.luaTimerAge:layer.beatorajaTimer<beatorajaTimerIds.size()?
                impl_->beatorajaTimerAges[layer.beatorajaTimer]:std::max(0.,now-impl_->luaSceneStart));
            if(animationTime<0)continue;
            const double end=layer.beatorajaLastFrame,loop=layer.beatorajaLoopStart;
            if(animationTime>end){
                if(loop<0)continue;
                animationTime=loop>=end?end:loop+std::fmod(animationTime-loop,end-loop);
            }
            if(animationTime<layer.beatorajaFirstFrame)continue;
        }
        // Per key mode geometry/visibility (extensions.gearModes.<mode>); elements hidden in the base layout stay hidden unless a mode shows them.
        const bool gearModeActive=impl_->screen==ScreenKind::Play&&impl_->gear.active&&impl_->gear.mode>0;
        const auto& modeGeometry=*layer.modeGeometry[std::size_t(std::clamp(gearModeActive?impl_->gear.mode:0,0,gearModeCount-1))];
        const bool hasModeGeometry=gearModeActive&&modeGeometry.type==bms::JsonValue::Type::Object;
        const bool shown=hasModeGeometry&&modeGeometry[L"visible"].type==bms::JsonValue::Type::Boolean?modeGeometry[L"visible"].boolean:(e.visible&&e.opacity>0&&e.tint.a>0);
        if(!shown)continue;
        // Elements bound to play.keyGuide are only shown until the song starts.
        if(impl_->screen==ScreenKind::Play&&layer.keyGuide&&!impl_->gear.keyGuide)continue;
        if(impl_->screen==ScreenKind::Play&&!impl_->gear.active&&impl_->gear.suppressNativeGear&&layer.nativeGearPart)continue;
        // Play elements that move with the gear follow the gear's screen edge; mirrored UI swaps edges.
        auto anchors=layer.anchors;
        if(impl_->screen==ScreenKind::Play&&impl_->gear.active){
            if(layer.gearLayouts)anchors.x=impl_->gear.position==0?bms::ui::Anchor::Start:impl_->gear.position==2?bms::ui::Anchor::End:bms::ui::Anchor::Center;
            else if(impl_->gear.mirrorUi)anchors.x=bms::ui::mirrored(anchors.x);
        }
        std::optional<D2D1_RECT_F> cover;
        const auto base=layerBase(layer,anchors,cover);
        HUD_SCOPE_IF(HudLayer,foreground);
        if(impl_->screen==ScreenKind::Play&&!imported&&!layer.hud&&!layer.fillMask&&(layer.nativeGearPart||layer.followGear)&&impl_->gear.active){
            const auto& gear=impl_->gear;
            auto d=layer.destination;const auto& layout=e.extensions[L"gearLayouts"][gear.position==0?L"left":gear.position==2?L"right":L"center"];
            if(layout.type==bms::JsonValue::Type::Object){d.x+=layout[L"x"].num(e.x)-e.x;d.y+=layout[L"y"].num(e.y)-e.y;}
            if(hasModeGeometry){d.x+=modeGeometry[L"x"].num(e.x)-e.x;d.y+=modeGeometry[L"y"].num(e.y)-e.y;if(e.width>0)d.width*=modeGeometry[L"width"].num(e.width)/e.width;if(e.height>0)d.height*=modeGeometry[L"height"].num(e.height)/e.height;}
            // The gear is authored around a reference point (gear centre, judgement line 720) and scales with
            // the engine deck about the engine's gear anchor.
            const double gearScale=gear.scale>0&&std::isfinite(gear.scale)?gear.scale:1.0;
            const auto gearTransform=[&](double referenceX){return D2D1::Matrix3x2F::Translation(float(-referenceX),-720.f)*D2D1::Matrix3x2F::Scale(float(gearScale),float(gearScale))*D2D1::Matrix3x2F::Translation(float(gear.centerX),float(gear.lineY));};
            if(!e.extensions[L"nativeGearPart"].boolean&&e.extensions[L"followGear"].boolean){const auto& center=e.extensions[L"gearLayouts"][L"center"];d.x=layer.destination.x+center[L"x"].num(e.x)-e.x;d.y=layer.destination.y+center[L"y"].num(e.y)-e.y;if(hasModeGeometry){d.x+=modeGeometry[L"x"].num(e.x)-e.x;d.y+=modeGeometry[L"y"].num(e.y)-e.y;}drawTransform.set(gearTransform(960));drawBitmap(d,float(e.opacity*e.tint.a/255.0),D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);continue;}
            const double centers[]={342,960,1578};const double referenceX=layout.type==bms::JsonValue::Type::Object?centers[gear.position]:960;
            float opacity=float(e.opacity*e.tint.a/255.0);
            if(e.id=="gear-gauge-fill-reference")d.width=(hasModeGeometry?modeGeometry[L"fullWidth"].num(556-8):556-8)*std::clamp(gear.gauge,0.0,100.0)/100;
            if(e.id.starts_with("gear-key-")&&!e.id.starts_with("gear-key-guide-")){const int lane=gearKeyLane(e.id,gear.mode);if(lane>=0&&lane<16&&gear.pressed[static_cast<size_t>(lane)])opacity*=.6f;}
            const auto local=(e.id=="gear-scratch-disc"||e.id=="gear-scratch-disc-p2")?D2D1::Matrix3x2F::Rotation(float(gear.rotation),D2D1::Point2F(float(d.x+d.width/2),float(d.y+d.height/2))):D2D1::Matrix3x2F::Identity();
            // Nearest keeps 1:1 pixel art crisp; any other scale needs filtering.
            drawTransform.set(local*gearTransform(referenceX));drawBitmap(d,opacity,std::abs(gearScale-1)<.01?D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR:D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);continue;
        }
        double ax=0,ay=0,as=1,ar=e.rotation,ao=e.opacity,dw=e.width,dh=e.height;
        double red=e.tint.r/255.,green=e.tint.g/255.,blue=e.tint.b/255.;
        if(impl_->screen==ScreenKind::Play&&impl_->gear.active&&!layer.hud&&!imported){const auto& layout=e.extensions[L"gearLayouts"][(impl_->gear.mirrorUi?2-impl_->gear.position:impl_->gear.position)==0?L"left":(impl_->gear.mirrorUi?2-impl_->gear.position:impl_->gear.position)==2?L"right":L"center"];if(layout.type==bms::JsonValue::Type::Object){ax=layout[L"x"].num(e.x)-e.x;ay=layout[L"y"].num(e.y)-e.y;}if(hasModeGeometry){ax+=modeGeometry[L"x"].num(e.x)-e.x;ay+=modeGeometry[L"y"].num(e.y)-e.y;}if(impl_->gear.mirrorUi)ax=impl_->resolution.width-(e.x+ax)-e.width-e.x;}

        if(impl_->screen==ScreenKind::Play&&layer.judgementCombo){if(impl_->anchorWidth>0&&impl_->anchorHeight>0){const auto anchorView=bms::ui::viewport(impl_->anchorWidth,impl_->anchorHeight,impl_->resolution.width,impl_->resolution.height);const double anchorScale=anchorView.scale;const double ox=bms::ui::anchorOffset(anchors.x,anchorView.extraX),oy=bms::ui::anchorOffset(anchors.y,anchorView.extraY);ax=layer.hud?(impl_->anchorX-ox)/anchorScale-impl_->resolution.width/2:(impl_->anchorX-ox)/anchorScale-e.width/2-e.x;ay=(impl_->anchorY-oy)/anchorScale-impl_->resolution.height*2.0/3+impl_->judgementOffset;}else {ax=layer.hud?0:(impl_->resolution.width-e.width)/2-e.x;ay=impl_->judgementOffset;}}
        { HUD_SCOPE_IF(Animations,foreground);
        for(const auto& track:layer.animations)if((!layer.judgementCombo||layer.hud)&&track.running(animationTime)){
            const double value=track.sample(usesBeatorajaTimer?animationTime:track.start+frameprof::settled(animationTime-track.start));
            if(track.property=="x")ax=value-e.x;else if(track.property=="y")ay=value-e.y;
            else if(track.property=="scale")as=value;else if(track.property=="rotation")ar=value;
            else if(track.property=="opacity")ao=value;else if(track.property=="width")dw=value;
            else if(track.property=="height")dh=value;else if(track.property=="red")red=value;
            else if(track.property=="green")green=value;else if(track.property=="blue")blue=value;
        }
        if(imported&&imported->turntable&&impl_->screen==ScreenKind::Play)ar+=impl_->gear.rotation;

        }
        if(dw<=0||dh<=0||ao<=0)continue;
        if(imported&&imported->barSlot>=0&&imported->barSlot<Impl::maxBarSlots){
            const auto slot=std::size_t(imported->barSlot);
            if(imported->barPart==BeatorajaLayer::BarPart::Bar){
                // While the list moves, a bar is on its way from the neighbouring slot (beatoraja BarRenderer).
                const float scroll=impl_->selectScroll;
                const auto next=imported->barSlot+(scroll>0?1:-1);
                if(scroll!=0&&next>=0&&next<Impl::maxBarSlots&&impl_->barRest[std::size_t(next)]&&impl_->barRest[slot]){
                    const double travelled=std::min(1.f,std::abs(scroll));
                    ax+=(impl_->barRest[std::size_t(next)]->x-impl_->barRest[slot]->x)*travelled;
                    ay+=(impl_->barRest[std::size_t(next)]->y-impl_->barRest[slot]->y)*travelled;
                }
                impl_->barOrigin[slot]=D2D1::Point2F(float(e.x+ax),float(e.y+ay));
            } else {
                if(!impl_->barOrigin[slot])continue;
                ax+=impl_->barOrigin[slot]->x;ay+=impl_->barOrigin[slot]->y;
            }
        }
        if(imported&&imported->cover){
            ay+=state.lift;
            if(imported->cover==1&&impl_->playfield)
                ay-=(impl_->playfield->judgeY-impl_->playfield->top)*state.hidden/100.;
        }
        if(imported&&imported->shiftJudge){
            if(layer.judgeDigits>=0){
                const auto& found=impl_->layers[std::size_t(layer.judgeDigits)];
                ax-=found.display.size()*(found.element.width+found.element.beatoraja->spacing)/2.;
            }
        }
        if(layer.judgementCombo&&!layer.hud)as=std::min(impl_->gear.judgementScale,e.width/std::max(1.0,layer.destination.width));
        if(imported&&imported->mouseRect){
            // beatoraja draws a mouseRect object only while the pointer is inside it, measured from the bottom-left
            // of the region the object is drawn at now (after animation), y up.
            if(impl_->pointerX<0)continue;
            const auto& m=*imported->mouseRect;
            const auto at=D2D1::Point2F(float(e.x+dw*imported->pivotX),float(e.y+dh*imported->pivotY));
            D2D1::Matrix3x2F inverse=D2D1::Matrix3x2F::Scale(float(as),float(as),at)*D2D1::Matrix3x2F::Rotation(float(std::remainder(ar,360.0)),at)*
                D2D1::Matrix3x2F::Translation(float(ax),float(ay))*base**D2D1::Matrix3x2F::ReinterpretBaseType(&old);
            if(!D2D1InvertMatrix(&inverse))continue;
            const auto p=inverse.TransformPoint(D2D1::Point2F(impl_->pointerX,impl_->pointerY));
            const double left=e.x+m.x,top=e.y+dh-m.y-m.height;
            if(!(p.x>=left&&p.x<left+m.width&&p.y>=top&&p.y<top+m.height))continue;
        }
        D2D1_RECT_F importedClip{0,0,width,height};
        const auto narrowClip=[&](const D2D1_RECT_F& bounds){
            importedClip.left=std::max(importedClip.left,bounds.left);
            importedClip.top=std::max(importedClip.top,bounds.top);
            importedClip.right=std::min(importedClip.right,bounds.right);
            importedClip.bottom=std::min(importedClip.bottom,bounds.bottom);
        };
        if(cover){
            // The cover clip is the layer's own window rectangle: it moves with the layer's animated offset, so
            // full-screen art that slides in from off screen (beatoraja option panels) is not clipped away.
            const float dx=float(ax*base._11+ay*base._21),dy=float(ax*base._12+ay*base._22);
            drawTransform.set(D2D1::Matrix3x2F::Identity());
            const auto bounds=D2D1::RectF(cover->left+dx,cover->top+dy,cover->right+dx,cover->bottom+dy);
            t->PushAxisAlignedClip(bounds,D2D1_ANTIALIAS_MODE_ALIASED);
            if(imported)narrowClip(bounds);
        }
        const bool textClip=(layer.text||layer.hud)&&e.textStyle.clip&&(!imported||imported->kind!=BeatorajaLayer::Kind::Digits);
        const bool hideClip=imported&&imported->cover&&imported->coverLine>=0;
        if(e.clip||textClip||hideClip)drawTransform.set(base);
        if(e.clip){
            const auto bounds=rect(*e.clip);
            t->PushAxisAlignedClip(bounds,D2D1_ANTIALIAS_MODE_ALIASED);
            if(imported){
                const auto first=base.TransformPoint({bounds.left,bounds.top});
                const auto last=base.TransformPoint({bounds.right,bounds.bottom});
                narrowClip({std::min(first.x,last.x),std::min(first.y,last.y),
                            std::max(first.x,last.x),std::max(first.y,last.y)});
            }
        }
        if(textClip){
            const double clipScale=layer.judgementCombo?1:as;
            // beatoraja's overflow only limits the width: letters taller than the box (the font draws from the
            // capital line, so l, [ and accents reach above it) are not cut at the top or bottom.
            const double clipY=imported?e.y+ay-dh*2:e.y+ay+dh*(1-clipScale)/2,clipH=imported?dh*5:dh*clipScale;
            t->PushAxisAlignedClip(rect({e.x+ax+dw*(1-clipScale)/2,clipY,dw*clipScale,clipH}),D2D1_ANTIALIAS_MODE_ALIASED);
        }
        if(hideClip){
            const auto line=impl_->resolution.height-imported->coverLine+(imported->linkLift?state.lift:0.);
            // beatoraja's SkinHidden cuts off whatever falls below disapearLine; only the part above it shows.
            t->PushAxisAlignedClip(D2D1::RectF(-1e6f,-1e6f,1e6f,float(line)),D2D1_ANTIALIAS_MODE_ALIASED);
        }
        const auto pivot=D2D1::Point2F(float(e.x+dw*(imported?imported->pivotX:.5)),float(e.y+dh*(imported?imported->pivotY:.5)));
        const auto translation=D2D1::Matrix3x2F::Translation(float(ax),float(ay));
        const auto local=as==1&&ar==0?translation:D2D1::Matrix3x2F::Scale(float(as),float(as),pivot)*
            D2D1::Matrix3x2F::Rotation(float(std::remainder(ar,360.0)),pivot)*translation;
        const auto transform=local*base;
        if((impl_->screen==ScreenKind::Select||impl_->screen==ScreenKind::Result)&&imported&&(imported->selectBarClickable||imported->selectSearch||
           imported->selectSlider||imported->selectButton||imported->selectAction)){
            auto inverse=transform*old;
            if(D2D1InvertMatrix(&inverse)){
                BeatorajaSelectControl control;
                control.windowToDesign=inverse;
                control.region={e.x,e.y,dw,dh};
                control.button=imported->selectButton;
                control.action=imported->selectAction;
                control.clickMode=imported->clickMode;
                control.search=imported->selectSearch;
                if(imported->selectBarClickable)
                    if(const auto* bar=impl_->selectBar(imported->barSlot))control.row=bar->row;
                if(imported->selectSlider){
                    control.slider=imported->ref;
                    const float range=static_cast<float>(imported->range);
                    if(imported->direction==0)control.dy=-range;
                    else if(imported->direction==1)control.dx=range;
                    else if(imported->direction==2)control.dy=range;
                    else control.dx=-range;
                }
                if(control.row>=0||control.search||control.slider||control.button||control.action)
                    impl_->selectControls.push_back(control);
            }
        }
        drawTransform.set(transform);
        const auto shownContent=Impl::content(layer);
        const frameprof::Scope<frameprof::Stage> contentStage(shownContent==frameprof::Content::Bga?frameprof::Stage::Bga:frameprof::Stage::Text,
            shownContent==frameprof::Content::Text||shownContent==frameprof::Content::Bga);
        if(layer.hud){if(frameprof::draws(shownContent,0)){const auto calls=layer.hud->draw(t,e,float(ao*e.tint.a/255.0));impl_->stats.hudDrawCalls+=calls;frameprof::note(frameprof::Counter::DrawCommands,calls);}if(e.textStyle.clip)t->PopAxisAlignedClip();if(e.clip)t->PopAxisAlignedClip();if(cover)t->PopAxisAlignedClip();continue;}
        auto destination=layer.destination;
        if(imported&&(!layer.text||imported->kind==BeatorajaLayer::Kind::Digits)){destination.width=dw;destination.height=dh;}
        else if(imported&&layer.text&&imported->kind==BeatorajaLayer::Kind::Plain){
            destination.x=e.x+(destination.x-e.x)*dw/e.width;destination.y=e.y+(destination.y-e.y)*dh/e.height;
            destination.width*=dw/e.width;destination.height*=dh/e.height;
        }
        if(layer.overflow>0)destination.x-=bms::ui::textMarqueeOffset(layer.overflow,frameprof::settled(std::chrono::duration<double>(std::chrono::steady_clock::now()-layer.marqueeStart).count()));
        { HUD_SCOPE_IF(HudBitmapGroup,foreground);if(foreground)HUD_BITMAP(layer.bitmap.Get(),1);
        if(imported){
            const float layerOpacity=float(ao*e.tint.a/255.);
            const double sceneAge=frameprof::settled(std::max(0.,now-impl_->luaSceneStart));
            using Kind=BeatorajaLayer::Kind;
            auto region=destination;
            if(imported->kind==Kind::Slider)region=sliderRegion(*imported,region,layer.rate);
            if(imported->kind==Kind::Distribution){region.x-=1;region.width+=2;}
            const auto r=rect(region);
            // A number's sign, spacing, alignment and fractional places can extend beyond its destination.
            const bool bounded=imported->kind!=Kind::Digits;
            bool clipped=false;
            if(bounded&&transform._12==0&&transform._21==0){
                const auto first=transform.TransformPoint({r.left,r.top});
                const auto last=transform.TransformPoint({r.right,r.bottom});
                clipped=std::max(first.x,last.x)<importedClip.left-1||std::min(first.x,last.x)>importedClip.right+1||
                        std::max(first.y,last.y)<importedClip.top-1||std::min(first.y,last.y)>importedClip.bottom+1;
            }
            // Design-space bounds of the layer (its transform without the design -> target base).
            D2D1_RECT_F bounds{};bool overlapsBga=false;
            if(!clipped&&impl_->bgaZ>=0&&e.z<impl_->bgaZ){
                const D2D1_POINT_2F corners[]{local.TransformPoint({r.left,r.top}),local.TransformPoint({r.right,r.top}),
                    local.TransformPoint({r.left,r.bottom}),local.TransformPoint({r.right,r.bottom})};
                bounds={corners[0].x,corners[0].y,corners[0].x,corners[0].y};
                for(const auto& c:corners){bounds.left=std::min(bounds.left,c.x);bounds.top=std::min(bounds.top,c.y);
                    bounds.right=std::max(bounds.right,c.x);bounds.bottom=std::max(bounds.bottom,c.y);}
                if(!bounded)bounds=D2D1::RectF(-1e5f,-1e5f,1e5f,1e5f);
                const auto& h=impl_->bgaHole;
                overlapsBga=bounds.left<h.right&&bounds.right>h.left&&bounds.top<h.bottom&&bounds.bottom>h.top;
            }
            if(clipped)++impl_->stats.culledSprites;
            else if(!overlapsBga)impl_->drawImported(layer,destination,source,transform,layerOpacity,red,green,blue,sceneAge,importedClip);
            else {
                // Draw everything except the BGA rectangle: bands above, below, left and right of it. The clips are
                // in design units, so they are pushed with the base (design -> target) transform only.
                constexpr float outside=1e5f;
                const auto& h=impl_->bgaHole;
                const D2D1_RECT_F bands[]{{-outside,-outside,outside,h.top},{-outside,h.bottom,outside,outside},{-outside,h.top,h.left,h.bottom},{h.right,h.top,outside,h.bottom}};
                for(const auto& band:bands){
                    if(!(bounds.left<band.right&&bounds.right>band.left&&bounds.top<band.bottom&&bounds.bottom>band.top))continue;
                    ++impl_->stats.bgaBandDraws;
                    drawTransform.set(base);
                    t->PushAxisAlignedClip(band,D2D1_ANTIALIAS_MODE_ALIASED);
                    drawTransform.set(transform);
                    const auto clip=importedClip;
                    if(imported->blend==3||imported->blend==4){
                        const auto first=base.TransformPoint({band.left,band.top});
                        const auto last=base.TransformPoint({band.right,band.bottom});
                        narrowClip({std::min(first.x,last.x),std::min(first.y,last.y),
                                    std::max(first.x,last.x),std::max(first.y,last.y)});
                    }
                    impl_->drawImported(layer,destination,source,transform,layerOpacity,red,green,blue,sceneAge,importedClip);
                    importedClip=clip;
                    drawTransform.set(transform);
                    t->PopAxisAlignedClip();
                }
            }
        }else drawBitmap(destination,float(ao*e.tint.a/255.0),(e.source||e.kind==ElementKind::Sprite)?
            D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR:D2D1_BITMAP_INTERPOLATION_MODE_LINEAR); }
        if(layer.fillMask&&frameprof::draws(shownContent)) {
            HUD_SCOPE_IF(HudMask,foreground);if(foreground)HUD_COUNT(HudMasks);
            const auto color=impl_->gear.judgementColor;
            impl_->textBrush->SetColor(D2D1::ColorF(GetRValue(color)/255.f,GetGValue(color)/255.f,GetBValue(color)/255.f));
            impl_->textBrush->SetOpacity(float(ao*e.tint.a/255.0));
            const auto antialias=t->GetAntialiasMode();t->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
            const auto bounds=rect(destination);t->FillOpacityMask(layer.fillMask.Get(),impl_->textBrush.Get(),D2D1_OPACITY_MASK_CONTENT_GRAPHICS,&bounds,&layer.source);
            t->SetAntialiasMode(antialias);
        }
        if(hideClip)t->PopAxisAlignedClip();
        if(textClip)t->PopAxisAlignedClip();
        if(e.clip)t->PopAxisAlignedClip();
        if(cover)t->PopAxisAlignedClip();
    }
    t->PopAxisAlignedClip();drawTransform.set(old);return true;
}
bool SkinRenderer::coversLegacySlots(int position,double left,double top,double right,double bottom) const noexcept {
    if(!impl_||position<0||position>2||!impl_->legacySlotsCovered[position])return false;
    const auto& bounds=impl_->legacyPanelBounds[position];
    return bounds[0]<=left&&bounds[1]<=top&&bounds[2]>=right&&bounds[3]>=bottom;
}
void SkinRenderer::setGearState(const SkinGearState& state) noexcept {if(impl_)impl_->gear=state;}
bool SkinRenderer::hasKeyGuides() const noexcept {
    if(!impl_)return false;
    for(const auto& layer:impl_->layers)if(layer.element.id.starts_with("gear-key-guide-"))return true;
    return false;
}
bool SkinRenderer::supportsGearMode(int mode) const noexcept {
    if(mode<=0)return true;
    if(!impl_||mode>=gearModeCount)return false;
    for(const auto& layer:impl_->layers)if(layer.element.extensions[L"nativeGearPart"].boolean&&layer.element.extensions[L"gearModes"][gearModeName(mode)].type==bms::JsonValue::Type::Object)return true;
    return false;
}
void SkinRenderer::emit(std::string_view event) noexcept {
    if(!impl_)return;
    const double now=impl_->animNow();
    if(event=="screen.enter")impl_->luaSceneStart=now;
    for(auto& layer:impl_->layers){
        if(layer.element.beatoraja||layer.beatorajaTimer<beatorajaTimerIds.size()||
           (layer.element.lua&&layer.element.lua->timer))continue;
        for(auto& track:layer.animations)
            if(track.trigger==event&&!(track.policy=="ignore"&&track.active&&(track.loop||now-track.start<track.duration))){
                track.start=now;track.active=true;impl_->contentChanged(layer);
            }
    }
}
void SkinRenderer::setBeatorajaTimerAges(const BeatorajaTimerAges& ages) noexcept {
    if(!impl_)return;
    const auto reset=[&](std::size_t timer) {
        return timer<ages.size()&&((ages[timer]<0)!=(impl_->beatorajaTimerAges[timer]<0)||
            ages[timer]<impl_->beatorajaTimerAges[timer]);
    };
    for(const auto index:impl_->timerLayers) {
        const auto& layer=impl_->layers[index];
        if(reset(layer.beatorajaTimer)||reset(layer.spriteTimer))impl_->contentChanged(layer);
    }
    impl_->beatorajaTimerAges=ages;
}
void SkinRenderer::setAnimationPaused(bool paused) noexcept {if(impl_)impl_->setAnimPaused(paused);}
void SkinRenderer::inheritSceneTime(const SkinRenderer& renderer) noexcept {
    if(!impl_||!renderer.impl_)return;
    const auto& source=*renderer.impl_;
    impl_->animationStart=source.animationStart;
    impl_->animPaused=source.animPaused;
    impl_->animPausedAt=source.animPausedAt;
    impl_->animPausedTotal=source.animPausedTotal;
    impl_->luaSceneStart=source.luaSceneStart;
    for(std::size_t i=0;i<std::min(impl_->layers.size(),source.layers.size());++i){
        auto& layer=impl_->layers[i];
        if(layer.video&&source.layers[i].element.id==layer.element.id)layer.videoStart=source.layers[i].videoStart;
    }
}
void SkinRenderer::setPointer(float x,float y) noexcept {
    if(!impl_)return;
    if(!std::isfinite(x)||!std::isfinite(y)||x<0||y<0)x=y=-1;
    if(impl_->pointerX==x&&impl_->pointerY==y)return;
    impl_->pointerX=x;impl_->pointerY=y;
    // Hover objects depend on the pointer, not on the skin data: redraw them when it moves.
    for(const auto& layer:impl_->layers)if(layer.element.beatoraja&&layer.element.beatoraja->mouseRect)impl_->contentChanged(layer);
}
void SkinRenderer::setJudgementRainbow(bool enabled) noexcept {if(impl_)impl_->judgementRainbow=enabled;}
void SkinRenderer::setJudgementAnchor(double x,double y,double w,double h) noexcept {if(impl_){impl_->anchorX=x;impl_->anchorY=y;impl_->anchorWidth=w;impl_->anchorHeight=h;}}
void SkinRenderer::setJudgementOffset(double offset) noexcept {if(impl_)impl_->judgementOffset=offset;}
void SkinRenderer::prewarmText() noexcept {if(impl_)try{impl_->prewarmText();}catch(...){}}
bool SkinRenderer::scrolling() const noexcept {if(impl_)for(const auto& layer:impl_->layers)if(layer.overflow>0)return true;return false;}
std::optional<BeatorajaSelectControl> SkinRenderer::beatorajaSelectControlAt(float x,float y) const noexcept {
    if(impl_)for(auto control=impl_->selectControls.rbegin();control!=impl_->selectControls.rend();++control)
        if(control->contains(x,y))return *control;
    return std::nullopt;
}

std::array<std::optional<double>,3> SkinRenderer::activateBeatorajaSelect(int callback,int direction,const SkinDataSnapshot& snapshot) noexcept {
    if(!impl_||!impl_->lua||(impl_->screen!=ScreenKind::Select&&impl_->screen!=ScreenKind::Result)||snapshot.screen()!=impl_->screen)return {};
    impl_->lua->beginFrame(&snapshot,std::max(0.,impl_->animNow()-impl_->luaSceneStart),impl_->beatorajaTimerAges);
    const auto writes=impl_->lua->activate(callback,direction);
    impl_->lua->endFrame();
    return writes;
}

bool SkinRenderer::hasBox(std::string_view mode) const noexcept {if(impl_)for(const auto& layer:impl_->layers)if(layer.element.kind==ElementKind::Box&&layer.element.boxMode==mode)return true;return false;}
bool SkinRenderer::updateBox(std::string_view mode,const std::uint32_t* pixels,unsigned width,unsigned height) noexcept {
    if(!impl_||!pixels||!width||!height||width>8192||height>8192||std::uint64_t(width)*height>limits_.imagePixels)return false;
    bool updated=false;
    for(auto& layer:impl_->layers){
        if(layer.element.kind!=ElementKind::Box||layer.element.boxMode!=mode)continue;
        const auto size=layer.bitmap->GetPixelSize();
        FRAME_STAGE(Upload);frameprof::noteUpload(std::uint64_t(width)*height*4);
        if(size.width!=width||size.height!=height){
            frameprof::noteTexture();
            ComPtr<ID2D1Bitmap> bitmap;
            const auto properties=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
            if(FAILED(impl_->target->CreateBitmap(D2D1::SizeU(width,height),pixels,width*4,properties,&bitmap)))return false;
            layer.bitmap=std::move(bitmap);
            layer.source=D2D1::RectF(0,0,float(width),float(height));
        }else if(FAILED(layer.bitmap->CopyFromMemory(nullptr,pixels,width*4)))return false;
        impl_->contentChanged(layer);
        updated=true;
    }
    return updated;
}
std::size_t SkinRenderer::contentRevision(bool foregroundOnly,bool skipForeground) const noexcept {
    if(!impl_)return 0;
    if(foregroundOnly)return impl_->contentRevisions[1];
    if(skipForeground)return impl_->contentRevisions[0];
    return impl_->revision;
}
bool SkinRenderer::animating() const noexcept {
    return impl_&&!impl_->animPaused&&std::any_of(impl_->layers.begin(),impl_->layers.end(),
        [&](const auto& layer){return impl_->layerAnimating(layer);});
}
bool SkinRenderer::overlayAnimating(bool foregroundOnly,bool skipForeground) const noexcept {
    if(!impl_)return false;
    if(impl_->screen==ScreenKind::Play&&(foregroundOnly!=skipForeground)){
        for(const auto index:impl_->playPass(foregroundOnly)){
            const auto& layer=impl_->layers[index];
            if(Impl::passesConditions(layer)&&(layer.overflow>0||impl_->layerAnimating(layer)))return true;
        }
        return false;
    }
    for(const auto& layer:impl_->layers){
        const bool foreground=impl_->foreground(layer);
        if((foregroundOnly&&!foreground)||(skipForeground&&foreground)||!Impl::passesConditions(layer))continue;
        if(layer.overflow>0||impl_->layerAnimating(layer))return true;
    }
    return false;
}
bool SkinRenderer::editGeometry(std::string_view id,double x,double y,double width,double height) noexcept {
    if(!impl_||!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(width)||!std::isfinite(height)||std::abs(x)>1000000||std::abs(y)>1000000||width<=0||height<=0||width>1000000||height>1000000)return false;
    for(auto& layer:impl_->layers)if(layer.element.id==id){auto& e=layer.element;
        if(layer.text){layer.destination.x+=x-e.x+(width-e.width)*(e.textStyle.align==TextAlign::Center?.5:e.textStyle.align==TextAlign::Right?1:0);layer.destination.y+=y-e.y+(height-e.height)*(e.textStyle.verticalAlign==TextVerticalAlign::Center?.5:e.textStyle.verticalAlign==TextVerticalAlign::Bottom?1:0);}
        else layer.destination={x,y,width,height};e.x=x;e.y=y;e.width=width;e.height=height;return true;}
    return false;
}
}
