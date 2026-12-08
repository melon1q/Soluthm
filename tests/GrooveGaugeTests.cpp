#include "GrooveGauge.h"
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <utility>

void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
void expectNear(double actual, double expected, const char* message) {
    require(std::abs(actual - expected) < 0.00001, message);
}

// Exercise runtime judgement dispatch; MSVC optimization of the fully constant fixture crashes CL.exe.
__declspec(noinline) void applyJudgement(GrooveGauge& gauge, TimingJudgement judgement) { gauge.apply(judgement); }

int main() {
    try {
        GrooveGauge gauge;
        expectNear(gauge.value(), 20.0, "normal starts at 20 percent");
        gauge.configure(200, GrooveGaugeMode::Normal);
        applyJudgement(gauge, TimingJudgement::Great);
        expectNear(gauge.value(), 21.0, "normal GREAT adds 200/N");
        applyJudgement(gauge, TimingJudgement::PGreat);
        expectNear(gauge.value(), 22.0, "normal PGREAT adds 200/N");
        applyJudgement(gauge, TimingJudgement::Good);
        expectNear(gauge.value(), 22.5, "normal GOOD adds half gain");
        applyJudgement(gauge, TimingJudgement::Bad);
        expectNear(gauge.value(), 20.5, "normal BAD loses 2 percent");
        applyJudgement(gauge, TimingJudgement::Poor);
        expectNear(gauge.value(), 14.5, "normal POOR loses 6 percent");
        require(!gauge.depleted() && !gauge.clearConditionMet(), "normal has no gauge-failure condition and needs 80 percent to clear");
        gauge.configure(200, GrooveGaugeMode::Easy);
        expectNear(gauge.value(), 20.0, "easy starts at 20 percent");
        applyJudgement(gauge, TimingJudgement::Good);
        expectNear(gauge.value(), 20.5, "easy GOOD adds half gain");
        applyJudgement(gauge, TimingJudgement::Bad);
        expectNear(gauge.value(), 18.9, "easy BAD loses 1.6 percent");
        applyJudgement(gauge, TimingJudgement::Poor);
        expectNear(gauge.value(), 14.1, "easy POOR loses 4.8 percent");
        gauge.configure(500, GrooveGaugeMode::Hard);
        expectNear(gauge.value(), 100.0, "hard starts full");
        applyJudgement(gauge, TimingJudgement::Great);
        expectNear(gauge.value(), 100.0, "hard GREAT gain is capped");
        applyJudgement(gauge, TimingJudgement::Good);
        expectNear(gauge.value(), 100.0, "hard GOOD does not change gauge");
        applyJudgement(gauge, TimingJudgement::Bad);
        expectNear(gauge.value(), 95.0, "hard BAD loses 5 percent");
        applyJudgement(gauge, TimingJudgement::Great);
        expectNear(gauge.value(), 95.16, "hard GREAT adds 0.16 percent");
        applyJudgement(gauge, TimingJudgement::Poor);
        expectNear(gauge.value(), 86.16, "hard POOR loses 9 percent");
        require(!gauge.depleted() && gauge.clearConditionMet(), "hard clears when gauge survives above zero");
        for (int i = 0; i < 10; ++i) applyJudgement(gauge, TimingJudgement::Poor);
        expectNear(gauge.value(), 0.0, "hard gauge floors at zero");
        require(gauge.depleted() && !gauge.clearConditionMet(), "hard zero gauge must fail");
        applyJudgement(gauge, TimingJudgement::PGreat);
        require(gauge.depleted(), "hard empty gauge must not revive past zero");
        gauge.reset();
        expectNear(gauge.value(), 100.0, "reset gauge");
        gauge.configure(10, GrooveGaugeMode::Easy);
        for (int i = 0; i < 3; ++i) applyJudgement(gauge, TimingJudgement::Great);
        require(gauge.clearConditionMet(), "normal/easy clear threshold is 80 percent");
        for (int i = 0; i < 20; ++i) applyJudgement(gauge, TimingJudgement::PGreat);
        expectNear(gauge.value(), 100.0, "gauge is capped at 100 percent");
        gauge.setCompatibilityEnabled(true);
        gauge.configure(1000, GrooveGaugeMode::Normal, 300);
        require(gauge.compatibilityActive(), "compatibility test mode should activate");
        gauge.apply(TimingJudgement::PGreat);
        expectNear(gauge.value(), 20.3, "compatibility NORMAL uses TOTAL");
        gauge.apply(TimingJudgement::Bad);
        expectNear(gauge.value(), 17.3, "compatibility NORMAL BAD loses 3");
        gauge.damage(100);expectNear(gauge.value(), 2, "compatibility NORMAL floors at 2");
        gauge.configure(1000, GrooveGaugeMode::Hard, 300);
        for(int i=0;i<10;++i)gauge.apply(TimingJudgement::Poor);
        expectNear(gauge.value(), 14, "compatibility HARD GUTS applies before damage");
        gauge.holdTick(false);expectNear(gauge.value(), 12.75, "HCN damage uses half BAD and GUTS");
        for(int i=0;i<20;++i)gauge.apply(TimingJudgement::Poor);
        require(gauge.depleted() && !gauge.clearConditionMet(), "compatibility HARD zero must fail");
        gauge.apply(TimingJudgement::PGreat);require(gauge.depleted(), "compatibility HARD must not revive");
        gauge.reset();expectNear(gauge.value(),100, "compatibility reset must reset bank");
        {
            GrooveGauge empty;
            const std::pair<GrooveGaugeMode, double> native[]{{GrooveGaugeMode::Normal, 18}, {GrooveGaugeMode::Easy, 18.4},
                {GrooveGaugeMode::Hard, 98}, {GrooveGaugeMode::Death, 100}, {GrooveGaugeMode::PAttack, 0},
                {GrooveGaugeMode::GAttack, 98}};
            for (const auto& [mode, value] : native) {
                empty.configure(1000, mode, 300);
                empty.applyEmptyPoor();
                expectNear(empty.value(), value, "native empty POOR amount");
                require(empty.depleted() == (mode == GrooveGaugeMode::PAttack), "only P-ATTACK dies on an empty POOR");
            }
            empty.configure(1000, GrooveGaugeMode::Hazard, 300);
            empty.applyEmptyPoor();
            expectNear(empty.value(), 90, "bank HAZARD loses 10 on an empty POOR");
        }
        gauge.configureAuthored(L"normal",L"off");
        require(!gauge.compatibilityActive(), "authored gauge must retain its own rules");
        gauge.configure(0, GrooveGaugeMode::Normal, 300);
        require(!gauge.compatibilityActive(), "zero notes must safely fall back");
        using soluthm::independent_gauge::Kind;
        using AutoShiftMode=soluthm::independent_gauge::Mode;
        for(const auto& fixture : std::array<std::pair<Kind,double>,6>{{
            {Kind::AssistEasy,18.5},{Kind::Easy,18.5},{Kind::Normal,17},
            {Kind::Hard,95},{Kind::ExHard,92},{Kind::Hazard,0}}}) {
            gauge.setCompatibilityTrialOptions(fixture.first,AutoShiftMode::None,Kind::AssistEasy);
            gauge.configure(1000,GrooveGaugeMode::Normal,300);
            require(gauge.compatibilityKind()==fixture.first,"selected trial gauge mismatch");
            gauge.apply(TimingJudgement::Bad);
            expectNear(gauge.value(),fixture.second,"trial gauge BAD value");
            require(gauge.depleted()==(fixture.first==Kind::Hazard),"trial gauge failure mismatch");
        }
        gauge.setCompatibilityTrialOptions(Kind::Hard,AutoShiftMode::SurvivalToGroove,Kind::AssistEasy);
        gauge.configure(1000,GrooveGaugeMode::Normal,300);
        for(int i=0;i<30;++i)gauge.apply(TimingJudgement::Poor);
        require(gauge.compatibilityKind()==Kind::Normal && !gauge.depleted(), "auto shift should continue with normal gauge");
        expectNear(gauge.value(),2,"normal gauge must be updated from the beginning");
        gauge.setCompatibilityTrialOptions(Kind::Hazard,AutoShiftMode::Continue,Kind::AssistEasy);
        gauge.configure(1000,GrooveGaugeMode::Normal,300);gauge.apply(TimingJudgement::Bad);
        require(!gauge.depleted() && !gauge.clearConditionMet() && gauge.value()==0,"continue mode must not fail or revive hazard");
        gauge.setCompatibilityTrialOptions(Kind::Normal,AutoShiftMode::BestClear,Kind::Normal);
        gauge.configure(1000,GrooveGaugeMode::Normal,300);
        require(gauge.compatibilityKind()==Kind::Hazard,"best clear must choose highest qualified gauge");
        gauge.apply(TimingJudgement::Bad);
        require(gauge.compatibilityKind()==Kind::ExHard,"best clear must update display after hazard fails");
        gauge.setCompatibilityTrialOptions(Kind::ExHard,AutoShiftMode::SelectToUnder,Kind::Easy);
        gauge.configure(1000,GrooveGaugeMode::Normal,300);
        for(int i=0;i<7;++i)gauge.apply(TimingJudgement::Poor);
        require(gauge.compatibilityKind()==Kind::Hard && !gauge.depleted(),"select-to-under must use the surviving HARD gauge");
        expectNear(gauge.value(),32,"shifted HARD must retain its accumulated value");
        gauge.setCompatibilityTrialOptions(Kind::Normal,AutoShiftMode::None,Kind::AssistEasy,soluthm::independent_gauge::Profile::BeatorajaLR2);
        gauge.configure(1000,GrooveGaugeMode::Normal,300);gauge.apply(TimingJudgement::Bad);
        expectNear(gauge.value(),16,"LR2 trial must use LR2 NORMAL BAD damage");
        gauge.setCompatibilityTrialOptions(Kind::Hard,AutoShiftMode::None,Kind::AssistEasy,soluthm::independent_gauge::Profile::LR2oraja);
        gauge.configure(1000,GrooveGaugeMode::Normal,300);gauge.damage(69);gauge.apply(TimingJudgement::Bad);
        expectNear(gauge.value(),27.4,"LR2oraja HARD must reduce damage below 32 percent");
        gauge.configure(1000,GrooveGaugeMode::Normal,300);gauge.damage(98);
        require(!gauge.depleted() && gauge.value()==2,"LR2oraja HARD must survive at exactly 2 percent");
        gauge.damage(.1);require(gauge.depleted() && gauge.value()==0,"LR2oraja HARD must fail below 2 percent");
        gauge.setCompatibilityTrialOptions(std::nullopt,AutoShiftMode::None,Kind::AssistEasy);
        gauge.setCompatibilityEnabled(false);gauge.configure(200, GrooveGaugeMode::Normal);
        gauge.apply(TimingJudgement::Bad);expectNear(gauge.value(),18, "normal mode must retain legacy rules");
        // The player's gauge auto shift, with no compatibility trial.
        {
            using Mode=soluthm::independent_gauge::Mode;
            GrooveGauge shifted;
            const auto poors=[&shifted](int count){for(int i=0;i<count;++i)shifted.apply(TimingJudgement::Poor);};
            shifted.setAutoShift(Mode::SurvivalToGroove,Kind::AssistEasy);
            shifted.configure(1000,GrooveGaugeMode::Hard,300);
            require(shifted.autoShiftActive()&&shifted.currentMode()==GrooveGaugeMode::Hard,"shift starts on the chosen gauge");
            poors(30);
            require(shifted.currentMode()==GrooveGaugeMode::Normal&&shifted.mode()==GrooveGaugeMode::Hard&&!shifted.depleted(),
                "an empty HARD moves to NORMAL and the play goes on");
            shifted.reset();
            require(shifted.currentMode()==GrooveGaugeMode::Hard,"a restart returns to the chosen gauge");
            shifted.setAutoShift(Mode::Continue,Kind::AssistEasy);
            shifted.configure(1000,GrooveGaugeMode::Hard,300);poors(30);
            require(!shifted.depleted()&&!shifted.clearConditionMet()&&shifted.value()==0,"CONTINUE plays on without a clear");
            shifted.setAutoShift(Mode::BestClear,Kind::AssistEasy);
            shifted.configure(1000,GrooveGaugeMode::Normal,300);
            require(shifted.currentMode()==GrooveGaugeMode::Hazard,"BEST CLEAR takes the highest gauge still alive");
            shifted.setAutoShift(Mode::SurvivalToGroove,Kind::AssistEasy);
            shifted.configure(1000,GrooveGaugeMode::Death,300);
            require(!shifted.autoShiftActive()&&shifted.currentMode()==GrooveGaugeMode::Death,"DEATH does not shift");
            shifted.apply(TimingJudgement::Poor);
            require(shifted.depleted(),"DEATH still ends the play");
            shifted.configurePractice(1000,Kind::Hard,soluthm::independent_gauge::Profile::SevenKeys,300,100);
            require(!shifted.autoShiftActive(),"practice does not shift");
            shifted.setAutoShift(Mode::None,Kind::AssistEasy);
            shifted.configure(200,GrooveGaugeMode::Normal);shifted.apply(TimingJudgement::Bad);
            expectNear(shifted.value(),18,"with the shift off NORMAL keeps its own rules");
        }
        std::cout << "Groove gauge: legacy and experimental compatibility paths passed.\n";
        // LR2 DEATH, P-ATTACK and G-ATTACK: start full, fail below 2 percent, no compatibility trial.
        gauge.configure(200, GrooveGaugeMode::Death);
        require(gauge.value()==100 && !gauge.compatibilityActive(),"DEATH starts full without the trial");
        gauge.apply(TimingJudgement::Good);gauge.apply(TimingJudgement::Great);
        require(gauge.value()==100 && !gauge.depleted(),"DEATH ignores GOOD and GREAT");
        gauge.apply(TimingJudgement::Bad);
        require(gauge.depleted() && !gauge.clearConditionMet(),"DEATH fails on one BAD");
        gauge.configure(200, GrooveGaugeMode::PAttack);
        gauge.apply(TimingJudgement::Great);expectNear(gauge.value(),99,"P-ATTACK GREAT costs 1 percent");
        gauge.apply(TimingJudgement::PGreat);expectNear(gauge.value(),99.1,"P-ATTACK PGREAT gives 0.1");
        require(gauge.clearConditionMet(),"P-ATTACK clears while alive");
        gauge.apply(TimingJudgement::Good);require(gauge.depleted(),"P-ATTACK fails on GOOD");
        gauge.configure(200, GrooveGaugeMode::GAttack);
        gauge.apply(TimingJudgement::PGreat);expectNear(gauge.value(),90,"G-ATTACK PGREAT costs 10 percent");
        gauge.apply(TimingJudgement::Good);expectNear(gauge.value(),90.1,"G-ATTACK GOOD gives 0.1");
        gauge.apply(TimingJudgement::Bad);expectNear(gauge.value(),84.1,"G-ATTACK BAD costs 6 percent");
        gauge.holdTick(true);expectNear(gauge.value(),84.1,"held charge-note ticks do not drain G-ATTACK");
        gauge.damage(82);require(!gauge.depleted(),"G-ATTACK survives at 2.1 percent");
        gauge.damage(.2);require(gauge.depleted(),"G-ATTACK fails below 2 percent");
        require(hardClearGauge(GrooveGaugeMode::PAttack) && hardClearGauge(GrooveGaugeMode::GAttack) && !hardClearGauge(GrooveGaugeMode::Death) &&
            survivalGauge(GrooveGaugeMode::Death),"P/G-ATTACK clear as HARD, DEATH as NORMAL; all are survival gauges");
        require(beatorajaGaugeType(GrooveGaugeMode::PAttack)==3 && beatorajaGaugeType(GrooveGaugeMode::GAttack)==3 &&
            beatorajaGaugeType(GrooveGaugeMode::Death)==5 && beatorajaGaugeType(GrooveGaugeMode::ExHard)==4,"skin gauge types");
        // ASSIST EASY, EX-HARD and HAZARD run on the independent gauge bank even without the compatibility trial.
        GrooveGauge bank;
        bank.configure(200, GrooveGaugeMode::ExHard);
        require(bank.compatibilityActive() && bank.value()==100 && bank.chartBorder()==0 && survivalGauge(GrooveGaugeMode::ExHard),"EX-HARD starts full on the bank");
        bank.apply(TimingJudgement::Poor);expectNear(bank.value(),84,"EX-HARD POOR costs 16 percent");
        require(!bank.depleted() && bank.clearConditionMet(),"EX-HARD clears while above 0");
        bank.configure(200, GrooveGaugeMode::Hazard);
        bank.apply(TimingJudgement::Good);bank.apply(TimingJudgement::Great);
        require(bank.value()==100 && !bank.depleted(),"HAZARD ignores GOOD and GREAT");
        bank.apply(TimingJudgement::Bad);
        require(bank.depleted() && bank.value()==0 && !bank.clearConditionMet(),"HAZARD fails on one BAD");
        bank.configure(200, GrooveGaugeMode::AssistEasy);
        require(bank.compatibilityActive() && bank.value()==20 && bank.chartBorder()==60 && !survivalGauge(GrooveGaugeMode::AssistEasy),"ASSIST EASY starts at 20 percent with a 60 percent border");
        for (int i = 0; i < 39; ++i) bank.apply(TimingJudgement::PGreat);
        require(!bank.clearConditionMet(),"ASSIST EASY at 59 percent has not cleared");
        bank.apply(TimingJudgement::PGreat);
        require(bank.clearConditionMet() && !bank.depleted(),"ASSIST EASY clears at 60 percent");
        bank.apply(TimingJudgement::Poor);require(!bank.depleted(),"ASSIST EASY never fails");
        bank.configure(0, GrooveGaugeMode::ExHard);
        require(!bank.compatibilityActive() && bank.mode()==GrooveGaugeMode::Hard && bank.value()==100,"a chart without notes falls back to the native HARD gauge");
        bank.configure(200, GrooveGaugeMode::Hard);
        require(!bank.compatibilityActive(),"HARD stays on the native gauge");
        // The key mode picks beatoraja's table: PMS (start 30, border 65, its own damage), 5K/10K (border 50), the rest SEVENKEYS.
        using soluthm::independent_gauge::Profile;
        bank.setChartRules(Profile::Pms);bank.configure(200, GrooveGaugeMode::AssistEasy);
        require(bank.value()==30 && bank.chartBorder()==65,"PMS ASSIST EASY starts at 30 percent and clears at 65");
        bank.apply(TimingJudgement::Poor);expectNear(bank.value(),28,"PMS ASSIST EASY POOR costs 2 percent");
        bank.configure(200, GrooveGaugeMode::ExHard);
        bank.apply(TimingJudgement::Bad);expectNear(bank.value(),90,"PMS EX-HARD BAD costs 10 percent");
        bank.apply(TimingJudgement::Poor);expectNear(bank.value(),75,"PMS EX-HARD POOR costs 15 percent");
        bank.setChartRules(Profile::FiveKeys);bank.configure(200, GrooveGaugeMode::AssistEasy);
        require(bank.value()==20 && bank.chartBorder()==50,"5K ASSIST EASY clears at 50");
        for (int i = 0; i < 30; ++i) bank.apply(TimingJudgement::PGreat);
        require(bank.clearConditionMet(),"5K ASSIST EASY clears at 50 percent");
        bank.configure(200, GrooveGaugeMode::ExHard);
        bank.apply(TimingJudgement::PGreat);require(bank.value()==100,"5K EX-HARD recovers nothing");
        bank.apply(TimingJudgement::Poor);require(bank.value()<=80,"5K EX-HARD POOR costs at least 20 percent");
        bank.setChartRules(Profile::SevenKeys);bank.configure(200, GrooveGaugeMode::AssistEasy);
        require(bank.value()==20 && bank.chartBorder()==60,"other modes keep the 7-key table");
        require(std::wstring(grooveGaugeModeName(GrooveGaugeMode::AssistEasy))==L"ASSIST EASY" && std::wstring(grooveGaugeModeName(GrooveGaugeMode::ExHard))==L"EX-HARD" &&
            std::wstring(grooveGaugeModeName(GrooveGaugeMode::Hazard))==L"HAZARD" && grooveGaugeModeCount==9,"names and count");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
