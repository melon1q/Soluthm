#pragma once
#include "BmsParser.h"
#include "Judgement.h"
#include "OfficialJudgement.h"
#include "ExtraModes.h"
#include "LaneLayout.h"
#include <algorithm>
#include <cmath>

namespace bms {
inline std::wstring assetId(const Chart& chart, const std::wstring& id) { return chart.objectBase==62?id:toLower(id); }
inline double valueAt(const std::vector<ValueEvent>& events, double time, double fallback) {
    const auto next=std::upper_bound(events.begin(),events.end(),time,[](double t,const ValueEvent&e){return t<e.timeSeconds;});
    return next==events.begin()?fallback:std::prev(next)->value;
}
inline double speedAt(const Chart& chart,double time) {
    const auto next=std::upper_bound(chart.speeds.begin(),chart.speeds.end(),time,[](double t,const ValueEvent&e){return t<e.timeSeconds;});
    const double start=next==chart.speeds.begin()?0:std::prev(next)->timeSeconds;
    const double value=next==chart.speeds.begin()?1:std::prev(next)->value;
    if(next==chart.speeds.end() || next->timeSeconds<=start) return value;
    return value+(next->value-value)*std::clamp((time-start)/(next->timeSeconds-start),0.0,1.0);
}
inline double rankPercent(const Chart& chart,double time) {
    // BMS RANK is a category; DEFEXRANK is a percentage, never a category.
    static constexpr double ranks[]{25,50,75,100,125};
    double percent=chart.extendedRank>0?chart.extendedRank*.75:ranks[std::clamp(chart.rank,0,4)];
    return valueAt(chart.judgeRanks,time,percent/.75)*.75;
}
inline constexpr double lr2EmptyPoorMs = 1000;
inline double lr2RankPercent(const Chart& chart, double time) {
    const int rank = chart.rank >= 0 && chart.rank <= 3 ? chart.rank : 2;
    const double authored = chart.extendedRank > 0 ? chart.extendedRank : (rank + 1) * 25;
    return valueAt(chart.judgeRanks, time, authored);
}
inline JudgementWindows lr2JudgementWindows(const Chart& chart, double time) {
    static constexpr JudgementWindows ranks[]{
        {0,0,0,200}, {8,24,40,200}, {15,30,60,200}, {18,40,100,200}, {21,60,120,200}
    };
    const double percent = std::max(0.0, lr2RankPercent(chart,time) * chart.judgeScale);
    const int lower = static_cast<int>(std::min(percent, 75.0) / 25);
    const double fraction = (percent - lower * 25) / 25;
    const double expansion = chart.halfJudgement ? 0.5 : 1.0;
    const double bad = 200 * expansion;
    const auto width = [&](double JudgementWindows::*member) {
        const double base = percent <= 100
            ? std::lerp(ranks[lower].*member, ranks[lower + 1].*member, fraction)
            : ranks[4].*member * percent / 100;
        return std::min(base * expansion, bad);
    };
    const double pg=width(&JudgementWindows::pGreatMs);
    const double great=chart.courseJudgeLimit>=2?pg:width(&JudgementWindows::greatMs);
    const JudgementWindows w{pg,great,chart.courseJudgeLimit?great:width(&JudgementWindows::goodMs),bad};
    return chart.expandJudge&&!chart.courseJudgeLimit?expandJudgementWindows(w,bad):w;
}
inline JudgementWindows chartJudgementWindows(const Chart& chart,double time,JudgementProfile profile) {
    auto w=judgementWindows(profile);
    const double factor=rankPercent(chart,time)/75.0*(chart.halfJudgement?.5:1)*chart.judgeScale;
    w.pGreatMs*=factor;w.greatMs*=factor;w.goodMs*=factor;w.badMs*=factor;
    return chart.expandJudge?expandJudgementWindows(w,w.badMs):w;
}
inline TimingJudgement judgeOffset(double offset, const JudgementWindows& w) {
    const double ms=std::abs(offset)*1000;
    if(ms<=w.pGreatMs)return TimingJudgement::PGreat;
    if(ms<=w.greatMs)return TimingJudgement::Great;
    if(ms<=w.goodMs)return TimingJudgement::Good;
    if(ms<=w.badMs)return TimingJudgement::Bad;
    return TimingJudgement::Poor;
}
inline TimingJudgement judgeChartOffset(const Chart& chart,double time,double offset,JudgementProfile profile) {
    return judgeOffset(offset, chartJudgementWindows(chart,time,profile));
}
inline bool usesOfficialJudgement(const Chart& chart) {
    return chart.extendedRank<=0 && chart.judgeRanks.empty() && !chart.halfJudgement;
}
inline bool isScratchLane(const Chart& chart,int lane) {
    return hasScratch(chart.mode) && (lane==0 || lane==8);
}
inline bool usesOfficialLane(const Chart& chart,int lane) {
    return usesOfficialJudgement(chart) && !isScratchLane(chart,lane);
}
inline double laneBadMilliseconds(const Chart& chart,double time,int lane,bool slow,JudgementProfile profile) {
    if(!usesOfficialLane(chart,lane))return chartJudgementWindows(chart,time,profile).badMs;
    const auto& w=officialJudgeWindow(chart.rank);return (slow?w.badSlow:w.badFast)*chart.judgeScale;
}
inline std::optional<TimingJudgement> judgeLaneOffset(const Chart& chart,double time,int lane,double seconds,JudgementProfile profile) {
    if(usesOfficialLane(chart,lane))return judgeOfficialMilliseconds(seconds*1000/chart.judgeScale,chart.rank,chart.expandJudge);
    const auto grade=judgeChartOffset(chart,time,seconds,profile);
    return grade==TimingJudgement::Poor?std::nullopt:std::optional{grade};
}
inline int nearestLaneNote(const Chart& chart,const std::vector<uint8_t>& hit,int lane,double time,double timingScale,JudgementProfile profile,double start=0) {
    const double slow=laneBadMilliseconds(chart,time,lane,true,profile)/1000*timingScale;
    const double fast=laneBadMilliseconds(chart,time,lane,false,profile)/1000*timingScale;
    auto first=std::lower_bound(chart.notes.begin(),chart.notes.end(),time-slow,[](const Note& n,double t){return n.timeSeconds<t;});
    int nearest=-1;double distance=std::max(slow,fast)+.000001;
    for(auto it=first;it!=chart.notes.end() && it->timeSeconds<=time+fast;++it) {
        const auto i=static_cast<size_t>(it-chart.notes.begin());
        if(i>=hit.size() || hit[i] || it->lane!=lane || it->timeSeconds<start)continue;
        if(!judgeLaneOffset(chart,time,lane,(time-it->timeSeconds)/timingScale,profile))continue;
        const double delta=std::abs(time-it->timeSeconds);
        if(delta<=distance){nearest=static_cast<int>(i);distance=delta;}
    }
    return nearest;
}
struct Lr2PressJudgement {
    int noteIndex = -1;
    TimingJudgement grade = TimingJudgement::Poor;
    std::vector<size_t> extraBads;
    std::optional<double> emptyPoor;
};
inline Lr2PressJudgement judgeLr2Press(const Chart& chart, const std::vector<uint8_t>& hit,
    int lane, double time, double timingScale, double start = 0) {
    const auto windows = lr2JudgementWindows(chart,time);
    const double bad = windows.badMs / 1000 * timingScale;
    const double early = lr2EmptyPoorMs / 1000 * timingScale;
    const auto first = std::lower_bound(chart.notes.begin(),chart.notes.end(),time-bad,
        [](const Note& note,double t){return note.timeSeconds<t;});
    Lr2PressJudgement result;
    for (auto it = first; it != chart.notes.end() && it->timeSeconds <= time + early; ++it) {
        const auto index = static_cast<size_t>(it - chart.notes.begin());
        if (index >= hit.size() || it->lane != lane || it->timeSeconds < start) continue;
        const double offset = time - it->timeSeconds;
        if (offset < 0 && !result.emptyPoor) result.emptyPoor = offset;
        if (hit[index]) continue;
        const auto grade = judgeOffset(offset / timingScale, windows);
        if (grade == TimingJudgement::Poor) continue;
        if (grade <= TimingJudgement::Good) {
            if (result.grade > TimingJudgement::Good) {
                result.noteIndex = static_cast<int>(index);
                result.grade = grade;
            }
        } else {
            result.extraBads.push_back(index);
            // A late BAD cannot start an LN. It may be picked up by another hit.
            if (result.noteIndex < 0 && !(offset > 0 && it->longNote() && it->mode == LongNoteMode::LN)) {
                result.noteIndex = static_cast<int>(index);
                result.grade = grade;
            }
        }
    }
    if (result.noteIndex >= 0) {
        const auto chosen = static_cast<size_t>(result.noteIndex);
        const bool beforeOnly = result.grade <= TimingJudgement::Good || chart.notes[chosen].longNote();
        // Earlier long notes are skipped until a tap note qualifies for the extra BAD.
        auto firstBad = std::find_if(result.extraBads.begin(), result.extraBads.end(), [&](size_t index) {
            return index > chosen || (index != chosen && !chart.notes[index].longNote());
        });
        result.extraBads.erase(result.extraBads.begin(), firstBad);
        std::erase_if(result.extraBads, [&](size_t index) { return index == chosen || (beforeOnly && index > chosen); });
        result.emptyPoor.reset();
    } else {
        result.extraBads.clear();
    }
    return result;
}
// beatoraja's empty POOR (MS) window around a note, in milliseconds. It is fixed: RANK, EXRANK and the
// judgement profile do not scale it.
inline constexpr double emptyPoorEarlyMilliseconds=500;
inline double emptyPoorLateMilliseconds(const Chart& chart,int lane) {
    return chart.mode==ChartMode::PopnNine?175:isScratchLane(chart,lane)?160:150;
}
// For a press that hit no note (nearestLaneNote returned -1): the signed offset (seconds, negative when
// early) to the closest note of the lane, judged or not, whose window holds the press. Nothing without one.
inline std::optional<double> emptyPoorOffset(const Chart& chart,int lane,double time,double timingScale,double start=0) {
    const double late=emptyPoorLateMilliseconds(chart,lane)/1000*timingScale;
    const double early=emptyPoorEarlyMilliseconds/1000*timingScale;
    std::optional<double> offset;
    auto it=std::lower_bound(chart.notes.begin(),chart.notes.end(),time-late,[](const Note& n,double t){return n.timeSeconds<t;});
    for(;it!=chart.notes.end() && it->timeSeconds<=time+early;++it) {
        if(it->lane!=lane || it->timeSeconds<start)continue;
        const double delta=time-it->timeSeconds;
        if(!offset || std::abs(delta)<std::abs(*offset))offset=delta;
    }
    return offset;
}
inline bool laneNoteExpired(const Chart& chart,const Note& note,double time,double timingScale,JudgementProfile profile) {
    return (time-note.timeSeconds)/timingScale*1000>laneBadMilliseconds(chart,time,note.lane,true,profile);
}
inline size_t judgementNoteCount(const Chart& chart) {
    size_t count=0;for(const auto& n:chart.notes)count+=n.longNote() && n.mode!=LongNoteMode::LN?2:1;return count;
}
// AUTO respects declared modes and chart options. FORCE overrides both.
inline LongNoteMode selectedLongNoteMode(const Chart& chart,int choice) {
    if(choice<3 && (chart.explicitLnMode || chart.longNoteMode!=LongNoteMode::LN))
        return chart.longNoteMode;
    return static_cast<LongNoteMode>(choice%3+1);
}
inline int songBarLongNoteLabel(const Chart& chart,int choice) {
    switch(selectedLongNoteMode(chart,choice)){
    case LongNoteMode::CN:return 3;
    case LongNoteMode::HCN:return 4;
    default:return 0;
    }
}
inline ChartSummary chartSummary(const Chart& chart) {
    if(chart.catalogOnly)return chart.catalogSummary;
    ChartSummary summary;
    for(const auto& note:chart.notes){
        if(isScratchLane(chart,note.lane))++summary.scratchNotes;
        if(note.longNote()){
            ++summary.longNoteCount;
            if(note.mode!=LongNoteMode::LN)++summary.chargeTailCount;
        }
    }
    summary.hasLongNotes=summary.longNoteCount!=0;
    summary.judgementNotes=static_cast<int>(std::min<size_t>(chart.notes.size()+summary.chargeTailCount,2147483647u));
    summary.minBpm=summary.maxBpm=chart.initialBpm;
    for(const auto& tempo:chart.tempos) {
        if(!std::isfinite(tempo.bpm))continue;
        summary.minBpm=std::min(summary.minBpm,tempo.bpm);
        summary.maxBpm=std::max(summary.maxBpm,tempo.bpm);
    }
    return summary;
}
inline ChartSummary selectionSummary(const Chart& chart,int choice) {
    auto summary=chartSummary(chart);
    const auto mode=selectedLongNoteMode(chart,choice);
    if(mode!=chart.longNoteMode){
        const int tails=mode==LongNoteMode::LN?0:summary.longNoteCount;
        summary.judgementNotes+=tails-summary.chargeTailCount;
        summary.chargeTailCount=tails;
    }
    return summary;
}
inline double chartTotal(const Chart& chart,size_t notes) {
    if(chart.total>0)return chart.total;
    const double n=static_cast<double>(notes);
    if(chart.mode==ChartMode::Keyboard24)return std::max(300.0,7.605*(n+100)/(0.01*n+6.5)); // beatoraja's keyboard default
    return std::max(260.0,7.605*n/(0.01*n+6.5));
}
// LR2oraja's default TOTAL differs from Soluthm's existing default. Keep
// BMSON's original percentage separate so its already-resolved value is never
// treated as a percentage a second time.
inline double lr2orajaChartTotal(const Chart& chart,size_t notes) {
    const double n=static_cast<double>(notes);
    const double standard=160.0+(n+std::clamp(n-400.0,0.0,200.0))*.16;
    if(chart.bmson && chart.bmsonRelativeTotal>0 && std::isfinite(chart.bmsonRelativeTotal)) {
        const double total=standard*(chart.bmsonRelativeTotal/100.0);
        return std::isfinite(total)&&total>0?total:standard;
    }
    if(chart.total>0 && std::isfinite(chart.total))return chart.total;
    return standard;
}
inline const HiddenNote* hiddenAt(const Chart& chart,int lane,double time) {
    const HiddenNote* last=nullptr;
    for(const auto& n:chart.invisible) {if(n.timeSeconds>time)break;if(n.lane==lane)last=&n;}
    return last;
}
inline std::wstring textAt(const Chart& chart,double time) {
    const auto next=std::upper_bound(chart.texts.begin(),chart.texts.end(),time,[](double t,const TextEvent&e){return t<e.timeSeconds;});
    return next==chart.texts.begin()?L"":std::prev(next)->text;
}
static_assert(LaneLayout::maxLanes==maxLanes);
inline LaneLayout chartLayout(const Chart& chart,int x,int width,int scratch) {
    if(const int keys=smallModeKeys(chart.mode))return {x,width,scratch,keys,1,false,false,true};
    return {x,width,scratch,chart.mode==ChartMode::FiveKey || chart.mode==ChartMode::TenKey?5:7,
        chart.mode==ChartMode::TenKey || chart.mode==ChartMode::FourteenKey?2:1,chart.mode==ChartMode::PopnNine,
        chart.mode==ChartMode::Keyboard24};
}
// Key / scratch lane widths of the play field: DP charts use narrower lanes so both sides fit.
// Every screen that lays out lanes (gameplay, loading preview, skin gear anchor) must use these.
// `scale` is the window/design (1920x1080) scale: widths are authored at FHD and scale with the window.
struct DeckWidths { int key; int scratch; };
inline DeckWidths chartDeckWidths(const Chart& chart,double scale=1.0) {
    const bool dual=chart.mode==ChartMode::TenKey || chart.mode==ChartMode::FourteenKey;
    const DeckWidths design=chart.mode==ChartMode::Keyboard24?DeckWidths{28,34}:dual?DeckWidths{std::max(28,LaneLayout::defaultKeyWidth*2/3),68}:DeckWidths{LaneLayout::defaultKeyWidth,LaneLayout::defaultScratchWidth};
    if(scale==1.0)return design;
    const auto scaled=[scale](int pixels){return std::max(1,static_cast<int>(std::lround(pixels*scale)));};
    return {scaled(design.key),scaled(design.scratch)};
}
inline int chartLanes(const Chart& chart) {
    switch(chart.mode) {
    case ChartMode::FiveKey:return 6; case ChartMode::TenKey:return 16;
    case ChartMode::FourteenKey:return 16;case ChartMode::PopnNine:return 9;
    case ChartMode::Keyboard24:return 26;
    case ChartMode::FourKey:return 4;case ChartMode::SixKey:return 6;default:return 8;
    }
}
} // namespace bms
