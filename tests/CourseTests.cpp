// Courses: header parsing (the shape published tables use), constraints, finding charts, the run state
// machine, trophies and the course record.
#include "Course.h"
#include "LongNoteHold.h"
#include "DifficultyTable.h"

#include <filesystem>
#include <iostream>
#include <string>

namespace {

int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { ++failures; std::cerr << "FAIL: " << what << "\n"; }
}

const std::wstring md5a(32, L'a'), md5b(32, L'b'), md5c(32, L'c'), md5d(32, L'd');

const wchar_t* headerJson = LR"({
  "name": "Test Table", "symbol": "st", "data_url": "score.json", "level_order": ["1", "2"],
  "course": [[
    {"name": "TEST 1st DAN", "constraint": ["grade_mirror", "gauge_lr2", "ln"],
     "trophy": [{"name": "bronzemedal", "missrate": 7.5, "scorerate": 0.0},
                {"name": "silvermedal", "missrate": 5.0, "scorerate": 70.0},
                {"name": "goldmedal", "missrate": 2.5, "scorerate": 85.0}],
     "md5": ["AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",
             "cccccccccccccccccccccccccccccccc", "dddddddddddddddddddddddddddddddd"]},
    {"name": "BROKEN", "md5": ["aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "not a hash"]},
    {"name": "FREE", "md5": ["aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"], "constraint": ["no_speed", "no_good"]}
  ], [
    {"name": "SECOND GROUP", "constraint": ["grade"], "md5": ["bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"]}
  ]]
})";

bms::course::Course sampleCourse() {
    bms::table::Table table;
    check(bms::table::parseHeader(headerJson, table), "the header parses");
    return table.courses.empty() ? bms::course::Course{} : table.courses.front();
}

void parsing() {
    using namespace bms::course;
    bms::table::Table table;
    bms::table::parseHeader(headerJson, table);
    check(table.courses.size() == 3, "arrays of arrays flatten; the course with a bad hash is dropped");
    const auto course = sampleCourse();
    check(course.name == L"TEST 1st DAN" && course.stages.size() == 4, "name and four stages");
    check(course.stages[0].md5 == md5a, "hashes are lower-cased");
    check(course.trophies.size() == 3 && course.trophies[2].name == L"goldmedal" && course.trophies[2].scoreRate == 85.0, "trophies");
    check(table.courses[1].name == L"FREE" && table.courses[2].name == L"SECOND GROUP", "order across the groups is kept");
    check(parseCourses(bms::JsonValue{}).empty(), "no course list is no courses");
}

void constraints() {
    using namespace bms::course;
    const auto grade = constraintsOf(sampleCourse());
    check(grade.grade && grade.laneRule == LaneRule::Mirror, "grade_mirror");
    check(grade.unsupported.empty() && grade.lnOverride == 1, "course forces LN");
    check(restrictLaneOption(grade, 0) == 0 && restrictLaneOption(grade, 1) == 1 && restrictLaneOption(grade, 2) == 0 &&
          restrictLaneOption(grade, 3) == 0 && restrictLaneOption(grade, 5) == 0, "mirror course: OFF and MIRROR only");
    bms::table::Table table;
    bms::table::parseHeader(headerJson, table);
    const auto freeCourse = constraintsOf(table.courses[1]);
    check(!freeCourse.grade && freeCourse.noSpeed && freeCourse.unsupported.empty() && freeCourse.judgeLimit==1 &&
          restrictLaneOption(freeCourse, 4) == 4, "no constraint on lanes leaves the option alone");
    Course extra;
    extra.constraint={L"gauge_9k",L"hcn",L"no_great",L"gauge_24k"};
    const auto limits=constraintsOf(extra);
    check(limits.gaugeKeys==9&&limits.lnOverride==3&&limits.judgeLimit==2&&
          limits.unsupported==std::vector<std::wstring>{L"gauge_24k"},"course constraint isolation");
    Constraints random; random.laneRule = LaneRule::Random;
    check(restrictLaneOption(random, 2) == 2 && restrictLaneOption(random, 3) == 0, "random course: up to RANDOM");
}

void library() {
    using namespace bms::course;
    LibraryIndex index;
    index.add(7, md5a, L"", false);
    index.add(8, md5a, L"", true);     // a playable copy wins over a hidden one
    index.add(9, md5b, std::wstring(64, L'f'), true);
    index.add(3, md5c, L"", true);
    const auto course = sampleCourse();
    const auto resolved = resolve(course, index);
    check(resolved == std::vector<int>{8, 9, 3, -1} && ownedStages(resolved) == 3, "charts found by hash, the missing one is -1");
    Stage bySha; bySha.sha256 = std::wstring(64, L'f');
    check(index.find(bySha) == 9, "SHA-256 matches too");
}

bms::course::StageResult stage(int ex, double gauge, bool depleted = false, bool abandoned = false, bool clear = true) {
    bms::course::StageResult result;
    result.exScore = ex; result.noteCount = 100; result.missCount = 2; result.judgements = {90, 5, 2, 1, 2};
    result.gauge = gauge; result.depleted = depleted; result.abandoned = abandoned; result.clearConditionMet = clear;
    return result;
}

void run() {
    using namespace bms::course;
    const auto course = sampleCourse();
    Run run;
    check(!run.start(course, {1, 2, 3}), "a course needs a chart for every stage");
    check(!run.start(course, {1, 2, 3, -1}), "and none missing");
    check(!run.active(), "a refused start leaves nothing running");
    check(run.start(course, {10, 11, 12, 13}) && run.running() && run.chartIndex() == 10 && run.stage() == 0, "starts on the first chart");
    check(!run.finalStage() && run.stageCount() == 4, "four stages");

    run.stageFinished(stage(150, 72.5));
    check(run.state() == State::Between && run.continues() && run.carriedGauge() == 72.5, "a passed stage waits for the next and carries the gauge");
    check(run.advance() == 11 && run.state() == State::Playing && run.stage() == 1, "advance moves to the next chart");
    check(run.advance() == -1, "advance only works between stages");
    run.stageFinished(stage(160, 60));
    run.advance();
    run.stageFinished(stage(170, 55));
    check(run.advance() == 13 && run.finalStage(), "last stage");
    run.stageFinished(stage(180, 83, false, false, true));
    check(run.state() == State::Cleared && !run.continues() && !run.running(), "the last stage on the clear line clears the course");
    check(run.totals().exScore == 660 && run.totals().noteCount == 400 && run.totals().missCount == 8 && run.totals().judgements[0] == 360,
          "totals add up");
    check(run.totals().exRate() == 660 * 100.0 / 800.0 && run.totals().missRate() == 2.0, "rates");
    check(earnedTrophy(course, run.totals()) == 1, "miss 2.0% and EX 82.5%: silver (gold needs 85%)");

    Run emptied;
    emptied.start(course, {1, 2, 3, 4});
    emptied.stageFinished(stage(100, 0, true));
    check(emptied.state() == State::Failed && !emptied.continues() && !emptied.aborted() && emptied.failedStage() == 0, "an empty gauge ends the course");
    check(emptied.advance() == -1, "no stage after a failure");

    Run quit;
    quit.start(course, {1, 2, 3, 4});
    quit.stageFinished(stage(100, 90));
    quit.advance();
    quit.stageFinished(stage(10, 50, false, true));
    check(quit.state() == State::Failed && quit.aborted() && quit.failedStage() == 1, "quitting a stage fails the course");

    Run lastShort;
    lastShort.start(course, {1, 2, 3, 4});
    for (int i = 0; i < 3; ++i) { lastShort.stageFinished(stage(100, 50)); lastShort.advance(); }
    lastShort.stageFinished(stage(100, 70, false, false, false));
    check(lastShort.state() == State::Failed && !lastShort.aborted(), "the last stage under the clear line fails it");

    Run left;
    left.start(course, {1, 2, 3, 4});
    left.stageFinished(stage(100, 90));
    left.abort();
    check(left.state() == State::Failed && left.aborted(), "leaving between stages ends the course");
    left.reset();
    check(!left.active(), "reset");
}

void trophies() {
    using namespace bms::course;
    const auto course = sampleCourse();
    Totals totals; totals.noteCount = 1000;
    totals.exScore = 1800; totals.missCount = 20;          // 90%, 2% miss
    check(earnedTrophy(course, totals) == 2, "gold");
    totals.missCount = 40;                                   // 4% miss: silver's 5% limit, not gold's 2.5%
    check(earnedTrophy(course, totals) == 1, "silver");
    totals.exScore = 1000; totals.missCount = 70;            // 50%, 7% miss
    check(earnedTrophy(course, totals) == 0, "bronze");
    totals.missCount = 90;
    check(earnedTrophy(course, totals) == -1, "too many misses earns none");
    check(trophyLabel(course.trophies[2]) == L"GOLD" && trophyLabel(Trophy{L"special", 0, 0}) == L"SPECIAL", "labels");
}

void records() {
    using namespace bms::course;
    const auto course = sampleCourse();
    const auto key = recordKey(course);
    check(key.size() == 16, "key is 16 hex digits");
    auto renamed = course; renamed.name = L"Renamed";
    check(recordKey(renamed) == key, "the name is not part of the key");
    auto reordered = course; std::swap(reordered.stages[0], reordered.stages[1]);
    check(recordKey(reordered) != key, "the stage order is");
    auto constrained = course; constrained.constraint.push_back(L"no_speed");
    check(recordKey(constrained) != key, "so are the constraints");
    auto shuffled = course; std::reverse(shuffled.constraint.begin(), shuffled.constraint.end());
    check(recordKey(shuffled) == key, "constraint order is not");

    Record record;
    Run cleared; cleared.start(course, {1, 2, 3, 4});
    for (int i = 0; i < 4; ++i) { cleared.stageFinished(stage(170, 85)); if (i < 3) cleared.advance(); }
    check(cleared.state() == State::Cleared, "setup: a cleared run");
    check(applyRun(record, cleared) && record.played == 1 && record.cleared == 1 && record.bestEx == 680 && record.bestTrophy == 2, "a clear sets the record");
    check(!applyRun(record, cleared) && record.played == 2 && record.cleared == 2, "the same clear again improves nothing");

    Run failed; failed.start(course, {1, 2, 3, 4});
    failed.stageFinished(stage(50, 0, true));
    check(!applyRun(record, failed) && record.played == 3 && record.cleared == 2 && record.bestEx == 680, "a failure counts as a play only");
    Run neverPlayed; neverPlayed.start(course, {1, 2, 3, 4}); neverPlayed.abort();
    check(!applyRun(record, neverPlayed) && record.played == 3, "a run that never finished a stage is not a play");

    const auto file = std::filesystem::temp_directory_path() / L"soluthm-course-test.ini";
    std::filesystem::remove(file);
    check(loadRecord(file, key) == Record{}, "no file, an empty record");
    check(saveRecord(file, key, record) && loadRecord(file, key) == record, "saved and read back");
    Record other; other.played = 1;
    saveRecord(file, L"ffffffffffffffff", other);
    check(loadRecord(file, key) == record && loadRecord(file, L"ffffffffffffffff") == other, "records are per course");
    std::filesystem::remove(file);
}

} // namespace

int main() {
    wchar_t path[32768]{};
    const auto length=GetEnvironmentVariableW(L"SOLUTHM_TEST_CN_PATH",path,32768);
    if(length>0&&length<32768){
        const auto chart=bms::BmsParser().parse(path).chart;
        int tested=0;
        for(const auto& note:chart.notes)if(note.lane==0&&note.longNote()&&note.mode==bms::LongNoteMode::CN){
            LongNoteHold hold;
            const double end=note.timeSeconds+note.lengthSeconds;
            hold.start(0,end,note.timeSeconds,note.mode,TimingJudgement::PGreat,1);
            check(hold.reversed(2)&&hold.reverse(end,.08)==HoldResult::PGreat,"parsed BSS tail");
            ++tested;
        }
        check(tested>0,"CN fixture has a scratch");
        std::cout<<"Parsed BSS tails: "<<tested<<"\n";
    }
    parsing();
    constraints();
    library();
    run();
    trophies();
    records();
    if (failures == 0) std::cout << "BmsCourseTests passed\n";
    return failures == 0 ? 0 : 1;
}
