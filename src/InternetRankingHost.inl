bool gIrDialogOpen{};
std::wstring gIrSessionAddress;
bool gIrLegacySession{};
HWND gIrSkinButton{};

// The saved account signs in at every start. Account actions in the ranking window drop a sign-in that is
// still on its way, and an expired session is renewed at most once in a while.
std::future<bms::ir::Reply> gIrLogin;
unsigned gIrAccountGeneration{}, gIrLoginAccount{};
std::wstring gIrLoginError;
std::chrono::steady_clock::time_point gIrReloginAllowedAt;
constexpr auto irReloginEvery = std::chrono::minutes(5);
// A result being sent on its own (Settings > Player: automatic submission), and which result screen it is for.
std::future<bms::ir::Reply> gIrAutoSubmit;
unsigned gIrResultSerial{}, gIrAutoSubmitResult{};

// The ranking skins show. Only reads (GET) are made on their own, and only while signed in, once the
// chart on screen has stayed for a moment; a score is still sent only from the ranking window.
constexpr UINT_PTR ID_IR_SKIN_TIMER = 0xB5A0;
constexpr auto irSettle = std::chrono::milliseconds(600);
constexpr auto irFreshFor = std::chrono::seconds(120);
constexpr auto irRetryFailedAfter = std::chrono::seconds(60);
constexpr auto irPauseAfterFailure = std::chrono::seconds(10);

struct IrTarget {
    std::wstring key;
    bms::ir::ChartKey chart;
    std::filesystem::path catalog; // a library-only chart is parsed on the request thread
};
struct IrCached {
    std::shared_ptr<const soluthm::skin::IrRankingView> view;
    std::chrono::steady_clock::time_point expires;
    bms::ir::ChartKey chart;
    std::optional<int> target;
};
struct IrShown {
    int index = -1;
    bool result{};
    std::filesystem::path path;
    std::optional<IrTarget> target;
    std::chrono::steady_clock::time_point since;
};
IrShown gIrShown;
std::map<std::wstring, IrCached> gIrCache;
std::future<bms::ir::Reply> gIrFetch;
std::wstring gIrFetchKey;
bool gIrFetchResult{};
unsigned gIrGeneration{}, gIrFetchGeneration{};
std::chrono::steady_clock::time_point gIrPausedUntil;

std::optional<int> onlineTarget(int notes){
    if(gIrSessionToken.empty()||!gIrShown.target||gIrShown.result)return {};
    const int index=gPlaying||gShowingResult||gIrBattleRequested?gActiveChartIndex:selectedIndex();
    if(index<0||index>=int(gCharts.size())||index!=gIrShown.index)return {};
    auto it=gIrCache.find(gIrShown.target->key);
    if(it==gIrCache.end()||it->second.chart.notes!=notes)return {};
    if(gIrBattleRequested && std::chrono::steady_clock::now()>=it->second.expires)return {};
    auto& chart=gCharts[index];
    if(chart.dpOption||!chart.randomSelections.empty()||it->second.chart.id!=chart.sha256)return {};
    if(gPlaying&&gChartOptions.rate!=1)return {};
    return it->second.target;
}

int irChartIndex() {
    const int index = !gShowingResult ? selectedIndex() : gCourseResultShown ? -1 : gActiveChartIndex;
    return index >= 0 && index < static_cast<int>(gCharts.size()) ? index : -1;
}

std::shared_ptr<const soluthm::skin::IrRankingView> irPlainView(soluthm::skin::IrStatus status) {
    static const auto views = [] {
        std::array<std::shared_ptr<const soluthm::skin::IrRankingView>, 6> made;
        for (std::size_t i = 0; i < made.size(); ++i) {
            auto view = std::make_shared<soluthm::skin::IrRankingView>();
            view->status = static_cast<soluthm::skin::IrStatus>(i);
            made[i] = std::move(view);
        }
        return made;
    }();
    return views[static_cast<std::size_t>(status)];
}

std::shared_ptr<const soluthm::skin::IrRankingView> irSkinView() {
    using soluthm::skin::IrStatus;
    if (gIrSessionToken.empty()) return irPlainView(IrStatus::Offline);
    const int index = irChartIndex();
    if (index < 0) return irPlainView(IrStatus::None);
    // The timer has not seen this chart yet: never show the previous one's ranking for it.
    if (index != gIrShown.index || gShowingResult != gIrShown.result ||
        gCharts[static_cast<std::size_t>(index)].path != gIrShown.path) return irPlainView(IrStatus::Waiting);
    if (!gIrShown.target) return irPlainView(IrStatus::None);
    if (const auto found = gIrCache.find(gIrShown.target->key); found != gIrCache.end()) return found->second.view;
    return irPlainView(gIrFetchKey == gIrShown.target->key ? IrStatus::Loading : IrStatus::Waiting);
}

std::optional<IrTarget> irTargetFor(int index) {
    const auto& chart = gCharts[static_cast<std::size_t>(index)];
    if (bms::dpOptionBattle(bms::dpOptionFromInt(chart.dpOption))) return std::nullopt;
    IrTarget target;
    if (!gShowingResult && chart.catalogOnly) {
        target.catalog = chart.path;
        target.key = L"file:" + chart.path.wstring();
        return target;
    }
    target.chart = bms::ir::chartKey(chart, gShowingResult ? gResultScore.noteCount() : bms::chartSummary(chart).judgementNotes);
    if (!target.chart.valid()) return std::nullopt;
    // Kept apart from the song list's entry: on a result, "my rank" waits for this play to be sent.
    target.key = (gShowingResult ? L"result:" : L"") + target.chart.id + L"/" + std::to_wstring(target.chart.notes);
    return target;
}

void irTrackShown() {
    const int index = irChartIndex();
    const auto path = index < 0 ? std::filesystem::path{} : gCharts[static_cast<std::size_t>(index)].path;
    if (index == gIrShown.index && gShowingResult == gIrShown.result && path == gIrShown.path) return;
    gIrShown = {index, gShowingResult, path, index < 0 ? std::nullopt : irTargetFor(index), std::chrono::steady_clock::now()};
    InvalidateRect(gWindow, nullptr, FALSE);
}

void irSkinInvalidate() {
    ++gIrGeneration; // a reply still on its way belongs to what was just dropped
    gIrFetchKey.clear();
    gIrCache.clear();
    gIrShown = {};
    gIrPausedUntil = {};
    if (gWindow) InvalidateRect(gWindow, nullptr, FALSE);
}

void irRemember(const std::wstring& key, const bms::ir::Reply& reply, std::optional<int> previousRank,
        bool onResult, bool automatic) {
    using soluthm::skin::IrRankingView;
    auto view = std::make_shared<IrRankingView>();
    const bool answered = reply.error.empty();
    view->status = answered ? soluthm::skin::IrStatus::Loaded : soluthm::skin::IrStatus::Failed;
    if (answered) {
        view->rowCount = std::min(reply.top.size(), IrRankingView::serverRows);
        for (std::size_t i = 0; i < view->rowCount; ++i)
            view->rows[i] = {reply.top[i].alias, reply.top[i].score.ex, reply.top[i].rank, reply.top[i].score.lamp};
        view->count(reply.top);
        if (reply.own) { view->rank = reply.own->rank; view->player = reply.own->alias; }
        view->previousRank = previousRank;
        // Nothing has been sent yet: the server's rank is the one held before this play.
        if (onResult && automatic) { view->previousRank = view->rank; view->rank.reset(); }
    }
    const auto now = std::chrono::steady_clock::now();
    if (gIrCache.size() >= 256) gIrCache.clear();
    // A result is read once: a later automatic read would undo what a submission showed.
    const auto expires = !answered ? now + irRetryFailedAfter :
        onResult ? std::chrono::steady_clock::time_point::max() : now + irFreshFor;
    gIrCache[key] = {std::move(view), expires,reply.targetChart,reply.targetEx};
    if (!answered) gIrPausedUntil = now + irPauseAfterFailure;
}

// A leaderboard the ranking window itself read or wrote.
void irSkinStore(const bms::ir::Reply& reply, bool submitted) {
    irTrackShown();
    if (!reply.error.empty() || !gIrShown.target) return;
    std::optional<int> previous;
    if (const auto found = gIrCache.find(gIrShown.target->key); found != gIrCache.end()) {
        previous = found->second.view->previousRank;
        if (submitted && !previous) previous = found->second.view->rank;
    }
    ++gIrGeneration; // an older read must not replace this
    gIrFetchKey.clear();
    irRemember(gIrShown.target->key, reply, previous, gIrShown.result, false);
    InvalidateRect(gWindow, nullptr, FALSE);
}

bool irScreenAvailable();

void irSkinFetch(const IrTarget& target) {
    const auto server = bms::ir::parseAddress(gIrSessionAddress);
    if (!server) return;
    try {
        std::packaged_task<bms::ir::Reply()> task(
            [server = *server, token = gIrSessionToken, target, choice=gOnlineTarget, legacy = gIrLegacySession]() -> bms::ir::Reply {
                try {
                    auto chart = target.chart;
                    if (!target.catalog.empty()) {
                        const auto parsed = bms::BmsParser(false, 0, false).parse(target.catalog);
                        chart = bms::ir::chartKey(parsed.chart, bms::chartSummary(parsed.chart).judgementNotes);
                    }
                    if (!chart.valid()) return {{}, {}, L"이 채보의 IR 식별 정보를 확인할 수 없습니다."};
                    auto reply=bms::ir::request(server,token,chart,std::nullopt,legacy);
                    if(!reply.error.empty()||choice.empty())return reply;
                    reply.targetChart=chart;
                    if(choice==L"#1"||choice==L"next"){
                        for(auto& row:reply.top){
                            if(choice==L"#1"&&row.rank==1)reply.targetEx=row.score.ex;
                            if(choice==L"next"&&reply.own&&row.rank<reply.own->rank&&
                               (!reply.targetEx||row.score.ex<*reply.targetEx))reply.targetEx=row.score.ex;
                        }
                    }else if(!legacy&&choice.rfind(L"profile:",0)!=0)try{ // a local profile's score is not on the server
                        auto data=bms::ir::requestJson(server,token,L"/v2/rivals/"+chart.id+L"/"+std::to_wstring(chart.notes),L"GET");
                        auto& rows=data[L"rivals"];
                        if(rows.array.size()<=20)for(auto& row:rows.array){
                            double ex=row[L"ex_score"].num(-1);
                            if(!(ex>=0&&ex<=2*chart.notes&&ex==std::floor(ex)))continue;
                            if(choice==L"@"+row[L"alias"].str()||(choice==L"best"&&(!reply.targetEx||ex>*reply.targetEx)))
                                reply.targetEx=int(ex);
                        }
                    }catch(const std::wstring& error){
                        // The ranking itself arrived and is still shown, only without a rival. An ended session signs in again.
                        if(error==bms::ir::statusError(401))return {{}, {}, error};
                    }
                    return reply;
                } catch (const std::wstring& error) {
                    return {{}, {}, error};
                } catch (const std::exception&) {
                    return {{}, {}, L"IR 요청을 완료하지 못했습니다."};
                }
            });
        auto pending = task.get_future();
        std::thread(std::move(task)).detach();
        gIrFetch = std::move(pending);
        gIrFetchKey = target.key;
        gIrFetchResult = gIrShown.result;
        gIrFetchGeneration = gIrGeneration;
        InvalidateRect(gWindow, nullptr, FALSE);
    } catch (const std::exception&) {
        gIrPausedUntil = std::chrono::steady_clock::now() + irRetryFailedAfter;
    }
}

// Asks for a session with an account's name and password. Runs on a request thread.
bms::ir::Reply irRequestSession(const bms::ir::ServerAddress& server, const wchar_t* route, std::string credentials) {
    bms::ir::Reply reply;
    try {
        reply.token = bms::ir::requestJson(server, {}, route, L"POST", std::move(credentials))[L"token"].str();
        if (!bms::ir::validToken(reply.token)) reply.error = L"서버가 유효한 세션을 발급하지 않았습니다.";
    } catch (const std::wstring& error) {
        reply.error = error;
    } catch (const std::exception&) {
        reply.error = L"IR 요청을 완료하지 못했습니다.";
    }
    return reply;
}

void irSignIn();
void syncPlayerSettings(); // the settings Player page shows the sign-in state

// Sessions last a day: a game left running longer signs in again with the saved account.
void irSessionExpired() {
    gIrSessionToken.clear();
    irSkinInvalidate();
    const auto now = std::chrono::steady_clock::now();
    if (!gIrLegacySession && now >= gIrReloginAllowedAt) {
        gIrReloginAllowedAt = now + irReloginEvery;
        irSignIn();
    }
    if (gRmlSettingsPageActive) syncPlayerSettings();
}

void CALLBACK irSkinTick(HWND window, UINT, UINT_PTR, DWORD) {
    if (gIrLogin.valid() && gIrLogin.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        bms::ir::Reply reply;
        try { reply = gIrLogin.get(); } catch (const std::exception&) { reply.error = L"IR 요청을 완료하지 못했습니다."; }
        if (gIrLoginAccount == gIrAccountGeneration) {
            gIrLoginError = reply.error;
            if (reply.error.empty()) {
                gIrSessionToken = reply.token;
                gIrLegacySession = false;
                irSkinInvalidate();
            }
            if (gRmlSettingsPageActive) syncPlayerSettings();
        }
    }
    if (gIrAutoSubmit.valid() && gIrAutoSubmit.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        bms::ir::Reply reply;
        try { reply = gIrAutoSubmit.get(); } catch (const std::exception&) { reply.error = L"IR 요청을 완료하지 못했습니다."; }
        // Shown only on the result it was sent from; the server keeps the score either way.
        if (gIrAutoSubmitResult == gIrResultSerial && gShowingResult) {
            if (reply.error.empty()) {
                irSkinStore(reply, true);
                gIrResultSubmitted = true;
            } else if (reply.error == bms::ir::statusError(401)) {
                irSessionExpired();
            }
            InvalidateRect(window, nullptr, FALSE);
        }
    }
    if (gIrFetch.valid() && gIrFetch.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        bms::ir::Reply reply;
        try { reply = gIrFetch.get(); } catch (...) { reply.error = L"IR 요청을 완료하지 못했습니다."; }
        if (gIrFetchGeneration == gIrGeneration) {
            if (reply.error == bms::ir::statusError(401)) {
                irSessionExpired();
            } else {
                irRemember(gIrFetchKey, reply, std::nullopt, gIrFetchResult, true);
                gIrFetchKey.clear();
            }
            InvalidateRect(window, nullptr, FALSE);
        }
    }
    if (gIrSessionToken.empty()) {
        if (!gIrFetch.valid() && !gIrLogin.valid() && !gIrAutoSubmit.valid()) KillTimer(window, ID_IR_SKIN_TIMER);
        return;
    }
    if (!irScreenAvailable()) return;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    // On the song list only an LR2 or beatoraja skin shows the ranking.
    if (!gShowingResult && !gLr2SelectActive&&(gOnlineTarget.empty()||gOnlineTarget.rfind(L"profile:",0)==0)) return;
#else
    if (!gShowingResult) return;
#endif
    irTrackShown();
    if (!gIrShown.target || gIrFetch.valid()) return;
    const auto now = std::chrono::steady_clock::now();
    if (now < gIrPausedUntil || now - gIrShown.since < irSettle) return;
    const auto found = gIrCache.find(gIrShown.target->key);
    if (found != gIrCache.end() && now < found->second.expires) return;
    irSkinFetch(*gIrShown.target);
}

void irSkinStart() {
    SetTimer(gWindow, ID_IR_SKIN_TIMER, 200, irSkinTick);
}

// Signs in with the saved account, as beatoraja does when it starts. Never blocks: the tick takes the
// reply, and a failure leaves the game signed out.
void irSignIn() {
    if (gIrLogin.valid()) return;
    const auto saved = bms::ir::loadAccount(gSettingsFile);
    if (!saved) return;
    const auto server = bms::ir::parseAddress(saved->server);
    auto password = bms::ir::openPassword(*saved);
    if (!server || password.empty()) return;
    auto credentials = bms::ir::accountBody(saved->alias, password);
    SecureZeroMemory(password.data(), password.size() * sizeof(wchar_t));
    try {
        std::packaged_task<bms::ir::Reply()> task(
            [server = *server, credentials = std::move(credentials)]() mutable {
                return irRequestSession(server, L"/v2/login", std::move(credentials));
            });
        auto pending = task.get_future();
        std::thread(std::move(task)).detach();
        gIrLogin = std::move(pending);
        gIrLoginAccount = gIrAccountGeneration;
        gIrLoginError.clear();
        gIrSessionAddress = saved->server;
        irSkinStart();
    } catch (const std::exception&) {
        gIrLoginError = L"IR 요청을 시작하지 못했습니다.";
    }
}

// Account steps shared by the ranking window and the settings Player page.
// Makes the given server the one in use: a saved password belongs to one server, and a session on another one ends.
void irUseServer(const std::wstring& address) {
    if (const auto saved = bms::ir::loadAccount(gSettingsFile); saved && saved->server != address)
        bms::ir::forgetPassword(gSettingsFile);
    if (gIrSessionAddress != address) {
        gIrSessionToken.clear();
        gIrLegacySession = false;
        irSkinInvalidate();
        gIrResultSubmitted = false;
    }
    gIrSessionAddress = address;
    WritePrivateProfileStringW(L"InternetRanking", L"Server", address.c_str(), gSettingsFile.c_str());
}

// A login or registration the server accepted: use its session and keep the account for the next start.
void irAcceptSession(const std::wstring& token, const bms::ir::SavedAccount& account) {
    gIrSessionToken = token;
    gIrLegacySession = false;
    irSkinInvalidate();
    irSkinStart();
    gIrResultSubmitted = false;
    gIrLoginError.clear();
    bms::ir::saveAccount(gSettingsFile, account);
    gDisplayPlayerNameStale = true; // a new IR user ID stands in for an empty player name
}

bool irSigningIn() { return gIrLogin.valid(); }

// Signed in, signing in, or why not. Shared by the ranking window and the Player page.
std::wstring irSessionText() {
    return !gIrSessionToken.empty() ? std::wstring(L"로그인되어 있습니다.") :
        gIrLogin.valid() ? std::wstring(L"저장한 계정으로 로그인하는 중입니다.") :
        !gIrLoginError.empty() ? L"자동 로그인 실패: " + gIrLoginError :
        std::wstring(L"서버 주소를 입력하고 로그인하세요.");
}

struct IrDialog {
    bms::ir::ChartKey chart;
    std::filesystem::path catalogPath;
    std::wstring title;
    std::optional<bms::ir::Score> score;
    std::future<bms::ir::Reply> pending;
    int action{};
    bms::ir::SavedAccount account; // of a login on its way, saved once the server accepts it
    std::filesystem::path chartFile; // of the chart played, when it may be uploaded to register it
};

// Sends the chart file just played so the server can register it; returns what to tell the player, empty when done.
std::wstring irUploadChart(const bms::ir::ServerAddress& server, const std::wstring& token,
        const bms::ir::ChartKey& chart, const std::filesystem::path& file) {
    try {
        std::error_code failure;
        const auto size = std::filesystem::file_size(file, failure);
        if (failure || size == 0) return L"채보 파일을 읽지 못했습니다.";
        if (size > bms::ir::maxRegistrationBytes) return bms::ir::statusError(400, "chart_too_large");
        std::string bytes(static_cast<std::size_t>(size), '\0');
        std::ifstream stream(file, std::ios::binary);
        if (!stream.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) return L"채보 파일을 읽지 못했습니다.";
        if (bms::detail::bcryptHexDigest(BCRYPT_SHA256_ALGORITHM, bytes.data(), bytes.size()) != chart.id)
            return bms::ir::statusError(400, "file_mismatch");
        return bms::ir::registerChart(server, token, chart, std::move(bytes));
    } catch (const std::exception&) {
        return L"채보 파일을 읽지 못했습니다.";
    }
}

// Sends a score with a v2 session; a chart the server does not know is registered from its file and sent again.
bms::ir::Reply irSendScore(const bms::ir::ServerAddress& server, const std::wstring& token, const bms::ir::ChartKey& chart,
        const bms::ir::Score& score, const std::filesystem::path& chartFile) {
    using namespace bms::ir;
    auto reply = request(server, token, chart, score, false);
    if (chartFile.empty() || reply.error != statusError(422)) return reply;
    const auto failure = irUploadChart(server, token, chart, chartFile);
    if (!failure.empty()) return failure == statusError(404) ? reply : Reply{{}, {}, failure};
    reply = request(server, token, chart, score, false);
    reply.registered = reply.error.empty();
    return reply;
}

// ---- automatic submission (Settings > Player), as beatoraja's IR send mode ----
// 0 off, 1 every eligible result, 2 cleared results, 3 results that beat the saved record.
constexpr int irAutoSubmitModes = 4;
int irAutoSubmitMode() {
    if (gSettingsFile.empty()) return 0;
    return std::clamp(static_cast<int>(GetPrivateProfileIntW(L"InternetRanking", L"AutoSubmit", 0, gSettingsFile.c_str())),
        0, irAutoSubmitModes - 1);
}
// Called once a result has opened and its record is saved. Never blocks; irSkinTick takes the reply.
void irAutoSubmitResult(bool cleared, bool improved) {
    ++gIrResultSerial;
    const int mode = irAutoSubmitMode();
    if (!mode || !gIrResult || gIrSessionToken.empty() || gIrLegacySession || gIrAutoSubmit.valid()) return;
    if ((mode == 2 && !cleared) || (mode == 3 && !improved)) return;
    if (gActiveChartIndex < 0 || gActiveChartIndex >= static_cast<int>(gCharts.size())) return;
    const auto& chart = gCharts[static_cast<size_t>(gActiveChartIndex)];
    if (chart.catalogOnly || bms::dpOptionBattle(bms::dpOptionFromInt(chart.dpOption))) return;
    const auto key = bms::ir::chartKey(chart, gResultScore.noteCount());
    const auto server = bms::ir::parseAddress(gIrSessionAddress);
    if (!key.valid() || !server) return;
    const auto file = !bms::ir::registrationBlocker(chart) && bms::ir::uploadableFormat(chart.path) ? chart.path : std::filesystem::path{};
    try {
        std::packaged_task<bms::ir::Reply()> task(
            [server = *server, token = gIrSessionToken, key, score = *gIrResult, file]() -> bms::ir::Reply {
                try { return irSendScore(server, token, key, score, file); }
                catch (const std::wstring& error) { return {{}, {}, error}; }
                catch (const std::exception&) { return {{}, {}, L"IR 요청을 완료하지 못했습니다."}; }
            });
        gIrAutoSubmit = task.get_future();
        std::thread(std::move(task)).detach();
        gIrAutoSubmitResult = gIrResultSerial;
        irSkinStart();
    } catch (const std::exception&) {}
}

std::wstring irScoreText(const bms::ir::Score& score) {
    auto text = std::to_wstring(score.ex) + L"   /   " + std::to_wstring(score.accuracy);
    if (score.lamp) text += L"   /   " + bms::ir::lampText(score.lamp) + L"   /   " + std::to_wstring(score.combo);
    return text;
}

std::wstring irRowText(const bms::ir::Row& row) {
    return uiFormat(L"{0}위   /   {1}", row.rank, row.alias + L"   /   " + irScoreText(row.score));
}

void setIrBusy(HWND dialog, const IrDialog& state, bool busy) {
    for (int id : {IDC_IR_ADDRESS, IDC_IR_TOKEN, IDC_IR_ALIAS, IDC_IR_REFRESH, IDC_IR_LOGIN, IDC_IR_REGISTER,
            IDC_IR_LOGOUT, IDC_IR_HISTORY, IDC_IR_RIVALS, IDC_IR_RIVAL_ALIAS, IDC_IR_RIVAL_ADD, IDC_IR_RIVAL_DELETE})
        EnableWindow(GetDlgItem(dialog, id), !busy);
    EnableWindow(GetDlgItem(dialog, IDC_IR_SUBMIT), !busy && state.score.has_value());
}

void irStatus(HWND dialog, std::wstring_view text) { SetDlgItemTextW(dialog, IDC_IR_STATUS, uiText(text).c_str()); }

void startIrRequest(HWND dialog, IrDialog& state, int action) {
    const bool submit = action == IDC_IR_SUBMIT;
    const bool account = action == IDC_IR_LOGIN || action == IDC_IR_REGISTER;
    const bool rivalEdit = action == IDC_IR_RIVAL_ADD || action == IDC_IR_RIVAL_DELETE;
    if (state.pending.valid() || (submit && !state.score)) return;
    wchar_t address[1024]{}, password[257]{}, alias[25]{};
    GetDlgItemTextW(dialog, IDC_IR_ADDRESS, address, static_cast<int>(std::size(address)));
    GetDlgItemTextW(dialog, rivalEdit ? IDC_IR_RIVAL_ALIAS : IDC_IR_ALIAS,
        alias, static_cast<int>(std::size(alias)));
    GetDlgItemTextW(dialog, IDC_IR_TOKEN, password, static_cast<int>(std::size(password)));
    const auto server = bms::ir::parseAddress(address);
    auto token = gIrSessionAddress == address ? gIrSessionToken : std::wstring{};
    const bool suppliedLegacy = (submit || action == IDC_IR_REFRESH) && !alias[0] && bms::ir::validToken(password);
    const bool legacy = suppliedLegacy || (!token.empty() && gIrLegacySession);
    if (suppliedLegacy) token = password;
    // An empty password signs in with the saved one, for this server and name only.
    if (action == IDC_IR_LOGIN && !password[0]) {
        if (const auto saved = bms::ir::loadAccount(gSettingsFile);
                saved && saved->server == address && saved->alias == alias) {
            auto remembered = bms::ir::openPassword(*saved);
            wcsncpy_s(password, remembered.c_str(), _TRUNCATE);
            SecureZeroMemory(remembered.data(), remembered.size() * sizeof(wchar_t));
        }
    }
    const bool usableAccount = account && bms::ir::validAlias(alias);
    auto credentials = usableAccount ? bms::ir::accountBody(alias, password) : std::string{};
    auto sealed = usableAccount && password[0] ? bms::ir::sealPassword(address, alias, password) : std::wstring{};
    const bool hasPassword = password[0] != L'\0';
    SecureZeroMemory(password, sizeof(password));
    // Signing out forgets the password even when no session is left to close.
    if (action == IDC_IR_LOGOUT) {
        ++gIrAccountGeneration;
        gIrLoginError.clear();
        bms::ir::forgetPassword(gSettingsFile);
    }
    const wchar_t* problem = nullptr;
    if (action == IDC_IR_LOGOUT && (token.empty() || legacy)) problem = L"저장한 비밀번호를 지웠습니다.";
    else if (!server) problem = L"HTTPS 서버 주소를 입력하세요. 로컬 테스트는 HTTP를 쓸 수 있습니다.";
    else if ((account || rivalEdit) && !bms::ir::validAlias(alias)) problem = L"이름은 영문 소문자, 숫자, 밑줄 3~24자로 입력하세요.";
    else if (account && !hasPassword) problem = L"비밀번호를 입력하세요.";
    else if (!account && (token.empty() || (legacy && !submit && action != IDC_IR_REFRESH)))
        problem = L"먼저 IR 계정에 로그인하세요.";
    if (problem) { irStatus(dialog, problem); return; }
    const auto score = submit ? state.score : std::nullopt;
    if (!SetTimer(dialog, 1, 100, nullptr)) {
        irStatus(dialog, L"IR 요청을 시작하지 못했습니다.");
        return;
    }
    try {
        std::packaged_task<bms::ir::Reply()> task(
            [server = *server, token, chart = state.chart, path = state.catalogPath, chartFile = state.chartFile, score, action,
                    account, rivalEdit, legacy, own = uiText(L"내 최고 기록"), none = uiText(L"기록 없음"),
                    alias = std::wstring(alias), credentials = std::move(credentials)]() mutable {
                using namespace bms::ir;
                try {
                    if (account)
                        return irRequestSession(server, action == IDC_IR_LOGIN ? L"/v2/login" : L"/v2/register",
                            std::move(credentials));
                    if (action == IDC_IR_LOGOUT) {
                        requestJson(server, token, L"/v2/logout", L"POST");
                        return Reply{};
                    }
                    if (rivalEdit) {
                        requestJson(server, token, L"/v2/rivals/" + alias, action == IDC_IR_RIVAL_ADD ? L"PUT" : L"DELETE");
                        return Reply{};
                    }
                    if (!path.empty()) {
                        const auto parsed = bms::BmsParser(false, 0, false).parse(path);
                        chart = bms::ir::chartKey(parsed.chart, bms::chartSummary(parsed.chart).judgementNotes);
                    }
                    if (!chart.valid()) return Reply{{}, {}, L"이 채보의 IR 식별 정보를 확인할 수 없습니다."};
                    if (action != IDC_IR_HISTORY && action != IDC_IR_RIVALS) {
                        // An unregistered chart is registered on the spot and the same attempt is sent again.
                        if (score && !legacy) return irSendScore(server, token, chart, *score, chartFile);
                        return request(server, token, chart, score, legacy);
                    }
                    const bool history = action == IDC_IR_HISTORY;
                    const auto data = requestJson(server, token, std::wstring(history ? L"/v2/history/" : L"/v2/rivals/") +
                        chart.id + L"/" + std::to_wstring(chart.notes), L"GET");
                    const auto& rows = data[history ? L"plays" : L"rivals"];
                    if (rows.type != bms::JsonValue::Type::Array || rows.array.size() > 20)
                        return Reply{{}, {}, L"IR 서버 응답을 읽지 못했습니다."};
                    const auto displayScore = [notes = chart.notes, &none](const bms::JsonValue& row) {
                        if (row[L"ex_score"].type == bms::JsonValue::Type::Null) return none;
                        const auto bounded = [&row](const wchar_t* key, int max) {
                            const auto value = row[key].num(-1);
                            if (value < 0 || value > max || value != std::floor(value)) throw std::runtime_error("invalid score");
                            return static_cast<int>(value);
                        };
                        return irScoreText({bounded(L"ex_score", 2 * notes), bounded(L"accuracy_score", 1'000'000),
                            bounded(L"lamp", 8), bounded(L"combo", 10'000'000)});
                    };
                    Reply reply;
                    if (!history) reply.details.push_back(own + L"   /   " + displayScore(data[L"own"]));
                    for (const auto& row : rows.array) {
                        const auto label = row[history ? L"played_at_utc" : L"alias"].str();
                        if (label.empty() || label.size() > 24 ||
                            label.find_first_of(L"\r\n\t") != std::wstring::npos) throw std::runtime_error("invalid label");
                        reply.details.push_back(label + L"   /   " + displayScore(row));
                    }
                    return reply;
                } catch (const std::wstring& error) {
                    return Reply{{}, {}, error};
                }
            });
        auto pending = task.get_future();
        std::thread(std::move(task)).detach();
        state.pending = std::move(pending);
    } catch (const std::exception&) {
        KillTimer(dialog, 1);
        irStatus(dialog, L"IR 요청을 시작하지 못했습니다.");
        return;
    }
    state.action = action;
    if (account) state.account = {address, alias, std::move(sealed)};
    if (account || suppliedLegacy || gIrSessionAddress != address) ++gIrAccountGeneration;
    irUseServer(address);
    if (suppliedLegacy) { gIrSessionToken = token; gIrLegacySession = true; irSkinStart(); }
    SetDlgItemTextW(dialog, IDC_IR_TOKEN, L"");
    SendDlgItemMessageW(dialog, IDC_IR_LIST, LB_RESETCONTENT, 0, 0);
    SetDlgItemTextW(dialog, IDC_IR_OWN, L"");
    irStatus(dialog, L"IR 요청 처리 중…");
    SetFocus(GetDlgItem(dialog, IDCANCEL));
    setIrBusy(dialog, state, true);
}

INT_PTR CALLBACK irDialogProc(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<IrDialog*>(GetWindowLongPtrW(dialog, DWLP_USER));
    switch (message) {
    case WM_INITDIALOG: {
        themeUtility(dialog);
        // The labels and buttons, from the Korean text of the dialog template.
        SetWindowTextW(dialog, uiText(L"Soluthm 인터넷 랭킹").c_str());
        EnumChildWindows(dialog, [](HWND child, LPARAM) -> BOOL {
            wchar_t type[16]{}, text[128]{};
            GetClassNameW(child, type, static_cast<int>(std::size(type)));
            GetWindowTextW(child, text, static_cast<int>(std::size(text)));
            if (_wcsicmp(type, L"EDIT") != 0 && text[0]) SetWindowTextW(child, uiText(text).c_str());
            return TRUE;
        }, 0);
        state = reinterpret_cast<IrDialog*>(lParam);
        SetDlgItemTextW(dialog, IDC_IR_CHART, state->title.c_str());
        SendDlgItemMessageW(dialog, IDC_IR_ADDRESS, EM_SETLIMITTEXT, 1023, 0);
        SendDlgItemMessageW(dialog, IDC_IR_TOKEN, EM_SETLIMITTEXT, 256, 0);
        SendDlgItemMessageW(dialog, IDC_IR_ALIAS, EM_SETLIMITTEXT, 24, 0);
        SendDlgItemMessageW(dialog, IDC_IR_RIVAL_ALIAS, EM_SETLIMITTEXT, 24, 0);
        wchar_t savedAddress[1024]{};
        GetPrivateProfileStringW(L"InternetRanking", L"Server", L"", savedAddress,
            static_cast<DWORD>(std::size(savedAddress)), gSettingsFile.c_str());
        SetDlgItemTextW(dialog, IDC_IR_ADDRESS, gIrSessionAddress.empty() ? savedAddress : gIrSessionAddress.c_str());
        if (const auto saved = bms::ir::loadAccount(gSettingsFile))
            SetDlgItemTextW(dialog, IDC_IR_ALIAS, saved->alias.c_str());
        const auto session = irSessionText();
        const auto status = state->score ?
            uiFormat(L"이번 결과  EX {0}   /   정확도 {1}", state->score->ex, state->score->accuracy) :
            (gShowingResult ? std::wstring(L"이 결과는 IR에 제출할 수 없습니다.") : session);
        irStatus(dialog, status);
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
        if (HIWORD(wParam) == BN_CLICKED) {
            switch (LOWORD(wParam)) {
            case IDC_IR_REFRESH: case IDC_IR_SUBMIT: case IDC_IR_LOGIN: case IDC_IR_REGISTER:
            case IDC_IR_LOGOUT: case IDC_IR_HISTORY: case IDC_IR_RIVALS: case IDC_IR_RIVAL_ADD: case IDC_IR_RIVAL_DELETE:
                startIrRequest(dialog, *state, LOWORD(wParam));
                return TRUE;
            }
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
                SetDlgItemTextW(dialog, IDC_IR_OWN, uiFormat(L"내 기록  {0}", irRowText(*response.own)).c_str());
            for (const auto& line : response.details)
                SendDlgItemMessageW(dialog, IDC_IR_LIST, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
            if (response.error.empty() && !response.token.empty()) irAcceptSession(response.token, state->account);
            if (response.error == bms::ir::statusError(401) && state->action != IDC_IR_LOGIN &&
                    state->action != IDC_IR_REGISTER && !gIrLegacySession)
                irSessionExpired();
            if (response.error.empty() && state->action == IDC_IR_LOGOUT) {
                gIrSessionToken.clear();
                irSkinInvalidate();
                gIrResultSubmitted = false;
            }
            if (response.error.empty() && (state->action == IDC_IR_REFRESH || state->action == IDC_IR_SUBMIT)) {
                irSkinStore(response, state->action == IDC_IR_SUBMIT);
                if (gShowingResult && state->action == IDC_IR_SUBMIT) gIrResultSubmitted = true;
            }
            irStatus(dialog, !response.error.empty() ? response.error.c_str() :
                state->action == IDC_IR_SUBMIT ? (response.registered ?
                    L"채보를 자동 등록하고 제출했습니다. 내 최고 기록을 표시합니다." :
                    L"제출했습니다. 내 최고 기록을 표시합니다.") :
                state->action == IDC_IR_HISTORY ? L"이 채보의 최근 플레이를 표시합니다 (UTC)." :
                state->action == IDC_IR_RIVALS ? L"이 채보의 라이벌 최고 기록을 표시합니다." :
                state->action != IDC_IR_REFRESH ? L"완료했습니다." :
                response.top.empty() ? L"아직 등록된 기록이 없습니다." : L"상위 20명을 표시합니다.");
        } catch (const std::exception&) {
            irStatus(dialog, L"IR 요청을 완료하지 못했습니다.");
        }
        return TRUE;
    case WM_CLOSE:
        EndDialog(dialog, 0);
        return TRUE;
    }
    return FALSE;
}

bool irScreenAvailable() {
    if (gStartupSplash || gPlaying || gLoading || gSettingsWindow || gSettingsFolder >= 0 ||
        gRmlSettingsPageActive || gCapturingBindings || gSongInfoVisible) return false;
    if (gShowingResult && (gResultFade.active() || gCourseResultShown || gResultRetryKey)) return false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (lr2SkinSelectShowing() || lr2KeyConfigShowing() || gLr2SearchEditing || lr2SelectInputLocked(WM_KEYDOWN) ||
        gLr2SelectFadeAt != std::chrono::steady_clock::time_point{} ||
        gLr2ResultExitStart != std::chrono::steady_clock::time_point{}) return false;
#endif
    return true;
}

void syncIrSkinButton(int width) {
    if (!irScreenAvailable() || width < ui(180) || (gShowingResult && beatorajaResultSkinActive())) {
        if (IsWindowVisible(gIrSkinButton)) ShowWindow(gIrSkinButton, SW_HIDE);
        return;
    }
    const int index = gShowingResult ? gActiveChartIndex : selectedIndex();
    const bool visible = index >= 0 && index < static_cast<int>(gCharts.size()) &&
        !bms::dpOptionBattle(bms::dpOptionFromInt(gCharts[static_cast<size_t>(index)].dpOption));
    if (!visible) {
        if (IsWindowVisible(gIrSkinButton)) ShowWindow(gIrSkinButton, SW_HIDE);
        return;
    }
    std::wstring title = L"IR (F11)";
    if (gShowingResult) {
        if (const auto rank = irSkinView()->rank) title += uiFormat(L" · {0}위", *rank);
    }
    if (gShowingResult && gIrResultSubmitted) title += uiText(L" · 제출됨");
    wchar_t previous[80]{};
    GetWindowTextW(gIrSkinButton, previous, static_cast<int>(std::size(previous)));
    if (title != previous) SetWindowTextW(gIrSkinButton, title.c_str());
    const int margin = ui(12), buttonWidth = ui(156), height = ui(30);
    const int top = margin + topMenuBarInset();
    const RECT target{width-margin-buttonWidth, top, width-margin, top+height};
    RECT current{};
    GetWindowRect(gIrSkinButton, &current);
    MapWindowPoints(nullptr, gWindow, reinterpret_cast<POINT*>(&current), 2);
    if (!EqualRect(&target, &current) || !IsWindowVisible(gIrSkinButton))
        SetWindowPos(gIrSkinButton, HWND_TOP, target.left, target.top, buttonWidth, height,
            SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

bool openInternetRanking() {
    if (!irScreenAvailable() || gIrDialogOpen) return false;
    const int index = gShowingResult ? gActiveChartIndex : selectedIndex();
    if (index < 0 || index >= static_cast<int>(gCharts.size())) {
        uiMessageBox(gWindow, L"순위를 볼 채보를 선택하세요.", L"Soluthm IR", MB_OK | MB_ICONINFORMATION);
        return true;
    }
    const auto& chart = gCharts[static_cast<size_t>(index)];
    if (bms::dpOptionBattle(bms::dpOptionFromInt(chart.dpOption))) {
        uiMessageBox(gWindow, L"BATTLE 플레이는 IR 대상이 아닙니다.", L"Soluthm IR", MB_OK | MB_ICONINFORMATION);
        return true;
    }
    IrDialog state;
    if (!gShowingResult && chart.catalogOnly) state.catalogPath = chart.path;
    else state.chart = bms::ir::chartKey(chart, gShowingResult ? gResultScore.noteCount() : bms::chartSummary(chart).judgementNotes);
    if (state.catalogPath.empty() && !state.chart.valid()) {
        uiMessageBox(gWindow, L"이 채보의 IR 식별 정보를 확인할 수 없습니다.", L"Soluthm IR", MB_OK | MB_ICONINFORMATION);
        return true;
    }
    state.title = chart.title + (chart.subtitle.empty() ? L"" : L" " + chart.subtitle);
    if (gShowingResult) state.score = gIrResult;
    if (gShowingResult && !chart.catalogOnly && !bms::ir::registrationBlocker(chart) && bms::ir::uploadableFormat(chart.path))
        state.chartFile = chart.path;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    const auto openedAt = std::chrono::steady_clock::now();
#endif
    gIrDialogOpen = true;
    const auto shown = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_INTERNET_RANKING),
        gWindow, irDialogProc, reinterpret_cast<LPARAM>(&state));
    gIrDialogOpen = false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (gShowingResult && gLr2ResultStart != std::chrono::steady_clock::time_point{})
        gLr2ResultStart += std::chrono::steady_clock::now() - openedAt;
#endif
    InvalidateRect(gWindow, nullptr, FALSE);
    if (shown == -1) uiMessageBox(gWindow, L"IR 창을 열지 못했습니다.", L"Soluthm IR", MB_OK | MB_ICONERROR);
    return true;
}

bool handleInternetRankingShortcut(const MSG& message) {
    if ((message.message != WM_KEYDOWN && message.message != WM_SYSKEYDOWN) ||
        message.wParam != VK_F11 || (message.lParam & (1LL << 29)) ||
        (message.hwnd != gWindow && !IsChild(gWindow, message.hwnd))) return false;
    if (message.lParam & (1LL << 30)) return true;
    return openInternetRanking();
}
