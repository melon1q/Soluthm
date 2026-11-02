#pragma once
// Opt-in only. No file I/O or growing containers in the measured interval.
#ifdef BMS_HUD_FRAME_PROBE
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
namespace hudprobe {
using Clock=std::chrono::steady_clock;
enum Stage { HudUpdate,HudBitmapGroup,HudMask,HudLayer,Animations,ResourcePrepare,PrepareCheck,SkinDraw,D2DBegin,D2DEnd,Present,Copy,CompositionDraw,Readback,ScoreUpdate,GaugeUpdate,GamePaint,Backdrop,LegacyIcons,LegacyDeck,GdiSync,ReflexSleep,PacerWait,Stages };
enum Count { AtlasBuilds,SkinPrepares,TargetChanges,PrepareTargetChanges,HudBitmaps,HudMasks,BitmapSwitches,TextUploads,Readbacks,Submits,HudTextUploads,QueueDeferred,PresentCalls,Counts };
inline constexpr const char* stageNames[]={"hud_update_cpu_ms","hud_bitmap_group_cpu_ms","hud_mask_cpu_ms","hud_layer_cpu_ms","animation_cpu_ms","resource_prepare_cpu_ms","prepare_check_cpu_ms","skin_draw_cpu_ms","d2d_begin_cpu_ms","d2d_end_cpu_ms","present_cpu_ms","copy_cpu_ms","composition_draw_cpu_ms","readback_cpu_ms","score_update_cpu_ms","gauge_update_cpu_ms","game_paint_cpu_ms","backdrop_cpu_ms","legacy_icons_cpu_ms","legacy_deck_cpu_ms","gdi_sync_cpu_ms","reflex_sleep_cpu_ms","pacer_wait_cpu_ms"};
inline constexpr const char* countNames[]={"atlas_builds","skin_prepares","target_changes","skin_target_changes","hud_bitmaps","hud_masks","bitmap_switches","text_uploads","readbacks","submits","hud_text_uploads","queue_deferred","present_calls"};
struct Row{std::uint64_t serial{};double wall{},chart{},interval{},cpu{};std::array<double,Stages> ns{};std::array<unsigned,Counts> counts{};};
struct Gpu{std::uint64_t serial{};double ms{};};
struct Submit{std::uint64_t serial{};double wall{};};
struct Recorder{
    static constexpr size_t capacity=65536;
    std::unique_ptr<Row[]> rows;std::unique_ptr<Gpu[]> gpu;std::unique_ptr<Submit[]> submits;
    Row row,pending;size_t size{},gpuSize{},submitSize{},dropped{};bool enabled{},active{},detailed=true,forceLegacyIcons{},legacyReflex{};
    Clock::time_point origin{},previous{},began{};const void* lastBitmap{};
    void allocate(){rows=std::make_unique<Row[]>(capacity);gpu=std::make_unique<Gpu[]>(capacity);submits=std::make_unique<Submit[]>(capacity);}
    void start(bool details){size=gpuSize=submitSize=dropped=0;row={};pending={};previous={};origin=Clock::now();detailed=details;enabled=true;active=false;}
    void begin(){if(!enabled)return;const auto now=Clock::now();row=pending;pending={};row.serial=size+1;row.wall=std::chrono::duration<double>(now-origin).count();row.interval=previous==Clock::time_point{}?0:std::chrono::duration<double,std::milli>(now-previous).count();began=previous=now;active=true;}
    void finish(double chart){if(!enabled||!active)return;row.chart=chart;row.cpu=std::chrono::duration<double,std::milli>(Clock::now()-began).count();active=false;if(size<capacity)rows[size++]=row;else ++dropped;}
    void count(Count c,unsigned n=1){if(enabled)(active?row:pending).counts[c]+=n;}
    void bitmap(const void* p,unsigned calls){if(!enabled)return;count(HudBitmaps,calls);if(lastBitmap!=p){count(BitmapSwitches);lastBitmap=p;}}
    void gpuSample(std::uint64_t serial,double ms){if(enabled&&gpuSize<capacity)gpu[gpuSize++]={serial,ms};}
    void submit(){if(!enabled)return;count(Submits);if(submitSize<capacity)submits[submitSize++]={active?row.serial:0,std::chrono::duration<double>(Clock::now()-origin).count()};}
    void save(const std::filesystem::path& prefix){enabled=false;active=false;std::ofstream f(prefix.wstring()+L".frames.csv");f.precision(12);f<<"serial,wall_s,chart_s,interval_ms,frame_cpu_ms";for(auto name:stageNames)f<<','<<name;for(auto name:countNames)f<<','<<name;f<<'\n';
        for(size_t i=0;i<size;++i){const auto& r=rows[i];f<<r.serial<<','<<r.wall<<','<<r.chart<<','<<r.interval<<','<<r.cpu;for(auto n:r.ns)f<<','<<n/1e6;for(auto n:r.counts)f<<','<<n;f<<'\n';}
        std::ofstream g(prefix.wstring()+L".gpu.csv");g.precision(12);g<<"serial,frame_gpu_bracket_ms\n";for(size_t i=0;i<gpuSize;++i)g<<gpu[i].serial<<','<<gpu[i].ms<<'\n';
        std::ofstream p(prefix.wstring()+L".submits.csv");p.precision(12);p<<"serial,wall_s\n";for(size_t i=0;i<submitSize;++i)p<<submits[i].serial<<','<<submits[i].wall<<'\n';
    }
};
inline Recorder recorder;
struct Scope{Stage stage;bool on;Clock::time_point start;explicit Scope(Stage s,bool condition=true):stage(s),on(condition&&recorder.enabled&&recorder.detailed){if(on)start=Clock::now();}~Scope(){if(on)(recorder.active?recorder.row:recorder.pending).ns[stage]+=std::chrono::duration<double,std::nano>(Clock::now()-start).count();}};
}
#define HUD_JOIN_(a,b) a##b
#define HUD_JOIN(a,b) HUD_JOIN_(a,b)
#define HUD_SCOPE(stage) hudprobe::Scope HUD_JOIN(hudScope,__LINE__)(hudprobe::stage)
#define HUD_SCOPE_IF(stage,condition) hudprobe::Scope HUD_JOIN(hudScope,__LINE__)(hudprobe::stage,condition)
#define HUD_COUNT(value) hudprobe::recorder.count(hudprobe::value)
#define HUD_BITMAP(pointer,calls) hudprobe::recorder.bitmap(pointer,calls)
#define HUD_FRAME_BEGIN() hudprobe::recorder.begin()
#define HUD_FRAME_END(chart) hudprobe::recorder.finish(chart)
#else
#define HUD_SCOPE(stage) ((void)0)
#define HUD_SCOPE_IF(stage,condition) ((void)0)
#define HUD_COUNT(value) ((void)0)
#define HUD_BITMAP(pointer,calls) ((void)0)
#define HUD_FRAME_BEGIN() ((void)0)
#define HUD_FRAME_END(chart) ((void)0)
#endif

#ifdef BMS_HUD_FRAME_PROBE
#define HUD_LEGACY_REFLEX() (hudprobe::recorder.legacyReflex)
#else
#define HUD_LEGACY_REFLEX() false
#endif
