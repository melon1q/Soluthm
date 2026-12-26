#pragma once
#include "VideoNv12.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

// Owned by one decoder worker. Published frames never share these scratch rows.
class VideoFrameScaler {
    struct Axis { int first{}, second{}; unsigned weight{}; };
    int sourceWidth_{}, sourceHeight_{}, width_{}, height_{};
    std::vector<Axis> x_, y_;
    std::vector<uint32_t> first_, second_, decoded_;
    static void axis(std::vector<Axis>& result, int source, int target) {
        result.resize(static_cast<size_t>(target));
        for (int i=0;i<target;++i) {
            const double p=std::clamp((i+.5)*source/target-.5,0.0,double(source-1));
            const int a=static_cast<int>(p);
            result[static_cast<size_t>(i)]={a,std::min(a+1,source-1),static_cast<unsigned>(std::lround((p-a)*256))};
        }
    }
    static uint32_t mix(uint32_t a,uint32_t b,unsigned weight) {
        const unsigned inverse=256-weight;
        const auto rb=(((a&0x00ff00ffu)*inverse+(b&0x00ff00ffu)*weight)>>8)&0x00ff00ffu;
        const auto ga=((((a>>8)&0x00ff00ffu)*inverse+((b>>8)&0x00ff00ffu)*weight)>>8)&0x00ff00ffu;
        return rb|(ga<<8);
    }
    void prepare(int sw,int sh,int width,int height,std::vector<uint32_t>& output) {
        if(sw!=sourceWidth_||sh!=sourceHeight_||width!=width_||height!=height_) {
            axis(x_,sw,width);axis(y_,sh,height);
            first_.resize(static_cast<size_t>(width));second_.resize(static_cast<size_t>(width));
            sourceWidth_=sw;sourceHeight_=sh;width_=width;height_=height;
        }
        output.resize(static_cast<size_t>(width)*height);
    }
    template<class GetRow>
    void render(int left, int top, int right, int bottom, GetRow getRow, std::vector<uint32_t>& output) {
        int previousFirst=-1,previousSecond=-1;
        const auto horizontal=[&](int y,std::vector<uint32_t>& row) {
            const auto* source=getRow(y);
            for(int x=left;x<right;++x) {
                const auto& p=x_[static_cast<size_t>(x)];
                row[static_cast<size_t>(x)]=mix(source[p.first],source[p.second],p.weight);
            }
        };
        for(int y=top;y<bottom;++y) {
            const auto& p=y_[static_cast<size_t>(y)];
            if(p.first!=previousFirst) {
                if(p.first==previousSecond)first_.swap(second_);else horizontal(p.first,first_);
                previousFirst=p.first;previousSecond=-1;
            }
            if(p.second!=previousSecond){horizontal(p.second,second_);previousSecond=p.second;}
            auto* row=output.data()+static_cast<size_t>(y)*width_;
            for(int x=left;x<right;++x)row[x]=mix(first_[static_cast<size_t>(x)],second_[static_cast<size_t>(x)],p.weight);
        }
    }
public:
    struct Region {
        int left, top, right, bottom;
        bool operator==(const Region&) const = default;
    };
    // Preserve full-frame interpolation coordinates while decoding only the
    // source spans sampled by the CPU HUD. Other pixels are unspecified.
    void scaleRegions(const uint8_t* source, int sw, int sh, nv12::Matrix matrix, bool fullRange,
                      int width, int height, std::span<const Region> regions, std::vector<uint32_t>& output) {
        if (sw == width && sh == height) {
            output.resize(static_cast<size_t>(width) * height);
            for (const auto& r : regions)
                for (int y = r.top; y < r.bottom; ++y)
                    nv12::convertRow(source, sw, sh, matrix, fullRange, y, r.left, r.right,
                                     output.data() + static_cast<size_t>(y) * width);
            return;
        }
        prepare(sw,sh,width,height,output);
        decoded_.resize(sw);
        for (const auto& r : regions) {
            const int begin = x_[r.left].first, end = x_[r.right-1].second + 1;
            render(r.left,r.top,r.right,r.bottom,[&](int y) {
                nv12::convertRow(source,sw,sh,matrix,fullRange,y,begin,end,decoded_.data());
                return decoded_.data();
            },output);
        }
    }
    void scaleNv12(const uint8_t* source, int sw, int sh, nv12::Matrix matrix, bool fullRange,
                   int width, int height, std::vector<uint32_t>& output) {
        const Region canvas{0, 0, width, height};
        scaleRegions(source, sw, sh, matrix, fullRange, width, height, std::span(&canvas, 1), output);
    }
    bool scale(int sw,int sh,const std::vector<uint32_t>& input,int width,int height,std::vector<uint32_t>& output) {
        if(sw<=0||sh<=0||uint64_t(sw)*sh>input.size()||width<=0||height<=0||uint64_t(width)*height*4>256ull*1024*1024)return false;
        try {
            // Preserve the compatibility API's in-place behavior without penalizing decoder frames.
            if(&input==&output) {
                std::vector<uint32_t> separate;
                if(!scale(sw,sh,input,width,height,separate))return false;
                output=std::move(separate);return true;
            }
            if(sw==width&&sh==height) {
                output.assign(input.begin(),input.begin()+static_cast<ptrdiff_t>(size_t(sw)*sh));return true;
            }
            prepare(sw,sh,width,height,output);
            render(0,0,width,height,[&](int y){ return input.data()+size_t(y)*sw; },output);
            return true;
        }catch(...){return false;}
    }
};
