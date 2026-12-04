#pragma once
#include "Lr2Parser.h"
#include <algorithm>

// Finds the .lr2skin files under a folder so a settings page can offer them per screen.
namespace soluthm::skin::lr2 {
struct SkinEntry {
    std::filesystem::path file;
    Header header;
};
struct SkinSearchLimits {
    int depth=8;
    std::size_t entries=50000, skins=512;
};

// Only headers are read: includes and images are not opened, and every screen type is listed.
inline std::vector<SkinEntry> findSkins(const std::filesystem::path& root,const SkinSearchLimits& limits={}) {
    std::vector<SkinEntry> skins;
    std::error_code error;
    std::filesystem::recursive_directory_iterator it(root,std::filesystem::directory_options::skip_permission_denied,error);
    std::size_t entries=0;
    for(;!error&&it!=std::filesystem::recursive_directory_iterator{};it.increment(error)) {
        if(++entries>limits.entries||skins.size()>=limits.skins)break;
        if(it.depth()>=limits.depth)it.disable_recursion_pending();
        const auto& path=it->path();
        if(_wcsicmp(path.extension().c_str(),L".lr2skin")!=0&&_wcsicmp(path.extension().c_str(),L".lr2ss")!=0)continue;
        std::error_code status;
        if(!it->is_regular_file(status))continue;
        Options options;
        options.headerOnly=true;
        auto result=parse(path,options);
        if(result)skins.push_back({path,std::move(result.document->header)});
    }
    std::sort(skins.begin(),skins.end(),[](const SkinEntry& a,const SkinEntry& b) {
        return a.header.name!=b.header.name?a.header.name<b.header.name:a.file<b.file;
    });
    return skins;
}

// A theme is a folder directly inside a skin root. Empty for a file that is not inside one.
inline std::wstring themeName(const std::filesystem::path& file,const std::vector<std::filesystem::path>& roots) {
    for(const auto& root:roots) {
        if(root.empty())continue;
        const auto relative=file.lexically_normal().lexically_relative(root.lexically_normal());
        if(relative.empty()||*relative.begin()==L".."||!relative.has_parent_path())continue;
        return relative.begin()->wstring();
    }
    return {};
}
// Every theme under the roots, once each whatever the letter case, in name order.
inline std::vector<std::wstring> themeNames(const std::vector<SkinEntry>& skins,const std::vector<std::filesystem::path>& roots) {
    std::vector<std::wstring> names;
    for(const auto& skin:skins) {
        auto name=themeName(skin.file,roots);
        if(!name.empty()&&std::none_of(names.begin(),names.end(),[&](const auto& seen){return _wcsicmp(seen.c_str(),name.c_str())==0;}))
            names.push_back(std::move(name));
    }
    std::sort(names.begin(),names.end(),[](const auto& a,const auto& b){return _wcsicmp(a.c_str(),b.c_str())<0;});
    return names;
}
// The theme's skin of one screen type: `current` when it already belongs to the theme, else the first by path,
// from the first root that has one. Empty when the theme has none.
inline std::filesystem::path themeSkin(const std::vector<SkinEntry>& skins,const std::vector<std::filesystem::path>& roots,
    const std::wstring& theme,int type,const std::filesystem::path& current) {
    const auto inTheme=[&](const std::filesystem::path& file,const std::vector<std::filesystem::path>& under) {
        return _wcsicmp(themeName(file,under).c_str(),theme.c_str())==0;
    };
    if(!current.empty()&&inTheme(current,roots))
        for(const auto& skin:skins)
            if(skin.header.type==type&&_wcsicmp(skin.file.lexically_normal().c_str(),current.lexically_normal().c_str())==0)return skin.file;
    for(const auto& root:roots) {
        std::filesystem::path first;
        for(const auto& skin:skins)
            if(skin.header.type==type&&inTheme(skin.file,{root})&&(first.empty()||skin.file<first))first=skin.file;
        if(!first.empty())return first;
    }
    return {};
}
}
