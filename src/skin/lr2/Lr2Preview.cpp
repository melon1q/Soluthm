#include "Lr2Preview.h"
#include "Lr2Font.h"
#include "skin/SkinInternal.h"
#include "skin/SpriteBatch.h"
#include "skin/DrawTransform.h"
#include "AsyncVideoBga.h"
#include "FrameProfiler.h"
#include <d2d1_1.h>
#include <d2d1effects.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <bit>
#include <bitset>
#include <cstring>
#include <ctime>
#include <fstream>
#include <limits>
#include <unordered_set>

namespace soluthm::skin::lr2 {
using Microsoft::WRL::ComPtr;
namespace {
struct SkinViewport {
    float scale,x,y,width,height,stretchX,stretchY;
    float translationX() const noexcept {return -x*stretchX;}
    float translationY() const noexcept {return -y*stretchY;}
};
SkinViewport skinViewport(int width,int height,unsigned designWidth,unsigned designHeight,bool stretch) noexcept {
    const float scale=std::min(float(width)/designWidth,float(height)/designHeight);
    const float w=designWidth*scale,h=designHeight*scale;
    return {scale,(width-w)*.5f,(height-h)*.5f,w,h,stretch?width/w:1.f,stretch?height/h:1.f};
}
bool usesPreviewClock(int timer) {
    // Start input, ready and play can run from preview time zero.
    // Fadeout, failed and key-triggered timers need a game event.
    return timer<=0||timer==1||timer==40||timer==41;
}
bool panelTimer(int timer) {
    return (timer>=21&&timer<=26)||(timer>=31&&timer<=36);
}
bool selectPanelButton(int id) {return id>=1&&id<=6;}
bool selectVolumeSlider(int id) {return id>=17&&id<=19;}
bool selectEqualizerSlider(int id) {return id>=10&&id<=16;}
bool selectEqualizerNumber(int id) {return id>=50&&id<=56;}
// Effector parameters: sliders 20-25 and numbers 60-65, two a slot.
bool selectEffectSlider(int id) {return id>=20&&id<=25;}
bool selectEffectNumber(int id) {return id>=60&&id<=65;}
constexpr int selectPitchSlider=26,selectPitchNumber=66,selectSkinSlider=7;
int effectParameter(const SelectFrame& frame,int index) {
    const auto& effect=frame.effects[static_cast<std::size_t>(index/2)];
    return index%2?effect.second:effect.first;
}
// Result timers: 2 the closing fade; 150 and 151 the graph (beatoraja TIMER_RESULTGRAPH_BEGIN/END, both on
// from the start); 152 the score update (TIMER_RESULT_UPDATESCORE).
// 11 carries on from the select screen, as on the decide screen.
bool resultTimer(int timer) {return timer==2||timer==11||(timer>=150&&timer<=152);}
// FAST presses, SLOW presses and combo breaks: play counts a result screen shows too (VibeCity comments).
bool playCountNumber(int id) {return id==212||id==214||id==216;}
// Decide timers: 2 the closing fade, 3 a key skipped the screen.
// 11 carries on from the select screen: the song list's last move.
bool decideTimer(int timer) {return timer==2||timer==3||timer==11;}
bool resultExComparison(int id) {return id==150||id==152||id==170||id==172;}
// Numbers only a result screen answers: the folder's levels, rates and differences.
bool resultOnlyNumber(int id) {return (id>=45&&id<=49)||(id>=250&&id<=259)||id==73||(id>=153&&id<=158)||id==178||id==183||id==184;}
// Differences that can be negative; only a 24-cell number sheet has a minus sign.
bool signedDifference(int id) {return id==109||id==152||id==153||id==154||id==172||id==178;}
// Numbers a play screen alone answers: judge offset, record counts and rate, level, MY BEST and target
// scores with their differences, the next rank, load progress, FAST/SLOW, combo breaks and the green number.
bool playOnlyNumber(int id) {
    return id==12||id==73||id==77||(id>=80&&id<=84)||id==96||id==109||id==121||id==150||(id>=152&&id<=154)||id==165||
        (id>=210&&id<=212)||id==214||id==216||id==302||id==303;
}
// MY BEST target numbers and the previous min BP, which depend on the record.
bool resultTargetNumber(int id) {return (id>=120&&id<=123)||id==125||id==126||(id>=130&&id<=134)||id==176;}
bool selectButton(int id) {return SelectFrame{}.buttonState(id).has_value();}
// LR2 has cells for the first six lane options only. R-RANDOM (6), SPIRAL (7), CROSS (8), RANDOM-EX (9) and
// ADAPTIVE RANDOM (11) show as RANDOM, S-RANDOM-EX (10) as S-RANDOM.
int lr2LaneCell(int option) noexcept {return option<6?option:option==10?3:2;}
// Select timers 100-119: an LR2 key held (1P 0-9, 2P 10-19). 17 and 18 open and close the course editor,
// which Soluthm lacks, so they never start.
bool selectKeyTimer(int timer) {return timer>=100&&timer<=119;}
bool selectCourseTimer(int timer) {return timer==17||timer==18;}
// 15 and 16 open and close the song's text viewer (TIMER_README_BEGIN/END), which Soluthm lacks.
bool selectReadmeTimer(int timer) {return timer==15||timer==16;}
// 2 is the fade after a song is chosen.
bool selectTimer(int timer) {return timer==2||timer==11||panelTimer(timer)||selectKeyTimer(timer)||selectCourseTimer(timer)||selectReadmeTimer(timer);}
// Numbers that do not depend on a song: the clock, the equalizer bands, effector parameters, pitch and volume sliders.
bool selectSystemNumber(int id) {return (id>=21&&id<=26)||selectEqualizerNumber(id)||selectEffectNumber(id)||id==selectPitchNumber||(id>=57&&id<=59);}
// Levels of a highlighted course's stages.
bool selectCourseNumber(int id) {return id>=250&&id<=254;}
// Levels of the other difficulties filed with the selected chart.
bool selectFolderNumber(int id) {return id>=45&&id<=49;}
bool usesPlayClock(int timer) {
    return usesPreviewClock(timer)||timer==2||timer==3||timer==143||timer==48||timer==42||timer==44||timer==46||timer==47||timer==446||timer==447||timer==140||
        (timer>=50&&timer<=69)||(timer>=70&&timer<=89)||
        (timer>=100&&timer<=119)||(timer>=120&&timer<=139);
}

// An SD theme enlarged to FHD has sheets of 6144 x 6179 and uncompressed files of 72 MiB, about 300 MiB per screen.
// Only the skin's own pictures get this room: chart pictures and font sheets keep the common limits.
skin::Limits sceneImageLimits() {
    skin::Limits limits;
    limits.fileBytes=96u<<20;
    limits.totalBytes=256ull<<20;
    limits.imagePixels=48u<<20;
    limits.totalDecodedImageBytes=512ull<<20;
    return limits;
}

Bytes decodeDds(IWICImagingFactory* factory,SkinResource& resource,const skin::Limits& limits,std::uint64_t remaining) {
    const auto& bytes=*resource.bytes;
    const auto u32=[&](std::size_t p) {
        return std::uint32_t(bytes[p]) | std::uint32_t(bytes[p+1])<<8 |
            std::uint32_t(bytes[p+2])<<16 | std::uint32_t(bytes[p+3])<<24;
    };
    if(bytes.size()<128||u32(0)!=0x20534444||u32(4)!=124||u32(76)!=32)
        throw std::runtime_error("Invalid DDS header");
    if(u32(112)!=0||u32(24)>1||(u32(8)&0x00800000))
        throw std::runtime_error("Unsupported DDS layout (expected a 2D texture)");
    resource.height=u32(12);
    resource.width=u32(16);
    const auto pixels=std::uint64_t(resource.width)*resource.height;
    if(!pixels||resource.width>limits.imageDimension||resource.height>limits.imageDimension||
       pixels>limits.imagePixels||pixels*4>remaining)
        throw std::runtime_error("DDS image dimensions or decoded byte limit exceeded");
    if(u32(80)&0x4) {
        constexpr std::uint32_t dxt1=0x31545844,dxt3=0x33545844,dxt5=0x35545844;
        const auto format=u32(84);
        if(format!=dxt1&&format!=dxt3&&format!=dxt5)
            throw std::runtime_error("Unsupported DDS FourCC (expected DXT1, DXT3 or DXT5)");
        const unsigned mipCount=(u32(8)&0x00020000)?u32(28):1;
        const auto maxMips=static_cast<unsigned>(std::bit_width(std::max(resource.width,resource.height)));
        if(!mipCount||mipCount>maxMips)
            throw std::runtime_error("Invalid DDS mip count");
        const std::size_t blockBytes=format==dxt1?8:16;
        std::size_t available=bytes.size()-128;
        for(unsigned mip=0;mip<mipCount;++mip) {
            const auto w=std::max(1u,resource.width>>mip);
            const auto h=std::max(1u,resource.height>>mip);
            const auto levelBytes=((w+3)/4)*((h+3)/4)*blockBytes;
            if(levelBytes>available)throw std::runtime_error("Truncated DDS block data");
            available-=levelBytes;
        }
        resource.kind=ResourceKind::Dds;
        return detail::decodeImage(factory,resource);
    }
    // Legacy A8R8G8B8 uses straight alpha. Only the first mip is needed.
    if(u32(80)!=0x41||u32(88)!=32||u32(92)!=0x00ff0000||u32(96)!=0x0000ff00||
       u32(100)!=0x000000ff||u32(104)!=0xff000000)
        throw std::runtime_error("Unsupported DDS layout (expected 2D A8R8G8B8)");
    const std::size_t rowBytes=resource.width*4;
    const std::size_t pitch=(u32(8)&0x8)?u32(20):rowBytes;
    if(pitch<rowBytes||pitch>(bytes.size()-128)/resource.height)
        throw std::runtime_error("Invalid or truncated DDS pixel rows");
    Bytes output(static_cast<std::size_t>(pixels)*4);
    for(unsigned y=0;y<resource.height;++y) {
        const auto* source=bytes.data()+128+y*pitch;
        auto* dest=output.data()+y*rowBytes;
        for(std::size_t x=0;x<rowBytes;x+=4) {
            const unsigned alpha=source[x+3];
            for(std::size_t i=0;i<3;++i)dest[x+i]=static_cast<BYTE>((source[x+i]*alpha+127)/255);
            dest[x+3]=static_cast<BYTE>(alpha);
        }
    }
    return output;
}

Bytes decodeTga(SkinResource& resource,const skin::Limits& limits,std::uint64_t remaining,bool& hasAlpha) {
    const auto& bytes=*resource.bytes;
    constexpr std::size_t headerSize=18;
    if(bytes.size()<headerSize)throw std::runtime_error("Truncated TGA header");
    const unsigned depth=bytes[16], descriptor=bytes[17], attributes=descriptor&15;
    const bool rle=bytes[2]==10;
    if(bytes[1]!=0||(bytes[2]!=2&&!rle)||(depth!=24&&depth!=32)||(descriptor&0xc0)||
       (attributes!=0&&(depth!=32||attributes!=8)))
        throw std::runtime_error("Unsupported TGA layout (expected 24-bit or 32-bit true color)");
    hasAlpha=attributes==8;
    resource.width=unsigned(bytes[12])|(unsigned(bytes[13])<<8);
    resource.height=unsigned(bytes[14])|(unsigned(bytes[15])<<8);
    const auto count=std::uint64_t(resource.width)*resource.height;
    if(!count||resource.width>limits.imageDimension||resource.height>limits.imageDimension||
       count>limits.imagePixels||count*4>remaining)
        throw std::runtime_error("TGA image dimensions or decoded byte limit exceeded");
    const std::size_t pixelBytes=depth/8;
    std::size_t input=headerSize+bytes[0];
    if(input>bytes.size()||(!rle&&count>(bytes.size()-input)/pixelBytes))
        throw std::runtime_error("Truncated TGA image data");
    Bytes output(static_cast<std::size_t>(count)*4);
    for(std::size_t pixel=0;pixel<count;) {
        unsigned packet=0;
        if(rle) {
            if(input==bytes.size())throw std::runtime_error("Truncated TGA packet header");
            packet=bytes[input++];
        }
        const auto length=rle?std::size_t((packet&127)+1):static_cast<std::size_t>(count);
        const bool repeated=(packet&128)!=0;
        const auto stored=(repeated?1:length)*pixelBytes;
        if(length>count-pixel||stored>bytes.size()-input)
            throw std::runtime_error("Invalid or truncated TGA pixel packet");
        for(std::size_t i=0;i<length;++i,++pixel) {
            const auto* source=bytes.data()+input+(repeated?0:i*pixelBytes);
            const auto column=pixel%resource.width,row=pixel/resource.width;
            const auto x=(descriptor&0x10)?resource.width-1-column:column;
            const auto y=(descriptor&0x20)?row:resource.height-1-row;
            auto* dest=output.data()+(y*resource.width+x)*4;
            const unsigned alpha=hasAlpha?source[3]:255;
            for(std::size_t c=0;c<3;++c)dest[c]=static_cast<BYTE>((source[c]*alpha+127)/255);
            dest[3]=static_cast<BYTE>(alpha);
        }
        input+=stored;
    }
    return output;
}

void applyColorKey(Bytes& pixels,const ColorKey& key,const ColorKey* previous=nullptr) {
    for(std::size_t i=0;i<pixels.size();i+=4) {
        auto* p=pixels.data()+i;
        if(previous&&p[3]==0) {
            // The cached RGB variant lost only the exact color it keyed out.
            p[0]=static_cast<BYTE>((*previous)[2]);
            p[1]=static_cast<BYTE>((*previous)[1]);
            p[2]=static_cast<BYTE>((*previous)[0]);
            p[3]=255;
        }
        if(p[2]==key[0]&&p[1]==key[1]&&p[0]==key[2])std::fill_n(p,4,BYTE{0});
    }
}
}

struct PreviewScene::Impl {
    bool stretch{};
    struct Image {
        unsigned width, height;
        Bytes pixels;
        ComPtr<ID2D1Bitmap1> bitmap;
        // An #IMAGE that names a movie (select background MOVIE): decoded off the drawing thread at its own
        // size, looping on the scene clock. pixels hold the first frame; the bitmap follows the latest one.
        std::shared_ptr<AsyncVideoBga> video;
        bool videoUploadPending{},usedByNotes{};
    };
    struct Layer {
        std::size_t image;
        ImageSource source;
        ImageGrid grid;
        ComPtr<ID2D1Effect> color;
        ComPtr<IDWriteTextFormat> textFormat;
        int font=-1; // Loaded #LR2FONT for a text layer, or -1 for the system font.
        // A select button without a picture: only its click area and state matter.
        bool transparent=false;
        // A gauge chart's line colour (red, green, blue), read from its SRC picture; the DST colour tints it.
        std::array<float,3> chartColor{1.f,1.f,1.f};
    };
    // Glyph sheets are decoded and uploaded the first time a character on them is drawn.
    struct FontSheet : Image {std::uint64_t lastUsed{};};
    struct LoadedFont {
        Font font;
        std::unordered_map<int,FontSheet> sheets;
        std::unordered_set<int> unusable;
        ComPtr<ID2D1Effect> tint;
    };
    static constexpr std::size_t maxFontSheets=96;
    std::vector<std::optional<LoadedFont>> fonts;
    std::array<std::array<std::unordered_map<int,std::vector<std::size_t>>,2>,2> judgeLayers; // side, combo, grade
    struct ChartSegment {std::size_t end;D2D1_POINT_2F head,tail;};
    struct ChartGeometry {
        const Layer* owner{};
        std::optional<std::array<float,4>> bounds;
        std::vector<ChartSegment> segments;
    };
    std::array<ChartGeometry,5> charts; // two gauge colors followed by current, best and target score
    std::size_t chartBuilds{};
    std::size_t fontSheets{},fontBytes{};
    std::uint64_t fontClock{},fontDecodes{};
    struct BarTitleLayout { int font=-1; Destination key{}; };
    std::array<std::optional<BarTitleLayout>,2> barTitles;
    ID2D1Bitmap1* fontSheet(LoadedFont& loaded,int index);
    unsigned width{}, height{};
    int sceneMilliseconds{},startInputMilliseconds{},closeMilliseconds{},fadeoutMilliseconds{};
    // Result #STARTINPUT's second and third values.
    int resultRankMilliseconds{},resultUpdateMilliseconds{};
    int skipMilliseconds{},loadStartMilliseconds{},loadEndMilliseconds{},playStartMilliseconds{};
    std::array<int,2> scratchSide{};
    bool resultScreen{},decideScreen{};
    int bannerIndex=102;
    std::size_t noteOrder{};
    std::size_t outputLayerStart{};
    float outputBgaWidth{},outputBgaHeight{};
    float bgaBoxWidth{},bgaBoxHeight{};
    bool hasBga{},hasLaneCover{},hasMouseCursor{};
    bool flipsResult{},disablesBga{};
    std::optional<ScreenData> screen;
    ComPtr<ID2D1SolidColorBrush> textBrush;
    // Blend 3 and above: a white texel inverts the target under a sprite; blend 4 multiplies
    // the sprite with a copy of the target.
    ComPtr<ID2D1Bitmap1> white, backdrop, outputBackdrop;
    ComPtr<ID2D1Effect> blendCrop, placement, multiply;
    SpriteBatch spriteBatch;
    std::array<std::optional<std::size_t>,10> barBodies{},barLamps{},barLevels{},barRanks{};
    std::vector<std::size_t> barFlashes;
    std::array<std::array<std::optional<Destination>,maxSelectBars>,2> barPositions{};
    int barCenter=-1,firstClickable{},lastClickable{};
    std::size_t barOrder{};
    std::vector<SelectControl> controls;
    SelectBar controlClip;
    std::optional<FrameScale> controlScale;
    ComPtr<IDWriteTextFormat> barText;
    ComPtr<IDWriteTextFormat> buttonLabel; // a value the button picture has no cell for (LIFT on HID+/SUD+)
    ComPtr<ID2D1Bitmap1> banner;
    std::shared_ptr<const SelectBanner> bannerImage;
    bool bannerUploadFailed{};
    ComPtr<ID2D1Bitmap> bga;
    std::uint64_t bgaRevision{};
    struct Note { std::size_t image; ImageGrid grid; int cycle,timer; };
    // Indexed by Soluthm lane; lanes the key mode lacks are empty.
    std::optional<std::array<PlayLane,16>> lanes;
    std::array<bool,16> usedLanes{};
    int playType=0;
    std::array<std::array<std::optional<Note>,playNoteParts>,16> notes,autoNotes;
    bool autoplay{};
    std::vector<Image> images;
    std::vector<std::size_t> movies;
    std::size_t movieUploads{};
    ID2D1Bitmap1* bitmapForDraw(Image& image) {
        if(image.videoUploadPending&&image.bitmap){
            const auto frame=image.video->frame();
            FRAME_STAGE(Upload);
            if(frame&&unsigned(frame->width)==image.width&&unsigned(frame->height)==image.height&&
               frame->pixels.size()==std::size_t(image.width)*image.height&&
               SUCCEEDED(image.bitmap->CopyFromMemory(nullptr,frame->pixels.data(),image.width*4))){
                image.videoUploadPending=false;
                ++movieUploads;
                frameprof::noteUpload(std::uint64_t(image.width)*image.height*4);
            }
        }
        return image.bitmap.Get();
    }
    std::vector<Layer> layers;
    ComPtr<ID2D1DeviceContext> context;
};

ID2D1Bitmap1* PreviewScene::Impl::fontSheet(LoadedFont& loaded,int index) {
    if(!context||loaded.unusable.contains(index))return nullptr;
    const auto upload=[&](FontSheet& image) -> ID2D1Bitmap1* {
        image.lastUsed=++fontClock;
        if(image.bitmap)return image.bitmap.Get();
        FRAME_STAGE(Upload);frameprof::noteTexture(std::uint64_t(image.width)*image.height*4);
        const auto properties=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
        if(FAILED(context->CreateBitmap(D2D1::SizeU(image.width,image.height),image.pixels.data(),
            image.width*4,&properties,&image.bitmap)))loaded.unusable.insert(index);
        return image.bitmap.Get();
    };
    if(const auto found=loaded.sheets.find(index);found!=loaded.sheets.end())return upload(found->second);
    loaded.unusable.insert(index); // Cleared below on success, so a bad sheet is tried once.
    try {
        auto file=loaded.font.textureFile(index);
        if(!file)return nullptr;
        const skin::Limits limits;
        SkinResource resource;
        resource.path=loaded.font.textures[static_cast<std::size_t>(index)];
        resource.bytes=std::make_shared<Bytes>(std::move(*file));
        std::string extension=resource.path.size()>=4?resource.path.substr(resource.path.size()-4):std::string{};
        for(char& c:extension)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');
        Bytes pixels;
        bool hasAlpha=true;
        if(extension==".tga")pixels=decodeTga(resource,limits,limits.totalDecodedImageBytes,hasAlpha);
        else {
            ComPtr<IWICImagingFactory> factory;
            if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))return nullptr;
            detail::imageInfo(resource,limits,true);
            pixels=detail::decodeImage(factory.Get(),resource,&hasAlpha);
        }
        if(!resource.width||!resource.height||pixels.size()<std::size_t(resource.width)*resource.height*4)return nullptr;
        // Keep recent glyph pages when a long song list touches more than the cache can retain.
        constexpr std::size_t fontBudget=32u<<20;
        if(pixels.size()>fontBudget)return nullptr;
        while(fontSheets>=maxFontSheets||fontBytes>fontBudget-pixels.size()) {
            LoadedFont* oldestFont=nullptr;
            int oldestIndex{};
            auto oldestAge=fontClock+1;
            for(auto& font:fonts)if(font)for(const auto& [sheetIndex,sheet]:font->sheets)
                if(sheet.lastUsed<oldestAge){oldestAge=sheet.lastUsed;oldestFont=&*font;oldestIndex=sheetIndex;}
            const auto oldest=oldestFont->sheets.find(oldestIndex);
            fontBytes-=oldest->second.pixels.size();
            oldestFont->sheets.erase(oldest);
            --fontSheets;
        }
        auto& sheet=loaded.sheets.emplace(index,FontSheet{Image{resource.width,resource.height,std::move(pixels),{}},0}).first->second;
        loaded.unusable.erase(index);
        fontBytes+=sheet.pixels.size();
        ++fontSheets;
        ++fontDecodes;
        return upload(sheet);
    } catch(const std::exception&) {
        return nullptr;
    }
}

PreviewScene::PreviewScene() : impl_(std::make_unique<Impl>()) {}
PreviewScene::~PreviewScene() = default;
std::size_t PreviewScene::imageCount() const noexcept {return impl_->images.size();}
std::size_t PreviewScene::layerCount() const noexcept {return impl_->layers.size();}
int PreviewScene::buttonStates(int id) const noexcept {
    int fewest=0;
    for(const auto& layer:impl_->layers) {
        const auto& source=layer.source;
        if(source.kind!=LayerKind::Button||source.parameters[0]!=id)continue;
        const int count=layer.grid.columns*layer.grid.rows;
        if(count<=1)continue; // one picture for every state
        const int states=source.parameters[4]>0?source.parameters[4]:count;
        if(states>0&&(fewest==0||states<fewest))fewest=states;
    }
    return fewest;
}
int PreviewScene::skinSelectorRows() const noexcept {
    int rows=0;
    for(const auto& layer:impl_->layers) {
        const int id=layer.source.parameters[0];
        if(layer.source.kind==LayerKind::Button&&id>=220&&id<220+SelectFrame::skinRowSlots)rows=std::max(rows,id-219);
    }
    return rows;
}
bool PreviewScene::hasBga() const noexcept {return impl_->hasBga;}
std::size_t PreviewScene::movieUploads() const noexcept {return impl_->movieUploads;}
std::uint64_t PreviewScene::fontSheetDecodes() const noexcept {return impl_->fontDecodes;}
std::size_t PreviewScene::chartGeometryBuilds() const noexcept {return impl_->chartBuilds;}
double PreviewScene::bgaAspect() const noexcept {
    return impl_->bgaBoxWidth>0&&impl_->bgaBoxHeight>0?double(impl_->bgaBoxWidth)/impl_->bgaBoxHeight:1.0;
}
int PreviewScene::outputBgaCanvasSize(const FrameScale& scale) const noexcept {
    if(impl_->outputBgaWidth<=0||impl_->outputBgaHeight<=0)return 0;
    const float pixels=std::max(impl_->outputBgaWidth*scale.outputWidth/scale.width,
                                impl_->outputBgaHeight*scale.outputHeight/scale.height);
    // The BGA compositor uses a square. Cap work for video and very large windows.
    return int(std::ceil(std::clamp(pixels,1.f,1080.f)));
}
bool PreviewScene::hasLaneCover() const noexcept {return impl_->hasLaneCover;}
bool PreviewScene::hasMouseCursor() const noexcept {return impl_->hasMouseCursor;}
bool PreviewScene::flipsResult() const noexcept {return impl_->flipsResult;}
bool PreviewScene::disablesBga() const noexcept {return impl_->disablesBga;}
void PreviewScene::setStretch(bool stretch) noexcept {
    if(impl_->stretch==stretch)return;
    impl_->stretch=stretch;
    impl_->controls.clear();
}
int PreviewScene::sceneMilliseconds() const noexcept {return impl_->sceneMilliseconds;}
int PreviewScene::startInputMilliseconds() const noexcept {return impl_->startInputMilliseconds;}
ResultInput PreviewScene::resultInput() const noexcept {
    return {impl_->startInputMilliseconds,impl_->resultRankMilliseconds,impl_->resultUpdateMilliseconds};
}
int PreviewScene::skipMilliseconds() const noexcept {return impl_->skipMilliseconds;}
int PreviewScene::loadStartMilliseconds() const noexcept {return impl_->loadStartMilliseconds;}
int PreviewScene::loadEndMilliseconds() const noexcept {return impl_->loadEndMilliseconds;}
int PreviewScene::playStartMilliseconds() const noexcept {return impl_->playStartMilliseconds;}
int PreviewScene::scratchSide(int player) const noexcept {return player==0||player==1?impl_->scratchSide[std::size_t(player)]:0;}
int PreviewScene::closeMilliseconds() const noexcept {return impl_->closeMilliseconds;}
int PreviewScene::fadeoutMilliseconds() const noexcept {return impl_->fadeoutMilliseconds;}

double PlayFrame::timer(int id,double sceneMilliseconds) const noexcept {
    if(id<=0)return sceneMilliseconds;
    // The 2P gauge (the ghost's own in a ghost battle) and last note follow the chart; each side has its own
    // full combo.
    if(versus())switch(id) {
        case 43: return ghost?sides[1].gaugeIncreaseAge:gaugeIncreaseAge;
        case 45: return ghost?sides[1].gaugeMaxAge:gaugeMaxAge;
        case 48: return sides[0].fullComboAge;
        case 49: return sides[1].fullComboAge;
        case 144: return finishAge;
    }
    switch(id) {
        case 1: return sceneMilliseconds;
        case 2: return fadeoutAge;
        case 3: return failedAge;
        case 143: return finishAge;
        case 48: return fullComboAge;
        case 40: return readyAge;
        case 41: return playAge;
        case 42: return gaugeIncreaseAge;
        case 44: return gaugeMaxAge;
        case 46: return judgementAge;
        case 47: return judgementAge2P;
        case 446: return comboOf(0)>0?judgementAge:-1;
        case 447: return comboOf(1)>0?judgementAge2P:-1;
        case 140: return rhythmAge;
        case 150: case 151: case 152: return result?sceneMilliseconds:-1;
    }
    if(id>=50&&id<=69)return bomb[id-50];
    if(id>=70&&id<=89)return hold[id-70];
    if(id>=100&&id<=119)return keyOn[id-100];
    if(id>=120&&id<=139)return keyOff[id-120];
    return -1;
}

std::optional<float> PlayFrame::graph(int type) const noexcept {
    const auto share=[](double part,double whole){return whole>0?float(std::clamp(part/whole,0.,1.)):0.f;};
    // Battle skins draw the score and target bars as the 1P and 2P scores side by side.
    if(versus()&&(type==10||type==14)) {
        const auto& side=sides[type==14?1:0];
        return share(side.exScore,2.*side.noteCount);
    }
    switch(type) {
        case 1: return share(elapsed,elapsed+remaining); // Position in the song.
        case 2: return loadProgress; // Loading before the song; 1 once it is over.
        // FT's loading bar uses the loading progress number's ID (165) as a graph type.
        case 165: return loadProgress;
        case 10: return share(exScore,2.*noteCount); // Score so far against the song's maximum.
        case 11: return share(exScore,2.*judgedNotes); // The same pace kept to the end.
        // Best and target scores: 12/14 where they stand at this point of the song, 13/15 at the end.
        case 12: return share(bestExScore.value_or(0)*judgedShare(),2.*noteCount);
        case 13: return share(bestExScore.value_or(0),2.*noteCount);
        case 14: return share(targetExScore*judgedShare(),2.*noteCount);
        case 15: return share(targetExScore,2.*noteCount);
    }
    return std::nullopt;
}

std::optional<bool> PlayFrame::option(int id) const noexcept {
    if(id>=150&&id<=155)return difficulty==id-150;
    if(versus()) {
        // 200-207 the 1P rank so far, 210-217 the 2P rank; 44/45 and 250-260 are the 2P gauge.
        if((id>=200&&id<=207)||(id>=210&&id<=217)) {
            constexpr int bounds[]{0,6,9,12,15,18,21,24,28};
            const auto& side=sides[id>=210?1:0];
            const int rank=7-id%10;
            const long long earned=27LL*side.exScore,possible=2LL*side.judgedNotes;
            if(possible<=0)return rank==0;
            return earned>=bounds[rank]*possible&&earned<bounds[rank+1]*possible;
        }
        if(id==44)return !hardGaugeOf(1);
        if(id==45)return hardGaugeOf(1);
        if(id>=250&&id<=260)return static_cast<int>(std::clamp(gaugeOf(1),0.,100.)/10)==id-250;
    }
    if(id==623)return ghost;
    // Rank bands are ninths of the maximum, counted in 27ths: F below 6, then E, D, C, B, A, AA, AAA.
    if((id>=200&&id<=207)||(id>=340&&id<=347)) {
        // Rank of the score so far, measured against the notes already judged.
        constexpr int bounds[]{0,6,9,12,15,18,21,24,28};
        const int rank=7-(id>=340?id-340:id-200);
        const long long earned=27LL*exScore,possible=2LL*judgedNotes;
        if(possible<=0)return rank==0;
        return earned>=bounds[rank]*possible&&earned<bounds[rank+1]*possible;
    }
    if(id>=220&&id<=227) {
        // Rank already secured even if every remaining note is missed.
        constexpr int bounds[]{24,21,18,15,12,9,6,0};
        return noteCount>0&&27LL*exScore>=bounds[id-220]*2LL*noteCount;
    }
    if(id>=230&&id<=240)return static_cast<int>(std::clamp(gauge,0.,100.)/10)==id-230;
    // The record's clear lamp before this play, and the chart's #RANK.
    if(id>=100&&id<=105)return clearLamp==id-100;
    if(id>=180&&id<=183)return judgeRank==id-180;
    // The latest judgement, PGREAT down to the empty POOR: 241-246 for 1P and 261-266 for 2P.
    if(id>=241&&id<=246)return judge==246-id;
    if(id>=261&&id<=266)return judge2P==266-id;
    // POOR BGA not shown / shown, for 1P (247/248) and 2P (267/268); there is one miss picture.
    if(id==247||id==267)return !poorBga;
    if(id==248||id==268)return poorBga;
    // 44/45 the 2P gauge kind and 250-260 its tenths: there is no 2P player's gauge.
    if(id==44||id==45||(id>=250&&id<=260))return false;
    // The course stage: 280-283 for stages 1-4, 289 for the final one. A single song counts as the final
    // stage, as Lunatic Vibes F says LR2 does.
    if((id>=280&&id<=283)||id==289)return stage==id;
    // A course (290) and its kind (291-293).
    if(id==290)return courseKind!=0;
    if(id>=291&&id<=293)return courseKind==id;
    // Stage count and stage charts are not wired to the skin.
    if((id>=580&&id<=584)||(id>=700&&id<=745&&id%10<=5&&id/10%10<=4))return false;
    switch(id) {
        // No 2P battle, and no extra mode.
        case 11: case 13: case 53: return false;
        case 52: return true;
        case 190: return !stageFile;
        case 191: return stageFile;
        case 194: return !backBmp;
        case 195: return backBmp;
        case 30: return !bgaExtended;
        case 31: return bgaExtended;
        case 32: return !autoplay;
        case 33: return autoplay;
        case 38: return !scoreGraph;
        case 39: return scoreGraph;
        // 54/55 and 56/57: auto scratch off/on for 1P and 2P (one setting covers both sides).
        case 54: return !autoScratch;
        case 55: return autoScratch;
        case 56: return !autoScratch2P;
        case 57: return autoScratch2P;
        case 80: return !loaded;
        case 81: return loaded;
        case 34: case 50: return true;
        case 35: case 36: case 37: case 51: case 83: return false;
        case 82: return !replay; // Replay off / a replay playing.
        case 84: return replay;
        case 160: return keys==7;
        case 161: return keys==5;
        case 162: return keys==14;
        case 163: return keys==10;
        case 164: return keys==9;
        case 40: return !bgaEnabled;
        case 41: return bgaEnabled;
        case 42: return !hardGauge;
        case 43: return hardGauge;
        case 170: return !hasBga;
        case 171: return hasBga;
        case 172: return !hasLongNotes;
        case 173: return hasLongNotes;
        case 176: return minBpm==maxBpm;
        case 177: return minBpm!=maxBpm;
        // 270-273 as beatoraja (OPTION_LANECOVER1_CHANGING, _LANECOVER1_ON, _LIFT1_ON, _HIDDEN1_ON).
        // Experimental: 272/273 used to answer the cover being adjusted (1P / 2P side).
        case 270: return adjustingCover;
        case 271: return laneCover>0;
        case 272: return liftActive;
        case 273: return hiddenCover;
        case 274: return laneCover>0;
        case 275: return (keys>=10||battle) && laneCover>0;
        case 276: return liftActive || hiddenCover;
        case 277: return (keys>=10||battle) && (liftActive || hiddenCover);
    }
    return std::nullopt;
}

std::optional<int> PlayFrame::buttonState(int id) const noexcept {
    if(id==41&&versus())return gaugeCell; // the 2P gauge kind
    switch(id) {
        case 40: return gaugeCell;
        case 42: return lr2LaneCell(laneOption);
        case 43: return lr2LaneCell(laneOption2P);
        case 55: return hiSpeedFix;
        case 72: return bgaButton;
        case 77: return (targetKind+1)%6; // As on the select screen: None (5) is cell 0.
        case 44: return autoScratch?1:0;   // 1P assist
        case 45: return autoScratch2P?1:0; // 2P assist
        // Missing features stay on their first cell: the 2P gauge (41), effector (20), gauge auto shift
        // (78, beatoraja's name) and replay saving (83).
        case 20: case 41: case 78: case 83: return 0;
    }
    return std::nullopt;
}

std::optional<bool> SelectFrame::option(int id) const noexcept {
    // The key config screen's mode; always answered, so its blocks switch while the screen runs.
    if(id>=400&&id<=402)return bindMode==(id==400?7:id==401?9:5);
    // Panels 1-9; only 1-6 can open.
    if(id>=21&&id<=29)return panel==id-20;
    // Nothing loads on the select screen (80), and no course is being picked stage by stage (572, as Lunatic
    // Vibes F answers it).
    if(id==80)return false;
    if(id==572)return true;
    // A course row: its kind, which stages it has and their difficulties.
    if(id==290)return courseRow;
    if(id>=291&&id<=293)return courseRow&&courseKind==id;
    if(id>=580&&id<=584)return courseRow&&id-580<courseStageCount;
    if(id>=700&&id<=745&&id%10<=5&&id/10%10<=4) {
        const auto stage=static_cast<std::size_t>(id/10%10);
        return courseRow&&static_cast<int>(stage)<courseStageCount&&courseStages[stage].difficulty==id%10;
    }
    if(id>=100&&id<=105)return songSelected&&clearLamp==id-100;
    if(id>=150&&id<=155)return songSelected&&difficulty==id-150;
    if(id>=160&&id<=164) {
        constexpr int keyCounts[]{7,5,14,10,9};
        return songSelected&&keys==keyCounts[id-160];
    }
    if(id>=180&&id<=183)return songSelected&&judgeRank==id-180;
    // 110 AAA down to 117 F: the best score rank; a chart without a score has none of them.
    if(id>=110&&id<=117)return songSelected&&rank==118-id;
    // 70-74: that difficulty's level fits the level graph; 75-79: it is beyond the graph.
    if(id>=70&&id<=79) {
        const bool beyond=songSelected&&folderLevels[static_cast<std::size_t>((id-70)%5)]>levelLimit();
        return beyond==(id>=75);
    }
    // Charts of each difficulty beside the selected one: none, any, exactly one, several.
    if(id>=500&&id<=519) {
        const int count=songSelected?folderCharts[static_cast<std::size_t>((id-500)%5)]:0;
        switch((id-500)/5) {
            case 0: return count==0;
            case 1: return count>0;
            case 2: return count==1;
            default: return count>1;
        }
    }
    // Clear lamp of each difficulty beside the selected chart: the tens digit is the difficulty (52x
    // BEGINNER to 56x INSANE), the last digit the song bar's lamp (1 failed, 2 easy, 3 normal, 4 hard,
    // 5 full combo). A difficulty without a chart has none of them.
    if(id>=521&&id<=565&&id%10>=1&&id%10<=5) {
        const auto slot=static_cast<std::size_t>(id/10-52);
        return songSelected&&folderCharts[slot]>0&&folderLamps[slot]==id%10;
    }
    if(IrRankingView::isOption(id))return ir.option(id,false);
    // Rival lamps and ranks, and the course stages: Soluthm has neither.
    if((id>=640&&id<=645)||(id>=650&&id<=657)||(id>=590&&id<=594))return false;
    // Options of the best play: its gauge when known, and the 1P lane option of the best clear (126 OFF,
    // 127 MIRROR, 128 RANDOM, 129 S-RANDOM, 130 H-RANDOM, 131 ALL-SCR; the others count as their lr2LaneCell).
    // Soluthm has no assist or lane effect choice, so 134 (no effect) is the only lane effect.
    if(id>=118&&id<=123)return songSelected&&bestGauge==id-118; // Groove, survival, death, easy, p-attack, g-attack.
    if(id>=126&&id<=131)return songSelected&&clearLamp>0&&id==126+lr2LaneCell(bestLaneOption);
    if(id>=134&&id<=137)return songSelected&&clearLamp>0&&id==134;
    if(id>=143&&id<=145)return false; // Extra mode, double battle, SP to DP.
    // The score is always saved; the clear lamp a clear could reach follows the gauge.
    if(id>=60&&id<=66) {
        switch(id) {
            case 61: return true;
            case 63: return saveLamp==2;
            case 64: return saveLamp==3;
            case 65: return saveLamp==4;
            default: return false;
        }
    }
    switch(id) {
        case 30: return !bgaExtended;
        case 31: return bgaExtended;
        case 38: return !scoreGraph;
        case 39: return scoreGraph;
        case 40: return !bgaEnabled;
        case 41: return bgaEnabled;
        // Groove-type (groove, easy) or survival-type (survival, death, p-attack, g-attack) gauge.
        case 42: return gaugeCell==0||gaugeCell==3;
        case 54: return !autoScratch;
        case 55: return autoScratch;
        case 56: return !autoScratch2P;
        case 57: return autoScratch2P;
        case 43: return gaugeCell!=0&&gaugeCell!=3;
        // No song text viewer.
        case 174: return true;
        case 175: return false;
        // No replay / the selected chart has one.
        case 196: return !(songSelected&&hasReplay);
        case 197: return songSelected&&hasReplay;
        case 1: return !songSelected&&!courseRow; // A folder row.
        case 2: case 5: return songSelected;
        case 3: return courseRow;
        case 4: return false; // A new course being edited.
        case 10: case 11: case 12: case 13: return false; // Double and battle play.
        case 170: return !(songSelected&&hasBga);
        case 171: return songSelected&&hasBga;
        case 172: return !(songSelected&&hasLongNotes);
        case 173: return songSelected&&hasLongNotes;
        case 176: return !(songSelected&&bpmChange);
        case 177: return songSelected&&bpmChange;
        case 184: return false;
        case 192: return !hasBanner;
        case 193: return hasBanner;
        case 620: case 624: return true;
        case 621: case 625: return false;
    }
    return std::nullopt;
}

std::optional<int> SelectFrame::recordNumber(int id) const noexcept {
    if(!songSelected)return std::nullopt;
    const auto rate=[this](int value) {return record.noteCount>0?std::optional(static_cast<int>(100LL*value/record.noteCount)):std::nullopt;};
    switch(id) {
        case 71: return record.exScore;
        case 73: return record.exScore&&record.noteCount>0?std::optional(static_cast<int>(100LL*(*record.exScore)/(2LL*record.noteCount))):std::nullopt;
        case 75: return record.maxCombo;
        case 70: return record.points;
        case 76: return record.missCount;
        case 77: return record.playCount;
        case 78: return record.clearCount;
        case 79: return record.playCount&&record.clearCount?std::optional(*record.playCount-*record.clearCount):std::nullopt;
    }
    if(id>=80&&id<=89&&record.judgements) {
        const int count=(*record.judgements)[static_cast<std::size_t>((id-80)%5)];
        return id<85?std::optional(count):rate(count);
    }
    return std::nullopt;
}

std::optional<int> SelectFrame::totalNumber(int id) const noexcept {
    const auto clamp=[](long long value){return static_cast<int>(std::clamp<long long>(value,0,std::numeric_limits<int>::max()));};
    switch(id) {
        // Total play time (beatoraja NUMBER_TOTALPLAYTIME_HOUR / _MINUTE / _SECOND).
        case 17: return clamp(totals.playSeconds/3600);
        case 18: return clamp(totals.playSeconds/60%60);
        case 19: return clamp(totals.playSeconds%60);
        case 30: return clamp(totals.playCount);
        case 31: return clamp(totals.clearCount);
        case 32: return clamp(totals.playCount-totals.clearCount);
    }
    if(id>=33&&id<=37)return clamp(totals.judgements[static_cast<std::size_t>(id-33)]);
    return std::nullopt;
}

std::span<const int> SelectFrame::bindInputs(int mode) noexcept {
    // 1P keys 101-109, scratch left and right 110/111, START 112, SELECT 113; the 2P side is 20 higher.
    static constexpr int seven[]{101,102,103,104,105,106,107,110,111,112,113,121,122,123,124,125,126,127,130,131,132,133};
    static constexpr int nine[]{101,102,103,104,105,106,107,108,109,112,113};
    static constexpr int five[]{101,102,103,104,105,110,111,112,113,121,122,123,124,125,130,131,132,133};
    if(mode==9)return nine;
    if(mode==5)return five;
    return seven;
}

std::optional<int> SelectFrame::buttonState(int id) const noexcept {
    if(selectPanelButton(id))return panel==id?1:0;
    if(isKeyConfigButton(id)) {
        if(id<140)return bindInput==id?1:0;
        if(id==143)return bindMode==9?1:bindMode==5?2:0;
        if(id>=150)return bindSlot==id-150?1:0;
        const auto inputs=bindInputs(id==141?9:id==142?5:7);
        const auto at=std::find(inputs.begin(),inputs.end(),bindInput);
        return at==inputs.end()?0:static_cast<int>(at-inputs.begin())+1;
    }
    switch(id) {
        case 10: return difficultyFilter;
        case 12: return sortMode;
        // LR2 order: OFF, MIRROR, RANDOM, S-RANDOM, H-RANDOM, ALL-SCR; see lr2LaneCell for the others.
        case 42: return lr2LaneCell(laneOption);
        case 43: return lr2LaneCell(laneOption2P);
        case 44: return autoScratch?1:0;   // 1P assist
        case 45: return autoScratch2P?1:0; // 2P assist
        case 54: return dpOption==1?1:0;   // FLIP off / on
        // LR2 order: OFF, BATTLE, D-BATTLE, SP TO DP, G-BATTLE. Soluthm's BATTLE (and L-ASSIST) is the double one.
        case 56: return dpOption==4?4:dpOption>=2?2:0;
        // The picture's cells: none, FAVORITE (yellow star), IGNORE (red star).
        case 90: return ignored?2:favorite?1:0;
        case 11: return keyMode;
        // TARGET's cells in LR2 order: no target, MY BEST, RANK AAA, AA, A, DEFAULT, then IR top/next/average.
        // Soluthm's kinds are MY BEST to DEFAULT, then no target. DEFAULT TARGET (76) is a click area; its rate is number 13.
        case 77: return (targetKind+1)%6; // None (5) is the first cell
        case 76: return 0;
        case 40: return gaugeCell;
        case 46: return laneCover>0?1:0;     // Lane cover off / on.
        case 50: return laneOptionState(); // Off, hidden, sudden, hidden+sudden, lift, sudden+lift.
        case 29: return equalizerOn?1:0;     // Equalizer off / on.
        // Effector: type (none, reverb, delay, low pass, high pass, flanger, chorus, distortion), on, target.
        case 20: case 21: case 22: return effects[static_cast<std::size_t>(id-20)].type;
        case 23: case 24: case 25: return effects[static_cast<std::size_t>(id-23)].on?1:0;
        case 26: case 27: case 28: return effects[static_cast<std::size_t>(id-26)].target;
        case 32: return pitchOn?1:0;
        case 33: return pitchType;           // Frequency, key pitch, BGM speed.
        case 190: return 0;                  // Skin change: a click area.
        case 70: return scoreGraph?1:0;
        case 73: return bgaExtended?1:0;    // BGA SIZE: normal, extend.
        case 72: return !bgaEnabled?0:bgaAutoOnly?2:1; // LR2 order: OFF, ON, AUTOPLAY ONLY (WMIX_HD, VibeCity pictures).
        case 75: return autoJudge?1:0;
        case 80: return screenMode?1:0;      // Window, fullscreen.
        case 55: return hiSpeedFix;          // Off, start, max, main, min BPM, then Soluthm's constant.
        case 13: case 14: case 15: case 16: case 57: case 74: return 0;
    }
    // Skin selector tabs, lit for the chosen screen. Soluthm has no 9KEY battle (184) choice and no course
    // result skin (185): those stay unlit. 220-229 are the option rows' click areas.
    if(id>=170&&id<=185)return id==skinTab?1:0;
    if(id>=220&&id<220+skinRowSlots)return 0;
    // Replay (19) is a click area drawn at its first cell. Features Soluthm lacks, held at their first
    // ("none") cell: text viewer, tag reset, 2P options, assist, HS-FIX,
    // turntable side, ghost, replay saving, IR and the course editor.
    // Help (200-206) is a click area too: the host shows Soluthm's own text.
    if((id>=17&&id<=19)||id==41||id==51||id==58||
       id==71||id==83||(id>=92&&id<=96)||(id>=200&&id<=206)||id==210||
       (id>=230&&id<=234)||(id>=240&&id<=243)||id==253||(id>=260&&id<=268))
        return 0;
    return std::nullopt;
}

bool SelectFrame::clickableButton(int id) noexcept {
    return selectPanelButton(id)||isKeyConfigButton(id)||(id>=200&&id<=206)||(id>=20&&id<=29)||id==32||id==33||(id>=170&&id<=177)||id==180||id==182||id==183||id==185||id==190||(id>=220&&id<220+skinRowSlots)||id==10||id==11||id==12||id==13||id==14||id==15||id==16||id==19||id==40||id==44||id==45||id==46||id==50||id==54||id==56||
        id==55||id==57||id==70||id==72||id==73||id==74||id==75||id==76||id==77||id==42||id==43||id==80||id==90||
        id==210; // internet ranking: opens the ranking window
}

bool SelectFrame::isOptionText(int ref) noexcept {
    return ref==1||ref==2||ref==30||ref==60||ref==61||ref==62||(ref>=63&&ref<=76)||ref==79||ref==80||ref==81||ref==84||ref==85||
        (ref>=150&&ref<=154)||(ref>=160&&ref<=164); // course stage titles and subtitles
}

std::wstring SelectFrame::optionText(int ref) const {
    const auto pick=[](int index,std::initializer_list<const wchar_t*> names) {
        return index>=0&&static_cast<std::size_t>(index)<names.size()?std::wstring(names.begin()[index]):std::wstring();
    };
    if((ref>=150&&ref<=154)||(ref>=160&&ref<=164)) {
        const int stage=ref%10;
        if(!courseRow||stage>=courseStageCount)return L"";
        const auto& song_=courseStages[static_cast<std::size_t>(stage)];
        return ref<160?song_.title:song_.subtitle;
    }
    switch(ref) {
        case 1: return pick(targetKind,{L"MY BEST",L"RANK AAA",L"RANK AA",L"RANK A",L"DEFAULT",L"OFF"});
        case 60: return pick(keyMode,{L"ALL",L"5KEYS",L"7KEYS",L"10KEYS",L"14KEYS",L"9KEYS"});
        case 2: return playerName;
        case 30: return searchEditing?searchText+L"_":searchText;
        case 62: return pick(difficultyFilter,{L"ALL",L"BEGINNER",L"NORMAL",L"HYPER",L"ANOTHER",L"INSANE"});
        case 61: return pick(sortMode,{L"DIRECTORY",L"LEVEL",L"TITLE",L"CLEAR",L"SCORE"});
        case 63: return pick(laneOption,{L"OFF",L"MIRROR",L"RANDOM",L"S-RANDOM",L"H-RANDOM",L"ALL-SCR",L"R-RANDOM",L"SPIRAL",L"CROSS",L"RANDOM-EX",L"S-RANDOM-EX",L"ADAPTIVE RANDOM"});
        case 64: return pick(laneOption2P,{L"OFF",L"MIRROR",L"RANDOM",L"S-RANDOM",L"H-RANDOM",L"ALL-SCR",L"R-RANDOM",L"SPIRAL",L"CROSS",L"RANDOM-EX",L"S-RANDOM-EX",L"ADAPTIVE RANDOM"});
        case 65: case 66: return pick(gaugeCell,{L"NORMAL",L"HARD",L"DEATH",L"EASY",L"P-ATTACK",L"G-ATTACK"});
        case 67: return autoScratch?L"AUTO SCRATCH":L"OFF";   // 1P assist
        case 68: return autoScratch2P?L"AUTO SCRATCH":L"OFF"; // 2P assist
        case 71: return scoreGraph?L"ON":L"OFF";
        case 73: return laneCover>0?L"ON":L"OFF";
        case 75: return bgaExtended?L"EXTEND":L"NORMAL";
        case 76: return !bgaEnabled?L"OFF":bgaAutoOnly?L"AUTOPLAY ONLY":L"ON";
        case 79: return pick(screenMode,{L"WINDOW",L"BORDERLESS",L"FULLSCREEN"});
        case 80: return pick(autoJudge,{L"OFF",L"SUGGEST",L"REALTIME"});
        case 81: return L"4 SLOTS"; // Replay saving is fixed: best score, latest, fewest misses and longest combo.
        case 84: return pick(laneOptionState(),{L"OFF",L"HIDDEN",L"SUDDEN",L"HID+SUD",L"LIFT",L"SUD+LIFT"});
        case 74: return pick(hiSpeedFix,{L"OFF",L"START BPM",L"MAX BPM",L"MAIN BPM",L"MIN BPM",L"CONSTANT"});
        case 69: return dpOption==2?L"BATTLE":dpOption==3?L"L-ASSIST":dpOption==4?L"G-BATTLE":L"OFF";
        case 70: return dpOption==1?L"FLIP":L"OFF";
    }
    // Ghost and the rest: Soluthm has none of them.
    return isOptionText(ref)?L"OFF":L"";
}

std::wstring SelectFrame::text(int ref) const {
    if(isKeyConfigText(ref))return bindTexts[static_cast<std::size_t>(ref-40)];
    if(ref>=10&&ref<=16)return song.songText[static_cast<std::size_t>(ref-10)];
    if(isTagText(ref)) {
        // LR2 order: 20 title, 21 subtitle, 22 full title, 23 genre, 24 artist, 25 subartist.
        if(ref<=25)return song.songText[static_cast<std::size_t>(ref-20)];
        if(ref==27)return songSelected?levelText:L"";
        if(ref==28) {
            constexpr const wchar_t* names[]{L"BEGINNER",L"NORMAL",L"HYPER",L"ANOTHER",L"INSANE"};
            return songSelected&&difficulty>=1&&difficulty<=5?names[difficulty-1]:L"";
        }
        if(ref==170)return courseRow?song.songText[0]:L"";
        return L""; // 26 search tags and 29 insane level: Soluthm keeps neither.
    }
    if(isSkinText(ref)) {
        if(ref==50)return skinTitle;
        if(ref==51)return skinMaker;
        return (ref<110?skinRowNames:skinRowValues)[static_cast<std::size_t>(ref%10)];
    }
    return optionText(ref);
}

std::optional<int> SelectFrame::settingNumber(int id) const noexcept {
    // 11 is the 2P hi-speed; Soluthm's note speed is shared by both sides.
    if(id==10||id==11)return static_cast<int>(std::lround(hiSpeed*100));
    if(id==12)return judgeTiming;
    if(id==13)return targetRate;
    return std::nullopt;
}

std::optional<float> SelectFrame::graph(int type) const noexcept {
    int value=-1;
    // 47: the best EX score's share of the maximum.
    if(type==47)return songSelected&&record.exScore&&record.noteCount>0?
        std::clamp(float(*record.exScore)/(2.f*float(record.noteCount)),0.f,1.f):0.f;
    if(type==3)value=level;
    else if(type>=5&&type<=9)value=folderLevels[static_cast<std::size_t>(type-5)];
    else return std::nullopt;
    if(!songSelected||value<=0)return 0.f;
    return float(std::min(value,levelLimit()))/float(levelLimit());
}

std::optional<int> PlayFrame::number(int id) const noexcept {
    if(IrRankingView::isLr2ResultNumber(id))return result&&ir?ir->lr2Number(id):std::nullopt;
    if(id>=21&&id<=26) {
        const std::time_t now=std::time(nullptr);
        std::tm local{};
        if(localtime_s(&local,&now))return std::nullopt;
        const int parts[]{local.tm_year+1900,local.tm_mon+1,local.tm_mday,local.tm_hour,local.tm_min,local.tm_sec};
        return parts[id-21];
    }
    if(id>=45&&id<=49) {
        const int level=folderLevels[static_cast<std::size_t>(id-45)];
        return level>=0?std::optional(level):std::nullopt;
    }
    if(id>=250&&id<=259) {
        const int level=courseLevels[static_cast<std::size_t>(id-250)];
        return result&&level>=0?std::optional(level):std::nullopt;
    }
    if(id==11&&versus())return number(10); // the 2P hi-speed: one speed serves both sides
    // A battle screen's two panels: 100-114 are the 1P side's numbers and 120-134 the 2P side's.
    if(versus()&&((id>=100&&id<=114)||(id>=120&&id<=134))) {
        const int index=id>=120?1:0;
        const auto& side=sides[index];
        const auto& other=sides[1-index];
        const int rate=side.noteCount?static_cast<int>(10000LL*side.exScore/(2LL*side.noteCount)):0;
        switch(id-(index?120:100)) {
            case 0: return side.points;
            case 1: return side.exScore;
            case 2: return rate/100;
            case 3: return rate%100;
            case 4: return side.combo;
            case 5: return side.maxCombo;
            case 6: return side.noteCount;
            case 7: return static_cast<int>(gaugeOf(index)/2)*2;
            case 8: return side.exScore-other.exScore;
            case 9: {
                if(side.noteCount<=0)return std::nullopt;
                const long long maximum=2LL*side.noteCount;
                const long long next=std::clamp(9LL*side.exScore/maximum+1,2LL,9LL);
                return static_cast<int>(side.exScore-(next*maximum+8)/9);
            }
            case 10: case 11: case 12: case 13: return side.judgementCounts[static_cast<std::size_t>(id-(index?130:110))];
            case 14: return side.judgementCounts[4]+side.emptyPoors;
        }
    }
    if(!result) {
        // MY BEST and the target are final scores; the differences compare with where each stands at this
        // point of the song, as there is no ghost.
        const auto ahead=[this](int score){return exScore-static_cast<int>(std::lround(score*judgedShare()));};
        switch(id) {
            case 12: return judgeTiming;
            // The record's best EX rate, as the select screen's 73.
            case 73: return bestExScore&&noteCount>0?std::optional(static_cast<int>(100LL*(*bestExScore)/(2LL*noteCount))):std::nullopt;
            case 302: return greenNumber;
            case 303: return whiteNumber;
            // Neither early nor late shows nothing.
            case 210: case 211: return fastSlow[id-210]?std::optional(fastSlow[id-210]):std::nullopt;
            case 77: return playCount;
            case 80: case 81: case 82: case 83: case 84:
                return recordJudgements?std::optional((*recordJudgements)[static_cast<std::size_t>(id-80)]):std::nullopt;
            case 96: return playLevel>=0?std::optional(playLevel):std::nullopt;
            case 121: return targetExScore;
            case 150: return bestExScore.value_or(0);
            case 152: return ahead(bestExScore.value_or(0));
            case 153: return ahead(targetExScore);
            case 165: return static_cast<int>(std::clamp(loadProgress,0.f,1.f)*100);
        }
    }
    if(id==212)return fastCount;
    if(id==214)return slowCount;
    if(id==216)return judgementCounts[3]+judgementCounts[4]; // BAD and POOR break the combo.
    // An EX score's share of the maximum in hundredths of a percent.
    const auto exRate=[this](int score){return noteCount?static_cast<int>(10000LL*score/(2LL*noteCount)):0;};
    switch(id) {
        // Result only, named as in Lunatic Vibes F (number.h). 73 is this play's rate: 20th tricoro puts it
        // beside this play's EX score (71) as 達成率.
        case 73: return result?std::optional(exRate(exScore)/100):std::nullopt;
        case 153: return result?std::optional(exScore-targetExScore):std::nullopt;
        // 109 is play's "difference to the next rank", reckoned like the result's 154.
        case 109: case 154: {
            if(noteCount<=0)return std::nullopt;
            // Points from the next rank's border: negative below it, and from the maximum (MAX) at AAA.
            // The border is the first score that reaches the rank, so it rounds up.
            const long long maximum=2LL*noteCount;
            const long long next=std::clamp(9LL*exScore/maximum+1,2LL,9LL);
            return static_cast<int>(exScore-(next*maximum+8)/9);
        }
        // The best rate before this play (155/156 and 183/184) and the target's rate (157/158).
        case 155: case 183: return result&&bestExScore?std::optional(exRate(*bestExScore)/100):std::nullopt;
        case 156: case 184: return result&&bestExScore?std::optional(exRate(*bestExScore)%100):std::nullopt;
        case 157: return result?std::optional(exRate(targetExScore)/100):std::nullopt;
        case 158: return result?std::optional(exRate(targetExScore)%100):std::nullopt;
        // This play's misses (177) against the lowest before it (176).
        case 178: return result&&bestMissCount?std::optional(judgementCounts[3]+judgementCounts[4]+emptyPoors-*bestMissCount):std::nullopt;
        case 76: case 177: return judgementCounts[3]+judgementCounts[4]+emptyPoors;
        case 120: return result?bestPoints:std::nullopt;
        // 121-123 the target score and its rate (beatoraja NUMBER_TARGET_SCORE), as on the play screen.
        case 121: return result?std::optional(targetExScore):std::nullopt;
        case 122: case 123: {
            if(!result)return std::nullopt;
            const int rate=exRate(targetExScore);
            return id==122?rate/100:rate%100;
        }
        case 125: return result&&bestMaxCombo>=0?std::optional(bestMaxCombo):std::nullopt;
        case 126: return result&&bestMaxCombo>=0?std::optional(noteCount):std::nullopt;
        case 130: case 131: case 132: case 133: case 134:
            return result&&bestJudgements?std::optional((*bestJudgements)[static_cast<std::size_t>(id-130)]):std::nullopt;
        case 176: return result?bestMissCount:std::nullopt;
        case 115: case 116: {
            const int rate=noteCount?static_cast<int>(10000LL*exScore/(2LL*noteCount)):0;
            return id==115?rate/100:rate%100;
        }
        case 150: case 170: return result?bestExScore:std::nullopt;
        case 152: case 172:
            if(result&&bestExScore)return exScore-*bestExScore;
            return std::nullopt;
        case 171: return exScore;
        // The target score, and how far the score so far is ahead of the target's pace.
        case 151: return targetExScore;
        case 108: return exScore-static_cast<int>(std::lround(targetExScore*judgedShare()));
        case 173: return bestMaxCombo;
        case 174: return maxCombo;
        case 175: return maxCombo-std::max(0,bestMaxCombo);
        case 10: return static_cast<int>(hiSpeed*100+.5);
        case 14: return laneCover*10;
        case 90: return static_cast<int>(maxBpm+.5);
        case 91: return static_cast<int>(minBpm+.5);
        case 71: case 101: return exScore;
        case 72: return noteCount*2;
        case 100: return points;
        case 102: case 103: {
            const int rate=noteCount?static_cast<int>(10000LL*exScore/(2LL*noteCount)):0;
            return id==102?rate/100:rate%100;
        }
        case 104: return combo;
        case 75: case 105: return maxCombo;
        case 74: case 106: return noteCount;
        case 107: return static_cast<int>(gauge/2)*2;
        case 110: case 111: case 112: case 113: return judgementCounts[id-110];
        case 114: return judgementCounts[4]+emptyPoors;
        case 160: return static_cast<int>(bpm+.5);
        case 161: return static_cast<int>(elapsed)/60;
        case 162: return static_cast<int>(elapsed)%60;
        case 163: return static_cast<int>(remaining)/60;
        case 164: return static_cast<int>(remaining)%60;
    }
    return std::nullopt;
}

namespace {
// LR2 blends: 0 and 1 alpha, 2 add, 3 subtract, 4 multiply, 9 and 10 invert what is under the sprite.
constexpr bool supportedBlend(int blend) noexcept {return (blend>=0&&blend<=4)||blend==9||blend==10;}
// As Lunatic Vibes F reads the others: 5 and 6 (LR2's XOR) add, 11 multiplies, and anything else draws as
// plain alpha, so a mistyped column does not lose the layer.
constexpr int drawnBlend(int blend) noexcept {return supportedBlend(blend)?blend:blend==5||blend==6?2:blend==11?4:1;}
}
bool PreviewScene::load(const Document& document,std::vector<Diagnostic>& diagnostics,bool play,const ScreenData* screen) {
    auto next=std::make_unique<Impl>();
    next->stretch=impl_->stretch;
    if(screen)next->screen=*screen;
    const bool decide=document.header.type==static_cast<int>(ScreenType::Decide);
    const bool resultScreen=isResultScreen(document.header.type);
    next->resultScreen=resultScreen;
    next->decideScreen=decide;
    // Decide #IGNOREINPUT: until then only Esc counts, so a key cannot skip the screen either.
    int ignoreInputMilliseconds{};
    for(const auto& command:document.commands) {
        if(command.enabled&&play&&command.name=="FLIPRESULT")next->flipsResult=true;
        if(command.enabled&&play&&command.name=="NOBGA")next->disablesBga=true;
        if(!command.enabled||command.fields.size()<2)continue;
        int* duration=nullptr;
        int limit=30000;
        if((decide||resultScreen)&&command.name=="SCENETIME")duration=&next->sceneMilliseconds;
        else if((decide||resultScreen||play||isSelectScreen(document.header.type))&&command.name=="STARTINPUT") {
            duration=&next->startInputMilliseconds;
            // Result: when the score update shows and how long it stays before a key leaves. Empty is 0.
            for(std::size_t field=2;resultScreen&&field<=3&&field<command.fields.size();++field) {
                const auto& text=command.fields[field];
                if(text.empty())continue;
                int value{};
                const auto [end,error]=std::from_chars(text.data(),text.data()+text.size(),value);
                if(error==std::errc{}&&end==text.data()+text.size()&&value>=0&&value<=limit)
                    (field==2?next->resultRankMilliseconds:next->resultUpdateMilliseconds)=value;
                else diagnostics.push_back({command.source,command.line,"Invalid STARTINPUT duration",false});
            }
        }
        else if(command.name=="FADEOUT"&&(play||resultScreen||decide||isSelectScreen(document.header.type))) {
            duration=&next->fadeoutMilliseconds;limit=10000;
        }
        else if(play&&command.name=="CLOSE") {duration=&next->closeMilliseconds;limit=10000;}
        else if(decide&&command.name=="SKIP")duration=&next->skipMilliseconds;
        else if(decide&&command.name=="IGNOREINPUT") {duration=&ignoreInputMilliseconds;limit=600000;}
        else if(play&&command.name=="LOADSTART")duration=&next->loadStartMilliseconds;
        else if(play&&command.name=="LOADEND")duration=&next->loadEndMilliseconds;
        else if(play&&command.name=="PLAYSTART")duration=&next->playStartMilliseconds;
        else if(play&&command.name=="SCRATCHSIDE") {
            // 1P and 2P scratch side: 0 left, 1 right. Empty fields keep the left side.
            for(std::size_t player=0;player<2&&player+1<command.fields.size();++player) {
                const auto& field=command.fields[player+1];
                if(field.empty())continue;
                int value{};
                const auto [end,error]=std::from_chars(field.data(),field.data()+field.size(),value);
                if(error==std::errc{}&&end==field.data()+field.size()&&(value==0||value==1))next->scratchSide[player]=value;
                else diagnostics.push_back({command.source,command.line,"Invalid SCRATCHSIDE value",false});
            }
            continue;
        }
        if(!duration)continue;
        const auto& field=command.fields[1];
        int value{};
        const auto [end,error]=std::from_chars(field.data(),field.data()+field.size(),value);
        if(error==std::errc{}&&end==field.data()+field.size()&&value>=0&&value<=limit)*duration=value;
        else diagnostics.push_back({command.source,command.line,"Invalid "+command.name+" duration",false});
    }
    next->startInputMilliseconds=std::max(next->startInputMilliseconds,ignoreInputMilliseconds);
    next->width=document.header.width;
    next->height=document.header.height;
    if(!next->width||!next->height)return false;
    auto model=imageModel(document,&diagnostics,play);
    if(!model)return false;
    const auto warn=[&](const Diagnostic& location,std::string message) {
        diagnostics.push_back({location.source,location.line,std::move(message),false});
    };
    ComPtr<IWICImagingFactory> factory;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))) {
        diagnostics.push_back({{},0,"Cannot initialize WIC image decoder",true});
        return false;
    }
    const skin::Limits limits=sceneImageLimits();
    const skin::Limits chartLimits;
    std::uint64_t encodedBytes=0, decodedBytes=0;
    // A failed image still owns its index. Cache failures as well as successful decodes.
    struct CachedImage {
        std::optional<std::size_t> first;
        std::map<ColorKey,std::size_t> keyed;
    };
    std::map<std::pair<std::filesystem::path,bool>,CachedImage> paths;
    struct Slot {bool visited{}; std::optional<std::size_t> image;};
    const auto stageIndex=model->images.size();
    const bool select=isSelectScreen(document.header.type);
    const bool skinSelect=document.header.type==static_cast<int>(ScreenType::SkinSelect);
    const bool keyConfig=document.header.type==static_cast<int>(ScreenType::KeyConfig);
    // The picture a select screen is handed: the song's banner (102), or on a skin select the skin's preview (105).
    const int bannerIndex=skinSelect?105:102;
    next->bannerIndex=bannerIndex;
    if(select) {
        next->barCenter=model->barCenter;
        next->firstClickable=model->firstClickable;
        next->lastClickable=model->lastClickable;
        next->barPositions=model->selectBarPositions;
    }
    // Pictures 100 (#STAGEFILE) and 101 (#BACKBMP) come from the chart, in slots after the skin's own.
    std::optional<std::size_t> stageSlot,backSlot;
    if(screen&&!screen->stageImage.empty()){stageSlot=model->images.size();model->images.push_back({"Stage image",{}, {}});}
    if(screen&&!screen->backImage.empty()){backSlot=model->images.size();model->images.push_back({"Back image",{}, {}});}
    std::vector<Slot> slots(model->images.size());
    auto loadImage=[&](std::size_t index)->std::optional<std::size_t> {
        auto& slot=slots[index];
        if(slot.visited)return slot.image;
        slot.visited=true;
        const auto& [name,location,key]=model->images[index];
        try {
            const bool stage=index>=stageIndex;
            const auto& imageLimits=stage?chartLimits:limits;
            const auto path=stage?(index==stageSlot?screen->stageImage:screen->backImage):
                resolveWildcardAsset(document.root,location.source,name,document.header.files);
            auto [entry,inserted]=paths.try_emplace(std::pair{path,stage});
            auto& cached=entry->second;
            const auto checkBudget=[&](std::uint64_t size) {
                if(next->images.size()>=limits.files)throw std::runtime_error("Image count limit exceeded");
                if(size>limits.totalDecodedImageBytes-decodedBytes)
                    throw std::runtime_error("Decoded image budget exceeded");
            };
            if(inserted) {
                auto extension=path.extension().wstring();
                for(auto& c:extension)if(c>=L'A'&&c<=L'Z')c+=L'a'-L'A';
                const bool movie=extension==L".mpg"||extension==L".mpeg"||extension==L".m1v"||extension==L".avi"||
                    extension==L".wmv"||extension==L".mp4"||extension==L".m4v"||extension==L".webm";
                if(movie&&!stage) {
                    // The first frame decides the size and is drawn until the decoder thread has the next one.
                    // The game starts Media Foundation at launch; tools and thumbnail workers may not have.
                    // MFStartup is reference counted, so one extra start for the process is harmless.
                    static const bool mediaFoundation=SUCCEEDED(MFStartup(MF_VERSION,MFSTARTUP_LITE));
                    (void)mediaFoundation;
                    const HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
                    VideoBga first;
                    const bool decoded=first.open(path)&&(first.update(0,true),first.ready());
                    if(SUCCEEDED(com))CoUninitialize();
                    if(!decoded)throw std::runtime_error("Cannot decode the movie (Media Foundation or MPEG-1)");
                    const auto width=static_cast<unsigned>(first.width()),height=static_cast<unsigned>(first.height());
                    checkBudget(std::uint64_t(width)*height*4);
                    Bytes pixels(std::size_t(width)*height*4);
                    std::memcpy(pixels.data(),first.pixels().data(),pixels.size());
                    auto video=std::make_shared<AsyncVideoBga>();
                    video->open(path,int(width),int(height),true);
                    cached.first=next->images.size();
                    next->movies.push_back(*cached.first);
                    next->images.push_back({width,height,std::move(pixels),{},std::move(video)});
                    decodedBytes+=next->images.back().pixels.size();
                    slot.image=cached.first;
                    return slot.image;
                }
                if(extension!=L".png"&&extension!=L".jpg"&&extension!=L".jpeg"&&extension!=L".bmp"&&extension!=L".dds"&&extension!=L".tga")
                    throw std::runtime_error("Unsupported image format (expected PNG, JPEG, BMP, DDS, TGA or a movie)");
                std::error_code ec;
                const auto size=std::filesystem::file_size(path,ec);
                if(ec||size==0||size>imageLimits.fileBytes||size>limits.totalBytes-encodedBytes)
                    throw std::runtime_error("Image file is empty, unreadable or exceeds byte limits");
                checkBudget(0);
                auto bytes=std::make_shared<Bytes>(static_cast<std::size_t>(size));
                std::ifstream input(path,std::ios::binary);
                if(!input.read(reinterpret_cast<char*>(bytes->data()),static_cast<std::streamsize>(size)))
                    throw std::runtime_error("Cannot read image bytes");
                encodedBytes+=size;
                SkinResource resource;
                resource.path=detail::utf8(path.stem().wstring()+extension);
                resource.bytes=std::move(bytes);
                Bytes pixels;
                bool hasAlpha=true;
                if(extension==L".dds")pixels=decodeDds(factory.Get(),resource,imageLimits,limits.totalDecodedImageBytes-decodedBytes);
                else if(extension==L".tga")pixels=decodeTga(resource,imageLimits,limits.totalDecodedImageBytes-decodedBytes,hasAlpha);
                else {
                    detail::imageInfo(resource,imageLimits,true);
                    checkBudget(std::uint64_t(resource.width)*resource.height*4);
                    pixels=detail::decodeImage(factory.Get(),resource,&hasAlpha);
                }
                if(stage)hasAlpha=true;
                if(!hasAlpha)applyColorKey(pixels,key);
                const auto imageIndex=next->images.size();
                if(!hasAlpha)cached.keyed.emplace(key,imageIndex);
                next->images.push_back({resource.width,resource.height,std::move(pixels),{}});
                decodedBytes+=next->images.back().pixels.size();
                cached.first=imageIndex;
            }
            if(!cached.first)return std::nullopt;
            if(cached.keyed.empty())slot.image=cached.first;
            else if(const auto variant=cached.keyed.find(key);variant!=cached.keyed.end())slot.image=variant->second;
            else {
                const auto& [previous,baseIndex]=*cached.keyed.begin();
                const auto& base=next->images[baseIndex];
                checkBudget(base.pixels.size());
                auto pixels=base.pixels;
                applyColorKey(pixels,key,&previous);
                const auto imageIndex=next->images.size();
                next->images.push_back({base.width,base.height,std::move(pixels),{}});
                decodedBytes+=next->images.back().pixels.size();
                cached.keyed.emplace(key,imageIndex);
                slot.image=imageIndex;
            }
        } catch(const detail::Failure& error) {
            warn(location,"IMAGE "+std::to_string(index)+" ("+name+"): "+error.error.message);
        } catch(const std::exception& error) {
            warn(location,"IMAGE "+std::to_string(index)+" ("+name+"): "+error.what());
        }
        return slot.image;
    };

    std::optional<std::size_t> solidImages[2];
    ComPtr<IDWriteFactory> textFactory;
    ComPtr<IDWriteFontCollection> systemFonts;
    // A #FONT declaration picks the face and weight: its first installed face, else Segoe UI.
    const auto makeTextFormat=[&](DWRITE_TEXT_ALIGNMENT align,const SystemFontDeclaration* declared=nullptr) {
        ComPtr<IDWriteTextFormat> format;
        if(!textFactory&&FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
                    reinterpret_cast<IUnknown**>(textFactory.GetAddressOf()))))return format;
        std::wstring face=L"Segoe UI";
        auto weight=DWRITE_FONT_WEIGHT_NORMAL;
        if(declared) {
            if(!systemFonts)textFactory->GetSystemFontCollection(&systemFonts);
            for(const auto& name:declared->faces) {
                const int n=MultiByteToWideChar(CP_UTF8,0,name.data(),int(name.size()),nullptr,0);
                if(n<=0)continue;
                std::wstring candidate(std::size_t(n),L'\0');
                MultiByteToWideChar(CP_UTF8,0,name.data(),int(name.size()),candidate.data(),n);
                UINT32 at{};BOOL exists=FALSE;
                if(systemFonts&&SUCCEEDED(systemFonts->FindFamilyName(candidate.c_str(),&at,&exists))&&exists){face=candidate;break;}
            }
            // DX Library thickness 0-9; -1 is its default (6).
            const int thickness=declared->thickness<0?6:std::clamp(declared->thickness,0,9);
            weight=static_cast<DWRITE_FONT_WEIGHT>(std::clamp(thickness*100,100,900));
            if(thickness==6)weight=DWRITE_FONT_WEIGHT_NORMAL;
        }
        if(SUCCEEDED(textFactory->CreateTextFormat(face.c_str(),nullptr,weight,
            DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,32.f,L"",&format))) {
            format->SetTextAlignment(align);
            format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
        return format;
    };
    // Fonts are read only when a text object uses them: a title font archive is several megabytes.
    next->fonts.resize(model->fonts.size());
    std::vector<bool> fontTried(model->fonts.size());
    const auto useFont=[&](int index) {
        if(index<0||static_cast<std::size_t>(index)>=model->fonts.size())return -1;
        const auto slot=static_cast<std::size_t>(index);
        if(!fontTried[slot]) {
            fontTried[slot]=true;
            const auto& declaration=model->fonts[slot];
            if(auto font=loadFont(document.root,declaration.location.source,declaration.path))
                next->fonts[slot]=Impl::LoadedFont{std::move(*font),{},{},{}};
            else warn(declaration.location,"LR2FONT unavailable; using the system font: "+declaration.path);
        }
        return next->fonts[slot]?index:-1;
    };
    // What a play screen can show is asked of a frame of its own kind: a battle screen has 2P values and
    // timers that the other screens lack.
    PlayFrame probe;
    probe.battle=isBattleScreen(document.header.type);
    for(auto& side:probe.sides)side.noteCount=1;
    const auto playClock=[&](int timer) {
        return usesPlayClock(timer)||(probe.battle&&(timer==43||timer==45||timer==49||timer==144));
    };
    for(std::size_t order=0;order<model->sources.size();++order) {
        auto& source=model->sources[order];
        if(model->noteOrder==order)next->noteOrder=next->layers.size();
        if(model->barOrder==order)next->barOrder=next->layers.size();
        const auto& location=source.location;
        const int index=source.values[1];
        const bool bga=source.kind==LayerKind::Bga;
        const bool solid=index==110||index==111;
        const bool text=source.kind==LayerKind::Text;
        const bool body=source.kind==LayerKind::BarBody;
        const bool lamp=source.kind==LayerKind::BarLamp;
        const bool banner=select&&source.kind==LayerKind::Image&&index==bannerIndex;
        const bool stage=!select&&source.kind==LayerKind::Image&&(index==100||index==101);
        const auto chartSlot=index==100?stageSlot:backSlot;
        if(stage&&!chartSlot)continue; // A chart without that picture shows nothing there.
        // No picture: an empty rectangle, or a 1-pixel placeholder too small for its cells.
        const bool transparent=select&&source.kind==LayerKind::Button&&(source.values[4]==0||source.values[5]==0||
            (source.values[4]==1&&source.values[6]>1)||(source.values[5]==1&&source.values[7]>1));
        if(source.destinations.empty()&&!body) {warn(location,"SRC_IMAGE has no valid DST_IMAGE"); continue;}
        if(source.kind==LayerKind::BarGraph&&!(select&&SelectFrame{}.graph(source.parameters[0]))&&
           !(play&&probe.graph(source.parameters[0]))) {
            warn(location,"Unsupported bar graph: "+std::to_string(source.parameters[0]));continue;
        }
        // Play number 65 is the effector, which Soluthm lacks: it stays blank.
        if(source.kind==LayerKind::Number&&play&&source.parameters[0]==65)continue;
        const bool playScreenNumber=play&&(playOnlyNumber(source.parameters[0])||selectFolderNumber(source.parameters[0]));
        if(source.kind==LayerKind::Number&&!playScreenNumber&&!(decide&&selectFolderNumber(source.parameters[0]))&&
           !(select&&(source.parameters[0]==96||selectSystemNumber(source.parameters[0])||
                                                      SelectFrame::isSettingNumber(source.parameters[0])||
                                                      selectFolderNumber(source.parameters[0])||
                                                      SelectFrame::isRecordNumber(source.parameters[0])||
                                                      SelectFrame::isTotalNumber(source.parameters[0])||
                                                      IrRankingView::isLr2SelectNumber(source.parameters[0])||
                                                      selectCourseNumber(source.parameters[0])))&&
           !(resultScreen&&(resultExComparison(source.parameters[0])||resultTargetNumber(source.parameters[0])||
                            resultOnlyNumber(source.parameters[0])||playCountNumber(source.parameters[0])||
                            IrRankingView::isLr2ResultNumber(source.parameters[0])))&&
           !(!playOnlyNumber(source.parameters[0])&&probe.number(source.parameters[0]))) {
            warn(location,"Unsupported number reference: "+std::to_string(source.parameters[0]));continue;
        }
        if(source.kind==LayerKind::Button) {
            const int id=source.parameters[0];
            if(select?!(selectButton(id)&&(keyConfig||!SelectFrame::isKeyConfigButton(id))):!((play||resultScreen)&&probe.buttonState(id))) {
                warn(location,std::string(select?"Unsupported select button: ":"Unsupported play button: ")+std::to_string(id));continue;
            }
        }
        if(source.kind==LayerKind::Slider) {
            const int id=source.parameters[2];
            // In play the hi-speed (2), the 1P/2P lane cover (4/5) and the song position (6) move a slider.
            if(play?id!=2&&id!=6&&id!=4&&id!=5:id!=1&&!selectVolumeSlider(id)&&!selectEqualizerSlider(id)&&!selectEffectSlider(id)&&id!=selectPitchSlider&&id!=selectSkinSlider) {
                warn(location,std::string(play?"Unsupported play slider: ":"Unsupported select slider: ")+std::to_string(id));continue;
            }
        }
        if(!bga&&!solid&&!transparent&&!text&&!stage&&!banner&&(index<0||index>=100||std::size_t(index)>=source.imageCount)) {
            warn(location,"Unsupported or undeclared SRC_IMAGE index: "+std::to_string(index)); continue;
        }
        if(!supportedBlend(source.blend)) {
            if(source.blend!=5&&source.blend!=6&&source.blend!=11)
                warn(location,"Unsupported DST_IMAGE blend drawn as alpha: "+std::to_string(source.blend));
            source.blend=drawnBlend(source.blend);
        }
        if(!(play?playClock(source.timer):usesPreviewClock(source.timer))&&
           !(select&&selectTimer(source.timer))&&!(resultScreen&&resultTimer(source.timer))&&!(decide&&decideTimer(source.timer))) {
            warn(location,"Unsupported destination timer: "+std::to_string(source.timer)); continue;
        }
        bool visible=true;
        for(const int condition:source.conditions) {
            if(!condition)continue;
            if(condition==std::numeric_limits<int>::min()) {visible=false; break;}
            if(resultScreen&&IrRankingView::isOption(std::abs(condition)))continue; // decided as the screen draws
            if(select&&SelectFrame{}.option(std::abs(condition)).has_value())continue;
            if(play&&probe.option(std::abs(condition)).has_value())continue;
            const auto found=document.optionValues.find(std::abs(condition));
            if(found==document.optionValues.end()) {
                warn(location,"DST_IMAGE condition unavailable in preview: "+std::to_string(condition));
                visible=false;
            } else if(found->second!=(condition>0))visible=false;
        }
        if(!visible)continue;
        if(next->layers.size()>=limits.elements) {
            warn(location,"Preview image layer limit exceeded");
            break;
        }
        std::optional<std::size_t> image;
        if(text) {
            // FT titles its play screen with string 22, which Lunatic Vibes F names a full title; read it as 12.
            if(play&&source.values[2]==22)source.values[2]=12;
            const int ref=source.values[2];
            const bool named=!select&&screen&&((play&&ref==1&&!screen->targetName.empty())||screen->optionTexts.count(ref));
            if(!(named||(ref>=10&&ref<=16)||(select&&(SelectFrame::isOptionText(ref)||SelectFrame::isTagText(ref)||SelectFrame::isSkinText(ref)))||(keyConfig&&SelectFrame::isKeyConfigText(ref)))||
               (!select&&!named&&(!screen||screen->songText[ref-10].empty())))continue;
            const int font=useFont(source.values[1]);
            const int fontIndex=source.values[1];
            const auto* declared=font<0&&fontIndex>=0&&std::size_t(fontIndex)<model->systemFonts.size()?&model->systemFonts[std::size_t(fontIndex)]:nullptr;
            auto format=makeTextFormat(source.values[3]==1?DWRITE_TEXT_ALIGNMENT_CENTER:
                source.values[3]==2?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_LEADING,declared);
            if(!format)continue;
            next->layers.push_back({0,std::move(source),{0,0,1,1,1,1},{},std::move(format)});
            next->layers.back().font=font;
            continue;
        }
        if(source.kind==LayerKind::GaugeChart||source.kind==LayerKind::ScoreChart) {
            // A line drawn from the recorded gauge or score, as thick as the destination is wide.
            if(!resultScreen||source.parameters[0]<=0||source.parameters[1]<=0) {
                warn(location,"Unsupported result chart");continue;
            }
            // Its colour is the small SRC patch it points at: WMIX keeps the DST white and switches only that
            // picture for its normal (green), hard (red) and chart colour options. The line takes the patch's
            // centre pixel, and stays the DST colour without a usable picture.
            std::array<float,3> color{1.f,1.f,1.f};
            if(index>=0&&index<100&&std::size_t(index)<source.imageCount) {
                if(const auto loaded=loadImage(static_cast<std::size_t>(index))) {
                    const auto& picture=next->images[*loaded];
                    const long long x=source.values[2]+std::max(0,source.values[4])/2;
                    const long long y=source.values[3]+std::max(0,source.values[5])/2;
                    if(x>=0&&y>=0&&x<picture.width&&y<picture.height) {
                        // Premultiplied BGRA; a fully transparent pixel has no colour.
                        const auto* pixel=picture.pixels.data()+(static_cast<std::size_t>(y)*picture.width+static_cast<std::size_t>(x))*4;
                        if(pixel[3])color={std::min(1.f,float(pixel[2])/pixel[3]),std::min(1.f,float(pixel[1])/pixel[3]),
                                           std::min(1.f,float(pixel[0])/pixel[3])};
                    }
                }
            }
            next->layers.push_back({0,std::move(source),{0,0,1,1,1,1},{}});
            next->layers.back().chartColor=color;
            continue;
        }
        if(bga||banner) {
            if(bga)next->hasBga=true;
            next->layers.push_back({0,std::move(source),{0,0,1,1,1,1},{}});
            continue;
        }
        if(solid||transparent) {
            auto& slot=solidImages[transparent?1:index-110];
            if(!slot) {
                const BYTE gray=!transparent&&index==110?0:255;
                next->images.push_back({1,1,{gray,gray,gray,255},{}});
                slot=next->images.size()-1;
            }
            image=slot;
            source.values[8]=source.values[9]=0;
        } else image=loadImage(stage?*chartSlot:static_cast<std::size_t>(index));
        if(!image) {warn(location,"SRC_IMAGE refers to unavailable IMAGE "+std::to_string(index)); continue;}
        const auto& pixels=next->images[*image];
        const auto grid=solid||transparent?std::optional(ImageGrid{0,0,1,1,1,1}):
            imageGrid(source,static_cast<int>(pixels.width),static_cast<int>(pixels.height));
        if(!grid) {warn(location,"SRC_IMAGE rectangle or sprite grid exceeds image bounds"); continue;}
        if(!(play?playClock(source.values[9]):usesPreviewClock(source.values[9]))&&
           !(select&&selectTimer(source.values[9]))&&!(resultScreen&&resultTimer(source.values[9]))&&
           !(decide&&decideTimer(source.values[9]))) {
            warn(location,"SRC_IMAGE gameplay timer is inactive; showing its first sprite frame");
            source.values[8]=0;
        } else if(!play&&!select) {
            // Decide and result timers the screen really runs; any other (1, 40, 41) follows the scene clock.
            const auto screenTimer=[&](int timer){return timer<=0||(resultScreen&&resultTimer(timer))||(decide&&decideTimer(timer));};
            if(!screenTimer(source.timer)||!screenTimer(source.values[9]))warn(location,"Gameplay timer simulated with the preview clock");
        }
        if((body||lamp)&&source.values[0]>=0&&source.values[0]<10)
            (body?next->barBodies:next->barLamps)[source.values[0]]=next->layers.size();
        if(source.kind==LayerKind::BarLevel||source.kind==LayerKind::BarRank)
            (source.kind==LayerKind::BarLevel?next->barLevels:next->barRanks)[static_cast<std::size_t>(source.values[0])]=next->layers.size();
        if(source.kind==LayerKind::BarFlash)next->barFlashes.push_back(next->layers.size());
        if(play&&source.kind==LayerKind::Slider&&(source.parameters[2]==4||source.parameters[2]==5))next->hasLaneCover=true;
        if(source.kind==LayerKind::MouseCursor)next->hasMouseCursor=true;
        next->layers.push_back({*image,std::move(source),*grid,{}});
        next->layers.back().transparent=transparent;
    }
    if(select&&!skinSelect&&!keyConfig) {
        if(next->barCenter<0||!model->barOrder||
           (!next->barPositions[0][next->barCenter]&&!next->barPositions[1][next->barCenter])||
           !next->barBodies[0]) {
            diagnostics.push_back({{},0,"Missing required select bar body, center or destination",true});
            return false;
        }
        next->barText=makeTextFormat(DWRITE_TEXT_ALIGNMENT_LEADING);
        if(!next->barText)return false;
        if(SUCCEEDED(textFactory->CreateTextFormat(L"Segoe UI",nullptr,DWRITE_FONT_WEIGHT_BOLD,DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,32.f,L"",&next->buttonLabel))) {
            next->buttonLabel->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            next->buttonLabel->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            next->buttonLabel->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
        for(std::size_t type=0;type<model->barTitles.size();++type) {
            const auto& title=model->barTitles[type];
            if(!title.destination)continue;
            if(const int font=useFont(title.font);font>=0)next->barTitles[type]=Impl::BarTitleLayout{font,*title.destination};
        }
        ComPtr<IDWriteInlineObject> ellipsis;
        if(SUCCEEDED(textFactory->CreateEllipsisTrimmingSign(next->barText.Get(),&ellipsis))) {
            const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
            next->barText->SetTrimming(&trimming,ellipsis.Get());
        }
        if(model->barOrder==model->sources.size())next->barOrder=next->layers.size();
    }
    if(!model->noteOrder||model->noteOrder==model->sources.size())next->noteOrder=next->layers.size();
    next->outputLayerStart=next->noteOrder;
    if(play) {
        for(const auto& layer:next->layers) {
            if(layer.source.kind!=LayerKind::Bga)continue;
            for(const auto& key:layer.source.destinations) {
                const float width=std::abs(float(key[3])),height=std::abs(float(key[4]));
                if(width*height>next->bgaBoxWidth*next->bgaBoxHeight) {next->bgaBoxWidth=width;next->bgaBoxHeight=height;}
            }
        }
        // Only split the source-over suffix before the notes. Moving an early
        // layer on its own would put it above sprites that originally covered it.
        for(std::size_t i=next->noteOrder;i>0;--i) {
            const auto& source=next->layers[i-1].source;
            if(source.blend>1)break;
            if(source.kind==LayerKind::Bga||source.kind==LayerKind::Judge||source.kind==LayerKind::Combo)
                next->outputLayerStart=i-1;
        }
        for(std::size_t i=0;i<next->layers.size();++i) {
            const auto& source=next->layers[i].source;
            if(source.kind!=LayerKind::Bga)continue;
            if(i<next->outputLayerStart||source.blend>1) {
                next->outputBgaWidth=next->outputBgaHeight=0;
                break;
            }
            for(const auto& key:source.destinations) {
                const float width=float(key[3])+(source.offset?float((*source.offset)[2]):0.f);
                const float height=float(key[4])+(source.offset?float((*source.offset)[3]):0.f);
                next->outputBgaWidth=std::max(next->outputBgaWidth,std::abs(width));
                next->outputBgaHeight=std::max(next->outputBgaHeight,std::abs(height));
            }
        }
        const int type=document.header.type;
        std::array<PlayLane,16> lanes{};
        // Lanes the key mode lacks (5KEY's last two keys, 7KEY's 2P side) stay empty at the right edge.
        std::optional<PlayLane> edge;
        for(std::size_t lane=0;lane<lanes.size();++lane) {
            const int mapped=lr2Lane(type,static_cast<int>(lane));
            if(mapped<0)continue;
            const auto& dst=model->tapDestinations[static_cast<std::size_t>(mapped)];
            if(!dst||(*dst)[1]<0||(*dst)[2]<0||
                std::int64_t((*dst)[1])+(*dst)[3]>next->width||
                std::int64_t((*dst)[2])+(*dst)[4]>next->height) {
                diagnostics.push_back({{},0,"Missing or out-of-bounds DST_NOTE lane "+std::to_string(mapped),true});
                return false;
            }
            const auto& key=*dst;
            lanes[lane]={key[1],key[1]+key[3],key[2]+key[4],key[4]};
            next->usedLanes[lane]=true;
            if(!edge||lanes[lane].right>=edge->right)edge=lanes[lane];
        }
        if(!edge) {
            diagnostics.push_back({{},0,"Unsupported play screen type "+std::to_string(type),true});
            return false;
        }
        for(std::size_t lane=0;lane<lanes.size();++lane)
            if(!next->usedLanes[lane])lanes[lane]={edge->right,edge->right,edge->noteBottom,edge->noteHeight};
        next->lanes=lanes;
        next->playType=type;
        for(std::size_t lane=0;lane<lanes.size();++lane) {
          if(!next->usedLanes[lane])continue;
          const auto mapped=static_cast<std::size_t>(lr2Lane(type,static_cast<int>(lane)));
          for(std::size_t part=0;part<playNoteParts;++part) {
            // Autoplay parts are optional; a missing or unusable one falls back to the usual part.
            if(const auto& source=model->autoNoteSources[mapped][part];source&&source->values[1]>=0&&
               source->values[1]<100&&std::size_t(source->values[1])<source->imageCount) {
                if(const auto image=loadImage(static_cast<std::size_t>(source->values[1]))) {
                    const auto& asset=next->images[*image];
                    if(const auto grid=imageGrid(*source,int(asset.width),int(asset.height)))
                        next->autoNotes[lane][part]=Impl::Note{*image,*grid,source->values[8],source->values[9]};
                }
            }
            const auto& source=model->noteSources[mapped][part];
            if(!source&&part!=static_cast<std::size_t>(PlayNotePart::Tap))continue;
            std::optional<std::size_t> image;
            if(source&&source->values[1]>=0&&source->values[1]<100&&
                std::size_t(source->values[1])<source->imageCount)
                image=loadImage(static_cast<std::size_t>(source->values[1]));
            if(image) {
                const auto& asset=next->images[*image];
                if(const auto grid=imageGrid(*source,int(asset.width),int(asset.height))) {
                    next->notes[lane][part]=Impl::Note{*image,*grid,source->values[8],source->values[9]};
                    continue;
                }
            }
            warn(source?source->location:Diagnostic{},"Using native note for LR2 lane "+std::to_string(mapped));
          }
        }
    }
    if(next->layers.empty()&&!play) {
        diagnostics.push_back({{},0,"No supported IMAGE/SRC_IMAGE/DST_IMAGE layers were loaded",true});
        return false;
    }
    for(const auto* lanes:{&next->notes,&next->autoNotes})
        for(const auto& lane:*lanes)for(const auto& note:lane)
            if(note)next->images[note->image].usedByNotes=true;
    for(std::size_t index=0;index<next->layers.size();++index){
        const auto& source=next->layers[index].source;
        if((source.kind==LayerKind::Judge||source.kind==LayerKind::Combo)&&source.side>=0&&source.side<2)
            next->judgeLayers[source.side][source.kind==LayerKind::Combo][source.values[0]].push_back(index);
    }
    impl_=std::move(next);
    return true;
}

std::optional<std::array<PlayLane,16>> PreviewScene::playLanes(int width,int height) const noexcept {
    if(!impl_->lanes||width<=0||height<=0)return std::nullopt;
    auto lanes=*impl_->lanes;
    const auto viewport=skinViewport(width,height,impl_->width,impl_->height,impl_->stretch);
    const float sx=viewport.scale*viewport.stretchX,sy=viewport.scale*viewport.stretchY;
    const float dx=impl_->stretch?0.f:viewport.x,dy=impl_->stretch?0.f:viewport.y;
    for(std::size_t index=0;index<lanes.size();++index) {
        auto& lane=lanes[index];
        lane.left=int(std::lround(dx+lane.left*sx));
        lane.right=int(std::lround(dx+lane.right*sx));
        lane.noteBottom=int(std::lround(dy+lane.noteBottom*sy));
        lane.noteHeight=std::max(1,int(std::lround(lane.noteHeight*sy)));
        if(impl_->usedLanes[index]&&lane.right<=lane.left)return std::nullopt;
    }
    return lanes;
}

NoteSprite PreviewScene::noteSprite(int lane,double milliseconds,PlayNotePart part,double heldMilliseconds) const noexcept {
    const auto index=static_cast<std::size_t>(part);
    if(lane<0||lane>=16||index>=playNoteParts)return {};
    const auto& usual=impl_->notes[lane];
    const auto& automatic=impl_->autoNotes[lane];
    const bool useAuto=impl_->autoplay&&(automatic[index]||(part==PlayNotePart::HeldBody&&
        automatic[static_cast<std::size_t>(PlayNotePart::Body)]));
    const auto& parts=useAuto?automatic:usual;
    const auto& note=parts[index]||part!=PlayNotePart::HeldBody?parts[index]:parts[static_cast<std::size_t>(PlayNotePart::Body)];
    if(!note)return {};
    // Hold timers are 70 plus the LR2 lane (70-79 1P, 80-89 2P).
    const double elapsed=note->timer<=0?milliseconds:note->timer==70+lr2Lane(impl_->playType,lane)?heldMilliseconds:-1;
    const auto& grid=note->grid;
    const int count=grid.columns*grid.rows;
    const int frame=note->cycle>0&&elapsed>=0&&std::isfinite(elapsed)?
        std::min(count-1,int(std::fmod(elapsed,double(note->cycle))*count/note->cycle)):0;
    return {impl_->images[note->image].bitmap.Get(),float(grid.x+frame%grid.columns*grid.width),
        float(grid.y+frame/grid.columns*grid.height),float(grid.width),float(grid.height)};
}

void PreviewScene::setAutoplay(bool autoplay) noexcept {impl_->autoplay=autoplay;}
void PreviewScene::setResultIr(std::shared_ptr<const IrRankingView> ir) noexcept {
    if(impl_->resultScreen&&impl_->screen)impl_->screen->numbers.ir=std::move(ir);
}

void PreviewScene::releaseDevice() {
    impl_->controls.clear();
    for(auto& font:impl_->fonts)if(font){
        for(auto& entry:font->sheets)entry.second.bitmap.Reset();
        font->unusable.clear();
        font->tint.Reset();
    }
    impl_->bga.Reset();
    impl_->banner.Reset();
    impl_->bannerUploadFailed=false;
    impl_->textBrush.Reset();
    impl_->white.Reset();
    impl_->backdrop.Reset();
    impl_->outputBackdrop.Reset();
    impl_->blendCrop.Reset();
    impl_->placement.Reset();
    impl_->multiply.Reset();
    for(auto& layer:impl_->layers)layer.color.Reset();
    for(auto& image:impl_->images){image.bitmap.Reset();image.videoUploadPending=image.video!=nullptr;}
    impl_->spriteBatch.setTarget(nullptr);
    impl_->context.Reset();
}

int PreviewScene::selectCenter() const noexcept {return impl_->barCenter;}

void SelectControl::unrotate(float& px,float& py) const noexcept {
    px=(px-viewportOffsetX)/viewportScaleX;
    py=(py-viewportOffsetY)/viewportScaleY;
    const auto inverse=D2D1::Matrix3x2F::Rotation(-angle,D2D1::Point2F(pivotX,pivotY));
    const auto point=inverse.TransformPoint(D2D1::Point2F(px,py));
    px=point.x;
    py=point.y;
}

bool SelectControl::contains(float px,float py) const noexcept {
    unrotate(px,py);
    return px>=x+std::min(0.f,dx)&&px<x+width+std::max(0.f,dx)&&
           py>=y+std::min(0.f,dy)&&py<y+height+std::max(0.f,dy);
}

float SelectControl::sliderPosition(float px,float py) const noexcept {
    unrotate(px,py);
    const float position=dx!=0.f?(px-x-width*.5f)/dx:dy!=0.f?(py-y-height*.5f)/dy:0.f;
    return std::clamp(position,0.f,1.f);
}

bool SelectControl::increment(float px,float py) const noexcept {
    unrotate(px,py);
    // LR2's "plusonly" field: 1 always adds; 0 subtracts on the left half and adds on the right.
    if(clickMode>0)return true;
    if(clickMode<0)return py<y+height*.5f;
    return px>=x+width*.5f;
}

std::optional<SelectControl> PreviewScene::selectControlAt(float x,float y) const noexcept {
    if(impl_->controlScale)impl_->controlScale->toCanvas(x,y);
    const auto& clip=impl_->controlClip;
    if(x<clip.x||y<clip.y||x>=clip.x+clip.width||y>=clip.y+clip.height)return std::nullopt;
    for(auto it=impl_->controls.rbegin();it!=impl_->controls.rend();++it) {
        if(!it->contains(x,y))continue;
        auto control=*it;
        if(const auto& scale=impl_->controlScale) {
            const float sx=scale->outputWidth/scale->width, sy=scale->outputHeight/scale->height;
            control.viewportScaleX*=sx;
            control.viewportScaleY*=sy;
            control.viewportOffsetX=scale->x+control.viewportOffsetX*sx;
            control.viewportOffsetY=scale->y+control.viewportOffsetY*sy;
        }
        return control;
    }
    return std::nullopt;
}

std::optional<SelectBar> PreviewScene::fittedSelectBar(int slot,int width,int height) const noexcept {
    if(impl_->barCenter<0||slot<0||slot>=maxSelectBars||width<=0||height<=0)return std::nullopt;
    const auto& active=impl_->barPositions[slot==impl_->barCenter][slot];
    const auto& key=active?active:impl_->barPositions[slot!=impl_->barCenter][slot];
    if(!key||(*key)[3]<=0||(*key)[4]<=0)return std::nullopt;
    const float scale=std::min(float(width)/impl_->width,float(height)/impl_->height);
    return SelectBar{(width-impl_->width*scale)*.5f+(*key)[1]*scale,
        (height-impl_->height*scale)*.5f+(*key)[2]*scale,(*key)[3]*scale,(*key)[4]*scale,
        slot>=impl_->firstClickable&&slot<=impl_->lastClickable};
}

std::optional<SelectBar> PreviewScene::selectBar(int slot,int width,int height) const noexcept {
    auto bar=fittedSelectBar(slot,width,height);
    if(bar&&impl_->stretch) {
        const auto viewport=skinViewport(width,height,impl_->width,impl_->height,true);
        bar->x=(bar->x-viewport.x)*viewport.stretchX;
        bar->y=(bar->y-viewport.y)*viewport.stretchY;
        bar->width*=viewport.stretchX;
        bar->height*=viewport.stretchY;
    }
    return bar;
}

std::shared_ptr<const SelectBanner> PreviewScene::decodeSelectBanner(const std::filesystem::path& path) noexcept try {
    if(path.empty())return {};
    std::error_code error;
    const auto bytes=std::filesystem::file_size(path,error);
    if(error||!bytes||bytes>skin::Limits{}.fileBytes)return {};
    const auto initialized=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    if(FAILED(initialized)&&initialized!=RPC_E_CHANGED_MODE)return {};
    struct Apartment {HRESULT result;~Apartment(){if(SUCCEEDED(result))CoUninitialize();}} apartment{initialized};
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> pixels;
    UINT width{},height{};
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)))||
       FAILED(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder))||
       FAILED(decoder->GetFrame(0,&frame))||FAILED(frame->GetSize(&width,&height))||
       !width||!height||width>2048||height>2048||
       FAILED(factory->CreateFormatConverter(&pixels))||
       FAILED(pixels->Initialize(frame.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return {};
    auto image=std::make_shared<SelectBanner>();
    image->width=width;image->height=height;
    image->pixels.resize(std::size_t(width)*height*4);
    if(FAILED(pixels->CopyPixels(nullptr,width*4,static_cast<UINT>(image->pixels.size()),image->pixels.data())))return {};
    return image;
} catch(...) { return {}; }

bool PreviewScene::updateSelectBanner(std::shared_ptr<const SelectBanner> image) {
    if(image!=impl_->bannerImage){
        impl_->bannerImage=std::move(image);
        impl_->banner.Reset();
        impl_->bannerUploadFailed=false;
    }
    if(impl_->banner)return true;
    if(!impl_->context||!impl_->bannerImage||impl_->bannerUploadFailed)return false;
    const auto& banner=*impl_->bannerImage;
    FRAME_STAGE(Upload);frameprof::noteTexture(std::uint64_t(banner.width)*banner.height*4);
    const auto properties=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
    impl_->bannerUploadFailed=FAILED(impl_->context->CreateBitmap(D2D1::SizeU(banner.width,banner.height),
        banner.pixels.data(),banner.width*4,&properties,&impl_->banner));
    return !impl_->bannerUploadFailed;
}

ID2D1Bitmap* PreviewScene::updateBga(const std::uint32_t* pixels,int width,int height,std::uint64_t revision) {
    if(!impl_->context||!pixels||width<=0||height<=0)return nullptr;
    const auto size=D2D1::SizeU(width,height);
    if(impl_->bga) {
        const auto oldSize=impl_->bga->GetPixelSize();
        if(oldSize.width!=size.width||oldSize.height!=size.height)impl_->bga.Reset();
    }
    HRESULT result=S_OK;
    FRAME_STAGE(Upload);
    if(!impl_->bga||revision!=impl_->bgaRevision)frameprof::noteUpload(std::uint64_t(size.width)*size.height*4);
    if(!impl_->bga) {
        frameprof::noteTexture();
        result=impl_->context->CreateBitmap(size,pixels,size.width*4,
            D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE)),
            &impl_->bga);
    } else if(revision!=impl_->bgaRevision)
        result=impl_->bga->CopyFromMemory(nullptr,pixels,size.width*4);
    if(FAILED(result))return nullptr;
    impl_->bgaRevision=revision;
    return impl_->bga.Get();
}

bool PreviewScene::prepare(ID2D1DeviceContext* target) {
    if(!target)return false;
    if(impl_->context.Get()==target)return true;
    releaseDevice();
    FRAME_STAGE(Upload);
    const auto properties=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
    for(auto& image:impl_->images) {
        frameprof::noteTexture(std::uint64_t(image.width)*image.height*4);
        if(FAILED(target->CreateBitmap(D2D1::SizeU(image.width,image.height),image.pixels.data(),
                                      image.width*4,&properties,&image.bitmap))) {
            releaseDevice();
            return false;
        }
    }
    for(auto& layer:impl_->layers) {
        if(layer.source.kind==LayerKind::Bga||
           (impl_->barCenter>=0&&layer.source.kind==LayerKind::Image&&layer.source.values[1]==102)||
           layer.source.kind==LayerKind::BarBody)continue;
        if(layer.textFormat||layer.source.kind==LayerKind::GaugeChart||layer.source.kind==LayerKind::ScoreChart) {
            if(!impl_->textBrush&&FAILED(target->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White),&impl_->textBrush))) {
                releaseDevice();
                return false;
            }
            continue;
        }
        const bool colored=std::any_of(layer.source.destinations.begin(),layer.source.destinations.end(),
            [](const Destination& key){return key[7]!=255||key[8]!=255||key[9]!=255;});
        if(!colored&&layer.source.blend<=1)continue;
        if(FAILED(target->CreateEffect(CLSID_D2D1ColorMatrix,&layer.color)) ||
           FAILED(layer.color->SetValue(D2D1_COLORMATRIX_PROP_ALPHA_MODE,D2D1_COLORMATRIX_ALPHA_MODE_PREMULTIPLIED))) {
            releaseDevice();
            return false;
        }
        layer.color->SetInput(0,impl_->images[layer.image].bitmap.Get());
    }
    if(impl_->barText&&!impl_->textBrush&&
       FAILED(target->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White),&impl_->textBrush))) {
        releaseDevice();
        return false;
    }
    const bool blends=std::any_of(impl_->layers.begin(),impl_->layers.end(),[](const Impl::Layer& layer){return layer.source.blend>=3;});
    if(blends) {
        const std::uint32_t texel=0xffffffffu;
        const auto opaque=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
        if(FAILED(target->CreateBitmap(D2D1::SizeU(1,1),&texel,4,&opaque,&impl_->white))||
           FAILED(target->CreateEffect(CLSID_D2D1Crop,&impl_->blendCrop))||
           FAILED(target->CreateEffect(CLSID_D2D12DAffineTransform,&impl_->placement))||
           FAILED(target->CreateEffect(CLSID_D2D1Blend,&impl_->multiply))||
           FAILED(impl_->multiply->SetValue(D2D1_BLEND_PROP_MODE,D2D1_BLEND_MODE_MULTIPLY))) {
            releaseDevice();
            return false;
        }
        impl_->placement->SetInputEffect(0,impl_->blendCrop.Get());
        impl_->multiply->SetInputEffect(1,impl_->placement.Get());
    }
    impl_->context=target;
    impl_->spriteBatch.setTarget(target);
    return true;
}

std::optional<FrameScale> PreviewScene::upscale(UpscaleFilter filter,int width,int height) const noexcept {
    return frameScale(filter,impl_->width,impl_->height,width,height,impl_->stretch);
}

void PreviewScene::draw(ID2D1DeviceContext* target,double milliseconds,int width,int height,
                        const PlayFrame* play,DrawPass pass,const SelectFrame* select,const ScreenTimers& timers,
                        const FrameScale* upscale,bool inheritTargetTransform) const {
    if(select)impl_->controls.clear();
    if(!target||impl_->context.Get()!=target||width<=0||height<=0)return;
    FRAME_STAGE(Skin);
    using frameprof::Content;
    // Advance the movie clocks once. Layers upload on first draw; note sprites are submitted separately.
    if(pass==DrawPass::All||pass==DrawPass::BeforeNotes||pass==DrawPass::NativeBeforeNotes)
        for(const auto index:impl_->movies){
            if(frameprof::off(frameprof::Feature::Animation))break;
            auto& image=impl_->images[index];
            image.videoUploadPending|=image.video->update(std::max(0.,milliseconds)/1000.);
            if(image.usedByNotes)impl_->bitmapForDraw(image);
        }
    const auto begin=pass==DrawPass::AfterNotes?impl_->noteOrder:
        pass==DrawPass::OutputBeforeNotes?impl_->outputLayerStart:0;
    const auto end=pass==DrawPass::NativeBeforeNotes?impl_->outputLayerStart:
        pass==DrawPass::BeforeNotes||pass==DrawPass::OutputBeforeNotes?impl_->noteOrder:impl_->layers.size();
    if(begin==end&&!select)return;
    const auto viewport=skinViewport(width,height,impl_->width,impl_->height,impl_->stretch);
    const float scale=viewport.scale,w=viewport.width,h=viewport.height;
    const float offsetX=viewport.x,offsetY=viewport.y;
    const float translateX=impl_->stretch?viewport.translationX():0.f;
    const float translateY=impl_->stretch?viewport.translationY():0.f;
    float pointerX=-1, pointerY=-1;
    if(select) {
        impl_->controlClip=impl_->stretch?SelectBar{0,0,float(width),float(height)}:SelectBar{offsetX,offsetY,w,h};
        impl_->controlScale=upscale?std::optional{*upscale}:std::nullopt;
        if(select->mouseX>=0&&select->mouseY>=0) {
            pointerX=select->mouseX;
            pointerY=select->mouseY;
            if(upscale)upscale->toCanvas(pointerX,pointerY);
        }
    }
    D2D1_MATRIX_3X2_F previous{};
    target->GetTransform(&previous);
    using D2D1::Matrix3x2F;
    auto output=Matrix3x2F::Scale(viewport.stretchX,viewport.stretchY)*Matrix3x2F::Translation(translateX,translateY);
    if(inheritTargetTransform)
        output=output*Matrix3x2F(previous._11,previous._12,previous._21,previous._22,previous._31,previous._32);
    DrawTransform drawTransform(*target, previous);
    const auto transform=[&](const Matrix3x2F& matrix) {drawTransform.set(matrix*output);};
    transform(Matrix3x2F::Identity());
    target->PushAxisAlignedClip(D2D1::RectF(offsetX,offsetY,offsetX+w,offsetY+h),D2D1_ANTIALIAS_MODE_ALIASED);
    const auto checkOption=[&](int option,bool wanted){
        if(impl_->resultScreen&&impl_->screen&&IrRankingView::isOption(option)) {
            static const IrRankingView signedOut;
            const auto& ir=impl_->screen->numbers.ir?*impl_->screen->numbers.ir:signedOut;
            if(*ir.option(option,false)!=wanted)return false;
        }
        if(play)if(const auto value=play->option(option);value&&*value!=wanted)return false;
        if(select)if(const auto value=select->option(option);value&&*value!=wanted)return false;
        return true;
    };
    std::bitset<512> checkedOptions,enabledOptions;
    const auto visible=[&](const ImageSource& source) {
        return std::all_of(source.conditions.begin(),source.conditions.end(),[&](int id){
            const int option=std::abs(id);
            if(option>=256)return checkOption(option,id>0);
            const auto slot=std::size_t(option)*2+(id<0);
            if(!checkedOptions[slot]){
                enabledOptions[slot]=checkOption(option,id>0);
                checkedOptions[slot]=true;
            }
            return bool(enabledOptions[slot]);
        });
    };
    const auto screenTimer=[&](int timer) {
        if(impl_->resultScreen&&timer==2)return timers.fadeout;
        if(impl_->resultScreen&&timer==152)return timers.updateScore.value_or(milliseconds);
        if(impl_->decideScreen&&timer==2)return timers.fadeout;
        if(impl_->decideScreen&&timer==3)return timers.skip;
        if((impl_->decideScreen||impl_->resultScreen)&&timer==11)return timers.songBar;
        if(select&&timer==2)return select->fadeoutAge;
        if(select&&selectReadmeTimer(timer))return -1.;
        if(select&&panelTimer(timer))return timer<30?select->panelOn[timer-21]:select->panelOff[timer-31];
        if(select&&selectKeyTimer(timer))return select->keyOn[static_cast<std::size_t>(timer-100)];
        if(select&&selectCourseTimer(timer))return -1.;
        if(select&&timer==11)return select->selectionAge;
        return milliseconds;
    };
    std::array<double,512> timerAges;
    std::bitset<512> sampledTimers;
    const auto timerAge=[&](int id){
        const auto age=[&]{return frameprof::settled((id<=0?milliseconds:play?play->timer(id,milliseconds):screenTimer(id))/1000)*1000;};
        if(id<=0||id>=int(timerAges.size()))return age();
        if(!sampledTimers[id]){
            timerAges[id]=age();
            sampledTimers[id]=true;
        }
        return timerAges[id];
    };
    const auto sample=[&](const Impl::Layer& layer) {
        const auto& source=layer.source;
        const bool judge=source.kind==LayerKind::Judge||source.kind==LayerKind::Combo;
        const double judgeAge=play?(source.side?play->judgementAge2P:play->judgementAge):-1;
        const double time=play&&judge&&source.timer<=0?judgeAge:timerAge(source.timer);
        const double spriteTime=source.values[9]==source.timer?time:
            play&&judge&&source.values[9]<=0?judgeAge:timerAge(source.values[9]);
        return sampleImage(source,layer.grid,time,w,h,impl_->width,impl_->height,spriteTime);
    };
    const auto sideJudge=[&](int side){return !play?-1:side?play->judge2P:play->judge;};
    const auto judgeLayer=[&](LayerKind kind,int side) -> const Impl::Layer* {
        const int grade=sideJudge(side);
        if(grade<0)return nullptr;
        const auto& grades=impl_->judgeLayers[side][kind==LayerKind::Combo];
        if(const auto group=grades.find(grade);group!=grades.end())
            for(const auto index:group->second)if(visible(impl_->layers[index].source))return &impl_->layers[index];
        return nullptr;
    };
    const auto drawable=[](const std::optional<ImageFrame>& frame){
        return frame&&frame->alpha>0&&frame->width>0&&frame->height>0;
    };
    const auto digitCount=[](long long value,int limit){
        int count=1;
        for(value=std::abs(value);value>=10&&count<limit;value/=10)++count;
        return count;
    };
    std::array<const Impl::Layer*,2> judges{};
    std::array<std::optional<ImageFrame>,2> anchors{};
    std::array<float,2> judgeShifts{};
    for(int side=0;side<2;++side) {
        const auto* judge=judges[static_cast<std::size_t>(side)]=judgeLayer(LayerKind::Judge,side);
        const auto& anchor=anchors[static_cast<std::size_t>(side)]=judge?sample(*judge):std::nullopt;
        if(!drawable(anchor)||judge->source.parameters[0]==1||play->comboOf(side)<=0)continue;
        if(const auto* combo=judgeLayer(LayerKind::Combo,side)) {
            const auto frame=sample(*combo);
            const int cells=combo->grid.columns*combo->grid.rows;
            if(drawable(frame)&&(cells%10==0||cells%11==0)) {
                const int digits=digitCount(play->comboOf(side),std::clamp(combo->source.parameters[2],1,15));
                judgeShifts[static_cast<std::size_t>(side)]=std::max(0.f,(frame->width+combo->source.parameters[4]*scale)*digits)*.5f;
            }
        }
    }
    // Draws with an LR2 bitmap font. Returns false, drawing nothing, when the font lacks a
    // character (LR2 fonts cover Shift_JIS only) so the caller can use the system font.
    const auto drawFontText=[&](int fontIndex,std::wstring_view text,float anchorX,float y,float maxWidth,
                                float size,int align,const D2D1_COLOR_F& color) {
        if(fontIndex<0||static_cast<std::size_t>(fontIndex)>=impl_->fonts.size()||!impl_->fonts[static_cast<std::size_t>(fontIndex)]||
           text.empty()||text.size()>512||size<=0)return false;
        FRAME_STAGE(Text);
        auto& loaded=*impl_->fonts[static_cast<std::size_t>(fontIndex)];
        const auto& font=loaded.font;
        const float glyphScale=size/font.size;
        float total=0;
        for(const wchar_t character:text) {
            const auto* glyph=font.glyph(character);
            if(!glyph||!impl_->fontSheet(loaded,glyph->texture))return false;
            total+=(glyph->width+font.margin)*glyphScale;
        }
        // LR2 narrows text that is wider than its box instead of clipping it.
        const float squeeze=maxWidth>0&&total>maxWidth?maxWidth/total:1.f;
        float x=align==1?anchorX-total*squeeze*.5f:align==2?anchorX-total*squeeze:anchorX;
        const bool tinted=color.r<.999f||color.g<.999f||color.b<.999f;
        if(tinted&&!loaded.tint&&(FAILED(target->CreateEffect(CLSID_D2D1ColorMatrix,&loaded.tint))||
            FAILED(loaded.tint->SetValue(D2D1_COLORMATRIX_PROP_ALPHA_MODE,D2D1_COLORMATRIX_ALPHA_MODE_PREMULTIPLIED))))loaded.tint.Reset();
        if(!tinted&&color.a==1&&impl_->spriteBatch.available()) {
            std::array<BatchedSprite,64> glyphs;
            std::size_t count=0;
            ComPtr<ID2D1Bitmap1> sheet;
            transform(Matrix3x2F::Identity());
            const auto flush=[&] {
                if(!count)return;
                if(!frameprof::draws(Content::Text)){count=0;return;}
                if(!impl_->spriteBatch.draw(sheet.Get(),{glyphs.data(),count},D2D1_BITMAP_INTERPOLATION_MODE_LINEAR)) {
                    for(std::size_t i=0;i<count;++i) {
                        const auto& glyph=glyphs[i];
                        const auto src=D2D1::RectF(float(glyph.source.left),float(glyph.source.top),
                            float(glyph.source.right),float(glyph.source.bottom));
                        target->DrawBitmap(sheet.Get(),glyph.destination,1,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,src);
                    }
                }
                count=0;
            };
            for(const wchar_t character:text) {
                const auto& glyph=*font.glyph(character);
                auto* texture=impl_->fontSheet(loaded,glyph.texture);
                if(sheet.Get()!=texture||count==glyphs.size())flush();
                sheet=texture;
                if(texture)glyphs[count++]={D2D1::RectF(x,y,x+glyph.width*glyphScale*squeeze,y+glyph.height*glyphScale),
                    D2D1::RectU(glyph.x,glyph.y,glyph.x+glyph.width,glyph.y+glyph.height)};
                x+=(glyph.width+font.margin)*glyphScale*squeeze;
            }
            flush();
            return true;
        }
        for(const wchar_t character:text) {
            const auto& glyph=*font.glyph(character);
            auto* sheet=impl_->fontSheet(loaded,glyph.texture);
            const float width=glyph.width*glyphScale*squeeze,height=glyph.height*glyphScale;
            const auto source=D2D1::RectF(float(glyph.x),float(glyph.y),float(glyph.x+glyph.width),float(glyph.y+glyph.height));
            if(!sheet||!frameprof::draws(Content::Text)) {
            } else if(tinted&&loaded.tint) {
                const D2D1_MATRIX_5X4_F matrix{color.r,0,0,0, 0,color.g,0,0, 0,0,color.b,0, 0,0,0,color.a, 0,0,0,0};
                loaded.tint->SetInput(0,sheet);
                loaded.tint->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX,matrix);
                transform(Matrix3x2F::Scale(width/glyph.width,height/glyph.height)*Matrix3x2F::Translation(x,y));
                const auto origin=D2D1::Point2F();
                target->DrawImage(loaded.tint.Get(),&origin,&source,D2D1_INTERPOLATION_MODE_LINEAR,D2D1_COMPOSITE_MODE_SOURCE_OVER);
            } else {
                transform(Matrix3x2F::Identity());
                target->DrawBitmap(sheet,D2D1::RectF(x,y,x+width,y+height),color.a,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,source);
            }
            x+=(glyph.width+font.margin)*glyphScale*squeeze;
        }
        return true;
    };
    const auto drawBarText=[&](std::wstring_view text,float x,float y,float textWidth,float em,D2D1_COLOR_F color) {
        if(text.empty()||textWidth<=0||em<=0||!frameprof::draws(Content::Text))return;
        FRAME_STAGE(Text);
        const float glyphScale=em/32.f;
        transform(Matrix3x2F::Scale(glyphScale,glyphScale)*Matrix3x2F::Translation(x,y));
        impl_->textBrush->SetColor(color);
        target->DrawText(text.data(),static_cast<UINT32>(text.size()),impl_->barText.Get(),
            D2D1::RectF(0,0,textWidth/glyphScale,44),impl_->textBrush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    };
    // One sprite of a layer, stretched to the given size, with the layer's tint, blend and rotation.
    const auto drawSprite=[&](const Impl::Layer& layer,const ImageFrame& frame,float x,float y,float spriteWidth,float spriteHeight,
                              const D2D1_RECT_F& src) {
        if(spriteWidth<=0||spriteHeight<=0||src.right<=src.left||src.bottom<=src.top)return;
        if(frame.angle==0&&output._12==0&&output._21==0&&
           (x+spriteWidth<offsetX-1||x>offsetX+w+1||y+spriteHeight<offsetY-1||y>offsetY+h+1))return;
        if(!layer.color&&frame.alpha<=0)return;
        // Stage file, backdrop and banner are pictures 100 to 102.
        const bool artwork=layer.source.kind==LayerKind::Image&&layer.source.values[1]>=100&&layer.source.values[1]<=102;
        if(!frameprof::draws(artwork?Content::Artwork:Content::Sprite))return;
        auto* bitmap=impl_->bitmapForDraw(impl_->images[layer.image]);
        const auto rotation=Matrix3x2F::Rotation(frame.angle,
            D2D1::Point2F(x+spriteWidth*frame.pivotX,y+spriteHeight*frame.pivotY));
        const int blend=layer.source.blend;
        const auto interpolation=layer.source.filter?D2D1_INTERPOLATION_MODE_LINEAR:D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR;
        if(!layer.color) {
            transform(rotation);
            target->DrawBitmap(bitmap,
                D2D1::RectF(x,y,x+spriteWidth,y+spriteHeight),frame.alpha,
                layer.source.filter?D2D1_BITMAP_INTERPOLATION_MODE_LINEAR:D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR,src);
            return;
        }
        // The effect applies the matrix in straight alpha and premultiplies the result.
        const D2D1_MATRIX_5X4_F color{
            frame.red,0,0,0, 0,frame.green,0,0, 0,0,frame.blue,0, 0,0,0,frame.alpha, 0,0,0,0};
        layer.color->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX,color);
        const auto placed=Matrix3x2F::Scale(spriteWidth/(src.right-src.left),spriteHeight/(src.bottom-src.top))*
                             Matrix3x2F::Translation(x,y)*rotation;
        const auto origin=D2D1::Point2F();
        // Inverts the target under the sprite's rectangle; done twice it restores the pixels exactly.
        const auto invert=[&]{
            transform(Matrix3x2F::Scale(spriteWidth,spriteHeight)*Matrix3x2F::Translation(x,y)*rotation);
            const auto unit=D2D1::RectF(0,0,1,1);
            target->DrawImage(impl_->white.Get(),&origin,&unit,D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR,D2D1_COMPOSITE_MODE_MASK_INVERT);
        };
        if(blend==4&&impl_->multiply) {
            ComPtr<ID2D1Image> current;
            ComPtr<ID2D1Bitmap1> drawn;
            target->GetTarget(&current);
            if(current&&SUCCEEDED(current.As(&drawn))) {
                const auto device=Matrix3x2F::Translation(-src.left,-src.top)*placed*output;
                auto bounds=D2D1::RectF(1e9f,1e9f,-1e9f,-1e9f);
                for(const auto corner:{D2D1::Point2F(src.left,src.top),D2D1::Point2F(src.right,src.top),
                                       D2D1::Point2F(src.left,src.bottom),D2D1::Point2F(src.right,src.bottom)}) {
                    const auto point=device.TransformPoint(corner);
                    bounds.left=std::min(bounds.left,point.x);bounds.top=std::min(bounds.top,point.y);
                    bounds.right=std::max(bounds.right,point.x);bounds.bottom=std::max(bounds.bottom,point.y);
                }
                if(output._12==0&&output._21==0){
                    const auto first=output.TransformPoint({offsetX,offsetY});
                    const auto last=output.TransformPoint({offsetX+w,offsetY+h});
                    bounds.left=std::max(bounds.left,std::min(first.x,last.x)-1);
                    bounds.top=std::max(bounds.top,std::min(first.y,last.y)-1);
                    bounds.right=std::min(bounds.right,std::max(first.x,last.x)+1);
                    bounds.bottom=std::min(bounds.bottom,std::max(first.y,last.y)+1);
                }
                const auto size=drawn->GetPixelSize();
                const auto clamp=[](float value,UINT32 limit){return static_cast<UINT32>(std::clamp(value,0.f,float(limit)));};
                const auto region=D2D1::RectU(clamp(std::floor(bounds.left),size.width),clamp(std::floor(bounds.top),size.height),
                    clamp(std::ceil(bounds.right),size.width),clamp(std::ceil(bounds.bottom),size.height));
                if(region.left>=region.right||region.top>=region.bottom)return;
                const auto extent=D2D1::SizeU(region.right-region.left,region.bottom-region.top);
                auto& backdrop=inheritTargetTransform?impl_->outputBackdrop:impl_->backdrop;
                const auto capacity=backdrop?backdrop->GetPixelSize():D2D1::SizeU();
                if(!backdrop||capacity.width<extent.width||capacity.height<extent.height||backdrop->GetPixelFormat().format!=drawn->GetPixelFormat().format) {
                    const auto properties=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,drawn->GetPixelFormat(),96,96);
                    backdrop.Reset();
                    target->CreateBitmap(D2D1::SizeU(std::max(capacity.width,extent.width),std::max(capacity.height,extent.height)),
                        nullptr,0,&properties,&backdrop);
                }
                const auto zero=D2D1::Point2U(0,0);
                frameprof::note(frameprof::Counter::Flushes);
                if(backdrop&&SUCCEEDED(target->Flush())&&SUCCEEDED(backdrop->CopyFromBitmap(&zero,drawn.Get(),&region))) {
                    impl_->blendCrop->SetInputEffect(0,layer.color.Get());
                    impl_->blendCrop->SetValue(D2D1_CROP_PROP_RECT,D2D1::Vector4F(src.left,src.top,src.right,src.bottom));
                    impl_->placement->SetValue(D2D1_2DAFFINETRANSFORM_PROP_TRANSFORM_MATRIX,
                        static_cast<D2D1_MATRIX_3X2_F>(device*Matrix3x2F::Translation(-float(region.left),-float(region.top))));
                    impl_->placement->SetValue(D2D1_2DAFFINETRANSFORM_PROP_INTERPOLATION_MODE,
                        layer.source.filter?D2D1_2DAFFINETRANSFORM_INTERPOLATION_MODE_LINEAR:D2D1_2DAFFINETRANSFORM_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
                    impl_->multiply->SetInput(0,backdrop.Get());
                    const auto area=D2D1::RectF(0,0,float(extent.width),float(extent.height));
                    const auto corner=D2D1::Point2F(float(region.left),float(region.top));
                    drawTransform.set(Matrix3x2F::Identity());
                    target->DrawImage(impl_->multiply.Get(),&corner,&area,D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR,D2D1_COMPOSITE_MODE_SOURCE_OVER);
                    impl_->multiply->SetInput(0,nullptr);
                    impl_->blendCrop->SetInput(0,nullptr);
                    return;
                }
            }
        }
        if(blend==3)invert();
        transform(placed);
        const auto mode=blend==2||blend==3?D2D1_COMPOSITE_MODE_PLUS:
            blend==9||blend==10?D2D1_COMPOSITE_MODE_MASK_INVERT:D2D1_COMPOSITE_MODE_SOURCE_OVER;
        target->DrawImage(layer.color.Get(),&origin,&src,interpolation,mode);
        if(blend==3)invert();
    };
    const auto frameSource=[](const ImageFrame& frame) {
        return D2D1::RectF(float(frame.sourceX),float(frame.sourceY),float(frame.sourceX+frame.sourceWidth),
            float(frame.sourceY+frame.sourceHeight));
    };
    // A number from a digit sheet: 10 digits, 11 with a blank, or 24 with signs. age picks the animated set.
    const auto drawDigits=[&](const Impl::Layer& layer,const ImageFrame& frame,float left,float top,long long number,
                              double age,bool combo) {
        const auto& source=layer.source;
        const auto& grid=layer.grid;
        const int count=grid.columns*grid.rows;
        const int setSize=!combo&&count%24==0?24:count%10==0?10:count%11==0?11:0;
        if(!setSize)return;
        const int sets=count/setSize;
        const int cycle=source.values[8];
        int base=cycle>0&&age>=0?setSize*std::min(sets-1,int(std::fmod(age,double(cycle))*sets/cycle)):0;
        if(setSize==24&&number<0)base+=12;
        const int digits=std::clamp(source.parameters[2],1,15)+(setSize==24?1:0);
        const float spacing=frame.width+source.parameters[4]*scale;
        const int align=source.parameters[1];
        std::array<int,16> glyphs{};
        auto magnitude=std::abs(number);
        int first=digits-1;
        for(int slot=digits-1;slot>=(setSize==24?1:0);--slot) {
            if(slot==digits-1||magnitude){glyphs[slot]=int(magnitude%10);first=slot;magnitude/=10;}
            else if(setSize!=10){glyphs[slot]=source.parameters[3]==1?0:10;first=slot;}
            else if(source.parameters[3]==1){glyphs[slot]=0;first=slot;}
        }
        if(setSize==24){first=0;glyphs[0]=11;}
        const float shift=combo&&align==1?(digits+first)*spacing*.5f:
            align==1?first*spacing:align==2?first*spacing*.5f:0;
        if(!layer.color&&frame.alpha==1&&frame.angle==0&&digits-first>1&&impl_->spriteBatch.available()) {
            std::array<BatchedSprite,16> sprites;
            for(int slot=first;slot<digits;++slot) {
                const int index=base+glyphs[slot];
                const int sx=grid.x+index%grid.columns*grid.width,sy=grid.y+index/grid.columns*grid.height;
                const float x=left+slot*spacing-shift;
                sprites[slot-first]={D2D1::RectF(x,top,x+frame.width,top+frame.height),
                    D2D1::RectU(sx,sy,sx+grid.width,sy+grid.height)};
            }
            transform(Matrix3x2F::Identity());
            if(!frameprof::draws())return;
            if(impl_->spriteBatch.draw(impl_->bitmapForDraw(impl_->images[layer.image]),
                {sprites.data(),static_cast<std::size_t>(digits-first)},
                source.filter?D2D1_BITMAP_INTERPOLATION_MODE_LINEAR:D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR))return;
        }
        for(int slot=first;slot<digits;++slot) {
            const int index=base+glyphs[slot];
            const float sx=float(grid.x+index%grid.columns*grid.width),sy=float(grid.y+index/grid.columns*grid.height);
            drawSprite(layer,frame,left+slot*spacing-shift,top,frame.width,frame.height,
                D2D1::RectF(sx,sy,sx+grid.width,sy+grid.height));
        }
    };
    const auto drawBars=[&]() {
        if(!select||!impl_->barText)return;
        // While the list is moving, each bar is on its way from the neighbouring slot.
        const auto movingBar=[&](int slot) {
            auto bar=fittedSelectBar(slot,width,height);
            if(!bar||select->scroll==0)return bar;
            const auto from=fittedSelectBar(slot+(select->scroll>0?1:-1),width,height);
            if(!from)return bar;
            const float travelled=std::min(1.f,std::abs(select->scroll));
            bar->x=std::lerp(bar->x,from->x,travelled);
            bar->y=std::lerp(bar->y,from->y,travelled);
            return bar;
        };
        // A part placed relative to its bar.
        const auto drawPart=[&](std::size_t index,const SelectBar& bar) {
            const auto& part=impl_->layers[index];
            if(!visible(part.source))return;
            if(const auto frame=sample(part);drawable(frame))
                drawSprite(part,*frame,bar.x+frame->x,bar.y+frame->y,frame->width,frame->height,frameSource(*frame));
        };
        for(int slot=0;slot<maxSelectBars;++slot) {
            const auto& row=select->songRows()[slot];
            const auto bar=movingBar(slot);
            if(!bar||row.title.empty())continue;
            if(bar->clickable&&row.row>=0) {
                SelectControl control;
                control.x=bar->x;control.y=bar->y;
                control.width=bar->width;control.height=bar->height;
                control.row=row.row;
                impl_->controls.push_back(control);
            }
            const int body=std::clamp(row.body,0,9);
            const auto asset=impl_->barBodies[body].value_or(*impl_->barBodies[0]);
            const auto& layer=impl_->layers[asset];
            const auto& grid=layer.grid;
            transform(Matrix3x2F::Identity());
            if(frameprof::draws())target->DrawBitmap(impl_->bitmapForDraw(impl_->images[layer.image]),
                D2D1::RectF(bar->x,bar->y,bar->x+bar->width,bar->y+bar->height),1,
                D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
                D2D1::RectF(float(grid.x),float(grid.y),float(grid.x+grid.width),float(grid.y+grid.height)));
            const bool selected=slot==impl_->barCenter;
            if(selected)for(const auto flash:impl_->barFlashes)drawPart(flash,*bar);
            if(const auto index=impl_->barLamps[std::clamp(row.lamp,0,9)])drawPart(*index,*bar);
            const auto color=selected?D2D1::ColorF(1.f,.95f,.75f):D2D1::ColorF(D2D1::ColorF::White);
            // The skin's level digits for the chart's difficulty, else its "no difficulty" digits, else text.
            bool levelDrawn=false;
            if(row.levelValue>=0) {
                const auto difficulty=static_cast<std::size_t>(std::clamp(row.difficulty,0,6));
                if(const auto index=impl_->barLevels[difficulty]?impl_->barLevels[difficulty]:impl_->barLevels[0]) {
                    const auto& digits=impl_->layers[*index];
                    levelDrawn=true;
                    if(const auto frame=sample(digits);drawable(frame)&&visible(digits.source))
                        drawDigits(digits,*frame,bar->x+frame->x,bar->y+frame->y,row.levelValue,milliseconds,false);
                }
            }
            const float titleLeft=bar->x+34*scale;
            // Text such as "100%" has no digit sprites: center it on the digit field, but keep it between the
            // field's left edge and a margin before the title (the skin's level box), shrinking to fit.
            if(!levelDrawn&&row.levelAtDigits&&!row.level.empty()) {
                if(const auto index=impl_->barLevels[0]) {
                    const auto& digits=impl_->layers[*index];
                    if(const auto frame=sample(digits);drawable(frame)) {
                        const int keta=std::clamp(digits.source.parameters[2],1,15);
                        const float field=keta*(frame->width+digits.source.parameters[4]*scale);
                        const float fieldLeft=bar->x+frame->x, center=fieldLeft+field*.5f;
                        const auto& font=impl_->barTitles[0]?impl_->barTitles[0]:impl_->barTitles[1];
                        const float limit=font?bar->x+font->key[1]*scale:titleLeft;
                        const float right=limit-10*scale, room=std::max(1.f,right-fieldLeft);
                        const float advance=.65f*static_cast<float>(row.level.size());
                        const float em=std::min(frame->height,room/advance);
                        const float textWidth=em*advance;
                        const float x=std::max(fieldLeft,std::min(center-textWidth*.5f,right-textWidth));
                        drawBarText(row.level,x,bar->y+frame->y+(frame->height-em*1.3f)*.5f,textWidth+em,em,color);
                        levelDrawn=true;
                    }
                }
            }
            if(!levelDrawn)drawBarText(row.level,bar->x+4*scale,bar->y+bar->height*.25f,28*scale,bar->height*.43f,color);
            const float titleWidth=std::min(bar->x+bar->width,offsetX+w)-titleLeft-5*scale;
            // The skin's own title font and position when it can spell the title, else the system font.
            const auto& title=impl_->barTitles[0]?impl_->barTitles[0]:impl_->barTitles[1];
            bool drawn=false;
            if(title) {
                const auto& key=title->key;
                const float x=bar->x+key[1]*scale;
                const float room=std::min({key[3]*scale,bar->x+bar->width-x,offsetX+w-x})-5*scale;
                drawn=room>0&&drawFontText(title->font,row.title,x,bar->y+key[2]*scale,room,key[4]*scale,0,
                    D2D1::ColorF(key[7]/255.f,key[8]/255.f,key[9]/255.f,std::clamp(key[6]/255.f,0.f,1.f)));
            }
            if(!drawn)drawBarText(row.title,titleLeft,bar->y+bar->height*.18f,titleWidth,bar->height*.55f,color);
            // Over the title: a long title runs underneath the rank.
            if(const auto index=impl_->barRanks[std::clamp(row.rank,0,8)];index&&row.rank>0)drawPart(*index,*bar);
        }
    };
    for(std::size_t i=begin;i<end;++i) {
        if(select&&i==impl_->barOrder)drawBars();
        const auto& layer=impl_->layers[i];
        const auto& source=layer.source;
        if(source.kind==LayerKind::BarBody||source.kind==LayerKind::BarLamp||source.kind==LayerKind::BarLevel||
           source.kind==LayerKind::BarRank||source.kind==LayerKind::BarFlash)continue;
        if(!visible(source))continue;
        if((source.kind==LayerKind::Judge||source.kind==LayerKind::Combo)&&
           sideJudge(source.side)!=source.values[0])continue;
        auto frame=sample(layer);
        // A select button keeps its click area while fully transparent, as skins use invisible buttons.
        const bool clickArea=select&&source.kind==LayerKind::Button&&frame&&frame->width>0&&frame->height>0;
        // LR2 blend 0 draws without blending, so alpha does not apply: WMIX declares its gauge chart with
        // alpha 0. Only the result charts are treated so; other blend 0 layers still use their alpha.
        if((source.kind==LayerKind::GaugeChart||source.kind==LayerKind::ScoreChart)&&source.blend==0&&frame)frame->alpha=1;
        if(!drawable(frame)&&!clickArea)continue;
        if(play&&source.turntable)frame->angle+=play->turntableAngle[static_cast<std::size_t>(source.turntable-1)];
        float left=offsetX+frame->x, top=offsetY+frame->y;
        if(select&&source.kind==LayerKind::Image&&source.values[1]==impl_->bannerIndex) {
            if(impl_->banner&&frameprof::draws(Content::Artwork)) {
                transform(Matrix3x2F::Identity());
                target->DrawBitmap(impl_->banner.Get(),D2D1::RectF(left,top,left+frame->width,top+frame->height),
                    frame->alpha,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
            }
            continue;
        }
        if(layer.textFormat) {
            if(!select&&!impl_->screen)continue;
            const auto text=[&]()->std::wstring {
                const int ref=source.values[2];
                if(select)return select->text(ref);
                if(const auto found=impl_->screen->optionTexts.find(ref);found!=impl_->screen->optionTexts.end())return found->second;
                return ref==1?impl_->screen->targetName:impl_->screen->songText[static_cast<std::size_t>(ref-10)];
            }();
            // The search word (string 30, edit 1) takes a click that starts typing. Its panel field works like
            // a button's: 0 always, -1 only while no panel is open, 1 or more only with that panel open.
            if(select&&source.values[2]==30&&source.values[4]==1) {
                const int panelField=source.values[5];
                if(panelField==0||(panelField<0?select->panel==0:select->panel==panelField)) {
                    const float anchor=source.values[3]==1?.5f:source.values[3]==2?1.f:0.f;
                    SelectControl control;
                    control.x=left-frame->width*anchor;control.y=top;control.width=frame->width;control.height=frame->height;
                    control.textField=30;
                    impl_->controls.push_back(control);
                }
            }
            if(drawFontText(layer.font,text,left,top,frame->width,frame->height,source.values[3],
                D2D1::ColorF(frame->red,frame->green,frame->blue,frame->alpha)))continue;
            if(!frameprof::draws(Content::Text))continue;
            FRAME_STAGE(Text);
            auto* brush=impl_->textBrush.Get();
            const float glyphScale=frame->height/32.f;
            const float textAnchor=source.values[3]==1?.5f:source.values[3]==2?1.f:0.f;
            transform(Matrix3x2F::Scale(glyphScale,glyphScale)*
                Matrix3x2F::Translation(left-frame->width*textAnchor,top));
            brush->SetColor(D2D1::ColorF(frame->red,frame->green,frame->blue,frame->alpha));
            target->DrawText(text.data(),static_cast<UINT32>(text.size()),layer.textFormat.Get(),
                D2D1::RectF(0,0,frame->width/glyphScale,48.f),brush,D2D1_DRAW_TEXT_OPTIONS_CLIP);
            continue;
        }
        for(std::size_t side=0;side<judges.size();++side)if(&layer==judges[side])left-=judgeShifts[side];
        if(play&&source.kind==LayerKind::JudgeLine)top+=play->judgeLineOffset/viewport.stretchY;
        if(source.kind==LayerKind::Bga) {
            if(!play||!play->bgaEnabled||!play->bga||!frameprof::draws(Content::Bga))continue;
            FRAME_STAGE(Bga);
            const auto rotation=Matrix3x2F::Rotation(frame->angle,
                D2D1::Point2F(left+frame->width*frame->pivotX,top+frame->height*frame->pivotY));
            transform(rotation);
            target->DrawBitmap(play->bga,D2D1::RectF(left,top,left+frame->width,top+frame->height),frame->alpha,
                source.filter?D2D1_BITMAP_INTERPOLATION_MODE_LINEAR:D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
            continue;
        }
        const auto sprite=[&](float x,float y,int sx,int sy) {
            drawSprite(layer,*frame,x,y,frame->width,frame->height,
                D2D1::RectF(float(sx),float(sy),float(sx+frame->sourceWidth),float(sy+frame->sourceHeight)));
        };
        const auto cell=[&](float x,float y,int index) {
            const auto& g=layer.grid;
            sprite(x,y,g.x+index%g.columns*g.width,g.y+index/g.columns*g.height);
        };
        // A result screen's buttons show the finished play's settings.
        const PlayFrame* buttonFrame=play?play:impl_->resultScreen&&impl_->screen?&impl_->screen->numbers:nullptr;
        if((select||buttonFrame)&&source.kind==LayerKind::Button) {
            const int id=source.parameters[0];
            const int count=layer.grid.columns*layer.grid.rows;
            // A single picture serves every state.
            const int state=count==1?0:(select?select->buttonState(id):buttonFrame->buttonState(id)).value_or(0);
            const int states=source.parameters[4]>0?source.parameters[4]:count;
            const int cellsPerState=count/states;
            if(!cellsPerState)continue;
            const auto& grid=layer.grid;
            const int animation=(frame->sourceY-grid.y)/grid.height*grid.columns+(frame->sourceX-grid.x)/grid.width;
            const int animationCell=static_cast<int>(static_cast<std::int64_t>(animation)*cellsPerState/count);
            // A value the picture has no cell for draws nothing, but the button stays clickable so the
            // player can move on to a value it does show.
            if(state<states&&!layer.transparent&&frame->alpha>0)cell(left,top,state*cellsPerState+animationCell);
            // HID+/SUD+ pictures stop at HID+SUD: LIFT and SUD+LIFT are written in the button's place instead.
            else if(select&&id==50&&state>=states&&impl_->buttonLabel&&frame->alpha>0&&frame->height>0) {
                if(!impl_->textBrush)target->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White),&impl_->textBrush);
                if(impl_->textBrush&&frameprof::draws(Content::Text)) {
                    const auto label=select->optionText(84);
                    const float glyphScale=frame->height*.52f/32.f;
                    transform(Matrix3x2F::Scale(glyphScale,glyphScale)*Matrix3x2F::Translation(left,top));
                    impl_->textBrush->SetColor(D2D1::ColorF(.8f,.8f,.8f,frame->alpha));
                    target->DrawText(label.data(),static_cast<UINT32>(label.size()),impl_->buttonLabel.Get(),
                        D2D1::RectF(0,0,frame->width/glyphScale,frame->height/glyphScale),impl_->textBrush.Get());
                }
            }
            // The panel field: 0 always, -1 only while no panel is open, 1 or more only with that panel open.
            const int panelField=source.parameters[2];
            const bool panelAllows=select&&(panelField==0||(panelField<0?select->panel==0:select->panel==panelField));
            if(source.parameters[1]==1&&panelAllows&&SelectFrame::clickableButton(id)&&((id!=15&&id!=16&&id!=90)||select->songSelected)) {
                impl_->controls.push_back({id,0,source.parameters[3],left,top,frame->width,frame->height,0,0,
                    frame->angle,left+frame->width*frame->pivotX,top+frame->height*frame->pivotY});
            }
        } else if((select||play)&&source.kind==LayerKind::Slider) {
            constexpr std::array<float,4> horizontal{0,1,0,-1},vertical{-1,0,1,0};
            const int direction=source.parameters[0], id=source.parameters[2];
            const float range=source.parameters[1]*scale;
            if(direction<0||direction>=4||range<0)continue;
            const bool volume=select&&selectVolumeSlider(id);
            const bool equalizer=select&&selectEqualizerSlider(id);
            const bool effect=select&&selectEffectSlider(id);
            const bool pitch=select&&id==selectPitchSlider;
            const bool skins=select&&id==selectSkinSlider;
            const float value=play?(id==2?std::clamp(float(play->hiSpeed)/10.f,0.f,1.f):
                id==4||id==5?std::clamp(play->laneCoverShare,0.f,1.f):play->graph(1).value_or(0.f)):volume?select->volumes[id-17]:equalizer?(select->equalizerGains[id-10]+12)/24.f:effect?effectParameter(*select,id-20)/100.f:pitch?(select->pitchSemitones+12)/24.f:skins?select->skinScroll:select->listPosition;
            const float dx=horizontal[direction]*range,dy=vertical[direction]*range;
            sprite(left+dx*value,top+dy*value,frame->sourceX,frame->sourceY);
            if(select&&range>0&&(volume||equalizer||effect||pitch||skins||(id==1&&select->canScroll))&&source.parameters[3]==0) {
                impl_->controls.push_back({0,id,0,left,top,frame->width,frame->height,dx,dy,
                    0,0,0});
            }
        } else if(source.kind==LayerKind::BarGraph) {
            // The filled part of the picture, stretched over the same share of the destination.
            const auto value=select?select->graph(source.parameters[0]):play?play->graph(source.parameters[0]):std::nullopt;
            if(!value||*value<=0)continue;
            const float filled=std::min(1.f,*value);
            auto src=frameSource(*frame);
            // A negative size in the skin means the bar grows back from the far edge: up, or to the left.
            const auto& last=source.destinations.back();
            if(source.parameters[1]==1) {
                src.top=src.bottom-float(frame->sourceHeight)*filled;
                const float length=frame->height*filled;
                drawSprite(layer,*frame,left,last[4]<0?top+frame->height-length:top,frame->width,length,src);
            } else {
                src.right=src.left+float(frame->sourceWidth)*filled;
                const float length=frame->width*filled;
                drawSprite(layer,*frame,last[3]<0?left+frame->width-length:left,top,length,frame->height,src);
            }
        } else if(source.kind==LayerKind::GaugeChart||source.kind==LayerKind::ScoreChart) {
            const auto* numbers=impl_->screen?&impl_->screen->numbers:nullptr;
            // Gauge: index 0 is the line below the clear border (LR2 skins call it the green line) and index 1
            // the part at or above it (the red line); both are drawn, whatever the gauge.
            // Score: index 0 is this play, 1 the best before it and 2 the target. Those two keep no replay of
            // their own, so each is a straight line to its final EX score.
            const bool scoreChart=source.kind==LayerKind::ScoreChart;
            const int part=source.values[0];
            if(!numbers||part<0||part>(scoreChart?2:1)||!impl_->textBrush)continue;
            const bool paceLine=scoreChart&&part>0;
            const auto final=part==1?numbers->bestExScore:numbers->targetExScore;
            if(paceLine&&(!final||numbers->noteCount<=0))continue;
            const auto& history=scoreChart?numbers->scoreHistory:numbers->gaugeHistory;
            if(history.size()<2)continue;
            // The line is revealed from left to right between the two times the skin gives.
            const double start=source.parameters[2],finish=source.parameters[3];
            const double shown=finish>start?std::clamp((milliseconds-start)/(finish-start),0.,1.):1.;
            const auto lastPoint=static_cast<std::size_t>(double(history.size()-1)*shown);
            if(!lastPoint)continue;
            const float fieldWidth=source.parameters[0]*scale,fieldHeight=source.parameters[1]*scale;
            const auto value=[&](std::size_t index){
                const float sample=history[index];
                if(paceLine&&sample>=0)return 50.f*float(*final)/float(numbers->noteCount)*float(index)/float(history.size()-1);
                return sample;
            };
            // The destination is the chart's bottom-left corner.
            const auto point=[&](std::size_t index,float sample) {
                return D2D1::Point2F(left+fieldWidth*float(index)/float(history.size()-1),
                    top-fieldHeight*std::clamp(sample,0.f,100.f)/100.f);
            };
            impl_->textBrush->SetColor(D2D1::ColorF(frame->red*layer.chartColor[0],frame->green*layer.chartColor[1],
                frame->blue*layer.chartColor[2],frame->alpha));
            transform(Matrix3x2F::Identity());
            const float border=numbers->gaugeBorder;
            const auto plot=[&](std::size_t end,const auto& submit){
                float from=value(0);
                for(std::size_t index=1;index<=end&&history[index]>=0;++index){
                    const float to=value(index);
                    const bool fromAbove=!scoreChart&&from>=border,toAbove=!scoreChart&&to>=border;
                    if(scoreChart||fromAbove==(part==1)||toAbove==(part==1)){
                        auto head=point(index-1,from),tail=point(index,to);
                        if(fromAbove!=toAbove){
                            const float share=(border-from)/(to-from);
                            const auto cut=D2D1::Point2F(head.x+(tail.x-head.x)*share,head.y+(tail.y-head.y)*share);
                            if(fromAbove==(part==1))tail=cut;else head=cut;
                        }
                        submit(Impl::ChartSegment{index,head,tail});
                    }
                    from=to;
                }
            };
            const float stroke=std::max(1.f,frame->width);
            const auto drawSegment=[&](const Impl::ChartSegment& segment){
                if(frameprof::draws())target->DrawLine(segment.head,segment.tail,impl_->textBrush.Get(),stroke);
            };
            auto& chart=impl_->charts[(scoreChart?2:0)+part];
            if(source.destinations.size()==1&&history.size()<=512&&(!chart.owner||chart.owner==&layer)){
                chart.owner=&layer;
                const std::array<float,4> bounds{left,top,fieldWidth,fieldHeight};
                if(chart.bounds!=bounds){
                    chart.segments.clear();
                    plot(history.size()-1,[&](const auto& segment){chart.segments.push_back(segment);});
                    chart.bounds=bounds;
                    ++impl_->chartBuilds;
                }
                for(const auto& segment:chart.segments){
                    if(segment.end>lastPoint)break;
                    drawSegment(segment);
                }
            }else{
                plot(lastPoint,drawSegment);
            }
        } else if(source.kind==LayerKind::MouseCursor) {
            // Drawn at the cursor, the destination's x and y giving the picture's offset from the hot spot.
            if(!select||pointerX<0||pointerY<0||pointerX>=width||pointerY>=height)continue;
            const float mouseX=(pointerX-translateX)/viewport.stretchX;
            const float mouseY=(pointerY-translateY)/viewport.stretchY;
            sprite(mouseX+frame->x,mouseY+frame->y,frame->sourceX,frame->sourceY);
        } else if(source.kind==LayerKind::OnMouse) {
            // Shown while the cursor is inside a rectangle given relative to the picture.
            // Panel -1 means "no panel open", 0 any state, otherwise that panel.
            const int panel=source.parameters[0];
            if(!select||(panel<0?select->panel!=0:panel>0&&select->panel!=panel))continue;
            const float hoverX=left+source.parameters[1]*scale,hoverY=top+source.parameters[2]*scale;
            const float mouseX=(pointerX-translateX)/viewport.stretchX;
            const float mouseY=(pointerY-translateY)/viewport.stretchY;
            if(mouseX<hoverX||mouseY<hoverY||mouseX>=hoverX+source.parameters[3]*scale||
               mouseY>=hoverY+source.parameters[4]*scale)continue;
            sprite(left,top,frame->sourceX,frame->sourceY);
        } else if(source.kind==LayerKind::MeasureLine) {
            if(!play)continue;
            for(float offset:play->measureOffsets)
                sprite(left,top+(offset+play->judgeLineOffset)/viewport.stretchY,frame->sourceX,frame->sourceY);
        } else if(source.kind==LayerKind::Gauge) {
            if(!play)continue;
            const int count=layer.grid.columns*layer.grid.rows;
            if(count<4)continue;
            const int lit=static_cast<int>(std::clamp(play->gaugeOf(source.side),0.,100.)/2);
            const bool hard=play->hardGaugeOf(source.side);
            for(int segment=0;segment<50;++segment) {
                const int color=hard||segment>=40?0:1;
                cell(left+segment*source.parameters[0]*scale,top,color+(segment<lit?0:2));
            }
        } else if(source.kind==LayerKind::Number||source.kind==LayerKind::Combo) {
            const bool combo=source.kind==LayerKind::Combo;
            const auto* numbers=play?play:select?&select->song.numbers:impl_->screen?&impl_->screen->numbers:nullptr;
            if(!numbers)continue;
            auto value=combo?std::optional(numbers->comboOf(source.side)):numbers->number(source.parameters[0]);
            if(select&&IrRankingView::isLr2SelectNumber(source.parameters[0])) {
                // These IDs are FAST/SLOW counts elsewhere, so a blank ranking must not fall back to them.
                if(!select->songSelected)continue;
                value=select->ir.lr2Number(source.parameters[0]);
            } else if(select&&SelectFrame::isSettingNumber(source.parameters[0]))
                value=select->settingNumber(source.parameters[0]);
            else if(select&&SelectFrame::isTotalNumber(source.parameters[0]))
                value=select->totalNumber(source.parameters[0]);
            else if(select&&selectEqualizerNumber(source.parameters[0]))
                value=select->equalizerGains[static_cast<std::size_t>(source.parameters[0]-50)];
            else if(select&&selectEffectNumber(source.parameters[0]))
                value=effectParameter(*select,source.parameters[0]-60);
            else if(select&&source.parameters[0]==selectPitchNumber)
                value=select->pitchSemitones;
            else if(select&&source.parameters[0]>=57&&source.parameters[0]<=59)
                value=static_cast<int>(std::lround(select->volumes[static_cast<std::size_t>(source.parameters[0]-57)]*100));
            else if(select&&selectCourseNumber(source.parameters[0])) {
                const int stage=source.parameters[0]-250;
                const int level=select->courseStages[static_cast<std::size_t>(stage)].level;
                if(!select->courseRow||stage>=select->courseStageCount||level<0)continue;
                value=level;
            } else if(select&&selectFolderNumber(source.parameters[0])) {
                const int folderLevel=select->folderLevels[static_cast<std::size_t>(source.parameters[0]-45)];
                if(!select->songSelected||folderLevel<0)continue;
                value=folderLevel;
            } else if(select&&!selectSystemNumber(source.parameters[0])) {
                if(!select->songSelected)continue;
                if(source.parameters[0]==96&&select->level>=0)value=select->level;
                // The best record's numbers come from the record; play-time counters have no meaning here.
                const int id=source.parameters[0];
                if(SelectFrame::isRecordNumber(id)) {
                    value=select->recordNumber(id);
                    if(!value)continue;
                }
                if((id>=100&&id<=104)||id==107||(id>=110&&id<=116)||id==171||id==174||id==177)continue;
                if(id==105&&select->clearLamp==0)continue;
            }
            if(!combo&&(source.parameters[0]==173||source.parameters[0]==175)&&numbers->bestMaxCombo<0)continue;
            if(!value||(combo&&!*value))continue;
            if(*value<0&&signedDifference(source.parameters[0])&&
               (layer.grid.columns*layer.grid.rows)%24!=0)continue;
            const double age=play&&source.values[9]>0?timerAge(source.values[9]):
                combo?(source.side?numbers->judgementAge2P:numbers->judgementAge):milliseconds;
            if(combo) {
                const auto& anchor=anchors[static_cast<std::size_t>(source.side)];
                if(!drawable(anchor))continue;
                left+=anchor->x;top+=anchor->y;
            }
            drawDigits(layer,*frame,left,top,*value,age,combo);
        } else {
            sprite(left,top,frame->sourceX,frame->sourceY);
        }
    }
    if(select&&impl_->barOrder==end)drawBars();
    if(select&&impl_->stretch)for(auto& control:impl_->controls) {
        control.viewportScaleX=viewport.stretchX;control.viewportScaleY=viewport.stretchY;
        control.viewportOffsetX=translateX;control.viewportOffsetY=translateY;
    }
    target->PopAxisAlignedClip();
    drawTransform.set(previous);
}
}
