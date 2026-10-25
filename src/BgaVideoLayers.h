#pragma once
#include "AsyncVideoBga.h"
#include "ChartRules.h"
#include "ChartOptions.h"
#include <array>
#include <memory>
#include <unordered_map>

class BgaVideoLayers {
    std::array<std::vector<bms::BgaEvent>,4> events_;
    int bgaMode_{};size_t failures_{};
    using Player=std::unique_ptr<AsyncVideoBga>;
    std::array<std::unordered_map<std::wstring,Player>,4> players_;
public:
    static bool isVideo(const std::filesystem::path& path) {
        const auto ext=bms::toLower(path.extension().wstring());
        return ext==L".mp4" || ext==L".m4v" || ext==L".mov" || ext==L".wmv" || ext==L".avi" || ext==L".mpeg" || ext==L".mpg" || ext==L".m1v" || ext==L".m2v";
    }
    size_t failures() const {return failures_;}
    void reset() {failures_=0;for(auto& layer:players_)layer.clear();for(auto& events:events_)events.clear();}
    bool declared() const { for(const auto& layer:players_)if(!layer.empty())return true;return false; }
    void prepare(const bms::Chart& chart,int width,int height,const std::atomic_bool* cancel=nullptr) {
        reset();
        bgaMode_=bms::forcedOptions(chart).bgaMode;
        auto authored=chart.bga;
        if(chart.bitmaps.contains(L"00"))authored.insert(authored.begin(),{0,bms::BgaLayer::Poor,L"00"});
        for(const auto& event:authored) {
            events_[static_cast<int>(event.layer)].push_back(event);
            if(cancel && cancel->load())return;
            const int layer=static_cast<int>(event.layer);
            const auto id=bms::assetId(chart,event.imageId);const auto asset=chart.bitmaps.find(id);
            if(asset==chart.bitmaps.end() || !isVideo(asset->second) || players_[layer].contains(id))continue;
            auto player=std::make_unique<AsyncVideoBga>();
            const auto prepareFile = [&](const std::filesystem::path& path) {
                player->open(path,width,height,false,chart.videoFps);
                return player->waitUntilPrepared(cancel);
            };
            bool prepared = prepareFile(asset->second);
            if(cancel && cancel->load())return;
            // A declared file can exist yet be undecodable (e.g. MPEG without
            // its Windows codec). Try only same-directory, same-stem versions.
            // Keep the original BMP ID/event, layer and video clock unchanged.
            if(!prepared) for(const auto* extension : {L".mp4",L".m4v",L".mov",L".wmv",L".avi",L".mpeg",L".mpg",L".m1v",L".m2v"}) {
                auto alternative = asset->second;
                alternative.replace_extension(extension);
                if(bms::toLower(alternative.wstring())==bms::toLower(asset->second.wstring()) ||
                    !bms::readableAssetExists(alternative))continue;
                prepared = prepareFile(alternative);
                if(cancel && cancel->load())return;
                if(prepared)break;
            }
            if(!prepared)++failures_;
            players_[layer][id]=std::move(player);
        }
    }
    std::shared_ptr<const AsyncVideoBga::Frame> frame(const bms::Chart& chart,int layer,double chartTime,int width,int height,bool wait=false,double poorTime=-1) {
        const auto& events=events_[layer];
        const auto next=std::upper_bound(events.begin(),events.end(),chartTime,[](double time,const bms::BgaEvent& e){return time<e.timeSeconds;});
        const bms::BgaEvent* last=next==events.begin()?nullptr:&*std::prev(next);
        std::wstring id=last?bms::assetId(chart,last->imageId):(layer==1?L"00":L"");
        const auto found=players_[layer].find(id);if(found==players_[layer].end())return {};
        // POOR playback restarts on each miss; other movies restart on every
        // authored event, even when the same BMP index is triggered again.
        const double start=layer==1 && poorTime>=0?poorTime:(last?last->timeSeconds:0);
        const int mode=bgaMode_;
        if(mode>0)if(const auto current=found->second->frame()) {
            const double scale=mode==2?.8:1;
            width=std::max(1,static_cast<int>(current->sourceWidth*scale));height=std::max(1,static_cast<int>(current->sourceHeight*scale));
        }
        found->second->request(std::max(0.0,chartTime-start),width,height);
        if(wait)found->second->waitUntilPrepared();
        return found->second->frame();
    }
};
