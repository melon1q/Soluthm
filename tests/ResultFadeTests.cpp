#include "ResultFade.h"
#include <cmath>
#include <stdexcept>
#include <iostream>
int main() {
    using namespace std::chrono_literals;
    ResultFade fade; const auto start = ResultFade::Clock::time_point{};
    const auto check=[](bool value){if(!value)throw std::runtime_error("Result fade boundary failure");};
    check(!fade.active() && fade.darkness(start)==0);
    fade.start(start);
    check(fade.outgoing(start) && fade.darkness(start)==0);
    check(std::abs(fade.darkness(start+100ms)-0.5)<1e-9);
    check(!fade.outgoing(start+200ms) && fade.darkness(start+200ms)==1);
    check(std::abs(fade.darkness(start+325ms)-0.5)<1e-9);
    check(!fade.finished(start+449ms) && fade.finished(start+450ms));
    check(fade.darkness(start+450ms)==0 && fade.darkness(start+1s)==0);
    fade.reset();check(!fade.active() && !fade.finished(start+1s));
    fade.start(start+1s);check(fade.outgoing(start+1s) && fade.darkness(start+1s)==0);
    // Held: black until the incoming screen's first frame, however long that takes, then the usual fade in.
    fade.start(start,true);
    check(fade.outgoing(start+199ms) && !fade.dark(start+199ms));
    fade.reveal(start+100ms);check(fade.outgoing(start+100ms) && fade.dark(start+200ms)); // too early: ignored
    check(fade.dark(start+5s) && fade.darkness(start+5s)==1 && !fade.outgoing(start+5s) && !fade.finished(start+5s));
    fade.reveal(start+5s);
    check(!fade.dark(start+5s) && !fade.outgoing(start+5s) && fade.darkness(start+5s)==1);
    check(std::abs(fade.darkness(start+5125ms)-0.5)<1e-9 && !fade.finished(start+5249ms) && fade.finished(start+5250ms));
    std::cout<<"Result fade: outgoing/incoming boundaries, reset and restart passed\n";
}
