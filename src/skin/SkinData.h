#pragma once
#include "IrRankingView.h"
#include "SkinPackage.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <bitset>
#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace soluthm::skin {
enum class BindingType { String, Integer, Real, Boolean };
enum class BindingId : std::uint8_t {
    SongTitle, SongArtist, SongGenre, SongBpm, ChartLevel, ChartLevelText, ChartDifficultyColor,
    PlayCombo, PlayScore, PlayGauge, PlayJudgement, PlayJudgementCombo, PlayPaused,
    ResultScore, ResultRank, ResultClearType, ResultMaxCombo, ResultCleared, PlayGaugeMode,
    SelectSpeedText, SelectJudgementText, SelectGaugeMode,
    PlayJudgementGrade, PlayJudgementAge,
    PlayJudgementProfile,
    SelectRecordBestScore, SelectRecordBestRank, SelectRecordClearType, SelectRecordMaxCombo,
    InfoNormalNotes, InfoLongNotes, InfoDuration,
    SongSubtitle,
    SummarySpeed, SummaryGauge, SummaryAccuracy, SummaryVolume,
    SelectKeyMode,
    PlayKeyGuide,
    SongFullTitle, PlayMaxCombo, PlayExScore, PlayBeatorajaPoint, PlayBeatorajaGauge,
    PlayMinBpm, PlayMaxBpm, PlayCurrentBpm,
    ResultExScore, ResultBeatorajaPoint, ResultPerfect, ResultGreat, ResultGood, ResultBad, ResultPoor,
    ResultTotalNotes, ResultRate, ResultRateDecimal,
    // Beatoraja play numbers (docs/BeatorajaSkinSupport.md); clock.* are every screen's local time.
    PlayElapsedMinute, PlayElapsedSecond, PlayRemainMinute, PlayRemainSecond, PlayLoadProgress, PlayHiSpeed,
    PlayHiSpeedDecimal, PlayDuration, PlayDurationGreen, PlayDurationRef1312, PlayDurationRef1313, PlayDurationRef1314,
    PlayDurationRef1315, PlayDurationRef1316, PlayDurationRef1317, PlayDurationRef1318, PlayDurationRef1319, PlayDurationRef1320,
    PlayDurationRef1321, PlayDurationRef1322, PlayDurationRef1323, PlayDurationRef1324, PlayDurationRef1325, PlayDurationRef1326,
    PlayDurationRef1327, PlayLaneCover, PlayLaneCoverFull, PlayLift, PlayHidden, PlayJudgeTiming, PlayMainBpm,
    PlayGaugeDecimal, PlayRate, PlayRateDecimal, PlayEarlyPerfect, PlayLatePerfect, PlayEarlyGreat,
    PlayLateGreat, PlayEarlyGood, PlayLateGood, PlayEarlyBad, PlayLateBad, PlayEarlyPoor,
    PlayLatePoor, PlayMiss, PlayEarlyMiss, PlayLateMiss, PlayTotalEarly, PlayTotalLate, PlayComboBreak, PlayPoorMiss, PlayBadPoorMiss,
    PlayJudgeOffset, PlayBestExScore, PlayTargetExScore, PlayDiffBest, PlayDiffTarget, PlayDiffNextRank,
    PlayTargetRate, PlayTargetRateDecimal, PlayNotesNormal, PlayNotesLong, PlayNotesScratch, PlayNotesBss,
    PlayNotesMine, ClockYear, ClockMonth, ClockDay, ClockHour, ClockMinute,
    ClockSecond,
    SongSubartist, SongFullArtist,
    // Beatoraja result: best before this play, its difference, and clear lamps (0..10).
    ResultBestExScore, ResultDiffBest, ResultBestMaxCombo, ResultDiffMaxCombo, ResultMissCount, ResultBestMissCount,
    ResultDiffMissCount, ResultClearLamp, ResultBestClearLamp,
    ResultIrRank,
    // Soluthm accuracy limit (docs/SoluthmSkinExtension-v1-draft.md): the setting, and whether this play can use it.
    PlayAccuracyLimit, PlayAccuracyLimitText, PlayAccuracyLimitActive, SelectAccuracyLimit, SelectAccuracyLimitText,
    ResultTargetExScore, ResultDiffTarget,
    // The player's name (Settings > Player), or the IR user ID when no name is set. beatoraja/LR2 string 2.
    PlayerName,
    // BMZ ref 1978: EX score minus the next grade border over all notes (E 2/9 .. AAA 8/9, MAX); 0 at MAX.
    PlayDiffNextBorder,
    // beatoraja 374/375 and 376/377: mean timing error of this play in ms (+ early) and its standard deviation,
    // whole part and two decimals (both signed).
    PlayTimingMean, PlayTimingMeanDecimal, PlayTimingDeviation, PlayTimingDeviationDecimal,
    // beatoraja 368 the chart's TOTAL, 20 frames per second, 27-29 how long Soluthm has been running.
    PlayChartTotal, PlayFps, AppUptimeHour, AppUptimeMinute, AppUptimeSecond,
    // BMZ 19062 / 19061: the tempo now and after the coming change (BPM CHANGE PREVIEW), 0 without one.
    PlayBpmPreviewFrom, PlayBpmPreviewTo,
    // Soluthm song memos of the selected song: the newest text on one line, whether there is one, how many.
    SelectMemo, SelectHasMemo, SelectMemoCount,
    Count, Invalid=255
};
struct BindingDefinition { BindingId id; std::string_view name; BindingType type; unsigned screens; };
struct BeatorajaPlayState {
    // keyMode is the beatoraja play type: 0 7KEY, 1 5KEY, 2 14KEY, 3 10KEY, 4 9KEY, 16 24KEY, BMZ 22 4KEY, 23 6KEY, 24 8KEY.
    int keyMode=-1,difficulty=-1,gaugeType{},judgement=-1,autoplay{},cover{},hidden{},timing{};
    // BMZ FAST / SLOW SEPARATION: the last scratch and key judgement's timing (-1 FAST, +1 SLOW, 0 none).
    int timingScratch{},timingKeys{};
    // BMZ BPM CHANGE PREVIEW (options 19064-19066): a tempo change is near, +1 faster, -1 slower, 0 none.
    int bpmPreview{};
    double gauge{},border{},lift{};
    bool hasBga{},bgaEnabled{},bgaExtended{},longNotes{},paused{},replay{};
    bool floating{};   // BMZ option 1901: FLOATING keeps a green number target (number 1902)
    bool selectHeld{}; // BMZ option 1921: the SELECT (E2) button is held
    int ruleMode=-1;   // BMZ options 1988..1990: 0 beatoraja, 1 LR2oraja, 2 DX judgement; -1 unknown
    int resultRank=-1; // beatoraja result rank: 0 AAA .. 7 F, -1 outside the result screen
    bool resultCleared{};
    // Play state for beatoraja ops: loading done (80/81), BPM change (176/177), practice (1080), judge rank
    // (180 very hard .. 184 very easy as 0..4), current 1P rank (200-207 as 0..7) and judged grades (2241-2246 bits).
    bool loaded=true,bpmChange{},practice{},adjustingCover{};
    // Course: the stage being played (0-based, -1 outside a course) and whether it is the last (280-283, 289, 290).
    int courseStage=-1;bool courseFinal{};
    bool lnForce{}; // BMZ 19168: the LN mode is a FORCE choice (select screen)
    int judgeRank=-1,playRank=-1,judgeExists{};
    // Select screen: the highlighted bar's type (BeatorajaSelectBar::type, -1 elsewhere) and its lamp (0..10).
    int selectBar=-1,selectLamp=-1,selectPanel{},selectReplaySlot=-1;
    unsigned courseOptions{};
    // Select: the highlighted bar is a random select command (1030) and a rival is chosen (624/625).
    bool selectRandom{},rival{};
    // Every screen with a chart: it is in a difficulty table (1008), has #RANDOM (178/179) and STOPs (1177).
    bool tableSong{},songRandom{},bpmStop{};
    bool stageFile{},backBmp{},banner{},secondReplay{},thirdReplay{},fourthReplay{},selectPlayable{},songDocument{};
    // Result screen: this play against the best before it, by option number from 330 (score, max combo, miss count,
    // -, -, score rank, target) and from 1330 for "the same"; the best's rank (0 AAA .. 7 F) and the target's; the
    // play's EX score against the target's (-1, 0, 1; 2 without one); replay slots this play was saved to (bit 0 slot 1).
    unsigned resultUpdated{},resultEqual{},replaySaved{};
    int bestRank=-1,targetRank=-1,targetSide=2;
    // Internet ranking options that are true, by irOptionBit. SkinDataProvider fills it from the ranking.
    unsigned irOptions{};
    bool operator==(const BeatorajaPlayState&) const = default;
};
// Online (51), rank updated (334) and the request states; 50 is the reverse of 51.
inline constexpr std::array irStateOptions{51,334,601,602,603,604,606,608};
inline unsigned irOptionBits(const IrRankingView* ir) noexcept {
    unsigned bits=0;
    for(std::size_t i=0;ir&&i<irStateOptions.size();++i)
        if(ir->option(irStateOptions[i],true).value_or(false))bits|=1u<<i;
    return bits;
}
std::optional<bool> beatorajaOption(const BeatorajaPlayState&,int id) noexcept;
// A course's constraint names as BeatorajaPlayState::courseOptions (bit 0 is option 1002).
unsigned beatorajaCourseOptions(const std::vector<std::wstring>& constraints) noexcept;
// Graphs 103 and 105-109: the level's share of beatoraja's highest level for the key mode; 0 for a mode it has none for.
double beatorajaLevelRate(int keyMode,int level) noexcept;
// Event indices the host fills on every screen, not just music select: LN mode 308, gauge 40, the lane option
// (beatoraja 42/43, BMZ arrange 344/345), the DP option 54 and the chart's favourite mark 90.
constexpr bool beatorajaEventOnEveryScreen(int ref) noexcept {
    return ref==308||ref==40||ref==42||ref==43||ref==54||ref==90||ref==344||ref==345;
}
// What this play did to the best before it, as options 330-336 and 1330-1336 tell it. Without a record beatoraja
// compares with an empty score: EX 0, combo 0, rank F and a miss count nothing can equal.
struct BeatorajaResultComparison {
    int ex{},maxCombo{},missCount{},maxEx{};
    std::optional<int> bestEx,bestCombo,bestMiss,targetEx;
};
void compareBeatorajaResult(BeatorajaPlayState&,const BeatorajaResultComparison&) noexcept;
// Number 154: EX score still missing to the next rank (AAA reached: to the maximum).
int beatorajaNextRankDiff(int ex,int maxEx) noexcept;
// beatoraja graph/slider fractions (0..1), kept out of BeatorajaPlayState so per-frame progress does not
// redraw every conditional layer. Index with beatorajaRateSlot; -1 means the type is not supported.
enum class BeatorajaRate { MusicProgress, LoadProgress, Score, ScoreNow, BestNow, Best, TargetNow, Target, Cover1, Cover2,
    SelectPosition, MasterVolume, KeyVolume, BgmVolume, SelectCombo, SelectExScore, SelectPerfect, SelectGreat,
    SelectGood, SelectBad, SelectPoor, SkinSelectScroll, RankingPosition,
    Level, LevelBeginner, LevelNormal, LevelHyper, LevelAnother, LevelInsane, Count };
int beatorajaRateSlot(int type,bool slider) noexcept;
bool beatorajaSelectNumberRef(int ref) noexcept;
// Of those, the ones a background read of the chart fills a moment after it is selected.
constexpr bool beatorajaSelectLateNumber(int ref) noexcept {return (ref>=350&&ref<=354)||(ref>=360&&ref<=365);}
// And those of the selected chart, its record or the rival's, which Lua reads as Integer.MIN_VALUE while there is none.
// Player totals, settings and folder counts stay 0.
constexpr bool beatorajaSelectChartNumber(int ref) noexcept {
    return (ref>=71&&ref<=92)||ref==96||(ref>=110&&ref<=114)||ref==171||ref==271||(ref>=280&&ref<=289)||ref==368||ref==371||ref==400||
        ref==1163||ref==1164;
}
// BMZ select text "bmz_select_mode" has no ref; this internal ref carries the key mode filter name.
inline constexpr int beatorajaBmzSelectModeText=20900;
int beatorajaSelectTextSlot(int ref) noexcept;
// Numbers and texts the host fills by ref, each only on the screens that define it; -1 elsewhere.
// A number is unset (blank, 0 in Lua) until the host has a value. See docs/BMZ-Skin-Extensions.md.
inline constexpr int beatorajaHostNumbers=93,beatorajaHostTexts=25;
int beatorajaHostNumberSlot(int ref,ScreenKind screen) noexcept;
int beatorajaHostTextSlot(int ref,ScreenKind screen) noexcept;
// The last judgement of a key (500-519, 24KEY also 1510-1526) picks an image; a set without a cell for it shows its first one.
constexpr bool beatorajaKeyJudgeRef(int ref) noexcept {return (ref>=500&&ref<520)||(ref>=1510&&ref<=1526);}
inline constexpr std::size_t beatorajaLampCount=11;
// Host-baked per-chart graph image (premultiplied BGRA rows): 0 notes, 1 judge, 2 fast/slow, 3 BPM, 4 result gauge.
// The renderer uploads it again only when revision changes.
struct BeatorajaGraphImage {
    std::shared_ptr<const std::vector<std::uint32_t>> pixels;
    unsigned width{},height{};
    std::uint64_t revision{};
};
inline constexpr int beatorajaGraphSlots=5;
// The latest 100 judged presses for the timing / hit-error visualizers: offsets in ms (early positive,
// INT32_MIN empty), index of the newest, judge windows as late/early pairs PG, GR, GD, BD, PR.
struct BeatorajaRecentJudges {
    std::array<int,100> offsets;
    int index{};
    std::array<int,10> area{};
    std::uint64_t revision{};
    BeatorajaRecentJudges() {offsets.fill(INT32_MIN);}
};
// One play's timing errors for the result's timingdistributiongraph: presses per ms, early positive, `center` is
// 0 ms; judge windows as late/early pairs PG, GR, GD, BD, PR.
struct BeatorajaTimingDistribution {
    static constexpr int center=150;
    std::array<int,center*2+1> counts{};
    std::array<int,10> area{};
    std::uint64_t revision{};
};
// beatoraja select screen song bars, one per skin bar slot (slot 0 first, as the skin's songlist lists them).
//   type : bar image frame, -1 = empty slot. 0 song, 1 folder, 2 table, 3 grade, 4 missing song, 5 command, 6 search
//   text : title text index 0..10 (0 normal, 1 new, 2/3 song, 4/5 folder, 6 table, 7 grade, 8 missing, 9 command, 10 search)
//   lamp : 0 no play, 1 failed, 2 assist, 3 light assist, 4 easy, 5 normal, 6 hard, 7 ex-hard, 8 full combo, 9 perfect, 10 max
//   label: bit 0 long notes, bit 1 random, bit 2 mines, bit 3 charge notes, bit 4 hell charge notes
struct BeatorajaSelectBar {
    int row=-1,type=-1,text=0,difficulty=0,level=-1,lamp=0,labels=0,trophy=-1;
    std::string title;
    std::array<int,beatorajaLampCount> folderLamps{};
    bool operator==(const BeatorajaSelectBar&) const = default;
};
struct BeatorajaSelectList {
    std::vector<BeatorajaSelectBar> bars;
    std::array<int,beatorajaLampCount> selectedFolderLamps{};
};
class SkinBindingRegistry {
public:
    static std::span<const BindingDefinition> definitions() noexcept;
    static const BindingDefinition* find(std::string_view name) noexcept;
    static const BindingDefinition* find(BindingId id) noexcept;
    static bool allowed(BindingId id,ScreenKind screen) noexcept;
};
class SkinDataSnapshot {
public:
    ScreenKind screen() const noexcept {return screen_;}
    bool active() const noexcept {return active_;}
    std::uint64_t revision() const noexcept {return revision_;}
    const SkinValue& value(BindingId id) const noexcept;
    const BeatorajaPlayState& beatorajaPlay() const noexcept {return beatoraja_;}
    std::optional<double> beatorajaRate(int type,bool slider) const noexcept {
        const int slot=beatorajaRateSlot(type,slider);
        if(slot<0)return std::nullopt;
        return rates_[static_cast<std::size_t>(slot)];
    }
    const BeatorajaGraphImage& beatorajaGraph(int slot) const noexcept {
        static const BeatorajaGraphImage none;
        return slot>=0&&slot<beatorajaGraphSlots?graphs_[static_cast<std::size_t>(slot)]:none;
    }
    const std::shared_ptr<const BeatorajaSelectList>& beatorajaSelect() const noexcept {return select_;}
    float beatorajaSelectScroll() const noexcept {return selectScroll_;}
    const std::shared_ptr<const BeatorajaRecentJudges>& beatorajaRecentJudges() const noexcept {return recent_;}
    const std::shared_ptr<const BeatorajaTimingDistribution>& beatorajaTimingDistribution() const noexcept {return timing_;}
    std::optional<std::int64_t> beatorajaSelectNumber(int ref) const noexcept;
    std::string_view beatorajaSelectText(int ref) const noexcept;
    std::optional<int> beatorajaSelectEventIndex(int ref) const noexcept;
    std::optional<std::int64_t> beatorajaHostNumber(int ref) const noexcept;
    std::string_view beatorajaHostText(int ref) const noexcept;
    // The internet ranking of the chart the screen shows; null on screens without one.
    const IrRankingView* internetRanking() const noexcept {return ir_.get();}
private:
    friend class SkinDataProvider;
    ScreenKind screen_{};
    bool active_{};
    std::uint64_t revision_{};
    std::array<SkinValue,static_cast<std::size_t>(BindingId::Count)> values_;
    BeatorajaPlayState beatoraja_;
    std::array<double,static_cast<std::size_t>(BeatorajaRate::Count)> rates_{};
    std::array<BeatorajaGraphImage,beatorajaGraphSlots> graphs_;
    std::shared_ptr<const BeatorajaSelectList> select_;
    float selectScroll_{}; // Fractional rows remaining in the current scroll.
    std::shared_ptr<const BeatorajaRecentJudges> recent_;
    std::shared_ptr<const BeatorajaTimingDistribution> timing_;
    std::array<std::optional<std::int64_t>,1165> selectNumbers_{};
    std::array<std::string,50> selectTexts_; // see beatorajaSelectTextSlot
    std::array<std::optional<int>,401> selectEvents_{};
    std::array<std::optional<std::int64_t>,beatorajaHostNumbers> hostNumbers_{};
    std::array<std::string,beatorajaHostTexts> hostTexts_;
    std::shared_ptr<const IrRankingView> ir_;
};
// Only the host owns this writer. Skins receive a const snapshot, never engine pointers.
// begin/set/end and renderer update run on the same UI owner thread.
class SkinDataProvider {
public:
    void beginFrame(ScreenKind screen);
    bool set(BindingId id,const SkinValue& value);
    bool setWide(BindingId id,std::wstring_view value);
    void setBeatorajaPlay(BeatorajaPlayState state) noexcept {
        state.irOptions=irOptionBits(snapshot_.ir_.get());
        snapshot_.beatoraja_=state;
    }
    // A view is never changed once handed over, so the pointer tells whether anything differs.
    void setInternetRanking(std::shared_ptr<const IrRankingView> ir) noexcept {
        if(ir==snapshot_.ir_)return;
        snapshot_.ir_=std::move(ir);
        snapshot_.beatoraja_.irOptions=irOptionBits(snapshot_.ir_.get());
        ++snapshot_.revision_;
    }
    // Keep a published row window immutable. Offset-only frames can reuse it.
    void setBeatorajaSelect(std::shared_ptr<const BeatorajaSelectList> list,float scroll=0) noexcept {
        snapshot_.select_=std::move(list);
        snapshot_.selectScroll_=scroll;
    }
    void setBeatorajaRecentJudges(std::shared_ptr<const BeatorajaRecentJudges> recent) noexcept {snapshot_.recent_=std::move(recent);}
    void setBeatorajaTimingDistribution(std::shared_ptr<const BeatorajaTimingDistribution> timing) noexcept {snapshot_.timing_=std::move(timing);}
    void resetBeatorajaSelectRefs() noexcept;
    void setBeatorajaSelectNumber(int ref,std::int64_t value) noexcept;
    void setBeatorajaSelectText(int ref,std::wstring_view value);
    void setBeatorajaSelectEventIndex(int ref,int value) noexcept;
    // Ignored for a ref the current screen does not define.
    void setBeatorajaHostNumber(int ref,std::optional<std::int64_t> value) noexcept;
    void setBeatorajaHostText(int ref,std::wstring_view value);
    void setBeatorajaGraph(int slot,BeatorajaGraphImage image) noexcept {
        if(slot>=0&&slot<beatorajaGraphSlots)snapshot_.graphs_[static_cast<std::size_t>(slot)]=std::move(image);
    }
    void setBeatorajaRate(BeatorajaRate rate,double value) noexcept {
        if(rate<BeatorajaRate::Count)snapshot_.rates_[static_cast<std::size_t>(rate)]=std::isfinite(value)?std::clamp(value,0.,1.):0.;
    }
    void endFrame();
    void clear();
    const SkinDataSnapshot& snapshot() const noexcept {return snapshot_;}
private:
    SkinDataSnapshot snapshot_;
    std::bitset<static_cast<std::size_t>(BindingId::Count)> seen_;
    std::bitset<static_cast<std::size_t>(BindingId::Count)> wideValid_;
    std::array<std::wstring,static_cast<std::size_t>(BindingId::Count)> wideCache_;
    std::array<std::wstring,beatorajaHostTexts> hostWide_; // the texts as given, so an unchanged one is not converted again
};
struct BindingDiagnostic { std::string element,binding,message; };
struct CompiledBinding { BindingId id=BindingId::Invalid; bool declared{}; ScreenKind screen{}; };
class SkinBindingResolver {
public:
    static CompiledBinding compile(const SkinElement& element,ScreenKind screen,
        std::vector<BindingDiagnostic>& diagnostics);
    // Reuses output capacity. No name lookup or JSON work after compile().
    static void resolve(const SkinElement& element,CompiledBinding binding,
        const SkinDataSnapshot* snapshot,std::string& output);
    static void formatValue(const SkinElement&,const SkinValue&,std::string& output);
};
}
