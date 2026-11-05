#pragma once
#include "SongSelection.h"
#include "SongGrouping.h"
#include "SongLibrarySources.h"
#include <map>
#include <set>
#include <fstream>
#include <windows.h>
namespace bms::ui {
class SongFolderNavigation {
    std::filesystem::path root_,current_;
    const Chart* indexedData_{};
    size_t indexedSize_=size_t(-1),indexedKnown_=size_t(-1);
    std::map<std::filesystem::path,std::set<std::filesystem::path>> children_,directories_;
    std::set<std::filesystem::path> indexedPreserved_;
    bool all_{};
    bool configuredEmpty_{};
    bool rootSongs_{};
    bool original_{};
    std::vector<std::filesystem::path> roots_;
    std::map<std::wstring,std::filesystem::path> displayParents_;
    std::filesystem::path owner(const std::filesystem::path& path)const {
        if(libraryContains(root_,path))return root_;
        for(const auto& r:roots_)if(libraryContains(r,path))return r;
        return {};
    }
    std::set<std::filesystem::path> visibleDirectories_;
    std::map<std::wstring,int> cursors_;
    std::wstring key()const{return rootSongs_?L"ROOT SONGS":all_?L"ALL SONGS":current_.wstring();}
public:
    // Call after in-place path edits; normal worker publication replaces the vector.
    void invalidate(){indexedSize_=size_t(-1);}
    std::set<std::filesystem::path> preservedFolders;
    std::vector<std::filesystem::path> folders;
    std::vector<std::filesystem::path> knownFolders;
    std::filesystem::path location()const{return rootSongs_?std::filesystem::path(L"ROOT SONGS"):all_?std::filesystem::path(L"ALL SONGS"):current_;}
    void restore(const std::filesystem::path& p,const std::vector<Chart>& charts){rootSongs_=false;if(p==L"ROOT SONGS"){current_=root_;all_=false;rootSongs_=true;return;}if(p==L"ALL SONGS"){all_=true;return;}if(p==root_){current_=root_;all_=false;return;}
        bool known=isLibraryFolder(p)||std::find(knownFolders.begin(),knownFolders.end(),p)!=knownFolders.end();
        for(const auto& c:charts){auto d=c.path.parent_path();while(!d.empty()&&d!=root_){if(d==p)known=true;auto parent=d.parent_path();if(parent==d)break;d=parent;}}
        if(known&&!owner(p).empty()){current_=p;all_=false;}}
    void root(const std::filesystem::path& p){configuredEmpty_=false;if(root_!=p){invalidate();root_=current_=p;all_=false;rootSongs_=false;cursors_.clear();knownFolders.clear();}}
    void remember(int row){cursors_[key()]=row;}
    int cursor()const{auto i=cursors_.find(key());return i==cursors_.end()?0:i->second;}
    void save(const std::filesystem::path& selected)const{if(root_.empty())return;try{
        auto file=root_/L".sevenmania-index"/L"navigation.bin",temp=file;temp+=L".tmp";std::filesystem::create_directories(file.parent_path());
        {std::ofstream f(temp,std::ios::binary|std::ios::trunc);for(const auto& p:{location(),selected}){auto value=p.wstring();uint32_t n=uint32_t(value.size());if(n>32768)return;f.write(reinterpret_cast<const char*>(&n),4);f.write(reinterpret_cast<const char*>(value.data()),n*sizeof(wchar_t));}f.flush();if(!f)return;}
        MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    }catch(...){}}
    std::filesystem::path restoreSaved(const std::vector<Chart>& charts){if(root_.empty())return {};try{
        std::ifstream f(root_/L".sevenmania-index"/L"navigation.bin",std::ios::binary);std::filesystem::path values[2];
        for(auto& p:values){uint32_t n{};f.read(reinterpret_cast<char*>(&n),4);if(!f||n>32768)return {};std::wstring value(n,L'\0');f.read(reinterpret_cast<char*>(value.data()),n*sizeof(wchar_t));if(!f)return {};p=value;}
        restore(values[0],charts);return values[1];
    }catch(...){return {};}}
    void configure(const std::vector<std::filesystem::path>& roots,bool original) {
        if(roots.empty()){root_.clear();current_.clear();roots_.clear();folders.clear();knownFolders.clear();visibleDirectories_.clear();displayParents_.clear();all_=rootSongs_=false;configuredEmpty_=true;return;}
        configuredEmpty_=false;
        std::vector<std::filesystem::path> previousRoots=roots_;
        if(original_!=original)invalidate();
        root(roots.front());original_=original;roots_.clear();
        for(size_t i=1;i<roots.size();++i) {
            if(libraryContains(root_,roots[i]))continue;
            bool covered=false;
            for(size_t j=1;j<roots.size();++j)if(i!=j&&libraryPathKey(roots[i])!=libraryPathKey(roots[j])&&libraryContains(roots[j],roots[i]))covered=true;
            if(!covered)roots_.push_back(roots[i]);
        }
        if(previousRoots!=roots_)invalidate();
        if(!all_&&owner(current_).empty())current_=root_;
    }
    bool isLibraryFolder(const std::filesystem::path& p)const{return std::find(roots_.begin(),roots_.end(),p)!=roots_.end();}
    std::filesystem::path displayParent(const std::filesystem::path& chart)const {
        auto it=displayParents_.find(libraryPathKey(chart.parent_path()));
        return it==displayParents_.end()?std::filesystem::path{}:it->second;
    }
    bool accepts(const std::filesystem::path& p)const{return !configuredEmpty_&&(all_||root_.empty()||(!isRoot()&&visibleDirectories_.contains(p.parent_path())));}
    void build(const std::vector<Chart>& charts,const std::vector<SongGroup>* =nullptr){
        if(root_.empty()){folders.clear();return;}
        if(indexedData_!=charts.data()||indexedSize_!=charts.size()||indexedKnown_!=knownFolders.size()||indexedPreserved_!=preservedFolders){
            std::set<std::filesystem::path> chartDirectories;
            std::map<std::filesystem::path,size_t> descendants;
            std::map<std::filesystem::path,std::set<std::wstring>> groups;
            const auto titles=canonicalSongTitles(charts);
            for(size_t i=0;i<charts.size();++i)if(!owner(charts[i].path).empty()){
                const auto d=charts[i].path.parent_path();chartDirectories.insert(d);
                groups[d].insert(songGroupIdentity(charts[i],titles[i]));
            }
            for(const auto& directory:chartDirectories){const auto source=owner(directory);auto d=directory;
                while(!d.empty()){++descendants[d];if(d==source)break;auto parent=d.parent_path();if(parent==d)break;d=parent;}}
            displayParents_.clear();directories_.clear();children_.clear();
            for(const auto& directory:chartDirectories){const auto source=owner(directory);auto anchor=directory;
                if(!original_&&descendants[directory]==1){
                    while(groups[directory].size()==1&&anchor!=source&&!preservedFolders.contains(anchor)){
                        auto parent=anchor.parent_path();
                        if(parent==source||parent.empty()||chartDirectories.contains(parent)||descendants[parent]!=1||preservedFolders.contains(parent))break;
                        anchor=parent;
                    }
                }
                auto display=directory;
                if(directory==root_)display=L"ROOT SONGS";
                else if(!original_&&directory!=source&&descendants[directory]==1&&!preservedFolders.contains(directory))
                    display=anchor.parent_path()==root_?anchor:anchor.parent_path();
                displayParents_[libraryPathKey(directory)]=display;
                directories_[display].insert(directory);
                if(display==L"ROOT SONGS"){children_[root_].insert(display);continue;}
                auto d=display;
                while(d!=source&&!d.empty()){auto parent=d.parent_path();if(parent==d)break;children_[parent].insert(d);d=parent;}
            }
            // Original view retains the previous explicit empty-directory support.
            if(original_)for(const auto& d:knownFolders)if(d!=root_&&!isLibraryFolder(d)&&!owner(d).empty()&&owner(d)==owner(d.parent_path()))children_[d.parent_path()].insert(d);
            for(const auto& r:roots_)children_[root_].insert(r);
            indexedData_=charts.data();indexedSize_=charts.size();indexedKnown_=knownFolders.size();indexedPreserved_=preservedFolders;
        }
        if(!all_&&!rootSongs_&&!isRoot()&&!isLibraryFolder(current_)&&!directories_.contains(current_)&&!children_.contains(current_)&&!(original_&&std::find(knownFolders.begin(),knownFolders.end(),current_)!=knownFolders.end())){
            auto it=displayParents_.find(libraryPathKey(current_));
            current_=it==displayParents_.end()?root_:it->second;
            if(current_==L"ROOT SONGS"){current_=root_;rootSongs_=true;}
        }
        visibleDirectories_.clear();
        const auto location=rootSongs_?std::filesystem::path(L"ROOT SONGS"):current_;
        if(auto it=directories_.find(location);it!=directories_.end())visibleDirectories_=it->second;
        folders.clear();
        if(!all_&&!rootSongs_)if(auto it=children_.find(current_);it!=children_.end())folders.assign(it->second.begin(),it->second.end());
    }
    bool isRoot()const{return !all_&&!rootSongs_&&current_==root_;}
    bool back(){if(isRoot())return false;if(rootSongs_){rootSongs_=false;return true;}if(all_)all_=false;else if(isLibraryFolder(current_))current_=root_;else current_=current_.parent_path();return true;}
    // Negative list IDs: -1 parent, -2 ALL SONGS, -3 and below real folders.
    void enter(int id){if(id==-1)back();else if(id==-2){all_=true;rootSongs_=false;}else if(id<=-3&&size_t(-id-3)<folders.size()){const auto destination=folders[size_t(-id-3)];rootSongs_=destination==L"ROOT SONGS";current_=rootSongs_?root_:destination;all_=false;}}
};
}
