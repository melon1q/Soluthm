#pragma once
#include "skin/SkinData.h"
#include <functional>

namespace soluthm::skin {
// Per-key timers cover 1P (base+0..9) and 2P (base+10..19): bomb 50, hold 70, key on 100, key off 120,
// HCN active 250 and HCN damage 270. Then fade-out 2, failed 3, 2P judge 47, full combo 48,
// rhythm 140, end of notes 143 and start input 1 (decide screen). 24KEY keys from the tenth on have ranges of
// their own (base+10..26): bomb 1000, hold 1200, key on 1400, key off 1600, HCN active 1800 and damage 2000.
inline constexpr std::array beatorajaTimerIds{40,41,46,42,44,240,243,446,
    50,51,52,53,54,55,56,57,58,59,60,61,62,63,64,65,66,67,68,69,
    70,71,72,73,74,75,76,77,78,79,80,81,82,83,84,85,86,87,88,89,
    100,101,102,103,104,105,106,107,108,109,110,111,112,113,114,115,116,117,118,119,
    120,121,122,123,124,125,126,127,128,129,130,131,132,133,134,135,136,137,138,139,
    250,251,252,253,254,255,256,257,258,259,260,261,262,263,264,265,266,267,268,269,
    270,271,272,273,274,275,276,277,278,279,280,281,282,283,284,285,286,287,288,289,
    2,3,47,48,140,141,143,1,10,11,12,13,14,21,22,23,24,25,26,31,32,33,34,35,36,
    172,173,174, // internet ranking request: begun, answered, failed
    348,349,350, // play: the score reached A, AA, AAA (6/9, 7/9, 8/9 of all notes)
    1010,1011,1012,1013,1014,1015,1016,1017,1018,1019,1020,1021,1022,1023,1024,1025,1026,
    1210,1211,1212,1213,1214,1215,1216,1217,1218,1219,1220,1221,1222,1223,1224,1225,1226,
    1410,1411,1412,1413,1414,1415,1416,1417,1418,1419,1420,1421,1422,1423,1424,1425,1426,
    1610,1611,1612,1613,1614,1615,1616,1617,1618,1619,1620,1621,1622,1623,1624,1625,1626,
    1810,1811,1812,1813,1814,1815,1816,1817,1818,1819,1820,1821,1822,1823,1824,1825,1826,
    2010,2011,2012,2013,2014,2015,2016,2017,2018,2019,2020,2021,2022,2023,2024,2025,2026,
    19010,19011, // BMZ play: the last scratch / key judgement (FAST / SLOW SEPARATION)
    19068}; // BMZ play: a BPM CHANGE PREVIEW began (restarts for each change)
// Timer id -> index into beatorajaTimerIds (-1 when unknown); the first occurrence wins, as std::find did.
inline constexpr int beatorajaTimerIdLimit=2027;
inline constexpr auto beatorajaTimerIndices=[]{
    std::array<short,beatorajaTimerIdLimit> slots{};
    slots.fill(-1);
    for(std::size_t i=0;i<beatorajaTimerIds.size();++i){
        const int id=beatorajaTimerIds[i];
        if(id>=19010)continue; // looked up by beatorajaTimerIndex itself
        if(id<0||id>=beatorajaTimerIdLimit)throw "timer id outside the lookup table";
        if(slots[std::size_t(id)]<0)slots[std::size_t(id)]=static_cast<short>(i);
    }
    return slots;
}();
inline constexpr std::size_t beatorajaTimerIndex(int id) noexcept {
    if(id>=19010&&id<=19011)return beatorajaTimerIds.size()-3+std::size_t(id-19010);
    if(id==19068)return beatorajaTimerIds.size()-1;
    return id>=0&&id<beatorajaTimerIdLimit&&beatorajaTimerIndices[std::size_t(id)]>=0?
        std::size_t(beatorajaTimerIndices[std::size_t(id)]):beatorajaTimerIds.size();
}
struct BeatorajaTimerAges : std::array<double,beatorajaTimerIds.size()> {
    BeatorajaTimerAges(double ready=-1,double play=-1,double judge=-1) noexcept {
        fill(-1);(*this)[0]=ready;(*this)[1]=play;(*this)[2]=judge;
    }
    double age(int id) const noexcept;
};

namespace beatoraja {
// The converter and the UI-thread renderer are the only owners of the VM.
class LuaCallbacks {
public:
    virtual ~LuaCallbacks()=default;
    virtual void beginFrame(const SkinDataSnapshot*,double sceneSeconds,const BeatorajaTimerAges&) noexcept=0;
    // The returned value is owned by this runtime and can change during the next frame.
    // An error gives an empty value for this frame and the callback runs again in the next one, as in beatoraja; only
    // the frame's instruction limit, the memory limit or many late frames in a row stop the skin's Lua for good. A frame
    // that runs out of time gives empty values for the rest of that frame.
    virtual const SkinValue& evaluate(int callback) noexcept=0;
    // More than half of the frame's budget is left, for work that may be skipped.
    virtual bool spareBudget() const noexcept=0;
    virtual std::array<std::optional<double>,3> activate(int callback,int direction) noexcept=0;
    virtual void endFrame() noexcept=0;
};

using ReadLuaScript=std::function<std::pair<std::string,Bytes>(std::string_view module)>;
using BuildLuaConfig=std::function<bms::JsonValue(const bms::JsonValue& header)>;
using ResolveLuaPath=std::function<std::string(std::string_view)>;

struct LuaSkinDocument {
    bms::JsonValue root;
    std::shared_ptr<LuaCallbacks> callbacks;
    unsigned nonFinite{}; // numbers that were NaN or infinite, read as 0
};
LuaSkinDocument executeSkin(const Limits&,const ReadLuaScript&,const BuildLuaConfig&,const ResolveLuaPath&);
int luaCallback(const bms::JsonValue&) noexcept;
// Chart difficulty (0 unknown .. 5 insane) that main_state.option(150..155) reports while a skin is built,
// as beatoraja builds skins per chart. -1 (the default): no chart, answered as 0 so one branch is taken.
// UI thread only; set it before load and reset it after.
void setLoadDifficulty(int difficulty) noexcept;
// Whether main_state.option(50/51) reports a signed-in player while a skin is built: ModernChic builds its
// ranking menu only then. Same use as setLoadDifficulty; false is the default.
void setLoadOnline(bool online) noexcept;
// Whether a skin asked for the sign-in state while it was built, since the last setLoadOnline.
bool loadReadOnline() noexcept;
// The state main_state answers with while a skin is built. beatoraja builds a result skin as the result opens, so a
// skin may lay itself out by the score; null (the default) is a skin loaded before there is a play. UI thread only.
class LoadStateScope {
public:
    explicit LoadStateScope(const SkinDataSnapshot* state) noexcept;
    ~LoadStateScope();
    LoadStateScope(const LoadStateScope&)=delete;
    LoadStateScope& operator=(const LoadStateScope&)=delete;
};
// Whether a skin executed since the last LoadStateScope began asked main_state for the play while it was built.
bool loadReadState() noexcept;
}
}
