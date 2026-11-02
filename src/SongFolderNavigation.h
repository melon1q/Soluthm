#pragma once
#include "SongSelection.h"
#include <map>
#include <set>
#include <fstream>
#include <windows.h>
namespace bms::ui {
class SongFolderNavigation {
    std::filesystem::path root_,current_;
    bool all_{};
    std::set<std::filesystem::path> visibleDirectories_;
    std::map<std::wstring,int> cursors_;
    std::wstring key()const{return all_?L"ALL SONGS":current_.wstring();}
public:
    std::vector<std::filesystem::path> folders;
    std::vector<std::filesystem::path> knownFolders;
    std::filesystem::path location()const{return all_?std::filesystem::path(L"ALL SONGS"):current_;}
    void restore(const std::filesystem::path& p,const std::vector<Chart>& charts){if(p==L"ALL SONGS"){all_=true;return;}if(p==root_){current_=root_;return;}
        bool known=std::find(knownFolders.begin(),knownFolders.end(),p)!=knownFolders.end();
        for(const auto& c:charts){auto d=c.path.parent_path();while(!d.empty()&&d!=root_){if(d==p)known=true;auto parent=d.parent_path();if(parent==d)break;d=parent;}}
        if(known){current_=p;all_=false;}}
    void root(const std::filesystem::path& p){if(root_!=p){root_=current_=p;all_=false;cursors_.clear();knownFolders.clear();}}
    void remember(int row){cursors_[key()]=row;}
    int cursor()const{auto i=cursors_.find(key());return i==cursors_.end()?0:i->second;}
    void save(const std::filesystem::path& selected)const{if(root_.empty())return;try{
        auto file=root_/L".sevenmania-index"/L"navigation.bin",temp=file;temp+=L".tmp";
        {std::ofstream f(temp,std::ios::binary|std::ios::trunc);for(const auto& p:{location(),selected}){auto value=p.wstring();uint32_t n=uint32_t(value.size());if(n>32768)return;f.write(reinterpret_cast<const char*>(&n),4);f.write(reinterpret_cast<const char*>(value.data()),n*sizeof(wchar_t));}f.flush();if(!f)return;}
        MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    }catch(...){}}
    std::filesystem::path restoreSaved(const std::vector<Chart>& charts){try{
        std::ifstream f(root_/L".sevenmania-index"/L"navigation.bin",std::ios::binary);std::filesystem::path values[2];
        for(auto& p:values){uint32_t n{};f.read(reinterpret_cast<char*>(&n),4);if(!f||n>32768)return {};std::wstring value(n,L'\0');f.read(reinterpret_cast<char*>(value.data()),n*sizeof(wchar_t));if(!f)return {};p=value;}
        restore(values[0],charts);return values[1];
    }catch(...){return {};}}
    bool accepts(const std::filesystem::path& p)const{return all_||visibleDirectories_.contains(p.parent_path());}
    void build(const std::vector<Chart>& charts,const std::vector<SongGroup>* groups=nullptr){
        std::set<std::filesystem::path> children,chartDirectories,hasNestedCharts;
        std::map<std::filesystem::path,size_t> groupCounts;
        if(groups)for(const auto& group:*groups)if(!group.chartIndices.empty()&&group.chartIndices.front()<charts.size())++groupCounts[charts[group.chartIndices.front()].path.parent_path()];
        visibleDirectories_.clear();visibleDirectories_.insert(current_);
        for(const auto& c:charts)chartDirectories.insert(c.path.parent_path());
        for(const auto& directory:chartDirectories){auto d=directory;while(!d.empty()&&d!=root_){auto parent=d.parent_path();if(parent==d)break;hasNestedCharts.insert(parent);d=parent;}}

        if(!all_)for(const auto& c:charts){auto d=c.path.parent_path();while(!d.empty()&&d!=root_&&d!=current_){auto parent=d.parent_path();if(parent==current_){children.insert(d);break;}if(parent==d)break;d=parent;}}
        if(!all_)for(const auto& d:knownFolders)if(d.parent_path()==current_)children.insert(d);
        if(current_!=root_&&!all_){bool present=false;for(const auto& d:knownFolders)if(d==current_)present=true;for(const auto& c:charts)if(c.path.parent_path()==current_)present=true;if(!present&&children.empty()){current_=root_;build(charts,groups);return;}}
        // Asset-only subdirectories do not make a song into a classification folder.
        for(auto it=children.begin();it!=children.end();){
            if(chartDirectories.contains(*it)&&!hasNestedCharts.contains(*it)&&(!groups||groupCounts[*it]==1)){visibleDirectories_.insert(*it);it=children.erase(it);}else ++it;
        }
        folders.assign(children.begin(),children.end());
    }
    bool isRoot()const{return !all_&&current_==root_;}
    bool back(){if(isRoot())return false;if(all_)all_=false;else current_=current_.parent_path();return true;}
    // Negative list IDs: -1 parent, -2 ALL SONGS, -3 and below real folders.
    void enter(int id){if(id==-1)back();else if(id==-2)all_=true;else if(id<=-3&&size_t(-id-3)<folders.size()){current_=folders[size_t(-id-3)];all_=false;}}
};
}
