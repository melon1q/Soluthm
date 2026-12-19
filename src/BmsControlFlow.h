#pragma once
#include <algorithm>
#include <cstdint>
#include <cwctype>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace bms {
// One #RANDOM or #SWITCH of a chart file, in file order; those inside branches not taken are listed too, so
// a block keeps its place in the list whatever the others select.
struct RandomBranch {
    bool isSwitch{};
    bool fixed{};                            // #SETRANDOM / #SETSWITCH: always the same branch
    int choices{}, selected{};               // selected is 0 when the block was not reached
    int firstMeasure = -1;                   // first measure with data inside its #IF / #CASE parts, taken or not
};

// Control flow is evaluated before any asset/timing declaration is collected.
// One seed per session/chart keeps scanning, previews and reloads on the same branch.
class BmsControlFlow {
    struct Random { int value{}; bool enabled{}; int branch = -1; };
    struct Block {
        bool isSwitch{}, parent{}, active{}, matched{}, skipped{}, sawElse{};
        int selection{};
        int branch = -1;
    };
    std::vector<Random> randoms_;
    std::vector<Block> blocks_;
    std::mt19937_64 rng_;
    std::vector<int> choices_;
    static constexpr std::size_t maxListedBranches = 4096;
    int list(bool isSwitch, bool fixed, int n) {
        if (branches.size() >= maxListedBranches) return -1;
        branches.push_back({isSwitch, fixed, n});
        return static_cast<int>(branches.size()) - 1;
    }
    // Always draws, so a chosen branch does not shift what later blocks draw.
    int draw(int n, bool fixed, int branch) {
        int selected = fixed ? n : std::uniform_int_distribution<int>(1, n)(rng_);
        if (branch >= 0) {
            const auto at = static_cast<std::size_t>(branch);
            if (!fixed && at < choices_.size() && choices_[at] >= 1 && choices_[at] <= n) selected = choices_[at];
            branches[at].selected = selected;
        }
        return selected;
    }
    static bool number(const std::wstring& text, int& n) {
        try { size_t used{}; n = std::stoi(text, &used); return used == text.size(); }
        catch (...) { return false; }
    }
public:
    std::vector<int> selections;
    std::vector<RandomBranch> branches;
    // choices: the branch to take for each entry of `branches`, by position; 0 or a missing one is drawn.
    explicit BmsControlFlow(uint64_t seed, std::vector<int> choices = {}) : rng_(seed), choices_(std::move(choices)) {}
    // A data line of this measure was read, whether or not its branch is taken.
    void noteMeasure(int measure) {
        for (const auto& block : blocks_) {
            if (block.branch < 0) continue;
            int& first = branches[static_cast<std::size_t>(block.branch)].firstMeasure;
            if (first < 0 || measure < first) first = measure;
        }
    }
    bool active() const { return blocks_.empty() || blocks_.back().active; }
    bool consume(const std::wstring& key, const std::wstring& value, std::vector<std::wstring>& errors) {
        int n{};
        const auto error = [&] { errors.push_back(L"잘못된 조건문: #" + key + L" " + value); };
        if (key == L"random" || key == L"setrandom") {
            if (!number(value, n) || n <= 0) { error(); n = 1; }
            const bool enabled = active();
            const bool fixed = key == L"setrandom";
            const int branch = list(false, fixed, n);
            const int selected = enabled ? draw(n, fixed, branch) : 0;
            randoms_.push_back({selected, enabled, branch});
            if (enabled) selections.push_back(selected);
        } else if (key == L"endrandom") {
            if (randoms_.empty()) error(); else randoms_.pop_back();
        } else if (key == L"if") {
            if (!number(value, n) || randoms_.empty()) error();
            const bool parent = active();
            const bool match = !randoms_.empty() && randoms_.back().enabled && randoms_.back().value == n;
            blocks_.push_back({false, parent, parent && match, match, false, false, 0, randoms_.empty() ? -1 : randoms_.back().branch});
        } else if (key == L"elseif" || key == L"else") {
            if (blocks_.empty() || blocks_.back().isSwitch || blocks_.back().sawElse) { error(); return true; }
            auto& b = blocks_.back();
            bool match = !b.matched;
            if (key == L"elseif") {
                if (!number(value, n) || randoms_.empty()) { error(); match = false; }
                else match = match && randoms_.back().value == n;
            } else b.sawElse = true;
            b.active = b.parent && match; b.matched |= match;
        } else if (key == L"endif") {
            if (blocks_.empty() || blocks_.back().isSwitch) error(); else blocks_.pop_back();
        } else if (key == L"switch" || key == L"setswitch") {
            if (!number(value, n) || n <= 0) { error(); n = 1; }
            const bool parent = active();
            const bool fixed = key == L"setswitch";
            const int branch = list(true, fixed, n);
            const int selected = parent ? draw(n, fixed, branch) : 0;
            blocks_.push_back({true, parent, false, false, false, false, selected, branch});
            if (parent) selections.push_back(selected);
        } else if (key == L"case" || key == L"def" || key == L"skip") {
            if (blocks_.empty() || !blocks_.back().isSwitch) { error(); return true; }
            auto& b = blocks_.back();
            if (key == L"skip") { if (b.active) b.skipped = true; b.active = false; }
            else {
                bool match = key == L"def" ? !b.matched : number(value, n) && n == b.selection;
                b.matched |= match;
                b.active = b.parent && !b.skipped && b.matched; // CASE fallthrough is deliberate.
            }
        } else if (key == L"endsw" || key == L"endswitch") {
            if (blocks_.empty() || !blocks_.back().isSwitch) error(); else blocks_.pop_back();
        } else return false;
        return true;
    }
    void finish(std::vector<std::wstring>& errors) const {
        if (!blocks_.empty()) errors.push_back(L"닫히지 않은 #IF 또는 #SWITCH 블록이 있습니다.");
        // ENDRANDOM is optional in widely distributed legacy charts.
    }
};
} // namespace bms
