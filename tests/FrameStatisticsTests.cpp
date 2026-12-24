#include "FrameStatistics.h"
#include "FrameProfiler.h"
#include <iostream>
#include <stdexcept>
static void check(bool value,const char* text){if(!value)throw std::runtime_error(text);}
static void profiler(){
    using namespace frameprof;
    check(draws(Content::Text)&&settled(9)==9,"a closed profiler must change nothing");
    check(recorder.start(),"profiler start");
    recorder.setContext(Scene::Select,SkinFormat::Beatoraja,120);
    const auto frame=[&](bool shown){
        const FrameScope attempt;
        {const Scope outer(Stage::Skin);Sleep(2);{const Scope inner(Stage::Text);Sleep(2);}{const Scope wait(Wait::Output);Sleep(2);}}
        recorder.drew();note(Counter::Uploads);
        if(shown)recorder.accepted(Output::Gpu);
    };
    frame(true);frame(false);frame(true);
    check(recorder.size()==2,"a row is one accepted submission");
    const Row& row=recorder.row(1);const auto self=[&](Stage stage){return row.totals.self[slot(stage)];};
    float sum=0;for(const float value:row.totals.self)sum+=value;
    check(std::abs(sum-row.totals.cpu)<.05f,"self times must add up to the CPU time");
    check(self(Stage::Skin)>1&&self(Stage::Text)>1&&row.waits[slot(Wait::Output)]>1&&
        row.totals.inclusive[slot(Stage::Skin)]>=self(Stage::Skin)+self(Stage::Text)-.05f,"nested stages and waits");
    check(row.refused>2&&row.totals.counters[slot(Counter::Refused)]==1&&row.totals.counters[slot(Counter::Uploads)]==1,"a refused attempt is not part of the frame");
    check(std::isnan(row.gpu),"no GPU result yet");
    recorder.gpuResult(row.serial,1.5,{});check(row.gpu==1.5f&&std::isnan(recorder.row(0).gpu),"GPU result joins its own row");
    recorder.suspend();frame(true);check(std::isnan(recorder.row(2).interval),"stillness is not a slow frame");
    recorder.setOff(Feature::Text,true);
    check(!draws(Content::Text)&&draws(Content::Sprite)&&settled(9)==9,"only the switched content is left out");
    frame(true);frame(true);
    std::vector<float> scratch;const auto summary=summarize(recorder,30,scratch);
    check(summary.rows==2&&summary.interval.samples==1,"states with different switches are not averaged together");
    recorder.setOff(Feature::Text,false);
    {const Scope wait(Wait::Limiter);Scope poll(Stage::Logic);Sleep(2);poll.abandon();}
    frame(true);const Row& polled=recorder.row(recorder.size()-1);
    check(polled.totals.self[slot(Stage::Logic)]==0,"an abandoned turn is no work");
    recorder.stop();check(draws(Content::Text)&&recorder.size()==0,"closing turns everything back on");
    std::vector<float> values;for(int i=1;i<=200;++i)values.push_back(float(i));
    const auto spread=distribution(values);
    check(spread.p50==100&&spread.p95==190&&spread.p99==198&&spread.minimum==1&&spread.maximum==200,"percentiles");
    check(std::abs(lowOnePercentFps(values)-1000/199.5)<.001,"profiler 1% low differs from FrameStatistics");
}
int main(){try{
    FrameStatistics stats;double time=0;stats.record(time);
    for(int i=0;i<5000;++i){time+=.001;check(!stats.record(time),"stable FPS alarmed");}
    check(std::abs(stats.average()-1000)<.01 && std::abs(stats.current()-1000)<.01 && std::abs(stats.lowOnePercent()-1000)<.01,"steady frame statistics wrong");
    unsigned alarms=0;for(int i=0;i<800;++i){time+=.00125;alarms+=stats.record(time);}
    check(alarms==1,"200 FPS drop should sound once, without repeated beeps");
    for(int i=0;i<1500;++i){time+=.001;stats.record(time);}
    alarms=0;for(int i=0;i<800;++i){time+=.00125;alarms+=stats.record(time);}
    check(alarms==1,"recovered drop did not rearm");
    const double average=stats.average();stats.suspend();check(!stats.record(time+100),"pause caused alarm");
    check(stats.average()==average,"pause counted toward average");
    stats.reset();time=0;stats.record(time);
    for(int i=0;i<600;++i){time+=.001;stats.record(time);time+=.003;stats.record(time);}
    check(std::abs(stats.average()-500)<.01 && std::abs(stats.lowOnePercent()-1000/3.0)<.01,"1% low must average slowest frame times, not the average FPS");
    stats.reset();time=0;stats.record(time);
    for(int i=0;i<20000;++i){time+=.001;stats.record(time);}
    check(std::abs(stats.lowOnePercent()-1000)<.01,"rolling window expiry failed");
    profiler();
    std::cout<<"Frame statistics: rates, slowest 1%, alarms, cooldown, pause and rolling window passed; profiler rows passed\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}return 0;}
