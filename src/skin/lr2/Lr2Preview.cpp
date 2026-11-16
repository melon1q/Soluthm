#include "Lr2Preview.h"
#include "skin/SkinInternal.h"
#include <d2d1_1.h>
#include <d2d1effects.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <bit>
#include <fstream>
#include <limits>

namespace sevenmania::skin::lr2 {
using Microsoft::WRL::ComPtr;
namespace {
bool usesPreviewClock(int timer) {
    // Start input, ready and play can run from preview time zero.
    // Fadeout, failed and key-triggered timers need a game event.
    return timer<=0||timer==1||timer==40||timer==41;
}

std::filesystem::path assetPattern(std::string value) {
    std::replace(value.begin(),value.end(),'\\','/');
    return std::filesystem::path(detail::wide(value,"LR2 asset path")).lexically_normal();
}

std::filesystem::path resolveImagePath(const Document& document,const Diagnostic& location,const std::string& name) {
    const auto wildcard=name.find('*');
    if(wildcard==name.npos)return resolveAssetPath(document.root,location.source,name);
    if(name.find('*',wildcard+1)!=name.npos||name.find_first_of("/\\",wildcard)!=name.npos)
        throw std::runtime_error("Unsupported IMAGE wildcard pattern");
    const auto pattern=assetPattern(name);
    for(const auto& file:document.header.files) {
        if(file.defaultName.empty()||_wcsicmp(pattern.c_str(),assetPattern(file.pattern).c_str())!=0)continue;
        if(file.defaultName.find_first_of("/\\:*?|")!=file.defaultName.npos)
            throw std::runtime_error("CUSTOMFILE default must be a filename stem");
        auto resolved=name;
        resolved.replace(wildcard,1,file.defaultName);
        return resolveAssetPath(document.root,location.source,resolved);
    }
    throw std::runtime_error("IMAGE wildcard has no matching CUSTOMFILE default");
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
    struct Image {
        unsigned width, height;
        Bytes pixels;
        ComPtr<ID2D1Bitmap1> bitmap;
    };
    struct Layer {
        std::size_t image;
        ImageSource source;
        ImageGrid grid;
        ComPtr<ID2D1Effect> color;
    };
    unsigned width{}, height{};
    struct Note { std::size_t image; ImageGrid grid; int cycle,timer; };
    std::optional<std::array<PlayLane,8>> lanes;
    std::array<std::array<std::optional<Note>,playNoteParts>,8> notes;
    std::vector<Image> images;
    std::vector<Layer> layers;
    ComPtr<ID2D1DeviceContext> context;
};

PreviewScene::PreviewScene() : impl_(std::make_unique<Impl>()) {}
PreviewScene::~PreviewScene() = default;
std::size_t PreviewScene::imageCount() const noexcept {return impl_->images.size();}
std::size_t PreviewScene::layerCount() const noexcept {return impl_->layers.size();}

bool PreviewScene::load(const Document& document,std::vector<Diagnostic>& diagnostics,bool play) {
    auto next=std::make_unique<Impl>();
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
    const skin::Limits limits;
    std::uint64_t encodedBytes=0, decodedBytes=0;
    // A failed image still owns its index. Cache failures as well as successful decodes.
    struct CachedImage {
        std::optional<std::size_t> first;
        std::map<ColorKey,std::size_t> keyed;
    };
    std::map<std::filesystem::path,CachedImage> paths;
    struct Slot {bool visited{}; std::optional<std::size_t> image;};
    std::vector<Slot> slots(model->images.size());
    auto loadImage=[&](std::size_t index)->std::optional<std::size_t> {
        auto& slot=slots[index];
        if(slot.visited)return slot.image;
        slot.visited=true;
        const auto& [name,location,key]=model->images[index];
        try {
            const auto path=resolveImagePath(document,location,name);
            auto [entry,inserted]=paths.try_emplace(path);
            auto& cached=entry->second;
            const auto checkBudget=[&](std::uint64_t size) {
                if(next->images.size()>=limits.files)throw std::runtime_error("Image count limit exceeded");
                if(size>limits.totalDecodedImageBytes-decodedBytes)
                    throw std::runtime_error("Decoded image budget exceeded");
            };
            if(inserted) {
                auto extension=path.extension().wstring();
                for(auto& c:extension)if(c>=L'A'&&c<=L'Z')c+=L'a'-L'A';
                if(extension!=L".png"&&extension!=L".jpg"&&extension!=L".jpeg"&&extension!=L".bmp"&&extension!=L".dds"&&extension!=L".tga")
                    throw std::runtime_error("Unsupported image format (expected PNG, JPEG, BMP, DDS or TGA)");
                std::error_code ec;
                const auto size=std::filesystem::file_size(path,ec);
                if(ec||size==0||size>limits.fileBytes||size>limits.totalBytes-encodedBytes)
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
                if(extension==L".dds")pixels=decodeDds(factory.Get(),resource,limits,limits.totalDecodedImageBytes-decodedBytes);
                else if(extension==L".tga")pixels=decodeTga(resource,limits,limits.totalDecodedImageBytes-decodedBytes,hasAlpha);
                else {
                    detail::imageInfo(resource,limits,true);
                    checkBudget(std::uint64_t(resource.width)*resource.height*4);
                    pixels=detail::decodeImage(factory.Get(),resource,&hasAlpha);
                }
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
    for(auto& source:model->sources) {
        const auto& location=source.location;
        const int index=source.values[1];
        const bool solid=index==110||index==111;
        if(source.destinations.empty()) {warn(location,"SRC_IMAGE has no valid DST_IMAGE"); continue;}
        if(!solid&&(index<0||index>=100||std::size_t(index)>=source.imageCount)) {
            warn(location,"Unsupported or undeclared SRC_IMAGE index: "+std::to_string(index)); continue;
        }
        if(source.blend<0||source.blend>2) {
            warn(location,"Unsupported DST_IMAGE blend: "+std::to_string(source.blend)); continue;
        }
        if(!usesPreviewClock(source.timer)) {
            warn(location,"DST_IMAGE gameplay timer is inactive in preview: "+std::to_string(source.timer)); continue;
        }
        bool visible=true;
        for(const int condition:source.conditions) {
            if(!condition)continue;
            if(condition==std::numeric_limits<int>::min()) {visible=false; break;}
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
        if(solid) {
            auto& slot=solidImages[index-110];
            if(!slot) {
                const BYTE gray=index==110?0:255;
                next->images.push_back({1,1,{gray,gray,gray,255},{}});
                slot=next->images.size()-1;
            }
            image=slot;
            source.values[8]=source.values[9]=0;
        } else image=loadImage(static_cast<std::size_t>(index));
        if(!image) {warn(location,"SRC_IMAGE refers to unavailable IMAGE "+std::to_string(index)); continue;}
        const auto& pixels=next->images[*image];
        const auto grid=solid?std::optional(ImageGrid{0,0,1,1,1,1}):
            imageGrid(source,static_cast<int>(pixels.width),static_cast<int>(pixels.height));
        if(!grid) {warn(location,"SRC_IMAGE rectangle or sprite grid exceeds image bounds"); continue;}
        if(!usesPreviewClock(source.values[9])) {
            warn(location,"SRC_IMAGE gameplay timer is inactive; showing its first sprite frame");
            source.values[8]=0;
        } else if(source.timer>0||source.values[9]>0)
            warn(location,"Gameplay timer simulated with the preview clock");
        next->layers.push_back({*image,std::move(source),*grid,{}});
    }
    if(play) {
        std::array<PlayLane,8> lanes{};
        for(std::size_t lane=0;lane<lanes.size();++lane) {
            const auto& dst=model->tapDestinations[lane];
            if(!dst||(*dst)[1]<0||(*dst)[2]<0||
                std::int64_t((*dst)[1])+(*dst)[3]>next->width||
                std::int64_t((*dst)[2])+(*dst)[4]>next->height) {
                diagnostics.push_back({{},0,"Missing or out-of-bounds DST_NOTE lane "+std::to_string(lane),true});
                return false;
            }
            const auto& key=*dst;
            lanes[lane]={key[1],key[1]+key[3],key[2]+key[4],key[4]};
        }
        next->lanes=lanes;
        for(std::size_t lane=0;lane<lanes.size();++lane) {
          for(std::size_t part=0;part<playNoteParts;++part) {
            const auto& source=model->noteSources[lane][part];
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
            warn(source?source->location:Diagnostic{},"Using native note for LR2 lane "+std::to_string(lane));
          }
        }
    }
    if(next->layers.empty()&&!play) {
        diagnostics.push_back({{},0,"No supported IMAGE/SRC_IMAGE/DST_IMAGE layers were loaded",true});
        return false;
    }
    impl_=std::move(next);
    return true;
}

std::optional<std::array<PlayLane,8>> PreviewScene::playLanes(int width,int height) const noexcept {
    if(!impl_->lanes||width<=0||height<=0)return std::nullopt;
    auto lanes=*impl_->lanes;
    const float scale=std::min(float(width)/impl_->width,float(height)/impl_->height);
    const float dx=(width-impl_->width*scale)*.5f,dy=(height-impl_->height*scale)*.5f;
    for(auto& lane:lanes) {
        lane.left=int(std::lround(dx+lane.left*scale));
        lane.right=int(std::lround(dx+lane.right*scale));
        lane.noteBottom=int(std::lround(dy+lane.noteBottom*scale));
        lane.noteHeight=std::max(1,int(std::lround(lane.noteHeight*scale)));
        if(lane.right<=lane.left)return std::nullopt;
    }
    return lanes;
}

NoteSprite PreviewScene::noteSprite(int lane,double milliseconds,PlayNotePart part,double heldMilliseconds) const noexcept {
    const auto index=static_cast<std::size_t>(part);
    if(lane<0||lane>=8||index>=playNoteParts)return {};
    const auto& parts=impl_->notes[lane];
    const auto& note=parts[index]||part!=PlayNotePart::HeldBody?parts[index]:parts[static_cast<std::size_t>(PlayNotePart::Body)];
    if(!note)return {};
    // 7KEY hold timers are 70 (scratch) through 77 (key 7).
    const double elapsed=note->timer<=0?milliseconds:note->timer==70+lane?heldMilliseconds:-1;
    const auto& grid=note->grid;
    const int count=grid.columns*grid.rows;
    const int frame=note->cycle>0&&elapsed>=0&&std::isfinite(elapsed)?
        std::min(count-1,int(std::fmod(elapsed,double(note->cycle))*count/note->cycle)):0;
    return {impl_->images[note->image].bitmap.Get(),float(grid.x+frame%grid.columns*grid.width),
        float(grid.y+frame/grid.columns*grid.height),float(grid.width),float(grid.height)};
}

void PreviewScene::releaseDevice() {
    for(auto& layer:impl_->layers)layer.color.Reset();
    for(auto& image:impl_->images)image.bitmap.Reset();
    impl_->context.Reset();
}

bool PreviewScene::prepare(ID2D1DeviceContext* target) {
    if(!target)return false;
    if(impl_->context.Get()==target)return true;
    releaseDevice();
    const auto properties=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
    for(auto& image:impl_->images) {
        if(FAILED(target->CreateBitmap(D2D1::SizeU(image.width,image.height),image.pixels.data(),
                                      image.width*4,&properties,&image.bitmap))) {
            releaseDevice();
            return false;
        }
    }
    for(auto& layer:impl_->layers) {
        const bool colored=std::any_of(layer.source.destinations.begin(),layer.source.destinations.end(),
            [](const Destination& key){return key[7]!=255||key[8]!=255||key[9]!=255;});
        if(!colored && layer.source.blend!=2)continue;
        if(FAILED(target->CreateEffect(CLSID_D2D1ColorMatrix,&layer.color)) ||
           FAILED(layer.color->SetValue(D2D1_COLORMATRIX_PROP_ALPHA_MODE,D2D1_COLORMATRIX_ALPHA_MODE_PREMULTIPLIED))) {
            releaseDevice();
            return false;
        }
        layer.color->SetInput(0,impl_->images[layer.image].bitmap.Get());
    }
    impl_->context=target;
    return true;
}

void PreviewScene::draw(ID2D1DeviceContext* target,double milliseconds,int width,int height) const {
    if(!target||impl_->context.Get()!=target||width<=0||height<=0)return;
    const float scale=std::min(float(width)/impl_->width,float(height)/impl_->height);
    const float w=impl_->width*scale, h=impl_->height*scale;
    const float offsetX=(width-w)*.5f, offsetY=(height-h)*.5f;
    D2D1_MATRIX_3X2_F previous{};
    target->GetTransform(&previous);
    using D2D1::Matrix3x2F;
    target->SetTransform(Matrix3x2F::Identity());
    target->PushAxisAlignedClip(D2D1::RectF(offsetX,offsetY,offsetX+w,offsetY+h),D2D1_ANTIALIAS_MODE_ALIASED);
    for(const auto& layer:impl_->layers) {
        const auto frame=sampleImage(layer.source,layer.grid,milliseconds,w,h,impl_->width,impl_->height);
        if(!frame||frame->alpha==0||frame->width<=0||frame->height<=0)continue;
        const float x=offsetX+frame->x, y=offsetY+frame->y;
        const auto rotation=Matrix3x2F::Rotation(frame->angle,
            D2D1::Point2F(x+frame->width*frame->pivotX,y+frame->height*frame->pivotY));
        const auto src=D2D1::RectF(float(frame->sourceX),float(frame->sourceY),
            float(frame->sourceX+frame->sourceWidth),float(frame->sourceY+frame->sourceHeight));
        if(!layer.color) {
            target->SetTransform(rotation);
            target->DrawBitmap(impl_->images[layer.image].bitmap.Get(),
                D2D1::RectF(x,y,x+frame->width,y+frame->height),frame->alpha,
                layer.source.filter?D2D1_BITMAP_INTERPOLATION_MODE_LINEAR:D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR,src);
        } else {
            // The effect applies the matrix in straight alpha and premultiplies the result.
            const D2D1_MATRIX_5X4_F color{
                frame->red,0,0,0, 0,frame->green,0,0, 0,0,frame->blue,0, 0,0,0,frame->alpha, 0,0,0,0};
            layer.color->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX,color);
            target->SetTransform(Matrix3x2F::Scale(frame->width/frame->sourceWidth,frame->height/frame->sourceHeight)*
                                 Matrix3x2F::Translation(x,y)*rotation);
            const auto origin=D2D1::Point2F();
            target->DrawImage(layer.color.Get(),&origin,&src,
                layer.source.filter?D2D1_INTERPOLATION_MODE_LINEAR:D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
                layer.source.blend==2?D2D1_COMPOSITE_MODE_PLUS:D2D1_COMPOSITE_MODE_SOURCE_OVER);
        }
    }
    target->PopAxisAlignedClip();
    target->SetTransform(previous);
}
}
