#pragma once
#include "Lr2Parser.h"
#include <array>
#include <charconv>
#include <string>
#include <vector>

namespace sevenmania::skin::lr2 {
struct ImageSource { std::array<int,10> values{}; std::vector<std::array<int,19>> destinations; };
struct ImageModel { std::vector<std::string> images; std::vector<ImageSource> sources; };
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
