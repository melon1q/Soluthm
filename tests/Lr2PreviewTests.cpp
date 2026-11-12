#include "skin/lr2/Lr2Preview.h"
#include "SkinRenderTestSupport.h"
#include <d2d1_1.h>
#include <array>

using namespace skin_test;
using namespace sevenmania::skin::lr2;

namespace {
struct PreviewSurface : Surface {
    ComPtr<ID2D1DeviceContext> drawing;
    PreviewSurface(unsigned w=640,unsigned h=480) : Surface(w,h,D3D_DRIVER_TYPE_WARP) {
        ComPtr<IDXGIDevice> dxgi;
        ComPtr<IDXGISurface> surface;
        ComPtr<ID2D1Device> d2d;
        ComPtr<ID2D1Bitmap1> bitmap;
        hr(device.As(&dxgi));
        hr(texture.As(&surface));
        hr(D2D1CreateDevice(dxgi.Get(),nullptr,&d2d));
        hr(d2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,&drawing));
        const auto properties=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
        hr(drawing->CreateBitmapFromDxgiSurface(surface.Get(),&properties,&bitmap));
        drawing->SetTarget(bitmap.Get());
        drawing->SetDpi(96,96);
    }
    void render(const PreviewScene& scene,double time) {
        drawing->BeginDraw();
        drawing->Clear(D2D1::ColorF(0,0,0));
        scene.draw(drawing.Get(),time,width,height);
        hr(drawing->EndDraw());
        context->CopyResource(staging.Get(),texture.Get());
    }
    void pixel(unsigned x,unsigned y,int r,int g,int b,const char* message) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        hr(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped));
        const auto* p=static_cast<const BYTE*>(mapped.pData)+y*mapped.RowPitch+x*4;
        const std::array<int,3> actual{p[2],p[1],p[0]};
        context->Unmap(staging.Get(),0);
        if(std::abs(actual[0]-r)>2||std::abs(actual[1]-g)>2||std::abs(actual[2]-b)>2) {
            std::cerr<<"pixel ("<<x<<","<<y<<"): "<<actual[0]<<","<<actual[1]<<","<<actual[2]<<"\n";
            require(false,message);
        }
        require(true,message);
    }
    std::uint64_t frameSignature() {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        hr(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped));
        std::uint64_t signature=0;
        for(unsigned y=0;y<height;++y) {
            const auto* row=static_cast<const BYTE*>(mapped.pData)+y*mapped.RowPitch;
            for(unsigned x=0;x<width*4;x+=4)
                signature=(signature^row[x]^(unsigned(row[x+1])<<8)^(unsigned(row[x+2])<<16))*1099511628211ull;
        }
        context->Unmap(staging.Get(),0);
        return signature;
    }
};

const Bytes sheet{
    0,255,0,255, 0,255,0,255, 255,255,255,255, 255,255,255,255,
    0,255,0,255, 0,255,0,255, 255,255,255,255, 255,255,255,255
};
void fixture(const std::filesystem::path& path) {
    const auto assets=path.parent_path().parent_path()/"Shared";
    std::filesystem::create_directories(assets);
    std::filesystem::create_directories(path.parent_path());
    save(assets/"sheet.png",sheet,4,2);
    // 1x1 24-bit BMP with padded row, BGRA blue-gray.
    const unsigned char bmp[]{
        'B','M',58,0,0,0,0,0,0,0,54,0,0,0, 40,0,0,0,1,0,0,0,1,0,0,0,
        1,0,24,0,0,0,0,0,4,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 64,32,16,0
    };
    std::ofstream(assets/"bg.BMP",std::ios::binary).write(reinterpret_cast<const char*>(bmp),sizeof(bmp));
    std::ofstream(assets/"unsupported.gif",std::ios::binary).put('x');
    std::array<unsigned char,132> dds{};
    const auto field=[&](unsigned offset,std::uint32_t value) {
        for(unsigned i=0;i<4;++i)dds[offset+i]=static_cast<unsigned char>(value>>(i*8));
    };
    field(0,0x20534444); field(4,124); field(8,0x100f); field(12,1); field(16,1); field(20,4);
    field(76,32); field(80,0x41); field(88,32); field(92,0xff0000); field(96,0xff00);
    field(100,0xff); field(104,0xff000000); field(108,0x1000); field(128,0x80ff0000);
    std::ofstream(assets/"red.dds",std::ios::binary).write(reinterpret_cast<const char*>(dds.data()),dds.size());
    std::ofstream(path,std::ios::binary)<<
        "#INFORMATION,0,Phase 2 Graphics Test,SevenMania\n"
        "#CUSTOMFILE,Background,.\\LR2files\\Shared\\*.BMP,bg\n"
        "#IMAGE,LR2files\\Shared\\*.BMP\n"
        "#IMAGE,missing.png\n"
        "#IMAGE,../Shared/sheet.png\n"
        "#IMAGE,LR2files\\Shared\\sheet.png\n"
        "#IMAGE,LR2files\\Shared\\unsupported.gif\n"
        "#IMAGE,C:\\forbidden.png\n"
        "#IMAGE,LR2files\\Shared\\red.dds\n"
        "#INCLUDE,parts.csv\n";
    std::ofstream(path.parent_path()/"parts.csv",std::ios::binary)<<
        "#SRC_IMAGE,0,0,0,0,-1,-1,1,1,0,0\n"
        "#DST_IMAGE,0,0,0,0,640,480,0,255,255,255,255,1\n"
        "#SRC_IMAGE,0,2,0,0,4,2,2,1,1000,0\n"
        "#DST_IMAGE,0,1000,120,40,40,20,0,1,255,0,0,1,0,0,0,0\n"
        "#DST_IMAGE,0,0,40,40,40,20,0,255,255,255,0,1,0,0,0,0\n"
        "#SRC_IMAGE,0,3,2,0,2,2,1,1,0,0\n"
        "#DST_IMAGE,0,0,200,40,30,10,0,128,0,0,255,2,1,-90,7\n"
        "#SRC_IMAGE,0,6,0,0,-1,-1\n"
        "#DST_IMAGE,0,0,300,40,30,30,0,255,255,255,255\n"
        "#SRC_IMAGE,0,1,0,0,1,1\n"
        "#DST_IMAGE,0,0,0,0,10,10,0,255,255,255,255\n"
        "#SRC_IMAGE,0,4,0,0,1,1\n"
        "#DST_IMAGE,0,0,0,0,10,10,0,255,255,255,255\n"
        "#SRC_IMAGE,0,5,0,0,1,1\n"
        "#DST_IMAGE,0,0,0,0,10,10,0,255,255,255,255\n"
        "#SRC_IMAGE,0,2,4,0,1,1\n"
        "#DST_IMAGE,0,0,0,0,10,10,0,255,255,255,255\n"
        "#SRC_IMAGE,0,99,0,0,1,1\n"
        "#DST_IMAGE,0,0,0,0,10,10,0,255,255,255,255\n";
}
}

int wmain(int argc,wchar_t** argv) try {
    require(argc==2||argc==3,"expected output directory or --real FILE");
    const HRESULT initialized=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    hr(initialized);
    struct Apartment {~Apartment(){CoUninitialize();}} apartment;
    if(argc==3) {
        require(std::wstring_view(argv[1])==L"--real-fhd","expected --real-fhd");
        Options options;
        options.previewIncludes=true;
        auto result=parse(argv[2],options);
        if(!result)for(const auto& diagnostic:result.diagnostics)
            if(diagnostic.error)std::cerr<<diagnostic.line<<": "<<diagnostic.message<<"\n";
        require(bool(result),"real LR2 parse failed");
        result.document->header.width=1920;
        result.document->header.height=1080;
        PreviewScene scene;
        const bool loaded=scene.load(*result.document,result.diagnostics);
        for(const auto& diagnostic:result.diagnostics)
            std::cout<<diagnostic.line<<": "<<diagnostic.message<<"\n";
        require(loaded,"real LR2 scene failed");
        PreviewSurface output(960,540);
        require(scene.prepare(output.drawing.Get()),"real LR2 upload failed");
        output.render(scene,750);
        const auto early=output.frameSignature();
        output.render(scene,1250);
        const auto later=output.frameSignature();
        require(early&&later&&early!=later,"real LR2 animation changes rendered pixels");
        std::cout<<scene.imageCount()<<" textures, "<<scene.layerCount()<<" layers\n";
        return 0;
    }
    const auto path=std::filesystem::path(argv[1])/"LR2files"/"Play"/"play.lr2skin";
    fixture(path);
    auto result=parse(path);
    require(bool(result),"fixture parse");
    PreviewScene scene;
    require(scene.load(*result.document,result.diagnostics),"fixture image load");
    require(scene.imageCount()==3&&scene.layerCount()==4,"deduplicated images and valid layers");
    for(const auto token:{"missing.png","Unsupported image format","relative literal path","index: 99","exceeds image bounds"})
        require(std::any_of(result.diagnostics.begin(),result.diagnostics.end(),
            [&](const auto& d){return d.line!=0&&d.message.find(token)!=std::string::npos;}),"expected diagnostic with line number");

    PreviewSurface first;
    require(scene.prepare(first.drawing.Get()),"first upload");
    first.render(scene,0);
    first.pixel(50,50,0,255,0,"first sprite frame over background at LR2 top-left");
    first.pixel(95,50,16,32,64,"uncovered background");
    first.pixel(195,60,16,32,192,"rotated additive tinted cropped sprite");
    first.pixel(215,45,16,32,64,"unrotated destination must be empty");
    first.pixel(310,50,136,16,32,"premultiplied DDS over BMP");
    first.render(scene,500);
    first.pixel(90,50,136,80,32,"second sprite with interpolated position, RGB and opacity");
    first.pixel(50,50,16,32,64,"sprite moved away");
    first.render(scene,1000);
    first.pixel(50,50,0,255,0,"destination and sprite loops");

    scene.releaseDevice();
    std::filesystem::remove(path.parent_path().parent_path()/"Shared"/"sheet.png");
    PreviewSurface recreated;
    require(scene.prepare(recreated.drawing.Get()),"recreated GPU device uploads cached pixels");
    recreated.render(scene,500);
    recreated.pixel(90,50,136,80,32,"cached image after device recreation");
    fixture(path);
    require(scene.load(*result.document,result.diagnostics),"reload scene");
    require(scene.prepare(recreated.drawing.Get()),"reloaded upload");
    recreated.render(scene,0);
    recreated.pixel(50,50,0,255,0,"reloaded scene render");
    std::cout<<checks<<" LR2 preview checks passed\n";
    return 0;
} catch(const std::exception& e) {
    std::cerr<<e.what()<<"\n";
    return 1;
}
