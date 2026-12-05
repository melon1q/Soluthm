#pragma once
#include "skin/SkinData.h"
#include <functional>

namespace soluthm::skin {
inline constexpr std::array beatorajaTimerIds{40,41,46,42,44,240,243,446,
    50,51,52,53,54,55,56,57,70,71,72,73,74,75,76,77,
    100,101,102,103,104,105,106,107,120,121,122,123,124,125,126,127,
    250,251,252,253,254,255,256,257,270,271,272,273,274,275,276,277};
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
    virtual SkinValue evaluate(int callback) noexcept=0;
    virtual void endFrame() noexcept=0;
};

using ReadLuaScript=std::function<std::pair<std::string,Bytes>(std::string_view module)>;
using BuildLuaConfig=std::function<bms::JsonValue(const bms::JsonValue& header)>;
using ResolveLuaPath=std::function<std::string(std::string_view)>;

struct LuaSkinDocument {
    bms::JsonValue root;
    std::shared_ptr<LuaCallbacks> callbacks;
};
LuaSkinDocument executeSkin(const Limits&,const ReadLuaScript&,const BuildLuaConfig&,const ResolveLuaPath&);
int luaCallback(const bms::JsonValue&) noexcept;
}
}
