// The windows of the top menu bar's Tools menu: the BMS integrity check and duplicate chart management.
// Modal like the play editors. The library may be replaced behind them, so they copy what they need when
// they open and never keep gCharts indices.
namespace library_tools {
using namespace bms::tools;
constexpr int listId = 101, statusId = 102, openId = 103, copyId = 104, selectId = 105, deleteId = 106;
constexpr UINT WM_TOOL_PROGRESS = WM_APP + 1, WM_TOOL_DONE = WM_APP + 2;
constexpr size_t maxRows = 5000;

struct Row { std::filesystem::path path; std::wstring text; };

struct Window {
    bool duplicates{};
    HWND dialog{};
    std::vector<ChartFile> files;       // the library when the window opened
    std::vector<DuplicateGroup> groups; // duplicate management
    std::vector<std::filesystem::path> rows; // by list row; empty for a group heading
    bool removed{};
    std::mutex mutex;
    std::vector<Row> found; // integrity problems, filled by the worker
    size_t problemCharts{};
    bool truncated{}, finished{};
    std::jthread worker; // last, so it is joined before anything it uses goes

    HWND item(int id) const { return GetDlgItem(dialog, id); }
    void status(const std::wstring& text) const { SetDlgItemTextW(dialog, statusId, text.c_str()); }
    void warn(const wchar_t* text) const { MessageBoxW(dialog, chartUiText(text).c_str(), L"Soluthm", MB_ICONWARNING); }
    void add(const std::wstring& text, const std::filesystem::path& path) {
        SendMessageW(item(listId), LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
        rows.push_back(path);
    }
    void control(int id, const wchar_t* type, const std::wstring& text, int x, int y, int w, int h, DWORD style = 0) {
        auto child = CreateWindowExW(0, type, text.c_str(), WS_CHILD | WS_VISIBLE | style, ui(x), ui(y), ui(w), ui(h),
            dialog, reinterpret_cast<HMENU>(INT_PTR(id)), GetModuleHandleW(nullptr), nullptr);
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(gSmallFont), TRUE);
    }
    void button(int id, const wchar_t* text, int x, int w) {
        control(id, L"BUTTON", chartUiText(text), x, 478, w, 32, WS_TABSTOP | BS_PUSHBUTTON);
    }
    // The list is as wide as its longest line.
    void fitList() const {
        const HWND list = item(listId);
        const HDC dc = GetDC(list);
        const HGDIOBJ previous = SelectObject(dc, gSmallFont);
        LONG width = 0;
        std::wstring text;
        const auto count = SendMessageW(list, LB_GETCOUNT, 0, 0);
        for (LRESULT i = 0; i < count; ++i) {
            text.resize(static_cast<size_t>(SendMessageW(list, LB_GETTEXTLEN, i, 0)) + 1);
            SendMessageW(list, LB_GETTEXT, i, reinterpret_cast<LPARAM>(text.data()));
            SIZE size{};
            GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size() - 1), &size);
            width = std::max(width, size.cx);
        }
        SelectObject(dc, previous);
        ReleaseDC(list, dc);
        SendMessageW(list, LB_SETHORIZONTALEXTENT, width + ui(12), 0);
    }
    std::vector<int> selection() const {
        const auto count = SendMessageW(item(listId), LB_GETSELCOUNT, 0, 0);
        std::vector<int> picked(static_cast<size_t>(std::max<LRESULT>(0, count)));
        if (!picked.empty())
            SendMessageW(item(listId), LB_GETSELITEMS, picked.size(), reinterpret_cast<LPARAM>(picked.data()));
        std::erase_if(picked, [&](int row) { return row < 0 || row >= int(rows.size()) || rows[size_t(row)].empty(); });
        return picked;
    }
    void openFolder() {
        const auto picked = selection();
        if (picked.empty()) return;
        const auto folder = rows[size_t(picked.front())].parent_path();
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(dialog, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
            warn(L"곡 폴더를 열 수 없습니다.");
    }
    void copyList() {
        const HWND list = item(listId);
        std::wstring report, text;
        const auto count = SendMessageW(list, LB_GETCOUNT, 0, 0);
        for (LRESULT i = 0; i < count; ++i) {
            text.resize(static_cast<size_t>(SendMessageW(list, LB_GETTEXTLEN, i, 0)) + 1);
            SendMessageW(list, LB_GETTEXT, i, reinterpret_cast<LPARAM>(text.data()));
            report.append(text.c_str()).append(L"\r\n");
        }
        status(chartUiText(copySongText(report) ? L"결과를 복사했습니다." : L"결과를 복사하지 못했습니다."));
    }

    void inspect(std::stop_token stop) {
        std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return pathKey(a.path) < pathKey(b.path); });
        files.erase(std::unique(files.begin(), files.end(),
            [](const auto& a, const auto& b) { return pathKey(a.path) == pathKey(b.path); }), files.end());
        constexpr const wchar_t* labels[]{L"재생 불가", L"누락 리소스", L"채보 오류", L"참고"};
        std::optional<bms::BmsParser> parser;
        std::filesystem::path folder;
        auto reported = std::chrono::steady_clock::now();
        for (size_t i = 0; i < files.size() && !stop.stop_requested(); ++i) {
            const auto& file = files[i];
            std::vector<Problem> problems;
            try {
                // One parser per folder reads its file names once. No asset recovery: see chartProblems.
                if (!parser || folder != file.path.parent_path()) { folder = file.path.parent_path(); parser.emplace(true, 0, false); }
                std::error_code error;
                if (!std::filesystem::is_regular_file(file.path, error)) problems = {{Severity::Unplayable, chartUiText(L"채보 파일이 없습니다.")}};
                else problems = chartProblems(parser->parse(file.path));
            } catch (const std::exception&) {
                problems = {{Severity::Unplayable, chartUiText(L"채보를 분석할 수 없습니다.")}};
            }
            if (!problems.empty()) {
                std::lock_guard lock(mutex);
                ++problemCharts;
                for (const auto& problem : problems) {
                    if (found.size() >= maxRows) { truncated = true; break; }
                    found.push_back({file.path, L"[" + chartUiText(labels[static_cast<int>(problem.severity)]) + L"] " +
                        file.title + L" — " + (problem.severity == Severity::MissingResource ? problem.detail : uiParts(problem.detail, L" / ")) + L"  |  " + file.path.wstring()});
                }
            }
            const auto now = std::chrono::steady_clock::now();
            if (now - reported >= std::chrono::milliseconds(100)) {
                reported = now;
                PostMessageW(dialog, WM_TOOL_PROGRESS, i + 1, files.size());
            }
        }
        if (!stop.stop_requested()) PostMessageW(dialog, WM_TOOL_DONE, 0, 0);
    }
    void showProblems() {
        std::lock_guard lock(mutex);
        finished = true;
        SendMessageW(item(listId), WM_SETREDRAW, FALSE, 0);
        for (const auto& row : found) add(row.text, row.path);
        SendMessageW(item(listId), WM_SETREDRAW, TRUE, 0);
        InvalidateRect(item(listId), nullptr, TRUE);
        fitList();
        status(chartUiText(L"검사 완료") + L" · " + chartUiText(L"검사한 채보") + L" " + std::to_wstring(files.size()) +
            L" · " + chartUiText(L"문제 있는 채보") + L" " + std::to_wstring(problemCharts) +
            (truncated ? L" · " + chartUiText(L"처음 5000건만 표시") : L""));
        EnableWindow(item(copyId), !found.empty());
        EnableWindow(item(openId), !found.empty());
        found.clear();
    }

    void showGroups() {
        groups = duplicateGroups(files);
        rows.clear();
        SendMessageW(item(listId), LB_RESETCONTENT, 0, 0);
        size_t copies = 0;
        for (size_t g = 0; g < groups.size(); ++g) {
            copies += groups[g].size() - 1;
            if (rows.size() >= maxRows) continue;
            add(L"── " + std::to_wstring(g + 1) + L". " + groups[g].front().title + L" (" +
                std::to_wstring(groups[g].size()) + L") ──", {});
            for (const auto& file : groups[g]) add(L"      " + file.path.wstring(), file.path);
        }
        fitList();
        status(groups.empty() ? chartUiText(L"내용이 같은 중복 채보가 없습니다.") :
            chartUiText(L"중복 그룹") + L" " + std::to_wstring(groups.size()) + L" · " +
            chartUiText(L"남는 사본") + L" " + std::to_wstring(copies));
        for (int id : {openId, copyId, selectId, deleteId}) EnableWindow(item(id), !groups.empty());
    }
    // Every file but the first of each group; only selects, deleting still asks.
    void selectCopies() {
        const HWND list = item(listId);
        SendMessageW(list, LB_SETSEL, FALSE, -1);
        bool first = true;
        for (size_t row = 0; row < rows.size(); ++row) {
            if (rows[row].empty()) first = true;
            else if (first) first = false;
            else SendMessageW(list, LB_SETSEL, TRUE, static_cast<LPARAM>(row));
        }
    }
    void removeSelected() {
        std::set<std::wstring> keys;
        std::vector<std::filesystem::path> targets;
        for (const int row : selection()) {
            const auto& path = rows[size_t(row)];
            if (keys.insert(pathKey(path)).second) targets.push_back(path);
        }
        if (targets.empty()) { warn(L"삭제할 파일을 선택하세요."); return; }
        if (!safeToRemove(groups, keys)) {
            warn(L"삭제하지 않았습니다. 그룹마다 파일을 하나 이상 남겨야 하며, 파일이 바뀌었거나 남는 파일과 같은 파일이면 삭제할 수 없습니다.");
            return;
        }
        const auto question = chartUiText(L"선택한 채보 파일만 휴지통으로 옮깁니다. 음원과 폴더는 남습니다. 계속할까요?") +
            L"\n\n" + chartUiText(L"파일 수") + L": " + std::to_wstring(targets.size());
        if (MessageBoxW(dialog, question.c_str(), L"Soluthm", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) return;
        if (!safeToRemove(groups, keys)) { warn(L"삭제하지 않았습니다. 파일이 바뀌었습니다."); return; }
        std::wstring from;
        for (const auto& path : targets) { from += std::filesystem::absolute(path).make_preferred().wstring(); from.push_back(L'\0'); }
        from.push_back(L'\0'); // SHFileOperation takes a double-terminated list
        SHFILEOPSTRUCTW operation{};
        operation.hwnd = dialog;
        operation.wFunc = FO_DELETE;
        operation.pFrom = from.c_str();
        // A drive without a Recycle Bin would delete for good: FOF_WANTNUKEWARNING keeps that question.
        operation.fFlags = FOF_ALLOWUNDO | FOF_WANTNUKEWARNING | FOF_NOCONFIRMATION;
        const bool failed = SHFileOperationW(&operation) != 0 || operation.fAnyOperationsAborted;
        std::set<std::wstring> gone;
        for (const auto& path : targets) {
            std::error_code error;
            if (!std::filesystem::exists(path, error) && !error) gone.insert(pathKey(path));
        }
        removed = removed || !gone.empty();
        std::erase_if(files, [&](const ChartFile& file) { return gone.contains(pathKey(file.path)); });
        showGroups();
        if (failed || gone.size() != targets.size()) warn(L"일부 파일을 삭제하지 못했습니다.");
    }

    void initialize() {
        control(statusId, L"STATIC", L"", 16, 12, 868, 22, SS_NOPREFIX | SS_ENDELLIPSIS);
        control(0, L"STATIC", chartUiText(duplicates ? L"파일 내용이 완전히 같은 채보만 묶습니다. 그룹마다 하나 이상은 남겨야 합니다."
            : L"#RANDOM 채보는 한 분기만 검사합니다. 두 번 누르면 곡 폴더를 엽니다."), 16, 34, 868, 22, SS_NOPREFIX);
        control(listId, L"LISTBOX", L"", 16, 62, 868, 402,
            WS_BORDER | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | LBS_EXTENDEDSEL);
        button(openId, L"곡 폴더 열기", 16, 150);
        button(copyId, L"결과 복사", 174, 130);
        if (duplicates) {
            button(selectId, L"그룹별 하나만 남기고 선택", 312, 230);
            button(deleteId, L"선택 삭제", 550, 150);
        }
        button(IDCANCEL, L"닫기", 784, 100);
        themeUtility(dialog);
        if (duplicates) { showGroups(); return; }
        EnableWindow(item(openId), FALSE);
        EnableWindow(item(copyId), FALSE);
        status(chartUiText(L"검사 중..."));
        worker = std::jthread([this](std::stop_token stop) { inspect(stop); });
    }
};

INT_PTR CALLBACK dialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_INITDIALOG) {
        auto& window = *reinterpret_cast<Window*>(lParam);
        window.dialog = dialog;
        SetWindowLongPtrW(dialog, DWLP_USER, lParam);
        SetWindowTextW(dialog, chartUiText(window.duplicates ? L"중복 채보 관리" : L"BMS 무결성 검사").c_str());
        RECT bounds{0, 0, ui(900), ui(524)};
        AdjustWindowRectExForDpi(&bounds, DWORD(GetWindowLongPtrW(dialog, GWL_STYLE)), FALSE,
            DWORD(GetWindowLongPtrW(dialog, GWL_EXSTYLE)), GetDpiForWindow(dialog));
        const int width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
        RECT owner{};
        GetWindowRect(gWindow, &owner);
        MONITORINFO monitor{sizeof(monitor)};
        GetMonitorInfoW(MonitorFromWindow(gWindow, MONITOR_DEFAULTTONEAREST), &monitor);
        const RECT work = monitor.rcWork;
        const int x = std::max<int>(work.left, std::min<int>((owner.left + owner.right - width) / 2, work.right - width));
        const int y = std::max<int>(work.top, std::min<int>((owner.top + owner.bottom - height) / 2, work.bottom - height));
        SetWindowPos(dialog, nullptr, x, y, width, height, SWP_NOZORDER);
        window.initialize();
        return TRUE;
    }
    auto* window = reinterpret_cast<Window*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (!window) return FALSE;
    if (message == WM_TOOL_PROGRESS) {
        if (!window->finished) window->status(chartUiText(L"검사 중...") + L" " + std::to_wstring(wParam) + L" / " + std::to_wstring(lParam));
        return TRUE;
    }
    if (message == WM_TOOL_DONE) { window->showProblems(); return TRUE; }
    if (message != WM_COMMAND) return FALSE;
    const int id = LOWORD(wParam);
    if (id == IDCANCEL) {
        window->worker = {}; // requests the stop and joins, while the dialog still takes its messages
        EndDialog(dialog, IDCANCEL);
    } else if (id == openId || (id == listId && HIWORD(wParam) == LBN_DBLCLK)) window->openFolder();
    else if (id == copyId) window->copyList();
    else if (id == selectId) window->selectCopies();
    else if (id == deleteId) window->removeSelected();
    else return FALSE;
    return TRUE;
}
}

void openLibraryTool(bool duplicates) {
    library_tools::Window window;
    window.duplicates = duplicates;
    window.files.reserve(gCharts.size());
    for (const auto& chart : gCharts) window.files.push_back({chart.path, chart.title, chart.md5, chart.sha256});
    struct alignas(4) Template { DLGTEMPLATE dialog; WORD menu, windowClass, title; } form{};
    form.dialog.style = WS_POPUP | WS_CAPTION | WS_SYSMENU | DS_MODALFRAME;
    form.dialog.cx = 300;
    form.dialog.cy = 200;
    releaseControls(); // the window takes the keyboard
    DpiContextScope gameDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (DialogBoxIndirectParamW(GetModuleHandleW(nullptr), &form.dialog, gWindow,
            library_tools::dialogProc, reinterpret_cast<LPARAM>(&window)) == -1)
        setStatus(chartUiText(L"편집 창을 열 수 없습니다."));
    if (window.removed) startLibraryValidation();
}
