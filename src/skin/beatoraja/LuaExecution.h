#pragma once
#include "skin/SkinData.h"
#include <functional>

namespace soluthm::skin {
inline constexpr std::array<int,3> beatorajaTimerIds{40,41,46};
using BeatorajaTimerAges=std::array<double,beatorajaTimerIds.size()>;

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
