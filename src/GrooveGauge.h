#pragma once
#include "Judgement.h"
#include "IndependentGaugeShift.h"
#include <algorithm>
#include <cstddef>
#include <array>
#include <string>
#include <optional>

// Saved as an int ([Gameplay] GrooveGaugeMode), so new modes go at the end.
// ASSIST EASY, EX-HARD and HAZARD are beatoraja's: they run on the independent gauge bank (IndependentGauge.h,
// the 7-key table) rather than on the native gauge below. NORMAL, EASY and HARD stay native.
enum class GrooveGaugeMode : int { Normal, Easy, Hard, Death, PAttack, GAttack, AssistEasy, ExHard, Hazard };
inline constexpr int grooveGaugeModeCount = 9;
inline constexpr bool bankGauge(GrooveGaugeMode mode) noexcept {
    return mode==GrooveGaugeMode::AssistEasy||mode==GrooveGaugeMode::ExHard||mode==GrooveGaugeMode::Hazard;
}

// LR2's DEATH, P.ATTACK and G.ATTACK (OpenLR2 LR2f.cpp as summarised in nulltask/be-music#142): they start
// at 100% like SURVIVAL and the play ends once the gauge drops below 2%.
inline constexpr bool lr2AttackGauge(GrooveGaugeMode mode) noexcept {
    return mode==GrooveGaugeMode::Death||mode==GrooveGaugeMode::PAttack||mode==GrooveGaugeMode::GAttack;
}
// Gauges that start full and fail when empty: the skin's hard gauge (red bar, LR2 option 43, gauge chart 1).
inline constexpr bool survivalGauge(GrooveGaugeMode mode) noexcept {
    return mode==GrooveGaugeMode::Hard||mode==GrooveGaugeMode::ExHard||mode==GrooveGaugeMode::Hazard||lr2AttackGauge(mode);
}
// LR2's clear lamp for a clear on the gauge: P.ATTACK and G.ATTACK count as HARD, DEATH as NORMAL.
inline constexpr bool hardClearGauge(GrooveGaugeMode mode) noexcept {
    return mode==GrooveGaugeMode::Hard||mode==GrooveGaugeMode::PAttack||mode==GrooveGaugeMode::GAttack;
}
// beatoraja's gauge type (0 assist easy .. 5 hazard) for skins. DEATH looks like HAZARD, P.ATTACK and G.ATTACK
// like HARD (as their clear lamp does).
inline constexpr int beatorajaGaugeType(GrooveGaugeMode mode) noexcept {
    switch(mode) {
    case GrooveGaugeMode::AssistEasy: return 0;
    case GrooveGaugeMode::Easy: return 1;
    case GrooveGaugeMode::Normal: return 2;
    case GrooveGaugeMode::ExHard: return 4;
    case GrooveGaugeMode::Death: case GrooveGaugeMode::Hazard: return 5;
    default: return 3;
    }
}
inline const wchar_t* grooveGaugeModeName(GrooveGaugeMode mode) noexcept {
    switch(mode) {
    case GrooveGaugeMode::Easy: return L"EASY";
    case GrooveGaugeMode::Hard: return L"HARD";
    case GrooveGaugeMode::Death: return L"DEATH";
    case GrooveGaugeMode::PAttack: return L"P-ATTACK";
    case GrooveGaugeMode::GAttack: return L"G-ATTACK";
    case GrooveGaugeMode::AssistEasy: return L"ASSIST EASY";
    case GrooveGaugeMode::ExHard: return L"EX-HARD";
    case GrooveGaugeMode::Hazard: return L"HAZARD";
    default: return L"NORMAL";
    }
}

// The groove gauge that looks like a beatoraja gauge kind; the class gauges are drawn as hard gauges.
inline constexpr GrooveGaugeMode grooveModeFor(soluthm::independent_gauge::Kind kind) noexcept {
    using soluthm::independent_gauge::Kind;
    switch(kind) {
    case Kind::AssistEasy: return GrooveGaugeMode::AssistEasy;
    case Kind::Easy: return GrooveGaugeMode::Easy;
    case Kind::Normal: return GrooveGaugeMode::Normal;
    case Kind::Hard: case Kind::Class: return GrooveGaugeMode::Hard;
    case Kind::Hazard: return GrooveGaugeMode::Hazard;
    default: return GrooveGaugeMode::ExHard;
    }
}

// beatoraja's gauge auto shift ([Gameplay] GaugeAutoShift, in the order of independent_gauge::Mode) and the
// lowest gauge BEST CLEAR and SELECT TO UNDER drop to ([Gameplay] BottomShiftableGauge: ASSIST EASY, EASY, NORMAL).
inline constexpr int gaugeAutoShiftCount = 5;
inline constexpr int gaugeShiftBottomCount = 3;
inline const wchar_t* gaugeAutoShiftName(int mode) noexcept {
    constexpr const wchar_t* names[gaugeAutoShiftCount]{L"OFF", L"CONTINUE", L"SURVIVAL TO GROOVE", L"BEST CLEAR", L"SELECT TO UNDER"};
    return names[mode >= 0 && mode < gaugeAutoShiftCount ? mode : 0];
}

class GrooveGauge {
    double value_ = 20.0;
    size_t noteCount_{};
    GrooveGaugeMode mode_ = GrooveGaugeMode::Normal;
    bool failed_{};
    double total_ = 200;
    bool authored_{},failAtZero_{};double initial_=20,clear_=80;
    std::array<double,5> awards_{};
    soluthm::independent_gauge::Bank compat_{};
    soluthm::independent_gauge::Selector compatShift_{};
    soluthm::independent_gauge::Mode compatShiftMode_{soluthm::independent_gauge::Mode::None};
    soluthm::independent_gauge::Kind compatBottom_{soluthm::independent_gauge::Kind::AssistEasy};
    soluthm::independent_gauge::Profile compatProfile_{soluthm::independent_gauge::Profile::SevenKeys};
    std::optional<soluthm::independent_gauge::Kind> compatOverride_{};
    soluthm::independent_gauge::Profile rules_{soluthm::independent_gauge::Profile::SevenKeys}; // the chart's key mode
    bool compatEnabled_{}, compatActive_{};
    // The player's gauge auto shift, apart from the compatibility trial's own options above.
    soluthm::independent_gauge::Mode autoShift_{soluthm::independent_gauge::Mode::None};
    soluthm::independent_gauge::Kind autoBottom_{soluthm::independent_gauge::Kind::AssistEasy};
    bool shifting_{};
    soluthm::independent_gauge::Kind selectedCompatKind() const {
        using soluthm::independent_gauge::Kind;
        if(compatOverride_)return *compatOverride_;
        switch(mode_) {
        case GrooveGaugeMode::AssistEasy:return Kind::AssistEasy;
        case GrooveGaugeMode::Easy:return Kind::Easy;
        case GrooveGaugeMode::Hard:return Kind::Hard;
        case GrooveGaugeMode::ExHard:return Kind::ExHard;
        case GrooveGaugeMode::Hazard:return Kind::Hazard;
        default:return Kind::Normal;
        }
    }
public:
    void setCompatibilityEnabled(bool enabled) { compatEnabled_=enabled; }
    // Which beatoraja gauge table the ASSIST EASY, EX-HARD and HAZARD gauges use (the chart's key mode). The
    // compatibility trial's own profile takes precedence while it is on. Takes effect from the next reset().
    void setChartRules(soluthm::independent_gauge::Profile rules) { rules_=rules; }
    void setCompatibilityTrialOptions(std::optional<soluthm::independent_gauge::Kind> selected,
        soluthm::independent_gauge::Mode mode, soluthm::independent_gauge::Kind bottom,
        soluthm::independent_gauge::Profile profile=soluthm::independent_gauge::Profile::SevenKeys) {
        compatOverride_=selected;compatShiftMode_=mode;compatBottom_=bottom;compatProfile_=profile;
    }
    // Takes effect from the next reset(). With a mode other than None, NORMAL, EASY and HARD also run on the bank
    // (beatoraja's tables), since shifting needs every gauge counted from the start of the song. DEATH, P-ATTACK,
    // G-ATTACK, a chart's own #GAUGE and practice have no shift.
    void setAutoShift(soluthm::independent_gauge::Mode mode, soluthm::independent_gauge::Kind bottom) {
        autoShift_=mode;autoBottom_=bottom;
    }
    soluthm::independent_gauge::Mode autoShift() const { return autoShift_; }
    soluthm::independent_gauge::Kind autoShiftBottom() const { return autoBottom_; }
    bool autoShiftActive() const { return shifting_; }
    // The gauge the play is on now: the chosen one unless the auto shift has moved it.
    GrooveGaugeMode currentMode() const { return shifting_?grooveModeFor(compatShift_.current()):mode_; }
    bool compatibilityActive() const { return compatActive_; }
    bool usesLr2orajaTrial() const {return compatEnabled_ && compatProfile_==soluthm::independent_gauge::Profile::LR2oraja;}
    bool hasCompatibilityOverride() const {return compatOverride_.has_value();}
    soluthm::independent_gauge::Kind compatibilityKind() const {return compatActive_?compatShift_.current():selectedCompatKind();}
    void configure(size_t noteCount, GrooveGaugeMode mode, double total = 200) {
        authored_=false;
        noteCount_ = noteCount; total_=total>0?total:200;
        mode_ = mode;
        reset();
    }
    // beatoraja practice: any of the nine gauges of any category, from a chosen value. configure() drops it.
    void configureCourse(size_t count,GrooveGaugeMode mode,soluthm::independent_gauge::Profile profile,double total){
        using namespace soluthm::independent_gauge;
        configure(count,mode,total);
        shifting_=false;
        compatActive_=compat_.configure(profile,total_,noteCount_) && compatShift_.configure(selectedCompatKind(),Mode::None,Kind::AssistEasy);
        if(compatActive_)compatShift_.update(compat_);
    }
    void configurePractice(size_t noteCount, soluthm::independent_gauge::Kind kind,
        soluthm::independent_gauge::Profile profile, double total, double startValue) {
        using namespace soluthm::independent_gauge;
        configure(noteCount, grooveModeFor(kind), total);
        shifting_ = false;
        compatActive_ = compat_.configure(profile, total_, noteCount_) && compatShift_.configure(kind, Mode::None, Kind::AssistEasy);
        if (!compatActive_) return;
        compat_.setValue(kind, static_cast<float>(startValue));
        compatShift_.update(compat_);
    }
    bool practiceKind(soluthm::independent_gauge::Kind kind) const { return compatActive_ && compatShift_.current() == kind; }
    void configureAuthored(std::wstring level,std::wstring extra) {
        // Published nanasigroove 1.552 compatibility table. Older 1.2x
        // releases interpret these aliases differently.
        if(level==L"gtp-easy"){level=L"beginner";if(extra==L"off")extra=L"easy";}
        else if(level==L"gtp-normal")level=L"normal";
        else if(level==L"gtp-full" || level==L"gtp-extra" || level==L"gtp-cool") {
            level=L"hyper";extra=extra==L"easy"?L"off":extra==L"off"?L"hard":extra;
        } else if(level==L"gtp-10miss") {
            level=L"danger";extra=extra==L"easy"?L"off":extra==L"off"?L"hard":extra;
        }
        authored_=true;compatActive_=false;shifting_=false;initial_=25;clear_=80;failAtZero_=false;awards_={1,1,.5,-3,-5};
        if(level==L"beginner") {initial_=30;clear_=70;awards_={1.2,1.2,.6,-2.4,-4};}
        if(level==L"hyper") {initial_=50;clear_=90;failAtZero_=true;awards_={1,.9,0,-4.5,-7.5};}
        if(level==L"danger") {initial_=100;clear_=0;failAtZero_=true;awards_={0,0,0,-20,-20};}
        if(extra==L"easy" && level==L"beginner")awards_={1.5,1.5,.75,-2.25,-3.75};
        if(extra==L"easy" && level==L"normal")awards_={1.1,1.1,.54,-2.71,-4.5};
        if(extra==L"hard") {
            if(level==L"beginner"){initial_=25;clear_=80;awards_={1.1,1,.5,-2.71,-4.5};}
            if(level==L"normal"){initial_=80;clear_=0;failAtZero_=true;awards_={.9,.8,.25,-3.31,-5.5};}
            if(level==L"hyper"){initial_=50;clear_=100;awards_={1,0,0,-9,-15};}
            if(level==L"danger")awards_={0,0,0,-100,-100};
        }
        if(extra==L"veryhard") {
            if(level==L"beginner"){initial_=25;clear_=80;awards_={1,1,.5,-2.86,-4.75};}
            if(level==L"normal"){initial_=60;clear_=0;failAtZero_=true;awards_={.79,.79,.2,-3.6,-6};}
            if(level==L"hyper"){initial_=40;clear_=100;awards_={1,0,0,-15,-25};}
            if(level==L"danger")awards_={0,-.02,-100,-100,-100};
        }
        reset();
    }
    void reset() {
        failed_=false;
        // The compatibility trial has no DEATH or ATTACK gauge, so those modes always use this gauge. ASSIST EASY,
        // EX-HARD and HAZARD always run on the bank, trial or not.
        const bool autoShifted=!compatEnabled_ && autoShift_!=soluthm::independent_gauge::Mode::None;
        compatActive_=!authored_ && !lr2AttackGauge(mode_) && (compatEnabled_||autoShifted||bankGauge(mode_)) && compat_.configure(compatEnabled_?compatProfile_:rules_,total_,noteCount_);
        if(compatActive_) {
            compatActive_=compatShift_.configure(selectedCompatKind(),autoShifted?autoShift_:compatShiftMode_,autoShifted?autoBottom_:compatBottom_);
            if(compatActive_)compatShift_.update(compat_);
        }
        shifting_=autoShifted && compatActive_;
        // No bank (a chart without notes, or an authored #GAUGE chart): the nearest native gauge stands in.
        if(!compatActive_&&bankGauge(mode_))mode_=mode_==GrooveGaugeMode::AssistEasy?GrooveGaugeMode::Easy:GrooveGaugeMode::Hard;
        value_=authored_?initial_:(survivalGauge(mode_)?100.0:20.0);
    }
    void apply(TimingJudgement judgement,double weight=1) {
        if(compatActive_) {
            using soluthm::independent_gauge::Event;
            Event event=Event::Poor;
            switch(judgement) {
            case TimingJudgement::PGreat:event=Event::PGreat;break;
            case TimingJudgement::Great:event=Event::Great;break;
            case TimingJudgement::Good:event=Event::Good;break;
            case TimingJudgement::Bad:event=Event::Bad;break;
            case TimingJudgement::Poor:break;
            }
            compat_.apply(event,static_cast<float>(weight));compatShift_.update(compat_);return;
        }
        if (failed_) return;
        const double noteGain = total_ / static_cast<double>(std::max<size_t>(1, noteCount_));
        double delta = 0.0;
        switch (judgement) {
        case TimingJudgement::PGreat:
        case TimingJudgement::Great:
            delta = mode_ == GrooveGaugeMode::Hard ? 0.16 : noteGain;
            break;
        case TimingJudgement::Good:
            delta = mode_ == GrooveGaugeMode::Hard ? 0.0 : noteGain / 2.0;
            break;
        case TimingJudgement::Bad:
            delta = mode_ == GrooveGaugeMode::Hard ? -5.0 : mode_ == GrooveGaugeMode::Easy ? -1.6 : -2.0;
            break;
        case TimingJudgement::Poor:
            delta = mode_ == GrooveGaugeMode::Hard ? -9.0 : mode_ == GrooveGaugeMode::Easy ? -4.8 : -6.0;
            break;
        }
        if(authored_) {delta=awards_[static_cast<size_t>(judgement)];if(delta>0)delta*=noteGain;}
        else if(lr2AttackGauge(mode_)) {
            // PGREAT, GREAT, GOOD, BAD, POOR. Fixed amounts; LR2's G.ATTACK scales PGREAT and POOR by SURVIVAL's
            // damage multiplier, which this player's SURVIVAL (HARD) gauge does not use either.
            constexpr double death[]{0,0,0,-100,-100},pAttack[]{.1,-1,-100,-100,-100},gAttack[]{-10,-1,.1,-6,-10};
            const auto* table=mode_==GrooveGaugeMode::Death?death:mode_==GrooveGaugeMode::PAttack?pAttack:gAttack;
            delta=table[static_cast<size_t>(judgement)];
        }
        value_=std::clamp(value_+delta*weight,0.0,100.0);
        updateFailed();
    }
    // An empty POOR. The bank gauges have their own column; the native NORMAL, EASY and HARD take LR2's
    // amounts, and DEATH none. A chart-authored #GAUGE has no published value, so it does not change.
    void applyEmptyPoor() {
        if(compatActive_){compat_.apply(soluthm::independent_gauge::Event::EmptyPoor,1.f);compatShift_.update(compat_);return;}
        if(failed_||authored_)return;
        double delta=mode_==GrooveGaugeMode::Easy?-1.6:-2.0;
        if(mode_==GrooveGaugeMode::Death)delta=0;
        else if(mode_==GrooveGaugeMode::PAttack)delta=-100;
        value_=std::clamp(value_+delta,0.0,100.0);
        updateFailed();
    }
    void damage(double amount) { if(compatActive_){compat_.mineDamage(static_cast<float>(amount));compatShift_.update(compat_);return;} if(failed_)return; value_=std::max(0.0,value_-std::max(0.0,amount)); updateFailed(); }
    // Hell charge note ticks. LR2 has none; on DEATH and ATTACK gauges holding does nothing (a PGREAT tick
    // would drain G.ATTACK) and letting go counts half a POOR.
    void holdTick(bool pressed) {
        if(compatActive_){compat_.hcnTick(pressed);compatShift_.update(compat_);return;}
        if(!authored_&&lr2AttackGauge(mode_)){if(!pressed)apply(TimingJudgement::Poor,0.5);return;}
        apply(pressed?TimingJudgement::PGreat:TimingJudgement::Poor,0.5);
    }
    // Course play: a stage after the first starts on the gauge the stage before it ended on.
    void carryValue(double value) {
        if(!std::isfinite(value))return;
        if(compatActive_){compat_.setValue(compatibilityKind(),static_cast<float>(value));compatShift_.update(compat_);return;}
        value_=std::clamp(value,0.0,100.0);updateFailed();
    }
    double value() const { return compatActive_?compat_.value(compatibilityKind()):value_; }
    // The border of the result's gauge chart: the clear value, or 0 for a gauge that fails when empty.
    double chartBorder() const {
        if(authored_)return clear_;
        if(compatActive_)return compat_.border(compatibilityKind()); // ASSIST EASY, EASY, NORMAL: their border; the rest fail at empty
        return survivalGauge(mode_)?0.:80.;
    }
    GrooveGaugeMode mode() const { return mode_; }
    size_t noteCount() const { return noteCount_; }
    bool depleted() const { return compatActive_?compatShift_.failed():failed_; }
    bool clearConditionMet() const {
        if(compatActive_)return compat_.qualified(compatibilityKind());
        if(authored_)return !failed_ && value_>=clear_;
        if(lr2AttackGauge(mode_))return !failed_;
        return mode_==GrooveGaugeMode::Hard?value_>0:value_>=80;
    }
private:
    void updateFailed() {
        if(authored_)failed_=failAtZero_&&value_<=0;
        else if(lr2AttackGauge(mode_))failed_=value_<2.0;
        else failed_=mode_==GrooveGaugeMode::Hard&&value_<=0;
    }
};
