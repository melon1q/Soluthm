// The settings Player page, laid out like beatoraja's player and IR settings. Included by SettingsWindow.inl
// before SettingsRmlPage.inl. The IR account is the one the ranking window (F11) uses: signing in here
// saves it the same way, and the game signs in with it again at every start.
constexpr int playerSettingsCategory = 7;
constexpr UINT_PTR ID_PLAYER_IR_TIMER = 0xB5A1;

struct PlayerIrRequest {
    std::future<bms::ir::Reply> pending;
    std::string action;
    bms::ir::SavedAccount account; // of a login or registration, saved once the server accepts it
    unsigned generation{};
};
PlayerIrRequest gPlayerIrRequest;
std::wstring gPlayerIrMessage;

std::wstring playerWide(const std::string& text) {
    if (text.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(std::max(length, 0)), L'\0');
    if (length > 0) MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), length);
    return out;
}
std::string playerUtf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(std::max(length, 0)), '\0');
    if (length > 0) WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), length, nullptr, nullptr);
    return out;
}
std::wstring playerTrimmed(std::wstring text) {
    const auto first = text.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos) return {};
    return text.substr(first, text.find_last_not_of(L" \t\r\n") - first + 1);
}

// The player's own name, kept apart from the IR user ID as beatoraja keeps it in the player config.
constexpr std::size_t playerNameLimit = 32;
std::wstring playerName() {
    wchar_t value[playerNameLimit + 1]{};
    GetPrivateProfileStringW(L"Player", L"Name", L"", value, static_cast<DWORD>(std::size(value)), gSettingsFile.c_str());
    return value;
}
// What skins show as the player: the name, or the IR user ID without one. Skins ask every frame, so it is
// read from the settings file only after a change.
std::wstring displayPlayerName() {
    if (gDisplayPlayerNameStale && !gSettingsFile.empty()) {
        gDisplayPlayerName = playerName();
        if (gDisplayPlayerName.empty())
            if (const auto saved = bms::ir::loadAccount(gSettingsFile)) gDisplayPlayerName = saved->alias;
        gDisplayPlayerNameStale = false;
    }
    return gDisplayPlayerName;
}

// Saved as typed; surrounding spaces are dropped and the length is capped.
void savePlayerName(const std::string& typed) {
    auto name = playerTrimmed(playerWide(typed));
    std::erase_if(name, [](wchar_t c) { return c < L' '; });
    if (name.size() > playerNameLimit) name.resize(playerNameLimit);
    if (!gSettingsFile.empty()) WritePrivateProfileStringW(L"Player", L"Name", name.empty() ? nullptr : name.c_str(), gSettingsFile.c_str());
    gDisplayPlayerNameStale = true;
}

// ---- player profiles (beatoraja's player list) ----
// The default profile is the root settings file; the others are players\<id>\ folders beside it.
std::wstring gProfileSelection;      // the profile picked in the list ("" the default one)
std::wstring gProfileMessage;

std::wstring profileNameIn(const std::filesystem::path& settings) {
    wchar_t value[playerNameLimit + 1]{};
    GetPrivateProfileStringW(L"Player", L"Name", L"", value, static_cast<DWORD>(std::size(value)), settings.c_str());
    return value;
}
// The profiles there are, the default one first, then by id.
std::vector<std::wstring> profileIds() {
    std::vector<std::wstring> ids{L""};
    const auto root = rootSettingsFile();
    if (!soluthm::profilesEnabled() || root.empty()) return ids;
    std::error_code error;
    for (std::filesystem::directory_iterator it(root.parent_path() / L"players", error), end; !error && it != end; it.increment(error)) {
        const auto id = it->path().filename().wstring();
        std::error_code status;
        if (soluthm::validProfileId(id) && std::filesystem::is_regular_file(soluthm::profileSettingsPath(root, id), status))
            ids.push_back(id);
    }
    std::sort(ids.begin() + 1, ids.end(), [](const auto& a, const auto& b) { return a.size() != b.size() ? a.size() < b.size() : a < b; });
    return ids;
}
std::wstring currentProfile() { return soluthm::profilesEnabled() ? soluthm::currentProfileId(rootSettingsFile()) : std::wstring{}; }
std::string profileLabel(const std::wstring& id) {
    auto name = profileNameIn(soluthm::profileSettingsPath(rootSettingsFile(), id));
    std::string label = name.empty() ? (id.empty() ? settingsText("기본 프로필") : playerUtf8(id)) : playerUtf8(name);
    if (id.empty()) label += " (" + settingsText("기본") + ")";
    if (id == currentProfile()) label += "  · " + settingsText("사용 중");
    return label;
}

void syncProfileSettings() {
    const auto ids = profileIds();
    if (std::find(ids.begin(), ids.end(), gProfileSelection) == ids.end()) gProfileSelection = currentProfile();
    std::vector<std::pair<std::string, std::string>> options;
    for (const auto& id : ids) options.emplace_back(id.empty() ? "default" : playerUtf8(id), profileLabel(id));
    gRmlSettingsPage.setOptions("profile-list", options);
    gRmlSettingsPage.setValue("profile-list", gProfileSelection.empty() ? "default" : playerUtf8(gProfileSelection));
    const bool idle = soluthm::profilesEnabled() && !gPlaying && !gShowingResult && !gLoading;
    const bool other = gProfileSelection != currentProfile();
    gRmlSettingsPage.setEnabled("profile-switch", idle && other);
    gRmlSettingsPage.setEnabled("profile-delete", idle && other && !gProfileSelection.empty());
    gRmlSettingsPage.setEnabled("profile-create", idle);
    gRmlSettingsPage.setEnabled("profile-new-name", idle);
    const char* state = !soluthm::profilesEnabled() ? "이 실행에서는 설정 파일이 지정되어 프로필을 바꿀 수 없습니다." :
        "프로필마다 설정, 키, 기록, 리플레이, 즐겨찾기, IR 계정을 따로 씁니다. 곡 폴더 색인과 난이도표 데이터는 함께 씁니다.";
    auto text = settingsText(state);
    if (!gProfileMessage.empty()) text += "\n" + settingsText(playerUtf8(gProfileMessage));
    gRmlSettingsPage.setText("profile-status", text);
}

// A new profile starts from this one's settings (display, sound, keys, song folders, skins) without its
// IR account, records, replays or favorites, as a new beatoraja player does.
void createProfile() {
    auto name = playerTrimmed(playerWide(gRmlSettingsPage.value("profile-new-name")));
    std::erase_if(name, [](wchar_t c) { return c < L' '; });
    if (name.size() > playerNameLimit) name.resize(playerNameLimit);
    if (name.empty()) { gProfileMessage = L"새 프로필의 플레이어 이름을 입력하세요."; return; }
    const auto root = rootSettingsFile();
    const auto ids = profileIds();
    if (ids.size() >= 32) { gProfileMessage = L"프로필은 32개까지 만들 수 있습니다."; return; }
    std::wstring id;
    for (int n = 2; id.empty(); ++n)
        if (std::find(ids.begin(), ids.end(), L"p" + std::to_wstring(n)) == ids.end()) id = L"p" + std::to_wstring(n);
    const auto settings = soluthm::profileSettingsPath(root, id);
    // Values still held by the open windows go to this profile's file first.
    if (IsWindow(gWindow)) SendMessageW(gWindow, WM_APPLY_SETTINGS, 0, 0);
    saveDisplaySettings();
    std::error_code error;
    std::filesystem::create_directories(settings.parent_path(), error);
    if (!error) std::filesystem::copy_file(gSettingsFile, settings, std::filesystem::copy_options::overwrite_existing, error);
    if (error || !soluthm::ensureUnicodeSettingsFile(settings, true)) {
        std::filesystem::remove_all(settings.parent_path(), error);
        gProfileMessage = L"새 프로필을 만들지 못했습니다.";
        return;
    }
    for (const wchar_t* key : {L"LoginServer", L"Alias", L"Password", L"AutoSubmit"})
        WritePrivateProfileStringW(L"InternetRanking", key, nullptr, settings.c_str());
    WritePrivateProfileStringW(L"Player", L"Name", name.c_str(), settings.c_str());
    for (const wchar_t* file : {L"lr2-skins.txt", L"ignored.txt"}) {
        std::error_code copied;
        if (std::filesystem::is_regular_file(gSettingsFile.parent_path() / file, copied))
            std::filesystem::copy_file(gSettingsFile.parent_path() / file, settings.parent_path() / file,
                std::filesystem::copy_options::overwrite_existing, copied);
    }
    gProfileSelection = id;
    gRmlSettingsPage.setValue("profile-new-name", "");
    gProfileMessage = L"새 프로필을 만들었습니다. 전환을 누르면 그 프로필로 다시 시작합니다.";
}

// Switching starts the game again: every setting is read once at start, so nothing is left half-changed.
void switchProfile() {
    if (gPlaying || gShowingResult || gLoading || gProfileSelection == currentProfile()) return;
    const std::wstring question = L"'" + playerWide(profileLabel(gProfileSelection)) + L"' " +
        playerWide(settingsText("프로필로 전환합니다. Soluthm을 다시 시작할까요?"));
    if (MessageBoxW(gSettingsWindow, question.c_str(), L"Soluthm", MB_ICONQUESTION | MB_YESNO) != IDYES) return;
    const auto file = soluthm::profilesFile(rootSettingsFile());
    if (!WritePrivateProfileStringW(L"Profiles", L"Current", gProfileSelection.empty() ? nullptr : gProfileSelection.c_str(), file.c_str()) &&
            !gProfileSelection.empty()) {
        gProfileMessage = L"프로필을 바꾸지 못했습니다.";
        return;
    }
    gRestartForProfile = true;
    PostMessageW(gSettingsWindow, WM_CLOSE, 0, 0);
    PostMessageW(gWindow, WM_CLOSE, 0, 0);
}

// Never the default or the one in use; the folder goes to the Recycle Bin, so it can be restored.
void deleteProfile() {
    const auto id = gProfileSelection;
    if (id.empty() || id == currentProfile() || !soluthm::validProfileId(id)) return;
    const std::wstring question = L"'" + playerWide(profileLabel(id)) + L"' " +
        playerWide(settingsText("프로필의 설정, 기록, 리플레이를 휴지통으로 옮깁니다. 계속할까요?"));
    if (MessageBoxW(gSettingsWindow, question.c_str(), L"Soluthm", MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) return;
    auto folder = soluthm::profileSettingsPath(rootSettingsFile(), id).parent_path().wstring();
    folder.push_back(L'\0'); // SHFileOperation takes a double-terminated list
    SHFILEOPSTRUCTW operation{};
    operation.hwnd = gSettingsWindow;
    operation.wFunc = FO_DELETE;
    operation.pFrom = folder.c_str();
    operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    const bool removed = SHFileOperationW(&operation) == 0 && !operation.fAnyOperationsAborted;
    gProfileMessage = removed ? L"프로필을 휴지통으로 옮겼습니다." : L"프로필을 지우지 못했습니다.";
    if (removed) gProfileSelection = currentProfile();
}

// Fills the fields from the saved account. Only when the page is built: later syncs must not undo typing.
void fillPlayerSettings() {
    gRmlSettingsPage.setValue("player-name", playerUtf8(playerName()));
    wchar_t savedAddress[1024]{};
    GetPrivateProfileStringW(L"InternetRanking", L"Server", L"", savedAddress,
        static_cast<DWORD>(std::size(savedAddress)), gSettingsFile.c_str());
    gRmlSettingsPage.setValue("ir-server", playerUtf8(gIrSessionAddress.empty() ? savedAddress : gIrSessionAddress));
    const auto saved = bms::ir::loadAccount(gSettingsFile);
    gRmlSettingsPage.setValue("ir-alias", saved ? playerUtf8(saved->alias) : std::string{});
    gRmlSettingsPage.setValue("ir-password", "");
    gRmlSettingsPage.setOptions("ir-auto-submit", {{"0", settingsText("끔")}, {"1", settingsText("항상")},
        {"2", settingsText("클리어 시")}, {"3", settingsText("기록 갱신 시")}});
    gRmlSettingsPage.setValue("ir-auto-submit", std::to_string(irAutoSubmitMode()));
}

void syncPlayerSettings() {
    if (!gRmlSettingsPage.window()) return;
    if (gSettingsCategory == playerSettingsCategory) syncProfileSettings(); // lists folders: only for this page
    const bool busy = gPlayerIrRequest.pending.valid();
    const bool signedIn = !gIrSessionToken.empty() && !gIrLegacySession;
    const auto saved = bms::ir::loadAccount(gSettingsFile);
    // The player name first, with the IR ID beside it when signed in.
    const auto name = playerName();
    std::string shown = !name.empty() ? playerUtf8(name) : signedIn && saved ? playerUtf8(saved->alias) : settingsText("(이름 없음)");
    shown += signedIn && saved ? "  ·  IR: " + playerUtf8(saved->alias) : "  ·  " + settingsText("(로그인하지 않음)");
    gRmlSettingsPage.setText("ir-player", shown);
    // The ranking window's wording; a server's own error is shown as it came.
    auto state = busy ? settingsText("IR 요청 처리 중…") :
        !gIrSessionToken.empty() ? settingsText("로그인되어 있습니다.") :
        gIrLogin.valid() ? settingsText("저장한 계정으로 로그인하는 중입니다.") :
        !gIrLoginError.empty() ? settingsText("자동 로그인 실패:") + " " + settingsStatusText(playerUtf8(gIrLoginError)) :
        settingsText("서버 주소를 입력하고 로그인하세요.");
    if (!busy && !gPlayerIrMessage.empty()) state += "\n" + settingsStatusText(playerUtf8(gPlayerIrMessage));
    gRmlSettingsPage.setText("ir-state", state);
    for (const char* id : {"ir-server", "ir-alias", "ir-password", "ir-login", "ir-register"})
        gRmlSettingsPage.setEnabled(id, !busy);
    gRmlSettingsPage.setEnabled("ir-logout", !busy && (signedIn || (saved && !saved->sealed.empty())));
    for (const char* id : {"ir-rival", "ir-rival-add", "ir-rival-delete"}) gRmlSettingsPage.setEnabled(id, !busy && signedIn);
}

void CALLBACK playerIrTick(HWND window, UINT, UINT_PTR, DWORD) {
    auto& request = gPlayerIrRequest;
    if (!request.pending.valid()) { KillTimer(window, ID_PLAYER_IR_TIMER); return; }
    if (request.pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    KillTimer(window, ID_PLAYER_IR_TIMER);
    bms::ir::Reply reply;
    try { reply = request.pending.get(); } catch (const std::exception&) { reply.error = L"IR 요청을 완료하지 못했습니다."; }
    if (request.generation != gIrAccountGeneration) return; // another account action came after it
    const bool account = request.action == "ir-login" || request.action == "ir-register";
    if (!reply.error.empty()) {
        gPlayerIrMessage = reply.error;
        if (!account && reply.error == bms::ir::statusError(401)) irSessionExpired();
    } else if (account) {
        irAcceptSession(reply.token, request.account);
        gPlayerIrMessage = request.action == "ir-register" ? L"회원가입하고 로그인했습니다." : L"로그인했습니다.";
    } else {
        gPlayerIrMessage = request.action == "ir-rival-add" ? L"라이벌을 추가했습니다." : L"라이벌을 삭제했습니다.";
    }
    request.account = {};
    if (gRmlSettingsPageActive) syncPlayerSettings();
}

void startPlayerIrRequest(const std::string& action) {
    if (gPlayerIrRequest.pending.valid()) return;
    const bool account = action == "ir-login" || action == "ir-register";
    const bool rival = action == "ir-rival-add" || action == "ir-rival-delete";
    const auto address = playerTrimmed(playerWide(gRmlSettingsPage.value("ir-server")));
    const auto alias = playerTrimmed(playerWide(gRmlSettingsPage.value(rival ? "ir-rival" : "ir-alias")));
    auto typed = gRmlSettingsPage.value("ir-password");
    auto password = playerWide(typed);
    SecureZeroMemory(typed.data(), typed.size());
    gRmlSettingsPage.setValue("ir-password", "");
    const auto finish = [&](const wchar_t* message) {
        SecureZeroMemory(password.data(), password.size() * sizeof(wchar_t));
        gPlayerIrMessage = message;
        syncPlayerSettings();
    };
    if (action == "ir-logout") {
        // Signing out forgets the password and ends the session here at once; the server is told if one is open.
        ++gIrAccountGeneration;
        gIrLoginError.clear();
        bms::ir::forgetPassword(gSettingsFile);
        const auto server = bms::ir::parseAddress(gIrSessionAddress);
        const auto token = gIrLegacySession ? std::wstring{} : gIrSessionToken;
        gIrSessionToken.clear();
        gIrLegacySession = false;
        irSkinInvalidate();
        gIrResultSubmitted = false;
        if (server && !token.empty()) {
            try {
                std::thread([server = *server, token] {
                    try { bms::ir::requestJson(server, token, L"/v2/logout", L"POST"); } catch (...) {}
                }).detach();
            } catch (const std::exception&) {}
        }
        finish(L"로그아웃했습니다. 저장한 비밀번호를 지웠습니다.");
        return;
    }
    const auto server = bms::ir::parseAddress(account ? address : gIrSessionAddress);
    if (!server) return finish(L"HTTPS 서버 주소를 입력하세요. 로컬 테스트는 HTTP를 쓸 수 있습니다.");
    if (!bms::ir::validAlias(alias)) return finish(L"이름은 영문 소문자, 숫자, 밑줄 3~24자로 입력하세요.");
    // An empty password signs in with the saved one, for this server and name only.
    if (action == "ir-login" && password.empty()) {
        if (const auto saved = bms::ir::loadAccount(gSettingsFile); saved && saved->server == address && saved->alias == alias)
            password = bms::ir::openPassword(*saved);
    }
    if (account && password.empty()) return finish(L"비밀번호를 입력하세요.");
    if (rival && (gIrSessionToken.empty() || gIrLegacySession)) return finish(L"먼저 IR 계정에 로그인하세요.");
    PlayerIrRequest request;
    request.action = action;
    std::packaged_task<bms::ir::Reply()> task;
    if (account) {
        auto credentials = bms::ir::accountBody(alias, password);
        request.account = {address, alias, bms::ir::sealPassword(address, alias, password)};
        task = std::packaged_task<bms::ir::Reply()>(
            [server = *server, route = action == "ir-login" ? L"/v2/login" : L"/v2/register",
                    credentials = std::move(credentials)]() mutable {
                return irRequestSession(server, route, std::move(credentials));
            });
    } else {
        task = std::packaged_task<bms::ir::Reply()>(
            [server = *server, token = gIrSessionToken, alias, add = action == "ir-rival-add"]() {
                try {
                    bms::ir::requestJson(server, token, L"/v2/rivals/" + alias, add ? L"PUT" : L"DELETE");
                    return bms::ir::Reply{};
                } catch (const std::wstring& error) {
                    return bms::ir::Reply{{}, {}, error};
                } catch (const std::exception&) {
                    return bms::ir::Reply{{}, {}, L"IR 요청을 완료하지 못했습니다."};
                }
            });
    }
    SecureZeroMemory(password.data(), password.size() * sizeof(wchar_t));
    try {
        request.pending = task.get_future();
        std::thread(std::move(task)).detach();
    } catch (const std::exception&) {
        return finish(L"IR 요청을 시작하지 못했습니다.");
    }
    // A new account drops a sign-in still on its way, and another server ends the session on the old one.
    if (account) {
        ++gIrAccountGeneration;
        irUseServer(address);
    }
    request.generation = gIrAccountGeneration;
    gPlayerIrRequest = std::move(request);
    gPlayerIrMessage.clear();
    // On the game window, so a reply that comes after Settings closed is still taken.
    SetTimer(gWindow, ID_PLAYER_IR_TIMER, 100, playerIrTick);
    syncPlayerSettings();
}

// True when the element belongs to this page.
bool handlePlayerSetting(const std::string& id, const std::string& value) {
    if (id.starts_with("profile-")) {
        if (id == "profile-list") gProfileSelection = value == "default" ? std::wstring{} : playerWide(value);
        else if (id == "profile-new-name") return true; // typing
        else if (id == "profile-create") createProfile();
        else if (id == "profile-switch") { switchProfile(); return true; }
        else if (id == "profile-delete") deleteProfile();
        gProfileMessage = id == "profile-list" ? std::wstring{} : gProfileMessage;
        syncPlayerSettings();
        return true;
    }
    if (id == "ir-auto-submit") {
        if (value.size() == 1 && value[0] >= '0' && value[0] < '0' + irAutoSubmitModes && !gSettingsFile.empty())
            WritePrivateProfileStringW(L"InternetRanking", L"AutoSubmit", std::to_wstring(value[0] - '0').c_str(), gSettingsFile.c_str());
        else gRmlSettingsPage.setValue("ir-auto-submit", std::to_string(irAutoSubmitMode()));
        return true;
    }
    if (id == "player-name") {
        savePlayerName(gRmlSettingsPage.value("player-name"));
        syncPlayerSettings();
        return true;
    }
    if (!id.starts_with("ir-")) return false;
    if (id == "ir-server" || id == "ir-alias" || id == "ir-password" || id == "ir-rival") return true; // typing
    if (id == "ir-login" || id == "ir-register" || id == "ir-logout" || id == "ir-rival-add" || id == "ir-rival-delete")
        startPlayerIrRequest(id);
    return true;
}
