#include "../src/LogicalInput.h"
#include <cstdio>
#include <stdexcept>

using namespace bms::input;

namespace {
void require(bool ok, const char* what) { if (!ok) throw std::runtime_error(what); }
struct Rig {
    LogicalInput input;
    Commands out;
    std::int64_t now = 1000;
    explicit Rig(Screen screen) { input.setScreen(screen, out); out.clear(); }
    Commands take() { auto result = out; out.clear(); return result; }
    Commands press(Button b, unsigned source = 1) { input.press(b, source, now, out); return take(); }
    Commands release(Button b, unsigned source = 1) { input.release(b, source, now, out); return take(); }
    Commands wait(std::int64_t ms) { now += ms; input.tick(now, out); return take(); }
};
}

int main() {
    try {
        { // select without a modifier
            Rig r(Screen::Select);
            require(r.press(Button::K1) == Commands{{Action::SelectKey, 1}}, "key 1");
            require(r.press(Button::K2) == Commands{{Action::FolderClose}}, "key 2 closes");
            require(r.press(Button::K6) == Commands{{Action::ReplaySlot}}, "key 6 replay slot");
            require(r.press(Button::ScratchA) == Commands{{Action::MoveStart, 1}}, "scratch A moves down");
            require(r.release(Button::ScratchA) == Commands{{Action::MoveStop, 1}}, "scratch release stops");
            require(r.press(Button::Up).empty(), "arrows are the list's own without a modifier");
        }
        { // START and SELECT layers, and the panels
            Rig r(Screen::Select);
            require(r.press(Button::Start) == Commands{{Action::Panel, 1}}, "start panel");
            require(r.press(Button::K1) == Commands{{Action::LaneOption1, 1}}, "start + 1");
            require(r.press(Button::K3) == Commands{{Action::Gauge, 1}}, "start + 3");
            require(r.press(Button::K6) == Commands{{Action::LaneOption2, -1}}, "start + 6");
            require(r.press(Button::ScratchB) == Commands{{Action::Target, 1}}, "start + scratch target");
            require(r.wait(299).empty(), "no repeat before 300 ms");
            require(r.wait(1) == Commands{{Action::Target, 1}}, "repeat at 300 ms");
            require(r.wait(50) == Commands{{Action::Target, 1}}, "then every 50 ms");
            require(r.release(Button::Start) == Commands{{Action::Panel, 0}}, "panel closes");
            require(r.wait(500).empty(), "releasing START stops the repeat");
            r.release(Button::K1);
            require(r.press(Button::Select) == Commands{{Action::Panel, 2}}, "select panel");
            require(r.press(Button::K1) == Commands{{Action::Assist, 1}}, "SELECT + 1: assist option");
            r.release(Button::K1);
            require(r.press(Button::Start) == Commands{{Action::Panel, 3}}, "both panel");
            require(r.press(Button::K1) == Commands{{Action::Bga}}, "both + 1");
            require(r.press(Button::K7) == Commands{{Action::NoteTiming, 1}}, "both + 7");
            require(r.wait(5000) == Commands{{Action::NoteTiming, 1}}, "a late tick repeats once, and select never stops");
        }
        { // key repeat and two keys for one button
            Rig r(Screen::Select);
            require(r.press(Button::K1, 1).size() == 1, "first press");
            require(r.press(Button::K1, 1).empty(), "auto-repeat ignored");
            require(r.press(Button::K1, 2).empty(), "second source of a held button");
            r.release(Button::K1, 1);
            require(r.input.held(Button::K1), "still held by the other source");
            r.release(Button::K1, 2);
            require(!r.input.held(Button::K1), "released");
        }
        { // play: hi-speed, cover, double press, long hold
            Rig r(Screen::Play);
            require(r.press(Button::K1).empty(), "lanes alone do nothing here");
            r.release(Button::K1);
            require(r.press(Button::Start).empty(), "start press");
            require(r.press(Button::K1) == Commands{{Action::HiSpeed, -1}}, "odd key slows");
            require(r.press(Button::K2) == Commands{{Action::HiSpeed, 1}}, "even key speeds up");
            require(r.press(Button::ScratchA) == Commands{{Action::Cover, 1}}, "start + scratch");
            r.release(Button::ScratchA);
            r.release(Button::Start);
            r.now += 200;
            require(r.press(Button::Start) == Commands{{Action::CoverToggle}}, "double press");
            r.release(Button::Start);
            r.now += 100;
            require(r.press(Button::Start).empty(), "the third press starts over");
            require(r.press(Button::Select).empty(), "both down");
            require(r.wait(999).empty(), "not yet");
            require(r.wait(1) == Commands{{Action::Stop}}, "held a second");
            require(r.wait(2000).empty(), "once");
        }
        { // letting go early cancels the stop
            Rig r(Screen::Play);
            r.press(Button::Start); r.press(Button::Select);
            r.wait(500); r.release(Button::Select);
            require(r.wait(1000).empty(), "released before a second");
        }
        { // carried buttons: modifiers still count, nothing fires
            Rig r(Screen::Select);
            r.press(Button::Start); r.press(Button::Select);
            r.input.setScreen(Screen::Play, r.out); r.take();
            require(r.wait(3000).empty(), "a carried chord does not stop the play");
            r.release(Button::Select);
            require(r.press(Button::K2) == Commands{{Action::HiSpeed, 1}}, "carried START still modifies");
            r.input.setScreen(Screen::PlayEnding, r.out); r.take();
            require(r.input.held(Button::K2), "carried key stays held");
            require(r.press(Button::K2).empty(), "and makes no new press");
        }
        { // after the last note, the ending, decide, result
            Rig r(Screen::PlayAfterLastNote);
            require(r.press(Button::Select) == Commands{{Action::Finish}}, "finish");
            Rig e(Screen::PlayEnding);
            require(e.press(Button::Start) == Commands{{Action::RetryNew}}, "retry new");
            require(e.press(Button::Select).empty(), "not with both");
            Rig d(Screen::Decide);
            require(d.press(Button::K3) == Commands{{Action::DecideSkip}}, "decide skip");
            require(d.press(Button::K2).empty(), "key 2 does not skip");
            d.press(Button::Start);
            require(d.press(Button::Select) == Commands{{Action::DecideCancel}}, "decide cancel");
            Rig s(Screen::Result);
            require(s.press(Button::K5) == Commands{{Action::ResultOk, 5}}, "result ok");
            require(s.press(Button::K6).empty(), "key 6 is the graph");
        }
        { // practice
            Rig r(Screen::Practice);
            require(r.press(Button::ScratchA) == Commands{{Action::PracticeCursor, 1}}, "cursor");
            r.release(Button::ScratchA);
            r.press(Button::K2);
            require(r.press(Button::ScratchB) == Commands{{Action::PracticeValue, 1}}, "value dial");
            require(r.press(Button::K1) == Commands{{Action::PracticeStart}}, "start");
            r.press(Button::Start); r.press(Button::Select);
            const auto late = r.wait(1000);
            require(!late.empty() && late.front() == Command{Action::PracticeBack}, "hold back");
        }
        { // focus loss releases everything
            Rig r(Screen::Select);
            r.press(Button::ScratchA); r.press(Button::Start);
            r.input.releaseAll(r.out);
            require(r.take() == Commands{{Action::Panel, 0}}, "panel closed");
            require(!r.input.modifierHeld() && !r.input.pending(), "nothing left");
        }
        std::puts("LogicalInput tests passed");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "LogicalInput test failed: %s\n", e.what());
        return 1;
    }
}
