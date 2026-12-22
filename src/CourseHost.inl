// Courses in the host (model, parser and record: Course.h). A course is a difficulty table's course entry:
// it is listed under the table beside its levels, Enter starts its first chart, and each stage's result
// leads on to the next stage with the gauge carried over. The last result, or the first failed stage,
// returns to the song list with the whole run's result in the status line.
// Included from Main.cpp after DifficultyTableHost.inl.
constexpr UINT WM_COURSE_NEXT = WM_APP + 111;
constexpr int courseRowBase = -3000000; // list IDs below the level rows (tableRowBase, levelRowBase)
constexpr int courseFolderBase = -5000000; // the root folders COURSE (this ID) and the class courses (one below)
constexpr int courseCodeStride = 1000;     // a course row's ID holds its table and its place in the table's list
int gCourseFolder = -1;                    // select screen: inside COURSE (0) or the class courses (1), or -1

int courseRowId(int table, int index) { return courseRowBase - (table * courseCodeStride + index); }

std::wstring gCourseStatus; // set when a run ends, shown once the song list is back
bool gCourseResultShown{};  // the course result screen has taken over from the last stage's result

std::filesystem::path courseRecordFile() {
    return (gSettingsFile.empty() ? executableFolder() : gSettingsFile.parent_path()) / L"course-records.ini";
}

const bms::course::Course* tableCourse(int table, int index) {
    if (table < 0 || table >= static_cast<int>(gTables.size()) || index < 0 || index >= courseCodeStride) return nullptr;
    const auto& courses = gTables[static_cast<size_t>(table)].table.courses;
    return index < static_cast<int>(courses.size()) ? &courses[static_cast<size_t>(index)] : nullptr;
}

// What the root folder lists: COURSE has every course of the registered tables, the class courses
// (a "grade" constraint: the dan certifications) the ones a class constraint marks.
bool courseInFolder(int folder, const bms::course::Course& course) {
    return folder == 0 || bms::course::constraintsOf(course).grade;
}
struct CourseEntry { int table{}, index{}; const bms::course::Course* course{}; };
std::vector<CourseEntry> courseFolderEntries(int folder) {
    std::vector<CourseEntry> out;
    for (int t = 0; t < static_cast<int>(gTables.size()); ++t) {
        const auto& courses = gTables[static_cast<size_t>(t)].table.courses;
        for (int i = 0; i < static_cast<int>(courses.size()) && i < courseCodeStride; ++i)
            if (courseInFolder(folder, courses[static_cast<size_t>(i)])) out.push_back({t, i, &courses[static_cast<size_t>(i)]});
    }
    return out;
}
std::wstring courseFolderLabel(int folder) {
    return std::wstring(folder == 0 ? L"COURSE" : L"단위인정") + L"  (" + std::to_wstring(courseFolderEntries(folder).size()) + L")";
}
std::wstring courseFolderLocationText() {
    return std::wstring(L"코스: ") + (gCourseFolder == 0 ? L"COURSE" : L"단위인정");
}

// "[COURSE] name  (owned/total)", with CLEAR once the course has been cleared.
std::wstring courseRowLabel(const bms::course::Course& course, const std::wstring& tableName = L"") {
    const auto resolved = bms::course::resolve(course, gCourseLibrary);
    std::wstring text = (tableName.empty() ? std::wstring(L"[COURSE] ") : L"[" + tableName + L"] ") + course.name + L"  (" + std::to_wstring(bms::course::ownedStages(resolved)) + L"/" + std::to_wstring(resolved.size()) + L")";
    if (bms::course::loadRecord(courseRecordFile(), bms::course::recordKey(course)).cleared > 0) text += L"  CLEAR";
    return text;
}

// The run's result as one status line. trophy: index into the course's trophies, or -1.
std::wstring courseSummary(const bms::course::Run& run, int trophy) {
    using bms::course::State;
    const auto& totals = run.totals();
    const auto number = [](double value, const wchar_t* format) { wchar_t buffer[32]; swprintf_s(buffer, format, value); return std::wstring(buffer); };
    const std::wstring stage = std::to_wstring(run.failedStage() + 1) + L"/" + std::to_wstring(run.stageCount());
    std::wstring text;
    if (run.state() == State::Cleared) {
        text = L"코스 클리어: " + run.course().name + L"  EX " + std::to_wstring(totals.exScore) + L" (" + number(totals.exRate(), L"%.1f") +
            L"%)  MISS " + std::to_wstring(totals.missCount) + L" (" + number(totals.missRate(), L"%.2f") + L"%)";
        if (trophy >= 0 && trophy < static_cast<int>(run.course().trophies.size()))
            text += L"  트로피 " + bms::course::trophyLabel(run.course().trophies[static_cast<size_t>(trophy)]);
    } else if (run.aborted()) {
        text = L"코스를 중단했습니다: " + run.course().name + L" (" + stage + L"번째 곡)";
    } else {
        text = L"코스 실패: " + run.course().name + L" (" + stage + L"번째 곡)";
    }
    if (!run.constraints().unsupported.empty()) {
        text += L"  [적용되지 않은 제약:";
        for (const auto& item : run.constraints().unsupported) text += L" " + item;
        text += L"]";
    }
    return text;
}

// The run is over: aborts it if it was still going, saves the course record, and leaves the summary in
// gCourseStatus. Nothing is recorded for a run that never finished a stage.
void courseFinishRun() {
    if (!gCourse.active()) return;
    gCourse.abort();
    int trophy = -1;
    if (gCourse.constraints().unsupported.empty() && gCourse.totals().noteCount > 0) {
        const auto key = bms::course::recordKey(gCourse.course());
        auto record = bms::course::loadRecord(courseRecordFile(), key);
        bms::course::applyRun(record, gCourse);
        bms::course::saveRecord(courseRecordFile(), key, record);
        if (gCourse.state() == bms::course::State::Cleared) trophy = bms::course::earnedTrophy(gCourse.course(), gCourse.totals());
    }
    gCourseStatus = courseSummary(gCourse, trophy);
    gCourse.reset();
}

// A stage ended (finishPlayback). Middle stages pass unless the gauge emptied or the player quit; only the
// last one is judged on the gauge's clear line. The outcome is what the stage's own result screen shows.
void courseStageFinished(bms::PlayOutcome& outcome) {
    if (gCourse.state() != bms::course::State::Playing) return;
    bms::course::StageResult stage;
    stage.exScore = gResultScore.exScore();
    stage.noteCount = gResultScore.noteCount();
    stage.missCount = gResultScore.missCount();
    stage.maxCombo = static_cast<int>(gFeedback.maxCombo());
    stage.points = gResultScore.value() / 5;
    stage.judgements = gResultScore.judgementCounts();
    stage.gauge = gGrooveGauge.value();
    stage.depleted = gGrooveGauge.depleted();
    stage.abandoned = gPlayAbandoned;
    stage.clearConditionMet = gGrooveGauge.clearConditionMet();
    const bool middle = !gCourse.finalStage();
    gCourse.stageFinished(stage);
    if (middle) outcome.cleared = !outcome.failed;
}

// A result is being left. True when the next stage follows it, so the caller keeps the course going;
// otherwise the run (if any) ends here.
bool courseLeaving(bool leavingResult) {
    if (!gCourse.active()) return false;
    if (leavingResult && gCourse.continues()) return true;
    courseFinishRun();
    return false;
}

// The gauge a stage after the first starts at.
void courseCarryGauge() {
    if (gCourse.running() && gCourse.stage() > 0) gGrooveGauge.carryValue(gCourse.carriedGauge());
}

// Enter on a course row (its ID's code: table * courseCodeStride + place in the table's list).
void startResolvedCourse(const bms::course::Course* course);
void startCourseByCode(int code) {
    if (gPlaying || gLoading || gShowingResult || gSettingsWindow) return;
    const auto* course = tableCourse(code / courseCodeStride, code % courseCodeStride);
    startResolvedCourse(course);
}

void startResolvedCourse(const bms::course::Course* course) {
    if (!course || course->stages.empty() || gPlaying || gLoading || gShowingResult || gSettingsWindow) return;
    const auto resolved = bms::course::resolve(*course, gCourseLibrary);
    const auto owned = bms::course::ownedStages(resolved);
    if (owned < resolved.size()) {
        setStatus(L"이 코스에 필요한 채보가 " + std::to_wstring(resolved.size() - owned) + L"개 없습니다 (" + std::to_wstring(owned) + L"/" + std::to_wstring(resolved.size()) + L").");
        return;
    }
    for (const int index : resolved) {
        const auto& chart = gCharts[static_cast<size_t>(index)];
        if (!chart.playable) { setStatus(chart.blockReason.empty() ? L"코스에 플레이할 수 없는 채보가 있습니다." : chart.blockReason); return; }
        if (!bms::gameplayModeAllowed(chart)) { setStatus(bms::gameplayModeBlockReason(chart)); return; }
    }
    const auto limits = bms::course::constraintsOf(*course);
    if (!limits.unsupported.empty()) {
        std::wstring warning = L"지원하지 않는 코스 조건";
        for (const auto& name : limits.unsupported) warning += L" " + name;
        warning += L"\n코스 기록과 IR 제출 없이 진행하시겠습니까?";
        if (MessageBoxW(gWindow, warning.c_str(), L"Soluthm", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return;
    }
    if (!gCourse.start(*course, resolved)) return;
    beginSelectedChart(false, false, {}, resolved.front());
    if (!gLoading) gCourse.reset(); // the first stage did not start; beginSelectedChart said why
}

// The next stage after a result (WM_COURSE_NEXT, posted when the result was left).
void startCourseStage() {
    if (!gCourse.continues() || gPlaying || gLoading || gShowingResult) return;
    int index = gCourse.advance();
    if (index < 0) return;
    // The stage is a library index from when the course started; the library may have changed since.
    const auto& stage = gCourse.course().stages[gCourse.stage()];
    const auto matches = [&](int i) {
        if (i < 0 || i >= static_cast<int>(gCharts.size())) return false;
        const auto& chart = gCharts[static_cast<size_t>(i)];
        return chart.playable && ((!stage.md5.empty() && chart.md5 == stage.md5) || (!stage.sha256.empty() && chart.sha256 == stage.sha256));
    };
    if (!matches(index)) {
        index = gCourseLibrary.find(stage);
        if (!matches(index)) { courseFinishRun(); setStatus(L"코스의 다음 곡을 라이브러리에서 찾지 못했습니다. " + gCourseStatus); gCourseStatus.clear(); return; }
        gCourse.retarget(index);
    }
    beginSelectedChart(false, false, {}, index);
    if (!gLoading) { courseFinishRun(); setStatus(gCourseStatus); gCourseStatus.clear(); }
}
