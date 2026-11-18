#pragma once
#include <algorithm>

namespace sevenmania::skin::lr2 {
// The LR2 play screen before the song: the scene (timer 0) starts when the skin first appears,
// loading is shown from LOADSTART for at least LOADEND milliseconds, READY (timer 40) starts when
// both the load and that minimum are over, and the song (timer 41) starts PLAYSTART later.
struct PlayLeadInTimes { int loadStart{}, loadEnd{}, playStart{}; };
struct PlayLeadIn {
    double sceneAge{};       // Timer 0, milliseconds since the scene appeared.
    double readyAge=-1;      // Timer 40, or -1 before READY.
    bool loaded{};           // Option 81 (80 is its negation).
    float progress{};        // Bar graph 2.
    bool start{};            // The song may start now.
};
// sceneAge: milliseconds since the scene appeared. loadedAt: scene milliseconds at which the host
// finished loading, or a negative value while it is still loading.
constexpr PlayLeadIn playLeadIn(const PlayLeadInTimes& times,double sceneAge,double loadedAt) noexcept {
    const double loadStart=std::max(0,times.loadStart),loadEnd=std::max(0,times.loadEnd);
    PlayLeadIn out;
    out.sceneAge=std::max(0.,sceneAge);
    const double minimum=loadStart+loadEnd;
    const bool hostLoaded=loadedAt>=0;
    const double readyAt=hostLoaded?std::max(loadedAt,minimum):-1;
    out.loaded=hostLoaded&&out.sceneAge>=readyAt;
    if(out.loaded) {
        out.progress=1.f;
        out.readyAge=out.sceneAge-readyAt;
        out.start=out.readyAge>=std::max(0,times.playStart);
    } else {
        // The bar follows the skin's minimum; it stops short of the end until the load is over.
        const double share=loadEnd>0?(out.sceneAge-loadStart)/loadEnd:(out.sceneAge>=loadStart?1.:0.);
        out.progress=static_cast<float>(std::clamp(share,0.,hostLoaded?1.:.99));
    }
    return out;
}
}
