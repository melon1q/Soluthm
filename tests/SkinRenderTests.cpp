#include "skin/SkinRenderer.h"
#include <d3d11.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <iostream>
#include <cmath>
#include <limits>
#include <fstream>
#include <algorithm>

using namespace sevenmania::skin;
using Microsoft::WRL::ComPtr;
namespace {
unsigned checks{};
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
void hr(HRESULT result){if(FAILED(result))throw std::runtime_error("DirectX/WIC operation failed: "+std::to_string(static_cast<unsigned>(result)));}
struct Surface {
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11Texture2D> texture,staging;ComPtr<ID2D1Factory> factory;ComPtr<ID2D1RenderTarget> target;
    unsigned width,height;
    Surface(unsigned w,unsigned h,D3D_DRIVER_TYPE driver):width(w),height(h) {
        hr(D3D11CreateDevice(nullptr,driver,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&context));
        D3D11_TEXTURE2D_DESC d{};d.Width=w;d.Height=h;d.MipLevels=1;d.ArraySize=1;
        d.Format=DXGI_FORMAT_B8G8R8A8_UNORM;d.SampleDesc.Count=1;d.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        hr(device->CreateTexture2D(&d,nullptr,&texture));
        d.BindFlags=0;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        hr(device->CreateTexture2D(&d,nullptr,&staging));
        ComPtr<IDXGISurface> surface;hr(texture.As(&surface));
        hr(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf()));
        hr(factory->CreateDxgiSurfaceRenderTarget(surface.Get(),D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(d.Format,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96),&target));
    }
    Bytes render(const SkinRenderer& renderer) {
        target->BeginDraw();target->Clear(D2D1::ColorF(0,0,0,1));
        const auto previous=D2D1::Matrix3x2F::Translation(7,9);target->SetTransform(previous);
        require(renderer.draw(float(width),float(height)),"draw failed");
        D2D1_MATRIX_3X2_F after;target->GetTransform(&after);
        require(after._31==7&&after._32==9,"caller transform not restored");
        hr(target->EndDraw());
        context->CopyResource(staging.Get(),texture.Get());D3D11_MAPPED_SUBRESOURCE m{};
        hr(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&m));Bytes pixels(std::size_t(width)*height*4);
        for(unsigned y=0;y<height;++y)std::copy_n(static_cast<const BYTE*>(m.pData)+std::size_t(y)*m.RowPitch,width*4,pixels.data()+std::size_t(y)*width*4);
        context->Unmap(staging.Get(),0);return pixels;
    }
};
void save(const std::filesystem::path& path,const Bytes& pixels,unsigned w,unsigned h) {
    ComPtr<IWICImagingFactory> f;ComPtr<IWICStream> stream;ComPtr<IWICBitmapEncoder> encoder;ComPtr<IWICBitmapFrameEncode> frame;
    hr(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&f)));
    hr(f->CreateStream(&stream));hr(stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE));
    hr(f->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder));hr(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache));
    hr(encoder->CreateNewFrame(&frame,nullptr));hr(frame->Initialize(nullptr));hr(frame->SetSize(w,h));
    auto format=GUID_WICPixelFormat32bppBGRA;hr(frame->SetPixelFormat(&format));
    hr(frame->WritePixels(h,w*4,static_cast<UINT>(pixels.size()),const_cast<BYTE*>(pixels.data())));hr(frame->Commit());hr(encoder->Commit());
}
void verify(Surface& surface,const Bytes& pixels) {
    const double scale=std::min(surface.width/320.0,surface.height/180.0);
    const double ox=(surface.width-320*scale)/2,oy=(surface.height-180*scale)/2;
    const auto color=[&](double x,double y,int r,int g,int b) {
        const auto px=unsigned(ox+x*scale),py=unsigned(oy+y*scale);const auto i=(std::size_t(py)*surface.width+px)*4;
        const bool ok=std::abs(int(pixels[i])-b)<=2&&std::abs(int(pixels[i+1])-g)<=2&&std::abs(int(pixels[i+2])-r)<=2;
        if(!ok)std::cerr<<surface.width<<"x"<<surface.height<<" at "<<x<<","<<y<<": RGB "<<int(pixels[i+2])<<","<<int(pixels[i+1])<<","<<int(pixels[i])<<" expected "<<r<<","<<g<<","<<b<<"\n";
        require(ok,"rendered pixel mismatch");
    };
    color(50,50,255,128,128);color(30,30,255,0,0);color(70,70,0,255,0);color(90,90,0,0,255);
    color(190,30,128,128,128);color(230,90,0,0,255);color(205,110,0,0,0);
    color(30,150,0,0,255);color(115,150,255,255,0);color(105,150,0,0,0);
    color(270,30,0,0,255);color(270,70,128,128,128);color(5,5,0,0,0);
    require(pixels[0]==0&&pixels[1]==0&&pixels[2]==0,"contain margin not preserved");
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        if(argc<3)throw std::runtime_error("Usage: SevenManiaSkinRenderTests package.semaskin output-directory [--hardware]");
        hr(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
        struct Apartment {~Apartment(){CoUninitialize();}} apartment;
        const auto output=std::filesystem::path(argv[2]);std::filesystem::create_directories(output);
        auto loaded=SkinLoader{}.load(argv[1]);require(bool(loaded),"render fixture load failed");
        bool hardware=false,preview=false;
        for(int i=3;i<argc;++i) {
            const std::wstring option=argv[i];
            if(option==L"--hardware")hardware=true;
            else if(option==L"--preview")preview=true;
            else throw std::runtime_error("Unknown option");
        }
        const auto driver=hardware?D3D_DRIVER_TYPE_HARDWARE:D3D_DRIVER_TYPE_WARP;
        if(preview) {
            for(const auto& [screen,layout]:loaded.package->screens) {
                (void)layout;Surface surface(1920,1080,driver);SkinRenderer renderer;
                auto error=renderer.prepare(loaded.package,screen,surface.target.Get());
                if(error)throw std::runtime_error(error->path+": "+error->message);
                save(output/(std::string(screenName(screen))+".png"),surface.render(renderer),1920,1080);
                const auto stats=renderer.stats();std::cout<<screenName(screen)<<": "<<stats.imageLayers<<" image layers, "<<stats.decodedImages<<" decodes, "<<stats.uploadedBitmaps<<" bitmaps\n";
            }
            return 0;
        }
        for(const auto size:{Resolution{320,180},Resolution{640,480},Resolution{1920,1080},Resolution{2560,1440},Resolution{800,180}}) {
            Surface surface(size.width,size.height,driver);SkinRenderer renderer;
            auto error=renderer.prepare(loaded.package,ScreenKind::Result,surface.target.Get());
            if(error)throw std::runtime_error(error->path+": "+error->message);
            const auto stats=renderer.stats();
            require(stats.decodedImages==3,"identical images decoded more than once");
            require(stats.uploadedBitmaps==7&&stats.imageLayers==10,"tinted texture/alias cache not reused");
            auto pixels=surface.render(renderer);verify(surface,pixels);
            save(output/(std::to_wstring(size.width)+L"x"+std::to_wstring(size.height)+L".png"),pixels,size.width,size.height);
            for(int i=0;i<5;++i)surface.render(renderer);
            require(renderer.stats().decodedImages==stats.decodedImages&&renderer.stats().uploadedBitmaps==stats.uploadedBitmaps,"frame reloaded resources");
            require(!renderer.draw(0,100)&&!renderer.draw(std::numeric_limits<float>::quiet_NaN(),100),"invalid viewport accepted");
            require(bool(renderer.prepare({},ScreenKind::Result,surface.target.Get())),"null package accepted");
            require(bool(renderer.prepare(loaded.package,ScreenKind::Play,surface.target.Get())),"missing screen accepted");
            require(bool(renderer.prepare(loaded.package,ScreenKind::Result,nullptr)),"null target accepted");
            verify(surface,surface.render(renderer)); // failed switch retained old target/resources
            renderer.unload();require(!renderer.draw(320,180)&&renderer.stats().uploadedBitmaps==0,"unload failed");
        }
        Surface surface(320,180,driver);SkinRenderer renderer;
        for(int i=0;i<100;++i) {
            require(!renderer.prepare(loaded.package,ScreenKind::Result,surface.target.Get()),"repeat prepare failed");
            surface.render(renderer);renderer.unload();
        }
        {
            Surface replacement(640,480,driver);
            require(!renderer.prepare(loaded.package,ScreenKind::Result,surface.target.Get()),"old target prepare failed");
            require(!renderer.prepare(loaded.package,ScreenKind::Result,replacement.target.Get()),"target recreation prepare failed");
            verify(replacement,replacement.render(renderer));renderer.unload();
        }
        {
            auto jpeg=*loaded.package;
            const auto file=std::filesystem::path(argv[1]).parent_path()/L"pixel.jpg";
            std::ifstream input(file,std::ios::binary);
            require(bool(input),"JPEG fixture missing");
            const Bytes data{std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
            for(const auto* id:{"white","alias"}) {
                jpeg.manifest.resourcePaths.at(id).path="assets/images/pixel.jpg";
                jpeg.resources.at(id).path="assets/images/pixel.jpg";
                jpeg.resources.at(id).bytes=std::make_shared<const Bytes>(data);
            }
            require(!renderer.prepare(std::make_shared<const SkinPackage>(jpeg),ScreenKind::Result,surface.target.Get()),"JPEG render prepare failed");
            surface.render(renderer);renderer.unload();
        }
        auto invalid=*loaded.package;
        invalid.screens.at(ScreenKind::Result).elements.front().rotation=std::numeric_limits<double>::infinity();
        require(!SkinLoader{}.prepare(invalid),"nonfinite rotation accepted");
        invalid=*loaded.package;invalid.screens.at(ScreenKind::Result).elements.front().source=SkinRect{0,0,999,2};
        require(!SkinLoader{}.prepare(invalid),"out-of-bounds source accepted");
        invalid=*loaded.package;invalid.screens.at(ScreenKind::Result).elements.front().clip=SkinRect{0,0,-1,2};
        require(!SkinLoader{}.prepare(invalid),"invalid clip accepted");
        require(!renderer.prepare(loaded.package,ScreenKind::Result,surface.target.Get()),"baseline prepare failed");
        invalid=*loaded.package;invalid.resources.erase("white");
        require(bool(renderer.prepare(std::make_shared<const SkinPackage>(invalid),ScreenKind::Result,surface.target.Get())),"missing image accepted");
        verify(surface,surface.render(renderer));
        invalid=*loaded.package;
        auto corrupt=std::make_shared<Bytes>(*invalid.resources.at("white").bytes);
        for(std::size_t i=42;i<corrupt->size()-12;++i)(*corrupt)[i]=0;
        invalid.resources.at("white").bytes=corrupt;invalid.resources.at("alias").bytes=corrupt;
        require(bool(renderer.prepare(std::make_shared<const SkinPackage>(invalid),ScreenKind::Result,surface.target.Get())),"corrupt pixels accepted");
        verify(surface,surface.render(renderer));
        Limits limited;limited.totalDecodedImageBytes=160;SkinRenderer bounded(limited);
        require(bool(bounded.prepare(loaded.package,ScreenKind::Result,surface.target.Get())),"tint bitmap budget ignored");
        std::cout<<"Skin render checks: "<<checks<<"; 100 load/draw/unload cycles; "<<(driver==D3D_DRIVER_TYPE_WARP?"D3D11 WARP":"D3D11 hardware")<<"\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
