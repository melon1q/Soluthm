#pragma once
#include "SongSelection.h"
#include <map>
#include <set>
namespace bms::ui {
class SongFolderNavigation {
    std::filesystem::path root_,current_;
    bool all_{};
    std::map<std::wstring,int> cursors_;
    std::wstring key()const{return all_?L"ALL SONGS":current_.wstring();}
public:
    std::vector<std::filesystem::path> folders;
    void root(const std::filesystem::path& p){if(root_!=p){root_=current_=p;all_=false;cursors_.clear();}}
    void remember(int row){cursors_[key()]=row;}
    int cursor()const{auto i=cursors_.find(key());return i==cursors_.end()?0:i->second;}
    bool accepts(const std::filesystem::path& p)const{return all_||toLower(p.parent_path().lexically_normal().wstring())==toLower(current_.lexically_normal().wstring());}
    void build(const std::vector<Chart>& charts){
        std::set<std::filesystem::path> children;
        if(!all_)for(const auto& c:charts){auto d=c.path.parent_path();while(!d.empty()&&d!=root_&&d!=current_){auto parent=d.parent_path();if(parent==current_){children.insert(d);break;}if(parent==d)break;d=parent;}}
        folders.assign(children.begin(),children.end());
    }
    bool isRoot()const{return !all_&&current_==root_;}
    bool back(){if(isRoot())return false;if(all_)all_=false;else current_=current_.parent_path();return true;}
    // Negative list IDs: -1 parent, -2 ALL SONGS, -3 and below real folders.
    void enter(int id){if(id==-1)back();else if(id==-2)all_=true;else if(id<=-3&&size_t(-id-3)<folders.size()){current_=folders[size_t(-id-3)];all_=false;}}
};
}
