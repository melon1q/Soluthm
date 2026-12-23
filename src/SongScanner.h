#pragma once
#include "SongLibrary.h"
#include "DirectoryWalk.h"
#include "SongLibrarySources.h"
#include "SongMetadataCache.h"
#include <set>

namespace bms {
struct SongIndexUpdate {
    std::vector<Chart> charts;
    std::vector<std::filesystem::path> folders;
    std::vector<std::wstring> warnings;
    bool complete{true};
};
inline void appendUniqueCharts(std::vector<Chart>& out,std::vector<Chart> input,std::set<std::wstring>& seen) {
    for(auto& chart:input)if(seen.insert(libraryPathKey(chart.path)).second)out.push_back(std::move(chart));
}
inline std::vector<Chart> snapshotSongLibraries(const SongLibrarySources& sources,const std::atomic_bool* cancelled=nullptr) {
    std::vector<Chart> out;std::set<std::wstring> seen;
    for(const auto& root:sources.scanRoots()) {
        if(cancelled&&*cancelled)break;
        SongMetadataCache cache(root,0,sources.cacheDirectory(root));
        appendUniqueCharts(out,cache.startupSnapshot(cancelled),seen);
    }
    return out;
}
// A targeted refresh retains immutable metadata for all other sources. Both
// workers publish an owned result; they never touch UI or selection objects.
inline SongIndexUpdate scanSongLibraries(const SongLibrarySources& sources,const std::atomic_bool* cancelled=nullptr,
    const LibraryProgress& progress={},const std::filesystem::path& target={},std::vector<Chart> previous={},
    std::vector<std::filesystem::path> previousFolders={}) {
    SongIndexUpdate update;std::set<std::wstring> seen;
    if(!target.empty())for(auto& c:previous)if(!libraryContains(target,c.path)&&seen.insert(libraryPathKey(c.path)).second)update.charts.push_back(std::move(c));
    if(!target.empty())for(auto& folder:previousFolders)if(!libraryContains(target,folder))update.folders.push_back(std::move(folder));
    const auto roots=target.empty()?sources.scanRoots():std::vector<std::filesystem::path>{target};
    for(size_t i=0;i<roots.size();++i) {
        if(cancelled&&*cancelled)return {};
        const auto& root=roots[i];std::error_code ec;
        if(!std::filesystem::is_directory(root,ec)) {update.warnings.push_back(L"연결되지 않은 라이브러리: "+root.wstring());continue;}
        try {
            std::vector<std::filesystem::path> unreadable;
            auto charts=scanSongFolder(root,cancelled,[&](size_t done,size_t total){if(progress)progress(i*1000+(total?done*1000/total:0),roots.size()*1000);},0,true,sources.cacheDirectory(root),&unreadable);
            if(cancelled&&cancelled->load())return {};
            SongMetadataCache(root,0,sources.cacheDirectory(root)).saveStartupSnapshot(charts);
            appendUniqueCharts(update.charts,std::move(charts),seen);
            for(const auto& folder:unreadable)update.warnings.push_back(L"읽지 못한 폴더: "+folder.wstring());
        } catch(const LibraryError& error) {if(cancelled&&*cancelled)return {};update.warnings.push_back(error.message);}
        walkDirectory(root,[&](const std::filesystem::directory_entry& entry,int) {
            if(cancelled&&*cancelled)return WalkStep::Stop;
            std::error_code status;
            if(!entry.is_directory(status))return WalkStep::Skip;
            const auto attributes=GetFileAttributesW(entry.path().c_str());
            if(entry.path().filename()==L".soluthm-index"||entry.path().filename()==L".sevenmania-index"||(attributes!=INVALID_FILE_ATTRIBUTES&&(attributes&FILE_ATTRIBUTE_REPARSE_POINT)))return WalkStep::Skip;
            update.folders.push_back(entry.path());
            return WalkStep::Enter;
        },[](const std::filesystem::path&){}); // reported by the chart scan above
        if(cancelled&&*cancelled)return {};
        if(progress)progress((i+1)*1000,roots.size()*1000);
    }
    return update;
}
}
