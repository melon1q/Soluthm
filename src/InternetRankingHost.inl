bool gIrDialogOpen{};
std::wstring gIrSessionAddress, gIrSessionToken;

struct IrDialog {
    bms::ir::ChartKey chart;
    std::filesystem::path catalogPath;
    std::wstring title;
    std::optional<bms::ir::Score> score;
    std::future<bms::ir::Reply> pending;
    bool submitting{};
};

std::wstring irRowText(const bms::ir::Row& row) {
    return std::to_wstring(row.rank) + L"위   /   " + row.alias + L"   /   " +
        std::to_wstring(row.score.ex) + L"   /   " + std::to_wstring(row.score.accuracy);
}

void setIrBusy(HWND dialog, const IrDialog& state, bool busy) {
    for (int id : {IDC_IR_ADDRESS, IDC_IR_TOKEN, IDC_IR_REFRESH})
        EnableWindow(GetDlgItem(dialog, id), !busy);
    EnableWindow(GetDlgItem(dialog, IDC_IR_SUBMIT), !busy && state.score.has_value());
}

void startIrRequest(HWND dialog, IrDialog& state, bool submit) {
    if (state.pending.valid() || (submit && !state.score)) return;
    wchar_t address[1024]{}, token[65]{};
    GetDlgItemTextW(dialog, IDC_IR_ADDRESS, address, static_cast<int>(std::size(address)));
    GetDlgItemTextW(dialog, IDC_IR_TOKEN, token, static_cast<int>(std::size(token)));
    const auto server = bms::ir::parseAddress(address);
    if (!server || !bms::ir::validToken(token)) {
        SetDlgItemTextW(dialog, IDC_IR_STATUS,
            server ? L"서버 운영자가 발급한 참가 토큰을 입력하세요." : L"HTTPS 서버 주소를 입력하세요. 로컬 테스트는 HTTP를 쓸 수 있습니다.");
        return;
    }
    const auto score = submit ? state.score : std::nullopt;
    if (!SetTimer(dialog, 1, 100, nullptr)) {
        SetDlgItemTextW(dialog, IDC_IR_STATUS, L"IR 요청을 시작하지 못했습니다.");
        return;
    }
    try {
        std::packaged_task<bms::ir::Reply()> task(
            [server = *server, token = std::wstring(token), chart = state.chart, path = state.catalogPath, score]() mutable {
                if (!path.empty()) {
                    const auto parsed = bms::BmsParser(false, 0, false).parse(path);
                    chart = bms::ir::chartKey(parsed.chart, bms::chartSummary(parsed.chart).judgementNotes);
                }
                if (!chart.valid()) return bms::ir::Reply{{}, {}, L"이 채보의 IR 식별 정보를 확인할 수 없습니다."};
                return bms::ir::request(server, token, chart, score);
            });
        auto pending = task.get_future();
        std::thread(std::move(task)).detach();
        state.pending = std::move(pending);
    } catch (const std::exception&) {
        KillTimer(dialog, 1);
        SetDlgItemTextW(dialog, IDC_IR_STATUS, L"IR 요청을 시작하지 못했습니다.");
        return;
    }
    state.submitting = submit;
    gIrSessionAddress = address;
    gIrSessionToken = token;
    WritePrivateProfileStringW(L"InternetRanking", L"Server", address, gSettingsFile.c_str());
    SendDlgItemMessageW(dialog, IDC_IR_LIST, LB_RESETCONTENT, 0, 0);
    SetDlgItemTextW(dialog, IDC_IR_OWN, L"");
    SetDlgItemTextW(dialog, IDC_IR_STATUS, submit ? L"이번 결과를 제출하는 중…" : L"순위를 불러오는 중…");
    SetFocus(GetDlgItem(dialog, IDCANCEL));
    setIrBusy(dialog, state, true);
}

INT_PTR CALLBACK irDialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<IrDialog*>(GetWindowLongPtrW(dialog, DWLP_USER));
    switch (message) {
    case WM_INITDIALOG: {
        state = reinterpret_cast<IrDialog*>(lParam);
        SetDlgItemTextW(dialog, IDC_IR_CHART, state->title.c_str());
        SendDlgItemMessageW(dialog, IDC_IR_ADDRESS, EM_SETLIMITTEXT, 1023, 0);
        SendDlgItemMessageW(dialog, IDC_IR_TOKEN, EM_SETLIMITTEXT, 64, 0);
        wchar_t savedAddress[1024]{};
        GetPrivateProfileStringW(L"InternetRanking", L"Server", L"", savedAddress,
            static_cast<DWORD>(std::size(savedAddress)), gSettingsFile.c_str());
        SetDlgItemTextW(dialog, IDC_IR_ADDRESS, gIrSessionAddress.empty() ? savedAddress : gIrSessionAddress.c_str());
        SetDlgItemTextW(dialog, IDC_IR_TOKEN, gIrSessionToken.c_str());
        const auto status = state->score ?
            L"이번 결과  EX " + std::to_wstring(state->score->ex) + L"   /   정확도 " +
                std::to_wstring(state->score->accuracy) :
            (gShowingResult ? L"이 결과는 IR에 제출할 수 없습니다." : L"서버 주소와 참가 토큰을 입력한 뒤 조회하세요.");
        SetDlgItemTextW(dialog, IDC_IR_STATUS, status.c_str());
        setIrBusy(dialog, *state, false);
        SetWindowLongPtrW(dialog, DWLP_USER, lParam);
        return TRUE;
    }
    case WM_COMMAND:
        if (!state) break;
        if (LOWORD(wParam) == IDCANCEL) { EndDialog(dialog, 0); return TRUE; }
        if (LOWORD(wParam) == IDC_IR_ADDRESS && HIWORD(wParam) == EN_CHANGE) {
            SetDlgItemTextW(dialog, IDC_IR_TOKEN, L"");
            SendDlgItemMessageW(dialog, IDC_IR_LIST, LB_RESETCONTENT, 0, 0);
            SetDlgItemTextW(dialog, IDC_IR_OWN, L"");
            return TRUE;
        }
        if (HIWORD(wParam) == BN_CLICKED && (LOWORD(wParam) == IDC_IR_REFRESH || LOWORD(wParam) == IDC_IR_SUBMIT)) {
            startIrRequest(dialog, *state, LOWORD(wParam) == IDC_IR_SUBMIT);
            return TRUE;
        }
        break;
    case WM_TIMER:
        if (!state || wParam != 1 || !state->pending.valid() ||
            state->pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) break;
        KillTimer(dialog, 1);
        setIrBusy(dialog, *state, false);
        try {
            const auto response = state->pending.get();
            for (const auto& row : response.top) {
                const auto line = irRowText(row);
                SendDlgItemMessageW(dialog, IDC_IR_LIST, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
            }
            if (response.own)
                SetDlgItemTextW(dialog, IDC_IR_OWN, (L"내 기록  " + irRowText(*response.own)).c_str());
            SetDlgItemTextW(dialog, IDC_IR_STATUS, !response.error.empty() ? response.error.c_str() :
                state->submitting ? L"제출했습니다. 내 최고 기록을 표시합니다." :
                response.top.empty() ? L"아직 등록된 기록이 없습니다." : L"상위 20명을 표시합니다.");
        } catch (const std::exception&) {
            SetDlgItemTextW(dialog, IDC_IR_STATUS, L"IR 요청을 완료하지 못했습니다.");
        }
        return TRUE;
    case WM_CLOSE:
        EndDialog(dialog, 0);
        return TRUE;
    }
    return FALSE;
}

bool handleInternetRankingShortcut(const MSG& message) {
    if ((message.message != WM_KEYDOWN && message.message != WM_SYSKEYDOWN) ||
        message.wParam != VK_F11 || (message.lParam & (1LL << 29)) || gStartupSplash ||
        gPlaying || gLoading || gSettingsWindow || gCapturingBindings || gSongInfoVisible)
        return false;
    if (message.hwnd != gWindow && !IsChild(gWindow, message.hwnd)) return false;
    if (message.lParam & (1LL << 30)) return true;
    if (gShowingResult && (gResultFade.active() || gCourseResultShown || gResultRetryKey)) return true;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (gLr2SearchEditing || lr2SelectInputLocked(WM_KEYDOWN) ||
        gLr2SelectFadeAt != std::chrono::steady_clock::time_point{} ||
        gLr2ResultExitStart != std::chrono::steady_clock::time_point{}) return true;
#endif
    const int index = gShowingResult ? gActiveChartIndex : selectedIndex();
    if (index < 0 || index >= static_cast<int>(gCharts.size())) {
        MessageBoxW(gWindow, L"순위를 볼 채보를 선택하세요.", L"Soluthm IR", MB_OK | MB_ICONINFORMATION);
        return true;
    }
    const auto& chart = gCharts[static_cast<size_t>(index)];
    if (bms::dpOptionBattle(bms::dpOptionFromInt(chart.dpOption))) {
        MessageBoxW(gWindow, L"BATTLE 플레이는 IR 대상이 아닙니다.", L"Soluthm IR", MB_OK | MB_ICONINFORMATION);
        return true;
    }
    IrDialog state;
    if (!gShowingResult && chart.catalogOnly) state.catalogPath = chart.path;
    else state.chart = bms::ir::chartKey(chart, gShowingResult ? gResultScore.noteCount() : bms::chartSummary(chart).judgementNotes);
    if (state.catalogPath.empty() && !state.chart.valid()) {
        MessageBoxW(gWindow, L"이 채보의 IR 식별 정보를 확인할 수 없습니다.", L"Soluthm IR", MB_OK | MB_ICONINFORMATION);
        return true;
    }
    state.title = chart.title + (chart.subtitle.empty() ? L"" : L" " + chart.subtitle);
    if (gShowingResult) state.score = gIrResult;
    gIrDialogOpen = true;
    const auto shown = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_INTERNET_RANKING),
        gWindow, irDialogProc, reinterpret_cast<LPARAM>(&state));
    gIrDialogOpen = false;
    if (shown == -1) MessageBoxW(gWindow, L"IR 창을 열지 못했습니다.", L"Soluthm IR", MB_OK | MB_ICONERROR);
    return true;
}
