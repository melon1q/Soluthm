// Plays a chart through the real host with scripted keys, then watches the saved replay at a different
// frame rate and with different settings: the score, combo, gauge and judged notes must come out the same.
#include "../src/Main.cpp"
#include <iostream>
#include <stdexcept>
#include <fstream>
#include <future>

namespace {
unsigned checks=0;
// The player pauses when its window loses focus, which a desktop in use can do to the test window at any
// moment. The messages are counted so such a pause can be told from any other.
unsigned focusLosses=0;
LRESULT CALLBACK ownerProc(HWND window,UINT message,WPARAM wParam,LPARAM lParam) {
    if(message==WM_KILLFOCUS)++focusLosses;
    // Another window coming to the front stops a play for good, as a quit. That is the desktop's doing here.
    if(message==WM_PLAY_FOCUS_LOST){std::cout<<"ignored a deactivation at "<<gPlayhead<<std::endl;return 0;}
    return windowProc(window,message,wParam,lParam);
}
// Only a pause that came from losing focus is lifted; any other one fails the test by never finishing.
void resumeAfterFocusLoss(unsigned& seen) {
    if(seen==focusLosses)return;
    seen=focusLosses;
    if(gPlaying&&gPaused){std::cout<<"resumed after a focus loss at "<<gPlayhead<<std::endl;resumePlayback();}
}
void require(bool value,const std::string& text){++checks;if(!value)throw std::runtime_error(text);}

struct Action { double time; int lane; bool press; };
struct Outcome {
    int exScore{}, score{}, misses{};
    unsigned maxCombo{}, combo{};
    double gauge{};
    bool cleared{}, failed{};
    std::array<int,5> judgements{};
    std::vector<unsigned char> hit;
};
Outcome outcome() {
    return {gResultScore.exScore(),gResultScore.value(),gResultScore.missCount(),gFeedback.maxCombo(),gFeedback.combo(),
        gGrooveGauge.value(),gResultGaugeCleared,gResultGaugeFailed,gResultScore.judgementCounts(),gHit};
}
void same(const Outcome& a,const Outcome& b,const std::string& name) {
    const auto text=[](const Outcome& o){
        std::string s="ex="+std::to_string(o.exScore)+" combo="+std::to_string(o.combo)+"/"+std::to_string(o.maxCombo)+
            " gauge="+std::to_string(o.gauge)+" judge=";
        for(int n:o.judgements)s+=std::to_string(n)+",";
        return s;
    };
    const bool equal=a.exScore==b.exScore&&a.score==b.score&&a.misses==b.misses&&a.maxCombo==b.maxCombo&&a.combo==b.combo&&
        a.gauge==b.gauge&&a.cleared==b.cleared&&a.failed==b.failed&&a.judgements==b.judgements&&a.hit==b.hit;
    require(equal,name+": replay differs\n  play   "+text(a)+"\n  replay "+text(b));
}

void writeFixture(const std::filesystem::path& folder,const std::filesystem::path& path,int lnMode) {
    {
        std::ofstream file(folder/L"silence.wav",std::ios::binary);
        const auto u16=[&](unsigned v){file.put(char(v));file.put(char(v>>8));};
        const auto u32=[&](unsigned v){u16(v&65535);u16(v>>16);};
        file.write("RIFF",4);u32(36+8820);file.write("WAVEfmt ",8);u32(16);u16(1);u16(1);
        u32(44100);u32(88200);u16(2);u16(16);file.write("data",4);u32(8820);
        const std::array<char,8820> zeros{};file.write(zeros.data(),zeros.size());
    }
    // BPM 240: one measure is one second.
    std::ofstream out(path,std::ios::trunc);
    out<<"#PLAYER 1\n#TITLE replay\n#BPM 240\n#RANK 2\n#TOTAL 220\n#WAV01 silence.wav\n#LNTYPE 1\n#LNMODE "<<lnMode<<"\n"
       <<"#00111:0101010101010101\n"
       <<"#00112:0001000100010001\n"
       <<"#00153:01000001\n"        // A long note on key 3, from 1.0 s to 1.75 s.
       <<"#00253:00010001\n"        // And another, 2.25 s to 2.75 s.
       <<"#00214:0101010101010101\n"
       <<"#002D5:000A000A\n"        // Two mines on key 5.
       <<"#00311:0101010101010101\n";
    for(int lane=1;lane<=4;++lane)
        out<<"#RANDOM 3\n#IF 1\n#0031"<<lane+1<<":01\n#ENDIF\n#IF 2\n#0031"<<lane+1<<":0001\n#ENDIF\n#IF 3\n#0031"<<lane+1<<":000001\n#ENDIF\n#ENDRANDOM\n";
    out<<"#00411:01010101\n";
}

// The keys of a deliberately uneven player, built from the arranged chart: early and late hits, misses,
// early long note releases, a stray press and a key held over a mine.
std::vector<Action> script(const bms::Chart& chart) {
    constexpr double offsets[]{0.0,0.011,-0.024,0.0,0.062,-0.093,0.15};
    std::vector<Action> actions;
    std::array<double,16> freeAt{};
    // The last charge note is never pressed, so its tail is missed with it.
    std::size_t skipped=chart.notes.size();
    for(std::size_t i=0;i<chart.notes.size();++i)if(chart.notes[i].longNote()&&chart.notes[i].mode==bms::LongNoteMode::CN)skipped=i;
    for(std::size_t i=0;i<chart.notes.size();++i) {
        const auto& note=chart.notes[i];
        if(i%9==4||i==skipped)continue; // Missed.
        const double press=std::max(note.timeSeconds+offsets[i%7],freeAt[note.lane]+0.004);
        double release=note.longNote()?note.timeSeconds+note.lengthSeconds+(i%2?-0.33:0.021):press+0.04;
        release=std::max(release,press+0.01);
        actions.push_back({press,note.lane,true});
        actions.push_back({release,note.lane,false});
        freeAt[note.lane]=release;
    }
    if(!chart.mines.empty()) {
        const auto& mine=chart.mines.front();
        actions.push_back({mine.timeSeconds-0.05,mine.lane,true});
        actions.push_back({mine.timeSeconds+0.05,mine.lane,false});
    }
    actions.push_back({0.4,7,true});
    actions.push_back({0.45,7,false});
    std::stable_sort(actions.begin(),actions.end(),[](const Action& a,const Action& b){return a.time<b.time;});
    return actions;
}

// What the load worker and the UI thread do between choosing a song and its first frame.
void start(const std::filesystem::path& path,std::shared_ptr<const bms::ReplayData> replay) {
    gShowingResult=false;gPlaying=false;gLoading=false;gAutoplay=false;gPractice={};
    gReplay=std::move(replay);gReplayNotice.clear();
    // The recording parse has its own seed; a replay must get the same chart from a different one.
    bms::BmsParser parser(false,gReplay?0:4321);
    if(gReplay)parser.useSeeds(gReplay->controlSeed,gReplay->optionSeed);
    auto parsed=parser.parse(path).chart;
    require(parsed.playable,"fixture is not playable");
    gCharts={parsed};
    gLoadResult={};gLoadResult.index=0;gLoadResult.chart=std::move(parsed);
    gPlaybackLoad.begin();gPlaybackLoad.resourcesLoaded();
    require(gPlaybackLoad.beginPreparation()&&prepareSelectedChartData(),"play preparation failed");
    std::wstring error;
    require(gAudio.prepare(gCharts[0],error),"fixture audio prepare failed");
    require(gPlaybackLoad.ready()&&startPreparedChart(false),"test audio output unavailable");
}
void pump() {
    MSG message{};
    while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE))DispatchMessageW(&message);
}
void end() {
    gAudio.stop();gShowingResult=false;gPlaybackLoad.reset();
}

// A scripted play at a short frame interval. pauseAt lifts every key while paused; quitAt gives up.
Outcome play(const std::filesystem::path& path,double pauseAt,double quitAt) {
    start(path,nullptr);
    require(gReplayRecorder.active(),"a normal play was not recorded");
    const auto actions=script(gCharts[0]);
    std::size_t next=0;
    unsigned seen=focusLosses;
    bool moved=false;
    const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    while(gPlaying) {
        require(std::chrono::steady_clock::now()<limit,"play did not finish");
        // As the realtime calibration does, in the middle of a long note.
        if(gPlayLaneJudge&&!moved&&gPlayhead>1.3){moved=true;setPlayLaneMs(3,25,gPlayhead);}
        resumeAfterFocusLoss(seen);
        const double now=heardPlayhead();
        for(;gPlaying&&next<actions.size()&&actions[next].time<=now;++next) {
            if(actions[next].press)pressLane(actions[next].lane);
            else releaseLaneInput(actions[next].lane);
        }
        if(pauseAt>0&&now>=pauseAt) {
            pauseAt=0;pausePlayback(false);require(gPaused,"pause failed");
            for(int lane=0;lane<16;++lane)releaseLaneInput(lane);
            Sleep(60);resumePlayback();require(!gPaused,"resume failed");
        }
        if(quitAt>0&&now>=quitAt){pausePlayback(false);quitPausedPlayback();quitAt=0;}
        if(gPlaying)updatePlaybackFrame();
        pump();Sleep(2);
    }
    require(gShowingResult,"play ended without a result");
    const auto result=outcome();
    SendMessageW(gWindow,WM_KILLFOCUS,0,0);
    require(gShowingResult,"losing the focus closed the result");
    same(result,outcome(),"losing the focus changed the result");
    end();
    return result;
}

Outcome watch(const std::filesystem::path& path,const std::shared_ptr<const bms::ReplayData>& replay,DWORD frameMilliseconds,bool pauseOnce) {
    start(path,replay);
    require(!gReplayRecorder.active()&&!playSavesRecord(),"watching a replay would save a record");
    require(gPlayLayout==replay->layout,"the replay did not get its chart back");
    const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(30);
    bool meddled=false;
    unsigned seen=focusLosses;
    while(gPlaying) {
        require(std::chrono::steady_clock::now()<limit,"replay did not finish: paused="+std::to_string(gPaused)+
            " playhead="+std::to_string(gPlayhead)+" heard="+std::to_string(heardPlayhead())+" duration="+std::to_string(gAudio.durationSeconds())+
            " running="+std::to_string(gAudio.isRunning())+" deviceLost="+std::to_string(gAudio.deviceLost())+
            " cursorDone="+std::to_string(gReplayCursor.finished())+" failEnding="+std::to_string(gFailureEndingStarted));
        if(!meddled&&heardPlayhead()>0.6) {
            meddled=true;
            // The viewer's keys and a lost focus must not touch the replayed play.
            const auto before=gPressed;
            for(int lane=0;lane<8;++lane){pressLane(lane);releaseLaneInput(lane);}
            require(gPressed==before,"the viewer's keys changed the replay");
            if(pauseOnce){
                pausePlayback(false);
                require(gPaused,"replay pause failed");
                const double target=replay->events.back().playhead>1.45?1.25:0.55;
                require(seekReplay(target)&&gPaused,"paused replay seek failed");
                const auto beforeRewind=outcome();
                const auto held=gPressed;
                const auto lights=gReplayLights;
                require(seekReplay(0)&&gPaused&&gResultScore.exScore()==0,"rewinding did not reset the replay score");
                require(std::none_of(gReplayLights.begin(),gReplayLights.end(),[](const auto& key){return key.down||key.until!=0;}),
                    "rewind did not clear replay input lights");
                require(seekReplay(target)&&gPaused&&gPressed==held,"seeking did not reconstruct held input");
                for(size_t i=0;i<lights.size();++i)
                    require(gReplayLights[i].down==lights[i].down && gReplayLights[i].until==lights[i].until &&
                        gReplayLights[i].direction==lights[i].direction,"seeking changed replay visualization");
                same(beforeRewind,outcome(),"seek reconstructed different judgement, combo or gauge state");
                resumePlayback();
            }
        }
        resumeAfterFocusLoss(seen);
        updatePlaybackFrame();
        pump();Sleep(frameMilliseconds);
    }
    require(gShowingResult,"replay ended without a result: focus losses="+std::to_string(focusLosses)+
        " active="+std::to_string(gActiveChartIndex)+" at="+std::to_string(gPlayhead)+
        " frame="+std::to_string(frameMilliseconds)+" ghost="+std::to_string(gGhostPass));
    const auto result=outcome();
    end();
    return result;
}

// The same replay as a ghost: worked out while the play loads, its timeline ends where the recorded play did
// and the live play starts untouched.
void faceGhost(const std::filesystem::path& path,const std::shared_ptr<const bms::ReplayData>& replay,const Outcome& played,const std::string& name) {
    const auto prepare=[&](std::shared_ptr<const bms::ReplayData> ghost) {
        gShowingResult=false;gPlaying=false;gReplay.reset();gReplayNotice.clear();gGhost=std::move(ghost);
        bms::BmsParser parser(false,0);parser.useSeeds(gGhost->controlSeed,gGhost->optionSeed);
        gLoadResult={};gLoadResult.index=0;gLoadResult.chart=parser.parse(path).chart;gCharts={gLoadResult.chart};
        gPlaybackLoad.reset();gPlaybackLoad.begin();gPlaybackLoad.resourcesLoaded();
        require(gPlaybackLoad.beginPreparation(),"preparation phase");
        return prepareSelectedChartData();
    };
    require(prepare(replay),name+": the ghost was refused");
    require(!gReplay&&!gPlaying&&!gReplayRecorder.active()&&!playSavesRecord(),name+": a ghost battle would be recorded");
    require(gResultScore.exScore()==0&&gFeedback.maxCombo()==0&&gPlayLaneSeed==replay->laneSeed&&gPlayLayout==replay->layout&&
        std::none_of(gHit.begin(),gHit.end(),[](auto hit){return hit!=0;}),name+": working out the ghost left its play behind");
    gGhostTimeline.seek(-1);
    require(gGhostTimeline.state().side.score.exScore()==0&&gGhostTimeline.noteShown(0),name+": the ghost started early");
    gGhostTimeline.seek(1e9);
    const auto& last=gGhostTimeline.state();
    require(last.side.score.exScore()==played.exScore&&last.side.score.judgementCounts()==played.judgements&&
        static_cast<unsigned>(last.side.maxCombo)==played.maxCombo&&last.gauge==played.gauge,name+": the ghost's timeline differs from the play");
    for(std::size_t i=0;i<gCharts[0].notes.size();++i)
        if(!gCharts[0].notes[i].longNote())require(gGhostTimeline.noteShown(i)==!played.hit[i],name+": the ghost's notes differ");
    bool bombed=false;
    for(std::size_t lane=0;lane<bms::ghostLaneCount;++lane)bombed|=gGhostTimeline.lane(lane).bomb>=0;
    require(bombed,name+": the ghost lit no bomb");
    gGhostTimeline.seek(-1); // a restart goes back to the start
    require(gGhostTimeline.state().side.score.exScore()==0&&gGhostTimeline.noteShown(0),name+": the ghost did not rewind");
    // A replay from before missed charge tails counted as POOR still faces the player.
    const int tails=last.side.score.missedTails();
    require(name!="cn-srandom-pause"||tails==1,name+": the missed charge tail was not counted");
    if(tails>0){
        auto legacy=std::make_shared<bms::ReplayData>(*replay);
        legacy->judgements[4]-=tails;
        require(prepare(legacy),name+": a replay with the older POOR count was refused");
    }
    std::cout<<name<<": "<<tails<<" missed tails"<<std::endl;
    auto wrong=std::make_shared<bms::ReplayData>(*replay);
    ++wrong->exScore;
    require(!prepare(wrong)&&!gReplayNotice.empty()&&gGhostTimeline.empty(),name+": a ghost that did not reproduce was accepted");
    gPlaybackLoad.reset();gGhost.reset();gReplayNotice.clear();
}

// The history analysis works the replay out on the select screen, over whatever the last play left behind.
void analyzeReplay(const std::filesystem::path& path,const std::shared_ptr<const bms::ReplayData>& replay,const Outcome& played,const std::string& name) {
    gReplay.reset();gShowingResult=gPlaying=gLoading=false;
    gCharts={bms::BmsParser(false,0).parse(path).chart};
    const auto library=bms::replayLayoutFingerprint(gCharts[0]);
    gActiveChartIndex=-1;gAutoplay=gPlayAutoScratch=gPractice.enabled=gPracticeStandby=true;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    const auto ending=std::chrono::steady_clock::now();
    gLr2Play.endingAt=ending;
#endif
    gResultScore.reset(7);gResultScore.apply(TimingJudgement::Good);
    const auto result=analyzePlay(0,replay,L"");
    require(result.data!=nullptr,name+": the replay could not be analysed");
    std::array<std::int64_t,5> units{};
    for(const auto& lane:result.data->lanes())for(std::size_t i=0;i<units.size();++i)units[i]+=lane.units[i];
    for(std::size_t i=0;i<units.size();++i)require(units[i]/2==played.judgements[i],name+": the lanes do not add up to the play");
    require(result.data->gaugePoints().back().value==played.gauge,name+": the analysed gauge ends elsewhere");
    require(result.data->gaugePoints().size()<=std::size_t(bms::PlayAnalysis::gaugeSlots)+1&&result.data->timing().count>0&&
        result.data->fast()+result.data->slow()<=result.data->timing().count,name+": analysis samples");
    // Every judgement went to a note: together they are the lanes' judgements, and a note got no more than it has.
    require(result.played&&result.played->credit.size()==result.played->chart.notes.size(),name+": no credit by note");
    double credited=0,judged=0;
    for(std::size_t i=0;i<result.played->credit.size();++i){
        const auto& note=result.played->chart.notes[i];
        credited+=result.played->credit[i]*(note.longNote()&&note.mode!=bms::LongNoteMode::LN?2:1);
    }
    for(std::size_t i=0;i<units.size();++i)judged+=units[i]/2.0*bms::judgementWeights[i]/100;
    require(std::abs(credited-judged)<1e-3,name+": the notes do not add up to the play: "+std::to_string(credited)+" against "+std::to_string(judged));
    const auto skill=skillPlayOf(result);
    require(skill&&skill->mode==result.played->chart.mode&&skill->timed==result.data->timing().count&&
        std::abs(skill->rate[0]-std::accumulate(result.played->credit.begin(),result.played->credit.end(),0.0)/static_cast<double>(result.played->credit.size()))<1e-6,
        name+": the skill profile got another play");
    const auto bars=result.data->histogram();
    require(std::accumulate(bars.begin(),bars.end(),0)==std::accumulate(result.data->timing().fine.begin(),result.data->timing().fine.end(),0),name+": histogram");
    require(gActiveChartIndex==-1&&gAutoplay&&gPlayAutoScratch&&gPractice.enabled&&gPracticeStandby&&!gPlaying&&!gReplay&&!gGhostPass&&!gPlayAnalysis&&
        gResultScore.judgementCounts()[2]==1&&gResultScore.noteCount()==7&&bms::replayLayoutFingerprint(gCharts[0])==library,name+": the analysis left its play behind");
#ifdef BMS_ENABLE_SKIN_BINDINGS
    require(gLr2Play.endingAt==ending,name+": the skin state was not put back");
    gLr2Play.endingAt={};
#endif
    gAutoplay=gPlayAutoScratch=gPractice.enabled=gPracticeStandby=false;
    // The pattern page of the same play: analysed from the file, then from the cache once the file is gone.
    {
        const auto file=std::filesystem::temp_directory_path()/(L"SoluthmPatternPage-"+std::to_wstring(GetCurrentProcessId())+L".sqlite");
        bms::pattern::Cache cache;
        require(cache.open(file),name+": no pattern cache");
        PatternJob job{1,replay->chartKey,path,file,replay,L""};
        job.played=result.played;
        const auto waiting=[]{return false;};
        const auto fresh=analyzePatterns(job,cache,waiting);
        require(fresh.original&&fresh.arranged&&!fresh.reason&&fresh.arranged->notes>0,name+": the patterns were not analysed");
        require(fresh.played&&(*fresh.played)[0]&&std::abs(*(*fresh.played)[0]-std::accumulate(result.played->credit.begin(),result.played->credit.end(),0.0)/
            static_cast<double>(result.played->credit.size()))<1e-6,name+": NOTES of the play is not its accuracy by note");
        require(cache.rows()==2,name+": the original and the arrangement are not kept apart");
        job.path.clear();job.played.reset(); // nor a result without the notes
        const auto kept=analyzePatterns(job,cache,waiting);
        require(kept.original&&kept.arranged&&!kept.played&&bms::pattern::pack(*kept.original)==bms::pattern::pack(*fresh.original)&&
            bms::pattern::pack(*kept.arranged)==bms::pattern::pack(*fresh.arranged),name+": the cache gave other patterns");
        job.key+=L"0";
        require(!analyzePatterns(job,cache,waiting).original,name+": patterns of a chart that is not there");
        job.path=path;
        const auto wrong=analyzePatterns(job,cache,waiting);
        require(!wrong.original&&wrong.reason&&cache.rows()==2,name+": a file that is not the played chart was analysed");
    }
    for(const auto* suffix:{L"",L"-wal",L"-shm"}){std::error_code ignored;std::filesystem::remove(std::filesystem::temp_directory_path()/
        (L"SoluthmPatternPage-"+std::to_wstring(GetCurrentProcessId())+L".sqlite"+suffix),ignored);}
    auto other=std::make_shared<bms::ReplayData>(*replay);
    ++other->layout;
    const auto refused=analyzePlay(0,other,L"");
    require(!refused.data&&refused.reason,name+": a replay of another layout was analysed");
}

void scenario(const std::filesystem::path& folder,const std::string& name,int lnMode,GrooveGaugeMode gauge,
    bms::LaneOption lane,double pauseAt,double quitAt) {
    const auto work=folder/name;
    std::filesystem::remove_all(work);
    std::filesystem::create_directories(work);
    const auto path=work/L"replay.bms";
    writeFixture(work,path,lnMode);
    gPlayRecords.clear();gPlayRecordsFile=work/L"records.ini";
    gGrooveGaugeMode=gauge;gLaneOption=lane;gTimingOffsets={};gAutoJudgeMode=bms::AutoJudgeAdjuster::Off;
    const bool lanes=name=="ln-random"||name=="hcn-mirror"; // with per-lane judge offsets
    gLaneJudgeEnabled=lanes;gLaneJudgeOffsets={};
    if(lanes)gLaneJudgeOffsets[static_cast<std::size_t>(bms::ChartMode::FiveKey)]={0,30,-25,-15,12,40};
    gReplayRules={1,2,3,4};
    const auto played=play(path,pauseAt,quitAt);
    gReplayRules={};
    require(std::accumulate(played.judgements.begin(),played.judgements.end(),0)>2,name+": the script judged too little to test");
    require(name!="gauge-fail"||(played.failed&&quitAt==0),name+": the gauge did not fail");
    const auto key=chartRecordId(gCharts[0]).key;
    auto saved=replayStore().load(key,bms::ReplaySlot::Last);
    require(saved&&replayStore().load(key,bms::ReplaySlot::Best),name+": the play saved no replay");
    require(saved->exScore==played.exScore&&saved->judgements==played.judgements&&!saved->events.empty(),name+": saved summary differs");
    if(name=="cn-srandom-pause"){
        for(int slot=1;slot<=4;++slot)
            require(replayStore().load(key,bms::ReplaySlot::Last,slot)==saved,"first record did not populate replay slot");
    }
    require(saved->events.size()<600,name+": idle frames were recorded");
    require(std::count_if(saved->events.begin(),saved->events.end(),[](const auto& event){return event.action==bms::ReplayAction::LaneOffset;})==
        (lanes?6:0),name+": the lane offsets are not in the replay");
    const auto replay=std::make_shared<const bms::ReplayData>(std::move(*saved));
    const auto record=*gPlayRecordStore.findPlayed(key);
    // Settings of the viewer that must not matter.
    gGrooveGaugeMode=gauge==GrooveGaugeMode::Normal?GrooveGaugeMode::Hard:GrooveGaugeMode::Normal;
    gLaneOption=lane==bms::LaneOption::Off?bms::LaneOption::SRandom:bms::LaneOption::Off;
    gTimingOffsets.judgeMs=40;gAccuracyLimit=AccuracyLimit::BelowPGreat;
    gLaneJudgeEnabled=true;for(auto& mode:gLaneJudgeOffsets)mode.fill(-60);
    same(played,watch(path,replay,1,true),name+" (short frames)");
    same(played,watch(path,replay,35,false),name+" (long frames)");
    same(played,watch(path,replay,400,false),name+" (very long frames)");
    gAccuracyLimit=AccuracyLimit::None;gTimingOffsets={};
    gLaneJudgeEnabled=false;gLaneJudgeOffsets={};
    require(gPlayRecordStore.findPlayed(key)->playCount==record.playCount,name+": watching counted as a play");
    require(replayStore().load(key,bms::ReplaySlot::Last)==*replay,name+": watching rewrote the replay");
    faceGhost(path,replay,played,name);
    analyzeReplay(path,replay,played,name);
    if(name=="cn-srandom-pause"){
        gIrSessionToken=L"fixture";
        gIrShown.index=gActiveChartIndex=0;
        gIrShown.target=IrTarget{L"fixture"};
        const int notes=int(bms::judgementNoteCount(gCharts[0]));
        gIrCache[L"fixture"]={nullptr,std::chrono::steady_clock::now()+irFreshFor,{gCharts[0].sha256,notes},notes};
        gIrBattleRequested=true;
        require(!onlineTarget(notes),"IR accepted a chart with RANDOM branches");
        // Model a fixed chart for the positive case. The next test reparses the fixture.
        gCharts[0].randomSelections.clear();
        gIrBattleEx=onlineTarget(notes);
        require(gIrBattleEx==notes&&!playSavesRecord()&&!onlineTarget(notes+1),"IR rival score or record exclusion");
        gIrBattleRequested=false;
        gIrBattleEx.reset();
        gIrSessionToken.clear();
        gIrCache.clear();
        gIrShown={};
    }

    // A chart that no longer arranges the same way is refused.
    auto stale=std::make_shared<bms::ReplayData>(*replay);
    ++stale->layout;
    gReplay=stale;gShowingResult=false;
    bms::BmsParser parser;parser.useSeeds(stale->controlSeed,stale->optionSeed);
    gLoadResult={};gLoadResult.index=0;gLoadResult.chart=parser.parse(path).chart;gCharts={gLoadResult.chart};
    gPlaybackLoad.begin();gPlaybackLoad.resourcesLoaded();require(gPlaybackLoad.beginPreparation(),"preparation phase");
    require(!prepareSelectedChartData()&&!gReplayNotice.empty(),name+": a replay of another layout was accepted");
    gPlaybackLoad.reset();gReplay.reset();gReplayNotice.clear();
    std::cout<<name<<": ex "<<played.exScore<<", max combo "<<played.maxCombo<<", gauge "<<played.gauge
        <<(played.failed?", failed":played.cleared?", cleared":", not cleared")<<", "<<replay->events.size()<<" steps\n";
}

// ADAPTIVE RANDOM: an unofficial play. Nothing of it reaches the records, the automatic replays or the IR; the replay
// the player keeps by hand brings its lanes back although everything they were made from has changed.
std::string bytesOf(const std::filesystem::path& file) {
    std::ifstream in(file,std::ios::binary);
    return {std::istreambuf_iterator<char>(in),{}};
}
std::map<std::filesystem::path,std::string> filesOf(const std::filesystem::path& folder) {
    std::map<std::filesystem::path,std::string> out;
    for(const auto& entry:std::filesystem::recursive_directory_iterator(folder))if(entry.is_regular_file())out[entry.path()]=bytesOf(entry.path());
    return out;
}
void adaptive(const std::filesystem::path& folder) {
    const auto work=folder/"adaptive";
    std::filesystem::remove_all(work);
    std::filesystem::create_directories(work);
    const auto path=work/L"replay.bms";
    writeFixture(work,path,1);
    gPlayRecords.clear();gPlayRecordsFile=work/L"records.ini";
    gGrooveGaugeMode=GrooveGaugeMode::Normal;gLaneOption=bms::LaneOption::Off;gReplayRules={};
    gHistory.stop(); // of an earlier run of the file
    for(const auto* name:{L"history.sqlite",L"pattern-cache.sqlite"})for(const auto* suffix:{L"",L"-wal",L"-shm"})
        std::filesystem::remove(folder/(std::wstring(name)+suffix));
    gHistory.start(historyFile(),gWindow);
    const auto historyRows=[] {
        std::promise<std::vector<bms::history::Play>> rows;
        gHistory.post([&rows](bms::history::Store& store){rows.set_value(store.recentPlays(10));});
        return rows.get_future().get();
    };
    play(path,0,0);
    const auto normalRows=historyRows();
    require(normalRows.size()==1&&normalRows[0].hasReplay,"adaptive: the normal play left no history row");
    require(gIrResult.has_value(),"adaptive: the normal play before it is no IR score either, so the check below proves nothing");
    const auto originalLayout=gPlayLayout;
    const auto key=chartRecordId(gCharts[0]).key;
    const auto record=*gPlayRecordStore.findPlayed(key);
    const auto files=filesOf(work);
    require(files.size()>3,"adaptive: the normal play left no record and replays");

    gLaneOption=bms::LaneOption::Adaptive;gReplayRules={6,6,6,6}; // every play to every slot, were it a record
    gAdaptiveSettings={bms::adaptive::Mode::Performance,100,bms::adaptive::allFactors};
    gAdaptiveProfiles.reset();
    const auto played=play(path,0,0);
    gReplayRules={};
    require(gAdaptivePlan&&!gAdaptivePlan->result.fallback&&gAdaptivePlan->result.moved>0&&gPlayLayout!=originalLayout,"adaptive: the chart was not rearranged");
    require(!playSavesRecord()&&!gIrResult,"adaptive: the play would go to the records or the IR");
    require(gPlayRecordStore.findPlayed(key)->playCount==record.playCount&&gPlayRecordStore.findPlayed(key)->bestExScore==record.bestExScore,"adaptive: the record moved");
    require(filesOf(work)==files,"adaptive: the play wrote a file");
    require(historyRows().size()==1,"adaptive: the play went to the history");
    require(std::accumulate(played.judgements.begin(),played.judgements.end(),0)>2&&played.maxCombo>0,"adaptive: judgement or combo did not run");
    const auto adaptiveLayout=gPlayLayout;
    const PlayRetry retry{gCharts[0].controlSeed,gCharts[0].optionSeed,gPlayLaneSeed,int(gPlayLaneOption),int(gPlayLaneOption2P),int(gPlayDpOption),gAdaptivePlan};

    gResultReplaySaved={};
    saveResultReplay(2);
    require(gResultReplaySaved[1],"adaptive: the replay was not kept");
    const auto kept=replayStore().load(key,bms::ReplaySlot::Last,2);
    require(kept&&kept->adaptive&&kept->laneOption==int(bms::LaneOption::Adaptive)&&kept->adaptive->strength==100&&kept->layout==adaptiveLayout,"adaptive: the replay does not say what it is");
    auto now=filesOf(work);
    for(const auto& [file,text]:files)require(now[file]==text,"adaptive: keeping the replay changed another file");
    require(now.size()==files.size()+1,"adaptive: keeping the replay wrote more than one file");

    // The normal play, worked out as the skill profile does, comes back from the worker as the profile of its key mode.
    {
        auto last=replayStore().load(key,bms::ReplaySlot::Last);
        require(last.has_value(),"adaptive: the normal play has no replay");
        gReplay.reset();gShowingResult=gPlaying=gLoading=false;
        gCharts={bms::BmsParser(false,0).parse(path).chart};
        const auto skill=skillPlayOf(analyzePlay(0,std::make_shared<const bms::ReplayData>(std::move(*last)),L""));
        require(skill&&skill->habits.lanes[1].notes>0,"adaptive: the play's habits were not worked out");
        gSkillPage.unsaved={{skillPlayName(normalRows[0]),bms::skill::pack(*skill)}};
        saveSkillPlays(); // asks for the profiles
        const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(10);
        // An earlier request may still answer with no plays.
        const auto arrived=[]{return gAdaptiveProfiles&&gAdaptiveProfiles->modes[std::size_t(bms::ChartMode::FiveKey)].charts==1;};
        while(!arrived()&&std::chrono::steady_clock::now()<limit){pump();Sleep(2);}
        require(adaptiveProfiles()&&arrived()&&
            gAdaptiveProfiles->modes[std::size_t(bms::ChartMode::SevenKey)].charts==0,"adaptive: the profiles are not of the analysed play");
        require(!gAdaptiveProfiles->modes[std::size_t(bms::ChartMode::FiveKey)].anyWeakness(),"adaptive: one play named a weakness");
    }
    // Another player, as far as the profile goes, with other settings.
    auto other=std::make_shared<AdaptiveProfiles>();
    other->rule=ruleSuffix();
    for(auto& profile:other->modes){profile.charts=50;profile.weakness.fill(1);profile.lanes={0,1,0,0.5};}
    gAdaptiveProfiles=other;
    gAdaptiveSettings={bms::adaptive::Mode::Training,40,1};
    gLaneOption=bms::LaneOption::SRandom;
    const auto replay=std::make_shared<const bms::ReplayData>(*kept);
    same(played,watch(path,replay,1,true),"adaptive (short frames)");
    same(played,watch(path,replay,35,false),"adaptive (long frames)");

    const auto prepare=[&](std::shared_ptr<const bms::ReplayData> watched,const std::optional<PlayRetry>& again) {
        gShowingResult=false;gPlaying=false;gReplay=std::move(watched);gRetry=again;gReplayNotice.clear();
        bms::BmsParser parser(false,0);parser.useSeeds(retry.controlSeed,retry.optionSeed);
        gLoadResult={};gLoadResult.index=0;gLoadResult.chart=parser.parse(path).chart;gCharts={gLoadResult.chart};
        gPlaybackLoad.reset();gPlaybackLoad.begin();gPlaybackLoad.resourcesLoaded();
        require(gPlaybackLoad.beginPreparation(),"preparation phase");
        const bool ready=prepareSelectedChartData();
        gPlaybackLoad.reset();gReplay.reset();gRetry.reset();
        return ready;
    };
    require(prepare(nullptr,retry)&&gPlayLayout==adaptiveLayout,"adaptive: a retry with the same lanes got others");
    auto broken=std::make_shared<bms::ReplayData>(*kept);
    broken->adaptive->lanes.notes.pop_back();
    require(!prepare(broken,{})&&!gReplayNotice.empty(),"adaptive: lanes of another chart were accepted");
    broken->adaptive.reset();
    require(!prepare(broken,{})&&!gReplayNotice.empty(),"adaptive: a replay without its lanes was accepted");
    // 0% is the chart as it is, and still no record.
    gLaneOption=bms::LaneOption::Adaptive;gAdaptiveSettings={bms::adaptive::Mode::Performance,0,bms::adaptive::allFactors};
    require(prepare(nullptr,{})&&gPlayLayout==originalLayout&&!playSavesRecord()&&gReplayRecorder.active(),"adaptive: 0% did not keep the original");
    // What the loading worker made is what is played.
    gAdaptiveSettings={bms::adaptive::Mode::Balanced,80,bms::adaptive::allFactors};
    const auto request=adaptiveRequest();
    require(request&&request->sides[0]&&!request->sides[1],"adaptive: the loading worker was asked for nothing");
    gPlaybackJob.adaptive=makeAdaptivePlan(bms::BmsParser(false,0).parse(path).chart,*request,nullptr);
    const auto made=gPlaybackJob.adaptive;
    {
        // Parsed with other seeds the chart has other notes: lanes that do not fit leave the original.
        const bool ready=prepare(nullptr,{});
        require(ready&&gAdaptivePlan&&(gAdaptivePlan==made||(gAdaptivePlan->result.fallback&&gPlayLayout==originalLayout)),"adaptive: the worker's lanes were not taken");
        bms::BmsParser parser(false,0);parser.useSeeds(retry.controlSeed,retry.optionSeed);
        gPlaybackJob.adaptive=makeAdaptivePlan(parser.parse(path).chart,*request,nullptr);
        const auto fitting=gPlaybackJob.adaptive;
        require(prepare(nullptr,{})&&gAdaptivePlan==fitting&&!fitting->result.fallback,"adaptive: lanes that fit were not taken");
        gPlaybackJob.adaptive.reset();
    }
    // The option of a side the chart does not have makes nothing unofficial, nor does the option of the play before.
    gLaneOption=bms::LaneOption::Off;gLaneOption2P=bms::LaneOption::Adaptive;
    require(prepare(nullptr,{})&&gPlayLayout==originalLayout&&playSavesRecord()&&!gAdaptivePlan,"adaptive: the next normal play is not recorded");
    gLaneOption2P=bms::LaneOption::Off;gAdaptiveSettings={};gAdaptiveProfiles.reset();gReplayNotice.clear();
    gHistory.stop();pump();gAdaptiveProfiles.reset();
    std::cout<<"adaptive: ex "<<played.exScore<<", kept by hand and replayed"<<std::endl;
}

// The whole application: key 7 on a chart plays it, then watches its replay (best or latest), through the
// real key handling, load worker (with the replay's parser seeds) and message loop.
namespace app {
std::filesystem::path chartPath;
std::vector<Action> actions;
std::size_t nextAction=0;
int state=0,result=1;
bool busy=false;
unsigned seen=0;
std::shared_ptr<const bms::ReplayData> watched;
Outcome played;
std::uint64_t playedLayout=0;
std::chrono::steady_clock::time_point began=std::chrono::steady_clock::now();
std::wstring windowText(HWND control){wchar_t text[256]{};GetWindowTextW(control,text,256);return text;}
void key(WPARAM code){PostMessageW(gWindow,WM_KEYDOWN,code,0);PostMessageW(gWindow,WM_KEYUP,code,LPARAM(0xC0000000));}
int playCount(){const auto* record=selectedIndex()<0?nullptr:gPlayRecordStore.findPlayed(chartRecordId(gCharts[selectedIndex()]).key);return record?record->playCount.value_or(0):0;}
void CALLBACK tick(HWND,UINT,UINT_PTR timer,DWORD){
    if(busy||!gWindow||!gList)return;
    busy=true;
    try{
        require(std::chrono::steady_clock::now()-began<std::chrono::seconds(90),"application run timed out in state "+std::to_string(state)+" loading="+std::to_string(gLoading)+" splash="+std::to_string(gStartupSplash)+" charts="+std::to_string(gCharts.size())+" rows="+std::to_string(ListView_GetItemCount(gList))+" selected="+std::to_string(selectedIndex())+" playing="+std::to_string(gPlaying)+" paused="+std::to_string(gPaused));
        resumeAfterFocusLoss(seen);
        switch(state){
        case 0: {
            if(gLoading||gStartupSplash)break;
            // Wait for the library scan, then open ALL SONGS until the chart itself is selected.
            if(ListView_GetItemCount(gList)<1)break;
            {
                static std::string last;
                std::string now="charts="+std::to_string(gCharts.size())+" groups="+std::to_string(gSongSelection.groups().size());
                for(const auto& c:gCharts)now+=" playable="+std::to_string(c.playable)+" mode="+std::to_string(int(c.mode));
                now+=" rows:";
                for(int row=0;row<ListView_GetItemCount(gList);++row){LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=row;ListView_GetItem(gList,&item);now+=" "+std::to_string(item.lParam);}
                if(now!=last){last=now;std::cout<<now<<std::endl;}
            }
            if(selectedIndex()<0){
                // Select the song's row, or open ALL SONGS while the list shows only folders.
                int song=-1,all=-1;
                for(int row=0;row<ListView_GetItemCount(gList);++row){
                    LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=row;
                    if(!ListView_GetItem(gList,&item))continue;
                    if(item.lParam>=0)song=row;else if(item.lParam==-2)all=row;
                }
                const int row=song>=0?song:all;
                if(row<0)break;
                ListView_SetItemState(gList,-1,0,LVIS_SELECTED|LVIS_FOCUSED);
                ListView_SetItemState(gList,row,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
                selectSongGroupFromListRow(row);updateSelection();
                if(song<0)navigateSongFolder();
                break;
            }
            require(gCharts[selectedIndex()].path.filename()==L"replay.bms","an unexpected chart was selected");
            stopBrowseMedia();gSongPreview.clearCache();
            require(windowText(gInfo).empty(),"a chart without a replay announced one");
            gIntroEnabled=0;gStartWaitEnabled=0;gAutoJudgeMode=bms::AutoJudgeAdjuster::Off;gLaneOption=bms::LaneOption::Random;
            gVolumes[0]=0;gPreviewVolume=0;gAudio.setVolumes(0,100,100,0);
            key('V');state=1;break; // the 7th key: without a replay it plays the chart
        }
        case 1:
            if(!gLoading&&!gPlaying)break;
            require(!replaying(),"key 7 without a replay did not start a normal play");state=2;break;
        case 2:
            if(!gPlaying){require(gLoading,"loading the play failed");break;}
            actions=script(gCharts[gActiveChartIndex]);nextAction=0;playedLayout=gPlayLayout;state=3;break;
        case 3: {
            const double now=heardPlayhead();
            for(;gPlaying&&!gPaused&&nextAction<actions.size()&&actions[nextAction].time<=now;++nextAction){
                if(actions[nextAction].press)pressLane(actions[nextAction].lane);else releaseLaneInput(actions[nextAction].lane);
            }
            if(gPlaying)break;
            require(gShowingResult,"the play had no result");played=outcome();showBrowseView();state=4;break;
        }
        case 4:
            require(playCount()==1,"the play was not recorded once");
            updateSelection();require(windowText(gInfo).find(L"7번 건반")!=std::wstring::npos,"the select screen does not offer the replay");
            gLaneOption=bms::LaneOption::Mirror;gGrooveGaugeMode=GrooveGaugeMode::Hard;
            key('V');state=5;break;
        case 5:
            if(!gPlaying)break;
            require(replaying(),"key 7 started a normal play");
            require(gPlayLayout==playedLayout&&gPlayLaneOption==bms::LaneOption::Random,"the replay was arranged differently");
            watched=gReplay;state=6;break;
        case 6:
            if(gPlaying)break;
            require(gShowingResult&&replaying(),"the replay had no result");
            same(played,outcome(),"application");showBrowseView();
            require(!replaying()&&gGrooveGaugeMode==GrooveGaugeMode::Hard&&gLaneOption==bms::LaneOption::Mirror,"the replay left its settings behind");
            require(playCount()==1,"watching counted as a play");
            key('4');key('V');state=7;break; // digit 4: best record -> latest play
        case 7:
            if(!gPlaying||heardPlayhead()<0.8)break;
            require(replaying()&&*gReplay==*watched,"the latest replay was not played");
            restartPlayback();require(replaying()&&gPlaying&&gResultScore.exScore()==0,"restart left the replay");
            state=8;break;
        case 8:
            if(heardPlayhead()<1.2)break;
            pausePlayback(false);require(gPaused,"replay pause failed");quitPausedPlayback();
            require(!gPlaying&&!gShowingResult&&!replaying(),"quitting a replay did not return to song select");
            require(playCount()==1,"quitting a replay counted as a play");
            std::cout<<"application: key 7 replay of ex "<<played.exScore<<" matched; "<<checks<<" checks passed"<<std::endl;
            result=0;state=9;KillTimer(nullptr,timer);DestroyWindow(gWindow);break;
        }
    }catch(const std::exception& error){std::cerr<<"application state "<<state<<": "<<error.what()<<std::endl;KillTimer(nullptr,timer);state=9;DestroyWindow(gWindow);}
    busy=false;
}
int run(const std::filesystem::path& folder){
    std::filesystem::remove_all(folder);
    const auto song=folder/L"Library"/L"Song";
    std::filesystem::create_directories(song);
    chartPath=song/L"replay.bms";writeFixture(song,chartPath,2);
    const auto config=folder/L"replay-app.ini";
    WritePrivateProfileStringW(L"SongLibrary",L"TestSongs",L"none",config.c_str()); // no bundled songs beside the fixture
    WritePrivateProfileStringW(L"SongLibrarySources",L"Root1",(folder/L"Library").c_str(),config.c_str());
    WritePrivateProfileStringW(L"Display",L"ScreenMode",L"0",config.c_str());
    // The fixture is a 5K chart; the select screen shows only 7K by default.
    WritePrivateProfileStringW(L"Browse",L"KeyMode",std::to_wstring(int(bms::KeyModeFilter::All)).c_str(),config.c_str());
    WritePrivateProfileStringW(L"Display",L"ResolutionWidth",L"1280",config.c_str());
    WritePrivateProfileStringW(L"Display",L"ResolutionHeight",L"720",config.c_str());
    SetEnvironmentVariableW(L"BMS_PLAYER_CONFIG_PATH",config.c_str());
    const auto timer=SetTimer(nullptr,0,10,tick);
    require(timer!=0,"timer creation failed");
    wWinMain(GetModuleHandleW(nullptr),nullptr,nullptr,SW_SHOWNOACTIVATE);
    KillTimer(nullptr,timer);
    return result;
}
}
}

int wmain(int argc,wchar_t** argv){
    if(argc<2||argc>3)return 2;const auto folder=std::filesystem::absolute(argv[1]);std::filesystem::create_directories(folder);
    if(argc==3){
        try{return app::run(folder);}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
    }
    Gdiplus::GdiplusStartupInput gdiplus;Gdiplus::GdiplusStartup(&gGdiPlusToken,&gdiplus,nullptr);CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);MFStartup(MF_VERSION);
    int result=0;
    try{
        gSettingsFile=folder/L"replay-test.ini";
        INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_LISTVIEW_CLASSES|ICC_BAR_CLASSES};InitCommonControlsEx(&controls);
        WNDCLASSW owner{};owner.hInstance=GetModuleHandleW(nullptr);owner.lpszClassName=L"ReplayOwner";owner.lpfnWndProc=ownerProc;
        require(RegisterClassW(&owner)!=0,"window class registration failed");
        gWindow=CreateWindowW(L"ReplayOwner",L"Replay tests",WS_OVERLAPPEDWINDOW,0,0,1280,860,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        require(gWindow!=nullptr,"owner creation failed");
        gStartupSplash=false;gIntroEnabled=0;gStartWaitEnabled=0;
        adaptive(folder);
        scenario(folder,"ln-random",1,GrooveGaugeMode::Normal,bms::LaneOption::Random,0,0);
        scenario(folder,"cn-srandom-pause",2,GrooveGaugeMode::Easy,bms::LaneOption::SRandom,1.4,0);
        scenario(folder,"hcn-mirror",3,GrooveGaugeMode::Normal,bms::LaneOption::Mirror,0,0);
        scenario(folder,"quit",1,GrooveGaugeMode::Normal,bms::LaneOption::Off,0,2.4);
        scenario(folder,"gauge-fail",1,GrooveGaugeMode::Death,bms::LaneOption::Off,0,0);
        std::cout<<checks<<" replay playback checks passed\n";
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';result=1;}
    gAudio.stop();if(IsWindow(gWindow))DestroyWindow(gWindow);gWindow=nullptr;
    MFShutdown();CoUninitialize();Gdiplus::GdiplusShutdown(gGdiPlusToken);return result;
}
