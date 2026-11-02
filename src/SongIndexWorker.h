#pragma once
#include "SongLibrary.h"
#include <mutex>
#include <optional>
#include <thread>
namespace bms {
struct SongIndexUpdate{std::vector<Chart> charts;std::vector<std::filesystem::path> folders;};
class SongIndexWorker{
    std::thread worker_;std::atomic_bool cancelled_{};std::mutex mutex_;std::optional<SongIndexUpdate> pending_;
public:
    ~SongIndexWorker(){cancel();}
    void cancel(){cancelled_=true;if(worker_.joinable())worker_.join();std::lock_guard lock(mutex_);pending_.reset();}
    template<class Notify>void start(std::filesystem::path root,Notify notify){cancel();cancelled_=false;worker_=std::thread([this,root,notify]{try{
        SongIndexUpdate update;update.charts=scanSongFolder(root,&cancelled_,{},0,true);
        std::error_code ec;for(std::filesystem::recursive_directory_iterator it(root,std::filesystem::directory_options::skip_permission_denied,ec),end;!ec&&it!=end;it.increment(ec)){
            if(cancelled_)return;
            if(it->path().filename()==L".sevenmania-index"){it.disable_recursion_pending();continue;}
            if(it->is_directory(ec))update.folders.push_back(it->path());
        }
        if(cancelled_)return;{std::lock_guard lock(mutex_);pending_=std::move(update);}notify();
    }catch(...){/* Leave the previously published library intact. */}});}
    bool hasPending(){std::lock_guard lock(mutex_);return pending_.has_value();}
    std::optional<SongIndexUpdate> take(){std::lock_guard lock(mutex_);auto out=std::move(pending_);pending_.reset();return out;}
};
}
