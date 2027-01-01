// Play history host (PlayHistory.h). One worker thread owns the SQLite connection: the window thread never
// reads or writes the file. It posts jobs and gets answers back as WM_HISTORY_* messages. When the file
// cannot be opened, history is skipped with one status message; the ini records are never affected.
// Included from Main.cpp after loadPlayRecords and the favorites host.

#include <deque>
#include <functional>

constexpr UINT WM_HISTORY_READY=WM_APP+117, WM_HISTORY_TEXT=WM_APP+118, WM_HISTORY_REPLAY=WM_APP+119;
constexpr UINT WM_HISTORY_WINDOW_TEXT=WM_APP+132;
// ROOT folder rows below the saved filters (-6000100 and 63 below).
constexpr int historyTodayFolderId=-6000200, historyRecentFolderId=-6000201;
bool isHistoryFolderId(int id){return id<=historyTodayFolderId&&id>=historyTodayFolderId-2;} // TODAY, RECENT, RIVAL AHEAD

struct HistorySets {
    std::wstring rule;
    long long today{};
    std::unordered_set<std::wstring> updated, recent; // charts improved today / played in the last 7 days
    bms::history::NearGaugeCharts nearGauge;
    int todayPlays{}, todayKeys{};
    long long totalPlays{}, totalKeys{};
    bms::history::RecentStats stats; // today's plays for BMZ select numbers 1930-1942 and texts 1943-1959, since the player's last reset
    bool failed{};
};
HistorySets gHistorySets;
std::uint64_t gHistoryStatsRevision{}; // moves with gHistorySets.stats
int gHistoryFolder=-1; // 0 TODAY UPDATED, 1 RECENT PLAYS, 2 RIVAL AHEAD
bool gHistoryFailureShown{};

class HistoryWorker {
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<std::function<void(bms::history::Store&)>> jobs_;
    bool stop_{};
    std::filesystem::path file_;
    void run(std::filesystem::path file,HWND window) {
        bms::history::Store store(std::move(file));
        if(!store.open()){
            auto* sets=new HistorySets;sets->failed=true;
            if(!PostMessageW(window,WM_HISTORY_READY,0,LPARAM(sets)))delete sets;
        }
        for(;;){
            std::function<void(bms::history::Store&)> job;
            {
                std::unique_lock lock(mutex_);
                changed_.wait(lock,[&]{return stop_||!jobs_.empty();});
                if(jobs_.empty())return; // stop only once every queued write has run
                job=std::move(jobs_.front());jobs_.pop_front();
            }
            if(store.isOpen())try{job(store);}catch(...){}
        }
    }
public:
    const std::filesystem::path& file() const { return file_; }
    void start(const std::filesystem::path& file,HWND window) {
        if(thread_.joinable()&&file==file_)return;
        stop();
        file_=file;
        if(file.empty())return;
        {std::lock_guard lock(mutex_);stop_=false;}
        thread_=std::thread([this,file,window]{run(file,window);});
    }
    void post(std::function<void(bms::history::Store&)> job) {
        if(!thread_.joinable())return;
        {std::lock_guard lock(mutex_);jobs_.push_back(std::move(job));}
        changed_.notify_one();
    }
    void stop() {
        if(!thread_.joinable())return;
        {std::lock_guard lock(mutex_);stop_=true;}
        changed_.notify_one();
        thread_.join();
        jobs_.clear();
    }
    ~HistoryWorker(){stop();}
};
HistoryWorker gHistory;

long long localDayStart(long long now) {
    const time_t t=time_t(now);
    tm local{};
    if(localtime_s(&local,&t))return now-now%86400;
    local.tm_hour=local.tm_min=local.tm_sec=0;local.tm_isdst=-1;
    return (long long)mktime(&local);
}
// Seconds to add to a Unix time so whole days fall on local midnights (for days()).
long long localDayOffset(long long now) { return ((-localDayStart(now))%86400+86400)%86400; }

int recordLampValue(const PlayRecord& r) {
    if(r.bestKnownClear)return int(r.bestKnownClear->lamp);
    return r.cleared?int(RecordClearLamp::Normal):r.played?int(RecordClearLamp::Failed):-1;
}

// The ini best records of the rule in use, copied once into the history as 'migrated' rows.
std::vector<bms::history::Play> historyMigrationRows() {
    std::vector<bms::history::Play> rows;
    rows.reserve(gPlayRecords.size());
    for(const auto& [key,r]:gPlayRecords){
        if(!r.played)continue;
        bms::history::Play p;
        p.chart=key;p.ex=r.bestExScore.value_or(0);p.notes=r.noteCount.value_or(0);
        p.miss=r.minMissCount.value_or(0);p.combo=int(r.maxCombo);p.lamp=recordLampValue(r);p.cleared=r.cleared;
        if(r.bestJudgements)p.judgements=*r.bestJudgements;
        rows.push_back(std::move(p));
    }
    return rows;
}

std::filesystem::path historyFile() {
    return gSettingsFile.empty()?std::filesystem::path{}:gSettingsFile.parent_path()/L"history.sqlite";
}

// The moment the player last reset today's statistics (Unix seconds). It hides older plays from those numbers
// only; the history itself keeps every play.
long long dailyStatsReset() {
    wchar_t text[32]{};
    GetPrivateProfileStringW(L"PlayTools",L"DailyStatsSince",L"0",text,32,gSettingsFile.c_str());
    return std::max(0LL,_wtoi64(text));
}
void resetDailyStats() {
    // From the next second on, so a play recorded within this one is not counted again after a restart.
    const auto since=(long long)std::time(nullptr)+1;
    if(!WritePrivateProfileStringW(L"PlayTools",L"DailyStatsSince",std::to_wstring(since).c_str(),gSettingsFile.c_str())){
        setStatus(L"설정 저장 실패");return;
    }
    gHistorySets.stats={};++gHistoryStatsRevision;
    setStatus(L"오늘 통계를 초기화했습니다. 플레이 이력은 그대로 남습니다.");
}

// The plays the skill profile has worked out (SkillProfileHost.inl), which ADAPTIVE RANDOM reads too.
std::filesystem::path skillCacheFile() { return gSettingsFile.empty() ? std::filesystem::path{} : gSettingsFile.parent_path() / L"pattern-cache.sqlite"; }
// The number of a play starts over with a new history file, so its time belongs to its name.
std::wstring skillPlayName(const bms::history::Play& play) { return std::to_wstring(play.id) + L":" + std::to_wstring(play.playedAt) + L":" + play.chart; }
void requestAdaptiveProfiles(); // AdaptiveHost.inl

// After loadPlayRecords: open this profile's history, migrate the rule once, and load the folder sets.
void historyAttach() {
#if defined(BMS_PERF_DIAGNOSTICS) || defined(BMS_FRAME_DIAGNOSTICS)
    return;
#endif
    if(!gWindow)return;
    gHistory.start(historyFile(),gWindow);
    const auto rule=ruleSuffix();
    const long long now=(long long)std::time(nullptr), today=localDayStart(now), offset=localDayOffset(now);
    const long long reset=dailyStatsReset(), statsSince=reset>now+1?today:std::max(today,reset); // one from the future: the clock was set back
    gHistory.post([rule,rows=historyMigrationRows(),today,offset,statsSince,window=gWindow](bms::history::Store& store){
        store.migrate(rule,rows);
        auto* sets=new HistorySets;
        sets->rule=rule;sets->today=today;
        sets->updated=store.chartsSince(rule,today,true);
        sets->recent=store.chartsSince(rule,today-6*86400,false);
        sets->nearGauge=store.nearGaugeCharts(rule);
        const auto days=store.days(offset,1);
        if(!days.empty()&&days.front().start==today){sets->todayPlays=days.front().plays;sets->todayKeys=days.front().keyPresses;}
        std::tie(sets->totalPlays,sets->totalKeys)=store.totals();
        sets->stats=store.recentStats(statsSince);
        if(!PostMessageW(window,WM_HISTORY_READY,0,LPARAM(sets)))delete sets;
    });
    requestAdaptiveProfiles();
}

void historyReady(std::unique_ptr<HistorySets> sets) {
    if(sets->failed){
        if(!gHistoryFailureShown)setStatus(L"플레이 이력 파일을 열 수 없어 이력 저장을 건너뜁니다");
        gHistoryFailureShown=true;
        return;
    }
    gHistoryFailureShown=false; // this profile's file opened
    if(sets->rule!=ruleSuffix())return; // a later attach is on its way
    const bool gaugeGoalsChanged=sets->rule!=gHistorySets.rule||sets->nearGauge!=gHistorySets.nearGauge;
    gHistorySets=std::move(*sets);++gHistoryStatsRevision;
    if((gHistoryFolder>=0||(gaugeGoalsChanged&&(gGoalFolder>=0||gSongFolders.isRoot())))&&
        !gPlaying&&!gShowingResult&&!gLoading&&!gSettingsWindow)rebuildSongRows(selectedGroupIndex());
}

bool rivalAhead(size_t chartIndex);
bool chartInHistoryFolder(size_t chartIndex) {
    if(gHistoryFolder<0)return true;
    if(gHistoryFolder==2)return rivalAhead(chartIndex);
    if(chartIndex>=gChartRecordKeys.size())return false;
    const auto& set=gHistoryFolder==0?gHistorySets.updated:gHistorySets.recent;
    return set.contains(gChartRecordKeys[chartIndex]);
}
std::wstring historyFolderLabel(int folder) {
    return folder==0?L"TODAY UPDATED  ("+std::to_wstring(gHistorySets.updated.size())+L")":
                     L"RECENT 7 DAYS  ("+std::to_wstring(gHistorySets.recent.size())+L")";
}
std::wstring historyFolderLocation() {
    if(gHistoryFolder==2)return uiText(L"라이벌 프로필 앞선 채보");
    return uiText(gHistoryFolder==0?L"오늘 기록 갱신":L"최근 7일 플레이")+
        uiFormat(L" · 오늘 {0}회 · 타건 {1} · 누적 {2}회",gHistorySets.todayPlays,gHistorySets.todayKeys,gHistorySets.totalPlays);
}

int replayKeyPresses(const std::vector<bms::ReplayEvent>& events) {
    int presses=0;
    for(const auto& e:events)
        presses+=e.action==bms::ReplayAction::Press||e.action==bms::ReplayAction::ScratchA||e.action==bms::ReplayAction::ScratchB;
    return presses;
}

// The result line on timing: mean and spread of the errors, a histogram, and the lane leaning most to one side.
std::wstring timingSummaryText() {
    const auto& t=gTimingStats;
    if(t.count<1)return {};
    wchar_t mean[32]{},deviation[32]{};
    swprintf_s(mean,L"%+.1f",t.mean());swprintf_s(deviation,L"%.1f",t.deviation());
    auto out=uiFormat(L"평균 {0}ms · σ {1}ms · [{2}]",mean,deviation,t.sparkline());
    if(const int lane=t.mostUneven();lane>=0)
        out+=uiFormat(L" · 레인 {0} FAST {1} / SLOW {2}",lane,t.lanes[size_t(lane)][0],t.lanes[size_t(lane)][1]);
    return out;
}

// A finished play that saves records: one history row. previous is the best record before this play.
void historyRecordPlay(const bms::Chart& chart,const std::optional<PlayRecord>& previous,bool cleared,bool abandoned,
                       const std::optional<bms::ReplayData>& replay) {
    if(gHistory.file().empty())return;
    bms::history::Play p;
    p.chart=chartRecordId(chart).key;p.rule=ruleSuffix();
    p.playedAt=(long long)std::time(nullptr);
    p.ex=gResultScore.exScore();p.notes=gResultScore.noteCount();p.miss=gResultScore.missCount();
    p.combo=int(gFeedback.maxCombo());p.lamp=int(currentClearInfo(cleared).lamp);p.cleared=cleared;p.abandoned=abandoned;
    p.judgements=gResultScore.judgementCounts();p.emptyPoors=gResultScore.emptyPoorCount();
    const auto options=currentPlayOptions(chart);p.gauge=options.gauge;p.lane=options.lane;
    p.improvedScore=!abandoned&&(!previous||!previous->bestExScore||p.ex>*previous->bestExScore);
    p.improvedLamp=!abandoned&&(!previous||p.lamp>recordLampValue(*previous));
    if(replay){p.keyPresses=replayKeyPresses(replay->events);p.replay=bms::serializeReplay(*replay);}
    if(p.rule==gHistorySets.rule){
        bms::history::rememberNearGaugeAttempt(gHistorySets.nearGauge,p);
        // Past midnight since the sets were loaded: today's lists start over (RECENT keeps its 7 days).
        if(const auto today=localDayStart(p.playedAt);today!=gHistorySets.today){
            gHistorySets.today=today;gHistorySets.updated.clear();gHistorySets.stats={};gHistorySets.todayPlays=gHistorySets.todayKeys=0;
        }
        gHistorySets.recent.insert(p.chart);
        gHistorySets.stats.add(p);++gHistoryStatsRevision;
        if(p.improvedScore||p.improvedLamp)gHistorySets.updated.insert(p.chart);
        ++gHistorySets.todayPlays;gHistorySets.todayKeys+=p.keyPresses;++gHistorySets.totalPlays;gHistorySets.totalKeys+=p.keyPresses;
    }
    // Against the best before this play (known here) and the last play saved before it (asked of the file).
    std::wstring best;
    if(previous&&previous->bestExScore){const int d=p.ex-*previous->bestExScore;best=L" · "+uiFormat(L"최고 대비 EX {0}",(d>=0?L"+":L"")+std::to_wstring(d));}
    if(const auto timing=timingSummaryText();!timing.empty())best+=L" · "+timing;
    // The worker only fills texts in: the language belongs to this thread.
    gHistory.post([p=std::move(p),best,against=uiText(L"이전 플레이 대비 EX {0} · BP {1}"),window=gWindow](bms::history::Store& store)mutable{
        if(!store.insert(p))return;
        const auto plays=store.chartPlays(p.chart,p.rule,3);
        std::wstring text;
        for(const auto& last:plays)if(last.id!=p.id&&!last.migrated){
            const int ex=p.ex-last.ex,miss=p.miss-last.miss;
            const std::wstring values[]{(ex>=0?L"+":L"")+std::to_wstring(ex),(miss>=0?L"+":L"")+std::to_wstring(miss)};
            text=uiInsert(against,values);
            break;
        }
        if(text.empty()&&best.empty())return;
        auto* out=new std::wstring(text.empty()?best.substr(3):text+best);
        if(!PostMessageW(window,WM_HISTORY_TEXT,0,LPARAM(out)))delete out;
    });
}

// The song information panel: the chart's latest plays as a small text graph (EX against the maximum).
void historyRequestChartText(size_t chartIndex, WPARAM windowRequest = 0) {
    if(chartIndex>=gCharts.size())return;
    const auto key=chartRecordId(gCharts[chartIndex]).key;
    const auto heading=uiText(windowRequest?L"":L"\n\n최근 플레이 (Ctrl+Shift+번호: 리플레이)"),none=uiText(windowRequest?L"기록 없음":L"\n(아직 없음)");
    gHistory.post([key,rule=ruleSuffix(),chartIndex,windowRequest,heading,none,window=gWindow](bms::history::Store& store){
        const auto plays=store.chartPlays(key,rule,10);
        std::wstring text=heading;
        int n=0;
        for(const auto& p:plays){
            if(p.migrated)continue;
            wchar_t date[32]{};
            const time_t t=time_t(p.playedAt);tm local{};
            if(!localtime_s(&local,&t))wcsftime(date,32,L"%m/%d %H:%M",&local);
            const auto max=std::max(1LL,2LL*p.notes);
            const auto bar=std::clamp(10LL*p.ex/max,0LL,10LL);
            if(!text.empty())text+=L"\n";
            text+=std::to_wstring(++n)+L". "+date+L"  "+std::wstring(size_t(bar),L'■')+std::wstring(size_t(10-bar),L'□')+
                L"  EX "+std::to_wstring(p.ex)+L"  BP "+std::to_wstring(p.miss)+(p.abandoned?L"  QUIT":L"")+(p.hasReplay?L"  ▶":L"");
        }
        if(!n)text+=none;
        auto* out=new std::wstring(std::move(text));
        if(!PostMessageW(window,windowRequest?WM_HISTORY_WINDOW_TEXT:WM_HISTORY_TEXT,
                         windowRequest?windowRequest:WPARAM(chartIndex)+1,LPARAM(out)))delete out;
    });
}

// Ctrl+Shift+1..9 on the select screen: the replay kept with the Nth latest play of the selected chart.
void historyPlayReplay(size_t chartIndex,int nth) {
    if(chartIndex>=gCharts.size())return;
    const auto key=chartRecordId(gCharts[chartIndex]).key;
    gHistory.post([key,rule=ruleSuffix(),chartIndex,nth,window=gWindow](bms::history::Store& store){
        int n=0;
        auto* out=new std::string;
        for(const auto& p:store.chartPlays(key,rule,50))if(!p.migrated&&++n==nth){
            if(auto text=store.replay(p.id))*out=std::move(*text);
            break;
        }
        if(!PostMessageW(window,WM_HISTORY_REPLAY,WPARAM(chartIndex),LPARAM(out)))delete out;
    });
}

// ---- Another local profile as the rival (target "profile:<id>", "profile:default" for the first one) ----
// Its best records of the same rule are read once, read-only, from its own file; records are keyed by
// chart hash, so they match across profiles. Nothing is ever written to it.
constexpr int rivalAheadFolderId=-6000202;
PlayRecordStore gRivalRecords;
std::wstring gRivalProfile; // the id loaded, empty when the target is not a profile

std::optional<std::wstring> rivalProfileId(const std::wstring& target) {
    if(target.rfind(L"profile:",0)!=0)return std::nullopt;
    auto id=target.substr(8);
    if(id==L"default")return std::wstring{};
    if(!soluthm::validProfileId(id))return std::nullopt;
    return id;
}
void loadRivalProfile() {
    gRivalRecords.records.clear();gRivalRecords.file.clear();gRivalProfile.clear();
    const auto id=rivalProfileId(gOnlineTarget);
    if(!id||!soluthm::profilesEnabled())return;
    std::filesystem::path file;
    try{file=soluthm::profileSettingsPath(soluthm::settingsPath(),*id).parent_path()/(L"BmsPlayer-records"+ruleSuffix()+L".ini");}catch(...){return;}
    std::error_code ec;
    if(file==gPlayRecordsFile||!std::filesystem::is_regular_file(file,ec))return;
    gRivalRecords.file=file;gRivalRecords.load();
    gRivalProfile=id->empty()?L"default":*id;
}
const PlayRecord* rivalRecordForChart(size_t chartIndex) {
    if(gRivalProfile.empty()||chartIndex>=gChartRecordKeys.size())return nullptr;
    return gRivalRecords.findPlayed(gChartRecordKeys[chartIndex]);
}
std::optional<int> rivalProfileTarget(int notes) {
    const int index=gPlaying||gShowingResult?gActiveChartIndex:selectedIndex();
    if(index<0)return std::nullopt;
    const auto* r=rivalRecordForChart(size_t(index));
    if(!r||!r->bestExScore||(r->noteCount&&*r->noteCount!=notes))return std::nullopt;
    return r->bestExScore;
}
// RIVAL AHEAD: charts where the rival's EX score or lamp is above mine.
bool rivalAhead(size_t chartIndex) {
    const auto* rival=rivalRecordForChart(chartIndex);
    if(!rival)return false;
    const auto* mine=playRecordForChart(chartIndex);
    if(!mine)return true;
    return rival->bestExScore.value_or(0)>mine->bestExScore.value_or(0)||recordLampValue(*rival)>recordLampValue(*mine);
}
