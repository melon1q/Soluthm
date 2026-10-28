#include "SkinRenderer.h"
#include "SkinInternal.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <tuple>
#include <limits>
#include <zlib.h>

namespace sevenmania::skin {
using Microsoft::WRL::ComPtr;
namespace {
void check(HRESULT hr,const std::string& path,const char* message) {
    if(FAILED(hr))detail::fail(ErrorCode::InvalidImage,path,message);
}
D2D1_RECT_F rect(const SkinRect& r) noexcept {
    return D2D1::RectF(float(r.x),float(r.y),float(r.x+r.width),float(r.y+r.height));
}
Bytes decode(IWICImagingFactory* factory,const SkinResource& r) {
    if(std::uint64_t(r.width)*r.height*4>std::numeric_limits<UINT>::max())
        detail::fail(ErrorCode::LimitExceeded,r.path,"Pixel buffer exceeds WIC addressable size");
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
            if(type==0x49444154)data=true;
            if(type==0x49454e44) {end=count==0&&at==b.size();break;}
        }
        if(!end||!data)detail::fail(ErrorCode::InvalidImage,r.path,"Missing PNG image data/end");
    }
    ComPtr<IWICStream> stream;ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;ComPtr<IWICFormatConverter> converter;
    check(factory->CreateStream(&stream),r.path,"Cannot create image stream");
    check(stream->InitializeFromMemory(const_cast<BYTE*>(r.bytes->data()),static_cast<DWORD>(r.bytes->size())),r.path,"Cannot open image bytes");
    check(factory->CreateDecoder(r.kind==ResourceKind::Png?GUID_ContainerFormatPng:GUID_ContainerFormatJpeg,nullptr,&decoder),r.path,"Cannot create image decoder");
    check(decoder->Initialize(stream.Get(),WICDecodeMetadataCacheOnDemand),r.path,"Cannot decode image");
    check(decoder->GetFrame(0,&frame),r.path,"Cannot read image frame");
    UINT w{},h{};check(frame->GetSize(&w,&h),r.path,"Cannot read image dimensions");
    if(w!=r.width||h!=r.height)detail::fail(ErrorCode::InvalidImage,r.path,"Image dimensions changed");
    check(factory->CreateFormatConverter(&converter),r.path,"Cannot create pixel converter");
    check(converter->Initialize(frame.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom),r.path,"Cannot convert image pixels");
    Bytes pixels(std::size_t(w)*h*4);
    check(converter->CopyPixels(nullptr,w*4,static_cast<UINT>(pixels.size()),pixels.data()),r.path,"Invalid image pixel data");
    return pixels;
}
}
struct SkinRenderer::Impl {
    struct Layer { SkinElement element; ComPtr<ID2D1Bitmap> bitmap; D2D1_RECT_F source; };
    ComPtr<ID2D1RenderTarget> target;
    Resolution resolution;
    std::vector<Layer> layers;
    SkinRenderStats stats;
};
SkinRenderer::SkinRenderer(Limits limits):limits_(limits){}
SkinRenderer::~SkinRenderer()=default;
void SkinRenderer::unload() noexcept {impl_.reset();}
SkinRenderStats SkinRenderer::stats() const noexcept {return impl_?impl_->stats:SkinRenderStats{};}
std::optional<SkinError> SkinRenderer::prepare(std::shared_ptr<const SkinPackage> package,ScreenKind screen,ID2D1RenderTarget* target) noexcept {
    try {
        if(!package||!target)detail::fail(ErrorCode::InvalidModel,"renderer","Package and target are required");
        // Also validates models constructed directly by future converters/callers.
        auto valid=SkinLoader(limits_).prepare(*package);
        if(!valid)return valid.error;
        package=std::move(valid.package);
        if(!package->screens.contains(screen))detail::fail(ErrorCode::NotFound,"renderer","Skin does not support this screen");
        auto next=std::make_unique<Impl>();next->target=target;
        const auto& layout=package->screens.at(screen);next->resolution=layout.resolution;
        const HRESULT initialized=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        check(initialized==RPC_E_CHANGED_MODE?S_OK:initialized,"renderer","Cannot initialize image apartment");
        struct Apartment {bool own;~Apartment(){if(own)CoUninitialize();}} apartment{SUCCEEDED(initialized)};
        ComPtr<IWICImagingFactory> factory;
        check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)),"renderer","Cannot create WIC factory");
        struct Decoded {std::shared_ptr<const Bytes> encoded;Bytes pixels;};
        std::vector<Decoded> decoded;
        using Key=std::tuple<std::size_t,unsigned,unsigned,unsigned>;
        std::map<Key,ComPtr<ID2D1Bitmap>> bitmaps;
        std::uint64_t decodedBytes=0;
        for(const auto& e:layout.elements) {
            if((e.kind!=ElementKind::Image&&e.kind!=ElementKind::Sprite)||!e.visible||e.opacity==0||e.tint.a==0) {++next->stats.skippedLayers;continue;}
            const auto& r=package->resources.at(e.resource);
            auto found=std::find_if(decoded.begin(),decoded.end(),[&](const auto& d){return d.encoded==r.bytes||*d.encoded==*r.bytes;});
            std::size_t index=std::size_t(found-decoded.begin());
            if(found==decoded.end()) {
                decodedBytes+=std::uint64_t(r.width)*r.height*4;
                if(decodedBytes>limits_.totalDecodedImageBytes)detail::fail(ErrorCode::LimitExceeded,r.path,"Decoded image budget exceeded");
                decoded.push_back({r.bytes,decode(factory.Get(),r)});++next->stats.decodedImages;
            }
            const Key key{index,e.tint.r,e.tint.g,e.tint.b};
            if(!bitmaps.contains(key)) {
                next->stats.bitmapBytes+=std::uint64_t(r.width)*r.height*4;
                if(next->stats.bitmapBytes>limits_.totalDecodedImageBytes)detail::fail(ErrorCode::LimitExceeded,r.path,"Tint bitmap budget exceeded");
                // Tint RGB is baked once; alpha remains a draw-time multiplier.
                auto pixels=decoded[index].pixels;
                for(std::size_t i=0;i<pixels.size();i+=4) {
                    pixels[i]=std::uint8_t((unsigned(pixels[i])*e.tint.b+127)/255);
                    pixels[i+1]=std::uint8_t((unsigned(pixels[i+1])*e.tint.g+127)/255);
                    pixels[i+2]=std::uint8_t((unsigned(pixels[i+2])*e.tint.r+127)/255);
                }
                ComPtr<ID2D1Bitmap> bitmap;
                check(target->CreateBitmap(D2D1::SizeU(r.width,r.height),pixels.data(),r.width*4,
                    D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96),&bitmap),r.path,"Cannot upload skin bitmap");
                bitmaps.emplace(key,std::move(bitmap));++next->stats.uploadedBitmaps;
            }
            SkinRect source{0,0,double(r.width),double(r.height)};
            if(e.kind==ElementKind::Sprite)source={0,0,double(e.sprite->frameWidth),double(e.sprite->frameHeight)};
            if(e.source)source=*e.source;
            next->layers.push_back({e,bitmaps.at(key),rect(source)});++next->stats.imageLayers;
        }
        impl_=std::move(next);return {};
    } catch(const detail::Failure& e){return e.error;}
      catch(const std::bad_alloc&){return SkinError{ErrorCode::AllocationFailed,"renderer","Skin render allocation failed"};}
      catch(const std::exception& e){return SkinError{ErrorCode::InvalidModel,"renderer",e.what()};}
      catch(...){return SkinError{ErrorCode::InvalidModel,"renderer","Unknown skin render failure"};}
}
bool SkinRenderer::draw(float width,float height) const noexcept {
    if(!impl_||!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)return false;
    const auto size=impl_->target->GetSize();
    if(width>size.width||height>size.height)return false;
    auto* t=impl_->target.Get();D2D1_MATRIX_3X2_F old{};t->GetTransform(&old);
    const float vw=float(impl_->resolution.width),vh=float(impl_->resolution.height);
    const float scale=std::min(width/vw,height/vh),ox=(width-vw*scale)*0.5f,oy=(height-vh*scale)*0.5f;
    const auto base=D2D1::Matrix3x2F::Scale(scale,scale)*D2D1::Matrix3x2F::Translation(ox,oy);
    t->SetTransform(D2D1::Matrix3x2F::Identity());
    t->PushAxisAlignedClip(D2D1::RectF(ox,oy,ox+vw*scale,oy+vh*scale),D2D1_ANTIALIAS_MODE_ALIASED);
    for(const auto& layer:impl_->layers) {
        const auto& e=layer.element;t->SetTransform(base);
        if(e.clip)t->PushAxisAlignedClip(rect(*e.clip),D2D1_ANTIALIAS_MODE_ALIASED);
        t->SetTransform(D2D1::Matrix3x2F::Rotation(float(std::remainder(e.rotation,360.0)),D2D1::Point2F(float(e.x+e.width/2),float(e.y+e.height/2)))*base);
        t->DrawBitmap(layer.bitmap.Get(),D2D1::RectF(float(e.x),float(e.y),float(e.x+e.width),float(e.y+e.height)),
            float(e.opacity*e.tint.a/255.0),
            (e.source||e.kind==ElementKind::Sprite)?D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR:D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,&layer.source);
        if(e.clip)t->PopAxisAlignedClip();
    }
    t->PopAxisAlignedClip();t->SetTransform(old);return true;
}
}
