// Existing decoder sequence, now publishing an immutable chart before media preparation.
void beginPlaybackLoadWorker(const std::filesystem::path& path,int width,int height) {
    gPlaybackJob.begin(path);gPlaybackJob.selected=gPlaybackLoadStarted;const auto generation=gPlaybackJob.generation;
    const auto replay=gReplay;
    const auto retry=gRetry;
    const auto pitch=gPlayPitch;
    const auto dp=gPlayDpOption;
    const int lnChoice = gCourse.running() ? (gCourse.constraints().lnOverride ? gCourse.constraints().lnOverride + 2 : 0) : gLnChoice;
    gLoadWorker=std::thread([lnChoice,path,width,height,generation,replay,retry,pitch,dp,loader=gAudio.makeSongLoader()]() mutable {
        const auto com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        try {
            auto begin=PlaybackLoadJob::Clock::now();
#ifdef BMS_PERF_DIAGNOSTICS
            bms::BmsParser parser(false,0x20261024);
#else
            bms::BmsParser parser;
#endif
            // A replay needs the #RANDOM branches and random chart options of the recorded play.
            if(replay)parser.useSeeds(replay->controlSeed,replay->optionSeed);
            else if(retry)parser.useSeeds(retry->controlSeed,retry->optionSeed);
            auto parsed=parser.parse(path).chart;
            if (lnChoice >= 3 || (lnChoice && !parsed.explicitLnMode && parsed.longNoteMode==bms::LongNoteMode::LN)) {
                parsed.longNoteMode=static_cast<bms::LongNoteMode>(lnChoice%3+1);
                for(auto& note:parsed.notes) if(note.longNote()) note.mode=parsed.longNoteMode;
            }
            gPlaybackJob.parseMs=PlaybackLoadJob::elapsed(begin);
            if(!bms::gameplayModeAllowed(parsed))gPlaybackJob.error=bms::gameplayModeBlockReason(parsed);
            else if(!parsed.playable)gPlaybackJob.error=parsed.blockReason;
            else if(!gLoadCancelled){
                // Before publishing: the layout, the skin and the sounds all follow the arranged chart.
                bms::applyDpOption(parsed,dp);
                const auto chart=std::make_shared<const bms::Chart>(std::move(parsed));gPlaybackJob.publish(chart);
                PostMessageW(gWindow,WM_PLAY_CHART_READY,generation,0);
                begin=PlaybackLoadJob::Clock::now();
                gBgaVideos.prepare(*chart,width,height,&gLoadCancelled);
                if(gBgaVideos.failures())gPlaybackJob.partial+=L"디코딩할 수 없는 BGA 영상 "+std::to_wstring(gBgaVideos.failures())+L"개 ";
                if(!gBgaVideos.declared()&&!chart->fallbackVideo.empty())gVideoBga.open(chart->fallbackVideo,width,height,true,chart->videoFps);
                gPlaybackJob.videoMs=PlaybackLoadJob::elapsed(begin);
                size_t failures{};begin=PlaybackLoadJob::Clock::now();
                const bool audio=loader->prepare(*chart,gPlaybackJob.error,&gLoadCancelled,true,&failures);
                gPlaybackJob.audioMs=PlaybackLoadJob::elapsed(begin);
                if(!audio&&gPlaybackJob.error.empty()&&!gLoadCancelled)gPlaybackJob.error=L"키음 준비에 실패했습니다.";
                if(failures)gPlaybackJob.partial+=L"디코딩할 수 없는 음원 "+std::to_wstring(failures)+L"개 ";
                begin=PlaybackLoadJob::Clock::now();
                if(audio&&gPlaybackJob.error.empty()&&!gLoadCancelled&&!loader->preparePlaybackRate(bms::forcedOptions(*chart).rate*pitch.speed(),gPlaybackJob.error,&gLoadCancelled,pitch.transpose())&&gPlaybackJob.error.empty()&&!gLoadCancelled)gPlaybackJob.error=L"재생속도 준비에 실패했습니다.";
                gPlaybackJob.rateMs=PlaybackLoadJob::elapsed(begin);
                begin=PlaybackLoadJob::Clock::now();
                if(gPlaybackJob.error.empty()&&!gLoadCancelled&&!chart->fallbackVideo.empty()){
                    if(!gBgaVideos.declared()&&!gVideoBga.waitUntilPrepared(&gLoadCancelled))gPlaybackJob.partial+=L"시작 영상 준비 실패 ";
                }
                gPlaybackJob.videoMs+=PlaybackLoadJob::elapsed(begin);
                gPlaybackJob.pcmBytes=loader->decodedBytes();
                if(audio&&gPlaybackJob.error.empty()&&!gLoadCancelled)gPlaybackJob.preparedAudio=std::move(loader);
            }
        }catch(...){gPlaybackJob.error=L"채보나 음원 준비 중 오류가 발생했습니다.";}
        if(SUCCEEDED(com))CoUninitialize();
        gPlaybackJob.done.store(true,std::memory_order_release);
        PostMessageW(gWindow,WM_LOAD_FINISHED,generation,1);
    });
}
