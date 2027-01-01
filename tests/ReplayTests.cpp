// The replay file format, recorder, cursor, per-chart store and the parser seeds a replay relies on.
#include "Replay.h"
#include "PlayOutcome.h"
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <thread>

namespace {
unsigned checks = 0;
void require(bool condition, const char* message) { ++checks; if (!condition) throw std::runtime_error(message); }

bms::ReplayData sample() {
    bms::ReplayData data;
    data.chartKey = L"c:\\곡\\譜面 test.bms";
    data.layout = std::numeric_limits<std::uint64_t>::max() - 3;
    data.controlSeed = 11; data.optionSeed = 12; data.laneSeed = std::numeric_limits<std::uint64_t>::max();
    data.laneOption = 2; data.laneOption2P = 5; data.gaugeMode = 1; data.judgementProfile = 2;
    data.exScore = 321; data.maxCombo = 45; data.cleared = true; data.missCount = 12;
    data.judgements = {150, 21, 3, 2, 1};
    data.savedAt = 1'800'000'000;
    data.events = {
        {bms::ReplayAction::Press, 1, 0.1, 0.1 - 0.007},
        {bms::ReplayAction::Tick, 0, 1.0 / 3, 1.0 / 7},
        {bms::ReplayAction::Release, 15, 12.5, -0.000001},
        {bms::ReplayAction::Lift, 3, 12.5, 12.5},
        {bms::ReplayAction::Quit, 0, 1e5, 1e5}};
    return data;
}

std::string replaced(std::string text, const std::string& from, const std::string& to) {
    const auto at = text.find(from);
    if (at == std::string::npos) throw std::runtime_error("test text not found: " + from);
    return text.replace(at, from.size(), to);
}

void format() {
    auto data = sample();
    data.lr2Judgement = true;
    data.sRandomCorrection = 1;
    data.events.insert(data.events.begin(), {bms::ReplayAction::LaneOffset, 7, -10, -12});
    const auto text = bms::serializeReplay(data);
    const auto read = bms::parseReplay(text);
    require(read && *read == data, "a replay does not read back exactly");
    const auto legacy = bms::parseReplay(replaced(text, "sRandomCorrection=1\n", ""));
    require(legacy && !legacy->sRandomCorrection, "legacy S-RANDOM layout changed");
    const auto old = bms::parseReplay(replaced(text, "lr2Judgement=1\n", ""));
    require(old && !old->lr2Judgement, "old replays must keep the original judgement rules");
    require(!bms::parseReplay(""), "empty file accepted");
    require(!bms::parseReplay(text.substr(0, text.size() - 4)), "file without its end accepted");
    require(!bms::parseReplay(text.substr(0, text.size() / 2)), "truncated file accepted");
    require(!bms::parseReplay(replaced(text, "SMREPLAY 1", "SMREPLAY 2")), "unknown version accepted");
    require(!bms::parseReplay(replaced(text, "P 1 ", "X 1 ")), "unknown action accepted");
    require(!bms::parseReplay(replaced(text, "P 1 ", "P 26 ")), "lane out of range accepted");
    require(!bms::parseReplay(replaced(text, "P 1 0.1 ", "P 1 nan ")), "non-finite time accepted");
    require(!bms::parseReplay(replaced(text, "events=6", "events=7")), "wrong event count accepted");
    require(!bms::parseReplay(replaced(text, "events=6", "events=999999999")), "huge event count accepted");
    require(!bms::parseReplay(replaced(text, "laneSeed=", "laneSeedX=")), "missing field accepted");
    require(!bms::parseReplay(replaced(text, "exScore=321", "exScore=many")), "unreadable number accepted");
}

void adaptive() {
    auto data = sample();
    const auto plain = bms::serializeReplay(data);
    require(plain.find("adaptive") == std::string::npos, "a replay without the option names it");
    require(!bms::parseReplay(plain)->adaptive, "an older replay got adaptive lanes");
    data.laneOption = static_cast<int>(bms::LaneOption::Adaptive);
    data.adaptive = bms::AdaptiveLanes{1, 2, 70, {"BCDZ", "", "H"}};
    const auto text = bms::serializeReplay(data);
    const auto read = bms::parseReplay(text);
    require(read && *read == data, "adaptive lanes do not read back exactly");
    require(!bms::parseReplay(replaced(text, "adaptiveNotes=BCDZ", "adaptiveNotes=BC~Z")), "a lane that is none was accepted");
    require(!bms::parseReplay(replaced(text, "adaptiveMines=H\n", "")), "adaptive lanes without the mines were accepted");
    require(!bms::parseReplay(replaced(text, "adaptive=1 2 70", "adaptive=1 2")), "an incomplete adaptive line was accepted");
    data.adaptive->lanes.notes.assign(200'000, 'C');
    const auto large = bms::parseReplay(bms::serializeReplay(data));
    require(large && *large == data, "the lanes of a large chart do not read back");
}

void recorder() {
    bms::ReplayRecorder recorder;
    recorder.add({bms::ReplayAction::Press, 1, 1, 1});
    require(recorder.events().empty(), "an idle recorder recorded");
    recorder.reset(true);
    auto mark = recorder.addTick(1, 1);
    recorder.dropTick(mark);
    require(recorder.events().empty(), "an idle tick was kept");
    mark = recorder.addTick(2, 2);
    require(recorder.events().size() == 1, "a tick was not added before judging");
    recorder.add({bms::ReplayAction::Press, 1, 2, 2});
    recorder.dropTick(mark);
    require(recorder.events().size() == 2, "a tick followed by another step was dropped");
    recorder.reset(false);
    require(recorder.events().empty() && !recorder.active(), "reset kept steps");
    recorder.dropTick(recorder.addTick(3, 3));
    require(recorder.events().empty(), "a stopped recorder recorded a tick");
}

void cursor() {
    auto data = std::make_shared<bms::ReplayData>();
    data->events = {{bms::ReplayAction::Press, 1, 1.0, 1.0}, {bms::ReplayAction::Release, 1, 3.0, 3.0},
                    {bms::ReplayAction::Press, 2, 2.9, 2.9}, {bms::ReplayAction::Release, 2, 4.0, 4.0}};
    bms::ReplayCursor cursor;
    cursor.reset(data);
    std::vector<double> seen;
    const auto collect = [&](const bms::ReplayEvent& event) { seen.push_back(event.playhead); return true; };
    cursor.due(0.5, collect);
    require(seen.empty(), "a step ran early");
    cursor.due(2.95, collect);
    require(seen == std::vector<double>{1.0}, "recorded order was not kept");
    cursor.due(3.0, collect);
    require(seen == std::vector<double>({1.0, 3.0, 2.9}), "due steps did not run in order");
    cursor.due(10, [&](const bms::ReplayEvent&) { cursor.clear(); return true; });
    require(cursor.finished(), "clearing inside a step did not stop the replay");
    cursor.reset(data);
    unsigned count = 0;
    cursor.due(10, [&](const bms::ReplayEvent&) { ++count; return false; });
    require(count == 1 && !cursor.finished(), "a handler could not stop the replay");
}

void fingerprint() {
    bms::Chart chart;
    chart.mode = bms::ChartMode::SevenKey;
    bms::Note note; note.lane = 1; note.timeSeconds = 1; chart.notes.push_back(note);
    chart.mines.push_back({2, 1.5, 3});
    const auto base = bms::replayLayoutFingerprint(chart);
    auto changed = chart; changed.notes[0].lane = 2;
    require(bms::replayLayoutFingerprint(changed) != base, "lane change kept the fingerprint");
    changed = chart; changed.notes[0].timeSeconds = 1.001;
    require(bms::replayLayoutFingerprint(changed) != base, "time change kept the fingerprint");
    changed = chart; changed.mines[0].lane = 3;
    require(bms::replayLayoutFingerprint(changed) != base, "mine change kept the fingerprint");
    changed = chart; changed.title = L"other"; changed.notes[0].timeSeconds += 1e-9;
    require(bms::replayLayoutFingerprint(changed) == base, "a change that is not played changed the fingerprint");
}

void store(const std::filesystem::path& folder) {
    std::filesystem::remove_all(folder);
    bms::ReplayStore store;
    require(!store.saveFinished(sample()) && !store.exists(L"x"), "a store without a folder saved");
    store.setDirectory(folder);
    auto data = sample();
    data.cleared = false;
    require(!store.exists(data.chartKey) && !store.load(data.chartKey, bms::ReplaySlot::Best), "an empty store has a replay");
    require(store.saveFinished(data), "save failed");
    require(store.exists(data.chartKey), "the store did not notice its new replay");
    const auto first = data;
    require(store.load(data.chartKey, bms::ReplaySlot::Best) == first && store.load(data.chartKey, bms::ReplaySlot::Last) == first,
        "the first play is both best and latest");
    data.exScore = 100;
    require(store.saveFinished(data), "second save failed");
    require(store.load(data.chartKey, bms::ReplaySlot::Best)->exScore == 321, "a worse play replaced the best");
    require(store.load(data.chartKey, bms::ReplaySlot::Last)->exScore == 100, "the latest play was not kept");
    data.exScore = 321; data.cleared = true;
    store.saveFinished(data);
    require(store.load(data.chartKey, bms::ReplaySlot::Best)->cleared, "a clear did not replace an equal failed best");
    data.maxCombo = 99;
    store.saveFinished(data);
    require(store.load(data.chartKey, bms::ReplaySlot::Best)->maxCombo == 45, "an equal play replaced the best");
    data.exScore = 400;
    store.saveFinished(data);
    require(store.load(data.chartKey, bms::ReplaySlot::Best)->exScore == 400, "a better play did not replace the best");
    // The fewest-misses and longest-combo slots follow their own measure, whatever the score does.
    data.exScore = 1; data.missCount = 2; data.maxCombo = 200;
    store.saveFinished(data);
    require(store.load(data.chartKey, bms::ReplaySlot::LongestCombo)->maxCombo == 200, "a longer combo was not kept");
    data.missCount = 9; data.maxCombo = 10;
    store.saveFinished(data);
    require(store.load(data.chartKey, bms::ReplaySlot::LongestCombo)->maxCombo == 200, "a shorter combo replaced the longest");
    require(store.load(data.chartKey, bms::ReplaySlot::FewestMisses)->missCount == 2, "the fewest misses were not kept");
    require(store.availableSlots(data.chartKey) == bms::ReplaySlots{true, true, true, true}, "four slots were not filled");
    require(bms::nextReplaySlot(bms::ReplaySlot::Last, {true, true, false, true}) == bms::ReplaySlot::LongestCombo,
        "an empty slot was not skipped");
    require(bms::nextReplaySlot(bms::ReplaySlot::LongestCombo, {}) == bms::ReplaySlot::Best, "the slots did not wrap");
    // A file under another chart's name is not that chart's replay.
    std::filesystem::copy_file(store.file(data.chartKey, bms::ReplaySlot::Last), store.file(L"other", bms::ReplaySlot::Last));
    require(!store.load(L"other", bms::ReplaySlot::Last), "another chart's replay was loaded");
    { std::ofstream broken(store.file(data.chartKey, bms::ReplaySlot::Best), std::ios::binary | std::ios::trunc); broken << "broken"; }
    require(!store.load(data.chartKey, bms::ReplaySlot::Best), "a damaged file was loaded");
    data.exScore = 1;
    store.saveFinished(data);
    require(store.load(data.chartKey, bms::ReplaySlot::Best)->exScore == 1, "a damaged best was not replaced");
    for (const auto& entry : std::filesystem::directory_iterator(folder))
        require(entry.path().extension() == L".smreplay", "a temporary file was left behind");

    bms::ReplayStore display;
    const auto waitForDisplay = [&] {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (!display.pollDisplaySlots()) {
            if (std::chrono::steady_clock::now() >= deadline)
                throw std::runtime_error("display replay lookup timed out");
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };
    display.setDirectory(folder);
    display.requestDisplaySlots(data.chartKey);
    require(display.hasPendingDisplaySlots(), "display replay lookup did not start");
    waitForDisplay();
    require(display.cachedSlots(data.chartKey) == bms::ReplaySlots{true, true, true, true},
        "display replay lookup lost slots");
    display.requestDisplaySlots(L"other");
    display.setDirectory(folder / L"empty-profile");
    waitForDisplay();
    require(!display.hasCachedReplay(L"other"), "old replay lookup populated a new profile");
    display.setDirectory(folder);
    display.requestDisplaySlots(L"other");
    waitForDisplay();
    require(display.cachedSlots(L"other") == bms::ReplaySlots{false, true, false, false},
        "discarding the old replay lookup prevented a retry");
}

void seeds(const std::filesystem::path& folder) {
    std::filesystem::create_directories(folder);
    const auto path = folder / L"random.bms";
    {
        std::ofstream out(path, std::ios::trunc);
        out << "#PLAYER 1\n#TITLE random\n#BPM 120\n#WAV01 a.wav\n#OPTION 774:rnd-random\n";
        for (int measure = 1; measure <= 12; ++measure) {
            out << "#RANDOM 4\n";
            for (int branch = 1; branch <= 4; ++branch)
                out << "#IF " << branch << "\n#" << (measure < 10 ? "00" : "0") << measure << "1" << branch << ":01\n#ENDIF\n";
            out << "#ENDRANDOM\n";
        }
    }
    const auto recorded = bms::BmsParser(false, 1234).parse(path).chart;
    const auto other = bms::BmsParser(false, 98765).parse(path).chart;
    require(recorded.notes.size() == 12, "random fixture did not parse");
    require(bms::replayLayoutFingerprint(other) != bms::replayLayoutFingerprint(recorded), "different seeds gave the same chart");
    bms::BmsParser parser(false, 98765);
    parser.useSeeds(recorded.controlSeed, recorded.optionSeed);
    const auto again = parser.parse(path).chart;
    require(again.randomSelections == recorded.randomSelections &&
        bms::replayLayoutFingerprint(again) == bms::replayLayoutFingerprint(recorded), "recorded seeds did not rebuild the chart");
}
}

int wmain(int argc, wchar_t** argv) {
    try {
        const std::filesystem::path folder = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::temp_directory_path() / L"BmsReplayTests";
        format();
        adaptive();
        recorder();
        cursor();
        fingerprint();
        store(folder / L"store");
        seeds(folder / L"seeds");
        require(!bms::playSavesRecord({false, false, false, false, true}), "watching a replay saved a record");
        require(bms::playSavesRecord({}), "a normal play saved no record");
        std::cout << checks << " replay checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
