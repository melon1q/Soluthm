#pragma once
// beatoraja's control scheme over logical buttons, whatever device they come from (keyboard or
// controller). The host feeds presses and releases and the current screen; this decides what a button
// means while START / SELECT are held, and owns the double press, the long hold and the repeats.
// Pure logic: no windows, no globals, time is passed in as milliseconds.
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace bms::input {

// K1..K9 are the lanes' keys (the 2P side uses the same ones). Up / Down are the arrow keys, which
// stand in for the scratch while an option is being changed.
enum class Button : std::uint8_t { K1, K2, K3, K4, K5, K6, K7, K8, K9, ScratchA, ScratchB, Start, Select, Up, Down };
inline constexpr std::size_t buttonCount = static_cast<std::size_t>(Button::Down) + 1;
inline Button keyButton(int number) { return static_cast<Button>(static_cast<int>(Button::K1) + number - 1); } // 1..9
inline int keyNumber(Button b) { return b <= Button::K9 ? static_cast<int>(b) - static_cast<int>(Button::K1) + 1 : 0; }

// Play also covers the lead-in before the song; PlayAfterLastNote is the tail once every note is judged;
// PlayEnding is the stopped / failed animation. Other: nothing here acts (settings, loading, ...).
enum class Screen : std::uint8_t { Other, Select, Decide, Play, PlayAfterLastNote, PlayEnding, Practice, Result };

enum class Action : std::uint8_t {
    // Select, nothing held
    MoveStart, MoveStop, // value: +1 down the list, -1 up
    SelectKey,           // value: 1, 3, 5 or 7 (a song: play / practice / autoplay / replay; a folder: open)
    FolderClose, ReplaySlot,
    // Select, START / SELECT held
    Panel, // value: 0 none, 1 START, 2 SELECT, 3 both
    LaneOption1, LaneOption2, Target, DoubleOption, // value: +1 / -1
    Gauge, HiSpeedFix, Bga, AutoAdjust, NoteTiming, // NoteTiming value: +1 / -1
    // beatoraja select panels: Assist (SELECT + key, value 1-7), GaugeShift and Duration (both + 2, + 4 / 6)
    Assist, GaugeShift, Duration, // Duration value: +1 / -1
    // Play
    HiSpeed, Cover, // value: +1 / -1 (Cover: +1 covers more)
    CoverToggle, Stop, Finish, RetryNew, RetrySame,
    // Decide
    DecideSkip, DecideCancel,
    // Practice setup
    PracticeCursor, PracticeValue, // value: +1 / -1 (cursor +1 is down)
    PracticeStart, PracticeBack,
    // Result
    ResultOk, // value: the key number
};
struct Command {
    Action action;
    int value{};
    bool operator==(const Command&) const = default;
};
using Commands = std::vector<Command>;

inline constexpr std::int64_t doublePressMs = 500;
inline constexpr std::int64_t holdStopMs = 1000;
inline constexpr std::int64_t repeatDelayMs = 300;
inline constexpr std::int64_t repeatIntervalMs = 50;

class LogicalInput {
public:
    Screen screen() const { return screen_; }
    bool held(Button b) const { return state(b).sources != 0; }
    bool modifierHeld() const { return held(Button::Start) || held(Button::Select); }
    int panel() const { return (held(Button::Start) ? 1 : 0) + (held(Button::Select) ? 2 : 0); }
    // True while tick() still has something to do.
    bool pending() const {
        if (stopAt_) return true;
        for (const auto& s : buttons_) if (s.repeatAt) return true;
        return false;
    }
    // 9K's keys 8 and 9 move the cover like the scratch does.
    void setNineKeys(bool nine) { nineKeys_ = nine; }
    // Which keys raise the hi-speed with START held (bit n = key n): the black keys. The others lower it.
    static constexpr unsigned evenKeys = 0x154;
    void setFasterKeys(unsigned keys) { fasterKeys_ = keys; }

    // Buttons still down are carried to the new screen: they count as held (and as modifiers) but start
    // nothing - no press, no long hold, no double press, no repeat.
    void setScreen(Screen next, Commands& out) {
        if (next == screen_) return;
        stopMoves(out);
        screen_ = next;
        stopAt_ = 0;
        lastStartPress_ = 0;
        for (auto& s : buttons_) { s.repeatAt = 0; s.carried = s.sources != 0; }
        if (screen_ == Screen::Select) out.push_back({Action::Panel, panel()});
    }

    // source: one bit per physical key or controller input, so that two keys for one button are OR-ed
    // and key repeat is ignored.
    void press(Button b, unsigned source, std::int64_t now, Commands& out) {
        auto& s = state(b);
        const bool was = s.sources != 0;
        if (s.sources & source) return;
        s.sources |= source;
        if (was) return;
        s.carried = false;
        if (b == Button::Start || b == Button::Select) modifierPressed(b, now, out);
        else actionPressed(b, now, out);
    }
    void release(Button b, unsigned source, std::int64_t now, Commands& out) {
        auto& s = state(b);
        if (!(s.sources & source)) return;
        s.sources &= ~source;
        if (s.sources) return;
        s.repeatAt = 0;
        s.carried = false;
        if (b == Button::Start || b == Button::Select) {
            stopAt_ = 0;
            if (screen_ == Screen::Select) {
                // A held target scroll stops with START.
                for (auto& other : buttons_) other.repeatAt = 0;
                out.push_back({Action::Panel, panel()});
            }
        } else if (screen_ == Screen::Select && s.moving) {
            s.moving = false;
            out.push_back({Action::MoveStop, direction(b)});
        }
        (void)now;
    }
    // The window lost focus, or the device went away.
    void releaseAll(Commands& out) {
        stopMoves(out);
        const bool modified = modifierHeld();
        for (auto& s : buttons_) s = {};
        stopAt_ = 0;
        lastStartPress_ = 0;
        if (modified && screen_ == Screen::Select) out.push_back({Action::Panel, 0});
    }
    void releaseSources(unsigned sources, std::int64_t now, Commands& out) {
        for (std::size_t i = 0; i < buttonCount; ++i)
            for (unsigned bits = buttons_[i].sources & sources; bits; bits &= bits - 1)
                release(static_cast<Button>(i), bits & (~bits + 1), now, out);
    }
    void tick(std::int64_t now, Commands& out) {
        if (stopAt_ && now >= stopAt_) {
            stopAt_ = 0;
            out.push_back({screen_ == Screen::Practice ? Action::PracticeBack : Action::Stop});
        }
        for (auto& s : buttons_) {
            if (!s.repeatAt || now < s.repeatAt) continue;
            out.push_back(s.repeat);
            // Late ticks do not pile up repeats.
            s.repeatAt += repeatIntervalMs;
            if (s.repeatAt <= now) s.repeatAt = now + repeatIntervalMs;
        }
    }

private:
    struct State {
        unsigned sources{};
        bool carried{};
        bool moving{};
        std::int64_t repeatAt{};
        Command repeat{Action::Stop};
    };
    State& state(Button b) { return buttons_[static_cast<std::size_t>(b)]; }
    const State& state(Button b) const { return buttons_[static_cast<std::size_t>(b)]; }
    // The scratch's two directions and the arrows: +1 is down the list.
    static int direction(Button b) { return b == Button::ScratchA || b == Button::Down ? 1 : -1; }
    static bool turns(Button b) { return b == Button::ScratchA || b == Button::ScratchB; }
    static bool turnsOrArrow(Button b) { return turns(b) || b == Button::Up || b == Button::Down; }

    void stopMoves(Commands& out) {
        for (std::size_t i = 0; i < buttonCount; ++i)
            if (buttons_[i].moving) {
                buttons_[i].moving = false;
                out.push_back({Action::MoveStop, direction(static_cast<Button>(i))});
            }
    }
    void repeating(Button b, Command command, std::int64_t now, Commands& out) {
        out.push_back(command);
        state(b).repeat = command;
        state(b).repeatAt = now + repeatDelayMs;
    }
    void modifierPressed(Button b, std::int64_t now, Commands& out) {
        const bool both = held(Button::Start) && held(Button::Select);
        if (screen_ == Screen::Select) {
            stopMoves(out);
            out.push_back({Action::Panel, panel()});
            return;
        }
        if (screen_ == Screen::Play) {
            if (b == Button::Start) {
                if (lastStartPress_ && now - lastStartPress_ <= doublePressMs && !held(Button::Select)) {
                    out.push_back({Action::CoverToggle});
                    lastStartPress_ = 0;
                } else lastStartPress_ = now;
            }
            if (both) stopAt_ = now + holdStopMs;
        } else if (screen_ == Screen::PlayAfterLastNote) {
            out.push_back({Action::Finish});
        } else if (screen_ == Screen::PlayEnding) {
            if (!both) out.push_back({b == Button::Start ? Action::RetryNew : Action::RetrySame});
        } else if (screen_ == Screen::Decide) {
            if (both) out.push_back({Action::DecideCancel});
        } else if (screen_ == Screen::Practice) {
            if (both) stopAt_ = now + holdStopMs;
        }
    }
    void actionPressed(Button b, std::int64_t now, Commands& out) {
        const int key = keyNumber(b);
        const bool start = held(Button::Start), select = held(Button::Select);
        switch (screen_) {
        case Screen::Select:
            if (start && select) {
                if (key == 1) out.push_back({Action::Bga});
                else if (key == 2) out.push_back({Action::GaugeShift});
                else if (key == 3) out.push_back({Action::AutoAdjust});
                else if (key == 4 || key == 6) repeating(b, {Action::Duration, key == 6 ? 1 : -1}, now, out);
                else if (key == 5) repeating(b, {Action::NoteTiming, -1}, now, out);
                else if (key == 7) repeating(b, {Action::NoteTiming, 1}, now, out);
            } else if (start) {
                if (turnsOrArrow(b)) repeating(b, {Action::Target, direction(b) > 0 ? -1 : 1}, now, out);
                else if (key == 1 || key == 2) out.push_back({Action::LaneOption1, key == 1 ? 1 : -1});
                else if (key == 3) out.push_back({Action::Gauge, 1});
                else if (key == 4) out.push_back({Action::DoubleOption, 1}); // beatoraja's DP option key
                else if (key == 5) out.push_back({Action::HiSpeedFix, 1});
                else if (key == 6 || key == 7) out.push_back({Action::LaneOption2, key == 7 ? 1 : -1});
            } else if (select) {
                if (key >= 1 && key <= 7) out.push_back({Action::Assist, key});
            } else {
                if (turns(b)) {
                    state(b).moving = true;
                    out.push_back({Action::MoveStart, direction(b)});
                } else if (key == 2 || key == 4) out.push_back({Action::FolderClose});
                else if (key == 6) out.push_back({Action::ReplaySlot});
                else if (key == 1 || key == 3 || key == 5 || key == 7) out.push_back({Action::SelectKey, key});
            }
            break;
        case Screen::Play:
            // The arrows move the cover without START.
            if (b == Button::Up || b == Button::Down) repeating(b, {Action::Cover, b == Button::Down ? 1 : -1}, now, out);
            else if (start && turns(b)) repeating(b, {Action::Cover, b == Button::ScratchA ? 1 : -1}, now, out);
            else if (start && nineKeys_ && (key == 8 || key == 9)) repeating(b, {Action::Cover, key == 8 ? 1 : -1}, now, out);
            else if (start && !select && key) out.push_back({Action::HiSpeed, (fasterKeys_ >> key) & 1u ? 1 : -1});
            break;
        case Screen::Decide:
            if (key == 1 || key == 3 || key == 5 || key == 7) out.push_back({Action::DecideSkip});
            break;
        case Screen::Practice:
            if (key == 1) out.push_back({Action::PracticeStart});
            else if (turnsOrArrow(b)) {
                // Key 2 held turns the scratch into the value dial.
                if (turns(b) && held(Button::K2)) repeating(b, {Action::PracticeValue, b == Button::ScratchB ? 1 : -1}, now, out);
                else repeating(b, {Action::PracticeCursor, b == Button::Down || b == Button::ScratchA ? 1 : -1}, now, out);
            }
            break;
        case Screen::Result:
            if ((key >= 1 && key <= 5) || key == 7) out.push_back({Action::ResultOk, key});
            break;
        default:
            break;
        }
    }

    std::array<State, buttonCount> buttons_{};
    Screen screen_{Screen::Other};
    bool nineKeys_{};
    unsigned fasterKeys_{evenKeys};
    std::int64_t stopAt_{}, lastStartPress_{}; // 0: none
};

} // namespace bms::input
