// Existing decoder sequence, now publishing an immutable chart before media preparation.
bool playBgaImagesVisible();
bool waitingForLr2Play();
void beginPlaybackLoadWorker(const std::filesystem::path& path,int width,int height,std::optional<PreviewPracticeRequest> previewPractice) {
    gPlaybackJob.begin(path);gPlaybackJob.selected=gPlaybackLoadStarted;const auto generation=gPlaybackJob.generation;
    auto branches = previewPractice ? std::move(previewPractice->branches) : std::vector<int>{};
    gPlaybackJob.previewPractice = std::move(previewPractice);
    const int scalePercent = gPlaybackJob.bgaVideoScalePercent = gBgaVideoScalePercent;
    const int sharpening = gPlaybackJob.bgaSharpening = gBgaSharpening;
    const int fpsLimit = gPlaybackJob.bgaVideoFps = gBgaVideoFps;
    const auto replay=gReplay?gReplay:gGhost; // a ghost battle parses and alters the chart as its ghost did
    const auto retry=gRetry;
    const auto pitch=gPlayPitch;
    const auto dp=gPlayDpOption;
    const int lnChoice = gCourse.running() ? (gCourse.constraints().lnOverride ? gCourse.constraints().lnOverride + 2 : 0) : gLnChoice;
    // A replay plays with the assists and trainer it was recorded with, not the current settings.
    const bool noMine=replay?(replay->assists&1)!=0:gNoMine&&!gCourse.running();
    const bool legacy=replay?(replay->assists&2)!=0:gLegacy&&!gCourse.running();
    const bool expand=replay?(replay->assists&4)!=0:gExpandJudge&&!gCourse.running();
    const int extraNote=replay?(replay->assists>>3)&3:gCourse.running()?0:gExtraNoteDepth;
    const auto extraLong=static_cast<bms::ExtraLongNote>(replay?std::min((replay->assists>>5)&7,bms::extraLongNoteCount-1):gCourse.running()?0:gExtraLongNote);
    const bool trainer=replay?replay->trainer!=0:!gTrainer.empty()&&!gCourse.running()&&!gPractice.enabled;
    const auto adaptive=adaptiveRequest();
    // LR2 can suppress BGA in its play skin. The UI will know after the scene is loaded.
    const bool prepareVideo=playBgaImagesVisible()&&!waitingForLr2Play();
    const auto cache=gNormalizePlay?gSettingsFile.parent_path():std::filesystem::path{};
    gLoadWorker=std::thread([adaptive,cache,trainer,noMine,legacy,expand,extraNote,extraLong,lnChoice,path,width,height,generation,replay,retry,pitch,dp,prepareVideo,scalePercent,sharpening,fpsLimit,branches=std::move(branches),loader=gAudio.makeSongLoader()]() mutable {
        const auto com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        const auto partial=[](std::wstring_view reason){gPlaybackJob.partial+=(gPlaybackJob.partial.empty()?L"":L" · ")+std::wstring(reason);};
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
            if (!branches.empty()) parser.chooseBranches(std::move(branches));
            auto parsed=parser.parse(path).chart;
            if (const auto mode=bms::selectedLongNoteMode(parsed,lnChoice);mode!=parsed.longNoteMode) {
                parsed.longNoteMode=mode;
                for(auto& note:parsed.notes) if(note.longNote()) note.mode=parsed.longNoteMode;
            }
            gPlaybackJob.parseMs=PlaybackLoadJob::elapsed(begin);
            bms::applyAssists(parsed,noMine,legacy);
            // EX LONG NOTE before EX NOTE, so the sounds EX NOTE moves stay plain notes.
            const auto longNotes=bms::applyExtraLongNotes(parsed,extraLong,parsed.optionSeed);
            const int movedSounds=bms::applyExtraNotes(parsed,extraNote);
            parsed.expandJudge=expand;
            // As in beatoraja: REMOVE, CN / HCN and moved sounds make the play an assist; ADD LN alone does not.
            parsed.extraAssist=movedSounds>0||longNotes.removed>0||longNotes.addedCharge>0;
            parsed.extraChanged=parsed.extraAssist||longNotes.addedLn>0;
            if(trainer&&(parsed.mode!=bms::ChartMode::SevenKey||dp!=bms::DpOption::Off))
                gPlaybackJob.error=L"TRAINER는 DP 옵션을 끈 7KEY만 지원합니다. 설정(F1)의 플레이 페이지에서 해제하세요.";
            else if(!bms::gameplayModeAllowed(parsed))gPlaybackJob.error=bms::gameplayModeBlockReason(parsed);
            else if(!parsed.playable)gPlaybackJob.error=parsed.blockReason;
            else if(!gLoadCancelled){
                // Before publishing: the layout, the skin and the sounds all follow the arranged chart.
                bms::applyDpOption(parsed,dp);
                // The list only: the window thread applies it with the other side's lane option.
                if(adaptive)gPlaybackJob.adaptive=makeAdaptivePlan(parsed,*adaptive,&gLoadCancelled);
                const auto chart=std::make_shared<const bms::Chart>(std::move(parsed));gPlaybackJob.publish(chart);
                PostMessageW(gWindow,WM_PLAY_CHART_READY,generation,0);
                begin=PlaybackLoadJob::Clock::now();
                gPlaybackJob.mediaStage=1;
                gBgaVideos.configure(*chart,scalePercent,sharpening,fpsLimit);
                if(prepareVideo&&!gLoadCancelled){
                    gBgaVideos.start(width,height);
                    gBgaVideos.waitUntilPrepared(&gLoadCancelled);
                    if(gBgaVideos.failures())partial(L"디코딩할 수 없는 BGA 영상 "+std::to_wstring(gBgaVideos.failures())+L"개");
                    if(!gLoadCancelled&&!gBgaVideos.declared()&&!chart->fallbackVideo.empty())
                        gVideoBga.open(chart->fallbackVideo,width,height,true,chart->videoFps,0,scalePercent,sharpening,fpsLimit);
                }else gPlaybackJob.videoDeferred=gBgaVideos.declared()||!chart->fallbackVideo.empty();
                gPlaybackJob.videoMs=PlaybackLoadJob::elapsed(begin);
                size_t failures{};begin=PlaybackLoadJob::Clock::now();
                gPlaybackJob.mediaStage=2;
                const bool audio=loader->prepare(*chart,gPlaybackJob.error,&gLoadCancelled,true,&failures);
                gPlaybackJob.mediaStage=3;
                if(audio&&!cache.empty())loader->normalize(*chart,cache,&gLoadCancelled);
                gPlaybackJob.audioMs=PlaybackLoadJob::elapsed(begin);
                if(!audio&&gPlaybackJob.error.empty()&&!gLoadCancelled)gPlaybackJob.error=L"키음 준비에 실패했습니다.";
                if(failures)partial(L"디코딩할 수 없는 음원 "+std::to_wstring(failures)+L"개");
                begin=PlaybackLoadJob::Clock::now();
                if(audio&&gPlaybackJob.error.empty()&&!gLoadCancelled&&!loader->preparePlaybackRate(bms::forcedOptions(*chart).rate*pitch.speed(),gPlaybackJob.error,&gLoadCancelled,pitch.transpose())&&gPlaybackJob.error.empty()&&!gLoadCancelled)gPlaybackJob.error=L"재생속도 준비에 실패했습니다.";
                gPlaybackJob.rateMs=PlaybackLoadJob::elapsed(begin);
                begin=PlaybackLoadJob::Clock::now();
                gPlaybackJob.mediaStage=4;
                if(prepareVideo&&gPlaybackJob.error.empty()&&!gLoadCancelled&&!chart->fallbackVideo.empty()){
                    if(!gBgaVideos.declared()&&!gVideoBga.waitUntilPrepared(&gLoadCancelled))partial(L"시작 영상 준비 실패");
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
