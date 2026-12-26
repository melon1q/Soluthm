#include "VideoFrameScaler.h"
#include <cstdlib>
#include <iostream>
#include <new>
#include <stdexcept>
#include <tuple>
static bool tracking=false;
static size_t allocations=0;
void* operator new(size_t size){if(tracking)++allocations;if(void* p=std::malloc(size?size:1))return p;throw std::bad_alloc();}
void operator delete(void* p) noexcept{std::free(p);}
void operator delete(void* p,size_t) noexcept{std::free(p);}
static void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
// Independent, slow four-tap reference with the original two-stage integer rounding.
static std::vector<uint32_t> reference(const std::vector<uint32_t>& input,int sw,int sh,int w,int h){
    std::vector<uint32_t> result(size_t(w)*h);
    const auto blend=[](uint32_t a,uint32_t b,unsigned t){uint32_t out=0;for(unsigned shift=0;shift<32;shift+=8)out|=(( ((a>>shift)&255)*(256-t)+((b>>shift)&255)*t)>>8)<<shift;return out;};
    for(int y=0;y<h;++y)for(int x=0;x<w;++x){
        const double px=std::clamp((x+.5)*sw/w-.5,0.0,double(sw-1)),py=std::clamp((y+.5)*sh/h-.5,0.0,double(sh-1));
        const int x0=int(px),y0=int(py),x1=std::min(x0+1,sw-1),y1=std::min(y0+1,sh-1);
        const auto wx=unsigned(std::lround((px-x0)*256)),wy=unsigned(std::lround((py-y0)*256));
        result[size_t(y)*w+x]=blend(blend(input[size_t(y0)*sw+x0],input[size_t(y0)*sw+x1],wx),blend(input[size_t(y1)*sw+x0],input[size_t(y1)*sw+x1],wx),wy);
    }return result;
}
static void checkNv12Scaling(VideoFrameScaler& scaler) {
    constexpr int sw = 16, sh = 12;
    std::vector<uint8_t> plane(nv12::bytes(sw, sh));
    uint32_t state = 17;
    for (auto& sample : plane) {
        state = state * 1664525u + 1013904223u;
        sample = static_cast<uint8_t>(state >> 24);
    }
    std::vector<uint32_t> decoded(sw * sh), output;
    for (const auto matrix : {nv12::Matrix::Bt601, nv12::Matrix::Bt709}) {
        for (const bool fullRange : {false, true}) {
            nv12::toBgra(plane.data(), sw, sh, matrix, fullRange, decoded.data());
            for (const auto& [w, h] : {std::pair{sw, sh}, {9, 5}, {23, 17}, {sw, sh}}) {
                const auto expected = reference(decoded, sw, sh, w, h);
                scaler.scaleNv12(plane.data(), sw, sh, matrix, fullRange, w, h, output);
                require(output == expected, "direct NV12 scaling changed pixels");

                constexpr uint32_t untouched = 0x12345678u;
                std::fill(output.begin(), output.end(), untouched);
                const VideoFrameScaler::Region hud{1, 1, w - 1, h - 1};
                scaler.scaleRegions(plane.data(), sw, sh, matrix, fullRange, w, h, std::span(&hud, 1), output);
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x < w; ++x) {
                        const size_t i = static_cast<size_t>(y) * w + x;
                        const bool inside = x >= hud.left && x < hud.right && y >= hud.top && y < hud.bottom;
                        require(output[i] == (inside ? expected[i] : untouched), "NV12 HUD region changed pixels");
                    }
            }
        }
    }
}
int main(){try{
    VideoFrameScaler scaler;std::vector<uint32_t> output;
    for(const auto [sw,sh,w,h]:{std::tuple{1,1,9,7},{9,7,1,1},{3,5,17,11},{17,11,3,5},{31,23,31,23},{31,23,1,59},{1,23,51,1}}){
        std::vector<uint32_t> input(size_t(sw)*sh);uint32_t state=17;
        for(auto& pixel:input){state=state*1664525u+1013904223u;pixel=state;}
        const auto expected=reference(input,sw,sh,w,h);
        for(int repeat=0;repeat<3;++repeat){require(scaler.scale(sw,sh,input,w,h,output),"scale failed");require(output==expected,"pixel mismatch");}
        auto inplace=input;require(scaler.scale(sw,sh,inplace,w,h,inplace)&&inplace==expected,"in-place mismatch");
    }
    std::vector<uint32_t> input(1920*1080,0xff987654u);
    for(const auto [w,h]:{std::pair{1280,720},{1920,1080}}){
        require(scaler.scale(1920,1080,input,w,h,output),"warmup failed");
        allocations=0;tracking=true;
        const bool ok=scaler.scale(1920,1080,input,w,h,output);tracking=false;
        require(ok&&allocations==0,"warmed scaler allocated scratch memory");
    }
    const auto saved=output;require(!scaler.scale(0,1,input,1,1,output),"accepted zero source");
    require(!scaler.scale(9999,9999,input,1,1,output),"accepted short input");
    require(!scaler.scale(1,1,input,100000,100000,output),"accepted oversized output");require(output==saved,"invalid call changed output");
    checkNv12Scaling(scaler);
    std::cout<<"Video scaler: RGB/NV12 pixels, resize, aliasing, limits and zero warmed allocations passed\n";
}catch(const std::exception& e){tracking=false;std::cerr<<e.what()<<'\n';return 1;}return 0;}
