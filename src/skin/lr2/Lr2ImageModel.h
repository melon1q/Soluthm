#pragma once
#include "Lr2Parser.h"
#include <array>
#include <charconv>
#include <string>
#include <vector>
#include <algorithm>
#include <cmath>

namespace sevenmania::skin::lr2 {
struct ImageSource { std::array<int,10> values{}; std::vector<std::array<int,19>> destinations; };
struct ImageModel { std::vector<std::string> images; std::vector<ImageSource> sources; };
struct ImageFrame { float x{},y{},width{},height{},alpha{}; int sourceX{},sourceY{},sourceWidth{},sourceHeight{}; };
// A preview can evaluate an already parsed image without reading or decoding a file.
// This first evaluator covers linear destination interpolation and a sprite grid.
inline std::optional<ImageFrame> sampleImage(const ImageSource& source,int imageWidth,int imageHeight,
                                             double milliseconds,float outputWidth,float outputHeight,
                                             unsigned designWidth,unsigned designHeight) noexcept {
    if(source.destinations.empty()||imageWidth<=0||imageHeight<=0||!designWidth||!designHeight||!std::isfinite(milliseconds)||milliseconds<0||outputWidth<=0||outputHeight<=0)return std::nullopt;
    const auto& v=source.values;int x=v[2],y=v[3],w=v[4]==-1?imageWidth:v[4],h=v[5]==-1?imageHeight:v[5];
    const int cols=std::max(1,v[6]),rows=std::max(1,v[7]);
    if(x<0||y<0||w<=0||h<=0||x>imageWidth-w||y>imageHeight-h||w%cols||h%rows||cols>4096||rows>4096)return std::nullopt;
    const auto* a=&source.destinations.front();const auto* b=a;
    for(const auto& d:source.destinations){if(d[0]<=milliseconds)a=&d;else {b=&d;break;}b=a;}
    float t=0;if(b!=a&&b->at(0)>a->at(0))t=float(std::clamp((milliseconds-a->at(0))/double(b->at(0)-a->at(0)),0.0,1.0));
    auto lerp=[&](int i){return float(a->at(i))+(float(b->at(i))-float(a->at(i)))*t;};
    float dx=lerp(1),dy=lerp(2),dw=lerp(3),dh=lerp(4);
    if(dw<0){dx+=dw;dw=-dw;}if(dh<0){dy+=dh;dh=-dh;}
    const auto count=cols*rows;int frame=0;if(v[8]>0)frame=int(std::fmod(milliseconds,double(v[8]))*count/v[8]);
    const int fw=w/cols,fh=h/rows;
    return ImageFrame{dx*outputWidth/designWidth,(float(designHeight)-dy-dh)*outputHeight/designHeight,
        dw*outputWidth/designWidth,dh*outputHeight/designHeight,std::clamp(lerp(6)/255.0f,0.0f,1.0f),
        x+(frame%cols)*fw,y+(frame/cols)*fh,fw,fh};
}
// Preserves declaration order and all numeric SOURCE/DESTINATION slots.
// Image files and GPU resources are deliberately not opened here.
inline std::optional<ImageModel> imageModel(const Document& document) {
    ImageModel out;
    auto read=[](const Command& c,std::size_t index,int& value){
        if(index>=c.fields.size()||c.fields[index].empty()){value=0;return true;}
        const auto& s=c.fields[index];auto [p,e]=std::from_chars(s.data(),s.data()+s.size(),value);
        return e==std::errc{}&&p==s.data()+s.size();
    };
    bool current=false;
    for(const auto& c:document.commands){
        if(!c.enabled)continue;
        if(c.name=="IMAGE") {if(c.fields.size()<2)return std::nullopt;out.images.push_back(c.fields[1]);}
        else if(c.name=="SRC_IMAGE") {
            ImageSource source;for(std::size_t i=0;i<source.values.size();++i)if(!read(c,i+1,source.values[i]))return std::nullopt;
            out.sources.push_back(std::move(source));current=true;
        } else if(c.name=="DST_IMAGE"&&current) {
            std::array<int,19> destination{};for(std::size_t i=0;i<destination.size();++i)if(!read(c,i+2,destination[i]))return std::nullopt;
            out.sources.back().destinations.push_back(destination);
        }
    }
    return out;
}
}
