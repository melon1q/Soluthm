// Skin select screen (beatoraja style): screens on the left, the chosen skin's preview with arrows to
// change it, and its CUSTOMOPTION / CUSTOMFILE / CUSTOMOFFSET rows below. Opened by the LR2 select
// skin's skin select button (14). Choices are saved and applied at once, through the same files the settings
// page uses. Previews: the skin's own picture, one beside it, or the skin drawn offscreen (Lr2Thumbnail).
// Included by SettingsWindow.inl after Lr2SkinSettings.inl.
#ifdef BMS_ENABLE_SKIN_BINDINGS
// skin/lr2/Lr2Thumbnail.h is included at the top of Main.cpp (this file sits inside its anonymous namespace).

constexpr UINT WM_SKIN_PREVIEW_READY = WM_APP + 99;
constexpr int skinSelectRowSlots = 40; // option rows in skinselect.rml

bms::ui::RmlSettingsHost gSkinSelectPage;
HWND gSkinSelectWindow{};
int gSkinSelectSlot = 0;            // lr2ScreenSlots() index of the highlighted screen
int gSkinSelectRow = -1;            // focused option row, -1 for the skin line
std::wstring gSkinSelectStatus;
// The screen list's THEME entry sits after the screen slots: one folder applied to every screen it has.
constexpr int skinSelectThemeSlot = static_cast<int>(lr2ScreenSlotCount);
int gSkinSelectTheme = -1;          // theme being looked at; -1 starts at the select skin's
bool gLr2SkinSelectOpen{};          // the chosen skin select skin (screen type 9) covers the select screen

// One option row: which header item it edits and how.
struct SkinSelectRow { char kind{}; std::size_t item{}; std::size_t part{}; std::string label, value; };
std::vector<SkinSelectRow> gSkinSelectRowsShown;

// ---- previews --------------------------------------------------------------------------------------
std::filesystem::path skinPreviewFolder() {
    return (gSettingsFile.empty() ? executableFolder() : soluthm::sharedDataFolder(gSettingsFile)) / L"skin-previews";
}
struct SkinPreviewRender {
    struct Job { std::filesystem::path skin, output; soluthm::skin::lr2::ScreenType type{}; soluthm::skin::lr2::SkinChoices choices; std::wstring playerName; };
    std::thread worker;
    std::mutex mutex;
    std::condition_variable changed;
    std::optional<Job> pending;
    bool stopping{};
    HWND notifyWindow{};
    std::set<std::wstring> failed; // outputs that could not be drawn; not retried this session
    void start(Job job, HWND window) {
        { std::lock_guard lock(mutex); pending = std::move(job); notifyWindow = window; }
        changed.notify_one();
        if (worker.joinable()) return;
        worker = std::thread([this] {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            for (;;) {
                std::optional<Job> next;
                {
                    std::unique_lock lock(mutex);
                    changed.wait(lock, [this] { return stopping || pending.has_value(); });
                    if (stopping) break;
                    next.swap(pending);
                }
                std::string error;
                const bool rendered = soluthm::skin::lr2::renderThumbnail(next->skin, next->type, next->choices, next->output, error, 1280, 720, next->playerName);
                std::lock_guard lock(mutex);
                if (!rendered) failed.insert(next->output.wstring());
                if (notifyWindow) PostMessageW(notifyWindow, WM_SKIN_PREVIEW_READY, 0, 0);
            }
            if (SUCCEEDED(com)) CoUninitialize();
        });
    }
    bool hasFailed(const std::filesystem::path& output) { std::lock_guard lock(mutex); return failed.contains(output.wstring()); }
    void clearWindow() { std::lock_guard lock(mutex); notifyWindow = nullptr; pending.reset(); }
    void stop() {
        { std::lock_guard lock(mutex); stopping = true; notifyWindow = nullptr; pending.reset(); }
        changed.notify_one();
        if (worker.joinable()) worker.join();
        stopping = false;
    }
    ~SkinPreviewRender() { stop(); }
} gSkinPreviewRender;
std::map<std::wstring, std::filesystem::path> gSkinPreviewFound; // skin file -> picture beside it (or empty)

std::string skinSelectUtf8(const std::wstring& text) { return lr2Utf8(text); }

// The picture of a skin with its current choices: one that exists, or the one being drawn, and why not yet.
struct SkinPicture { std::filesystem::path shown, drawing; const char* note = ""; };
std::filesystem::path gSkinPreviewRequested; // the last picture asked for, so it is not queued again
SkinPicture skinPicture(const std::filesystem::path& skin, soluthm::skin::lr2::ScreenType type, HWND notify) {
    if (type == soluthm::skin::lr2::ScreenType::SoundSet)
        return {{}, {}, skin.empty() ? "기본 소리 (설정의 사운드 폴더)" : "사운드셋"};
    if (skin.empty()) return {{}, {}, "Soluthm 내장 스킨"};
    auto found = gSkinPreviewFound.find(skin.wstring());
    if (found == gSkinPreviewFound.end())
        found = gSkinPreviewFound.emplace(skin.wstring(), soluthm::skin::lr2::findThumbnail(skin)).first;
    if (!found->second.empty()) return {found->second};
    const auto choices = lr2SkinChoices(skin);
    const auto playerName = displayPlayerName();
    const auto rendered = skinPreviewFolder() / soluthm::skin::lr2::thumbnailCacheName(skin, choices, playerName);
    std::error_code ec;
    if (std::filesystem::is_regular_file(rendered, ec)) return {rendered};
    if (gSkinPreviewRender.hasFailed(rendered)) return {{}, {}, "미리보기를 만들지 못했습니다"};
    if (notify || gSkinPreviewRequested != rendered) gSkinPreviewRender.start({skin, rendered, type, choices, playerName}, notify);
    gSkinPreviewRequested = rendered;
    return {{}, rendered, "미리보기 만드는 중..."};
}

void showSkinPreview(const std::filesystem::path& skin, soluthm::skin::lr2::ScreenType type) {
    const auto picture = skinPicture(skin, type, gSkinSelectWindow);
    gSkinSelectPage.setImage("preview", picture.shown.empty() ? std::string() : skinSelectUtf8(picture.shown.wstring()) + "#preview");
    gSkinSelectPage.setText("preview-note", settingsText(picture.note));
}

// ---- the chosen skin and its rows -------------------------------------------------------------------
// Candidates for a screen: the Soluthm skin (empty path), then every found skin of that type.
std::vector<std::filesystem::path> skinSelectCandidates(soluthm::skin::lr2::ScreenType type) {
    std::vector<std::filesystem::path> out{{}};
    for (const auto& skin : gLr2Skins) if (skin.header.type == static_cast<int>(type)) out.push_back(skin.file);
    return out;
}
const soluthm::skin::lr2::SkinEntry* skinSelectEntry(const std::filesystem::path& file) {
    for (const auto& skin : gLr2Skins) if (sameLr2SkinFile(skin.file, file)) return &skin;
    return nullptr;
}

// beatoraja skins: custom options, file choices and offsets from the skin, stored in <file>.options.json.
constexpr std::array<const char*, 6> beatorajaOffsetAxes{"X", "Y", "W", "H", "R", "A"};
std::string beatorajaRowText(const std::wstring& text) {
    if (text.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(std::max(0, length)), ' ');
    if (length > 0) WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), length, nullptr, nullptr);
    return out;
}
std::vector<SkinSelectRow> beatorajaCustomRows(const std::filesystem::path& file) {
    std::vector<SkinSelectRow> rows;
    const auto custom = soluthm::skin::beatoraja::readCustomization(file);
    if (!custom) return rows;
    for (std::size_t i = 0; i < custom->options.size(); ++i) {
        const auto& option = custom->options[i];
        rows.push_back({'o', i, 0, beatorajaRowText(option.name), beatorajaRowText(option.items[option.selected])});
    }
    for (std::size_t i = 0; i < custom->files.size(); ++i) {
        const auto& entry = custom->files[i];
        rows.push_back({'f', i, 0, beatorajaRowText(entry.name),
            beatorajaRowText(std::filesystem::path(entry.choices[entry.selected]).stem().wstring())});
    }
    for (std::size_t i = 0; i < custom->offsets.size(); ++i)
        for (std::size_t axis = 0; axis < beatorajaOffsetAxes.size(); ++axis)
            if (custom->offsets[i].axes[axis])
                rows.push_back({'k', i, axis, beatorajaRowText(custom->offsets[i].name) + " " + beatorajaOffsetAxes[axis],
                    std::to_string(custom->offsets[i].values[axis])});
    return rows;
}
// A changed beatoraja skin is loaded again the next time its screen needs it.
void beatorajaSkinOptionsChanged(const std::filesystem::path& file) {
    if (sameSkinPath(gSkinSource, file)) gBeatorajaPlayFromSlot = false;
    if (sameSkinPath(gBeatorajaResultSource, file)) gBeatorajaResultFromSlot = false;
    if (sameSkinPath(gBeatorajaCourseResultSource, file)) { gBeatorajaCourseResultSkin.clear(); gBeatorajaCourseResultSource.clear(); }
    if (sameSkinPath(gBeatorajaDecideSource, file)) gBeatorajaDecideSource.clear();
    if (sameLr2SkinFile(gLr2SelectFile, file)) gLr2SelectSkinPending = true;
    syncBeatorajaSkinSlots();
}
std::optional<bool> cycleBeatorajaSkinRow(const std::filesystem::path& file, const SkinSelectRow& shown, int direction) {
    auto custom = soluthm::skin::beatoraja::readCustomization(file);
    if (!custom) return std::nullopt;
    const auto cycle = [direction](std::size_t current, std::size_t count) {
        return (current + count + static_cast<std::size_t>(direction > 0 ? 1 : count - 1)) % count;
    };
    if (shown.kind == 'o' && shown.item < custom->options.size()) {
        auto& option = custom->options[shown.item];
        option.selected = cycle(option.selected, option.items.size());
    } else if (shown.kind == 'f' && shown.item < custom->files.size()) {
        auto& entry = custom->files[shown.item];
        entry.selected = cycle(entry.selected, entry.choices.size());
    } else if (shown.kind == 'k' && shown.item < custom->offsets.size() && shown.part < beatorajaOffsetAxes.size()) {
        auto& value = custom->offsets[shown.item].values[shown.part];
        value = std::clamp(value + (direction > 0 ? 1 : -1), -9999, 9999);
    } else return std::nullopt;
    if (!soluthm::skin::beatoraja::saveCustomization(file, *custom)) return false;
    beatorajaSkinOptionsChanged(file);
    return true;
}

std::vector<SkinSelectRow> skinSelectRows(const std::filesystem::path& file) {
    std::vector<SkinSelectRow> rows;
    if (file.empty()) return rows;
    if (beatorajaSkinFile(file)) return beatorajaCustomRows(file);
    const auto document = lr2SkinHeader(file);
    if (!document) return rows;
    const auto& header = document->header;
    for (std::size_t i = 0; i < header.options.size(); ++i) {
        const auto& option = header.options[i];
        if (option.choices.empty()) continue;
        const auto selected = std::min<std::size_t>(static_cast<std::size_t>(std::max(0, option.selected)), option.choices.size() - 1);
        rows.push_back({'o', i, 0, option.name, option.choices[selected]});
    }
    for (std::size_t i = 0; i < header.files.size(); ++i) {
        const auto& entry = header.files[i];
        const auto stems = soluthm::skin::lr2::listWildcardChoices(document->root, file, entry.pattern);
        std::string value = stems.empty() ? settingsText("(파일 없음)") : stems.front();
        for (const auto& stem : stems) if (stem == entry.selected) { value = stem; break; }
        if (entry.selected.empty()) for (const auto& stem : stems) if (stem == entry.defaultName) { value = stem; break; }
        rows.push_back({'f', i, 0, entry.name, value});
    }
    for (std::size_t i = 0; i < header.offsets.size(); ++i)
        for (std::size_t part = 0; part < lr2OffsetParts.size(); ++part)
            if (header.offsets[i].enabled[part])
                rows.push_back({'k', i, part, header.offsets[i].name + " " + lr2OffsetParts[part].label, std::to_string(header.offsets[i].values[part])});
    return rows;
}

bool skinSelectLocked() { return gLr2CommandLine || gPlaying || gLoading || gShowingResult; }

// ---- themes ----------------------------------------------------------------------------------------
std::vector<std::filesystem::path> skinThemeRoots() { return {gLr2SkinRoot, gLr2LegacySkinRoot}; }
// The screens a theme fills. Sound sets are chosen on their own.
bool themeFills(soluthm::skin::lr2::ScreenType type) {
    return static_cast<int>(type) <= static_cast<int>(soluthm::skin::lr2::ScreenType::Result) ||
        type == soluthm::skin::lr2::ScreenType::CourseResult || type == soluthm::skin::lr2::ScreenType::SkinSelect ||
        type == soluthm::skin::lr2::ScreenType::KeyConfig || soluthm::skin::lr2::beatorajaOnlyScreen(type);
}
std::vector<std::wstring> skinThemes() {
    auto names = soluthm::skin::lr2::themeNames(gLr2Skins, skinThemeRoots());
    // A folder with only battle or system screens has nothing to apply.
    std::erase_if(names, [](const std::wstring& name) {
        const auto slots = lr2ScreenSlots();
        return std::none_of(slots.begin(), slots.end(), [&](const Lr2ScreenSlot& slot) {
            return themeFills(slot.type) &&
                !soluthm::skin::lr2::themeSkin(gLr2Skins, skinThemeRoots(), name, static_cast<int>(slot.type), {}).empty();
        });
    });
    return names;
}
// Which theme the page shows, and the file each slot would get from it (empty: that screen is left as it is).
struct SkinThemeView {
    std::vector<std::wstring> names;
    std::array<std::filesystem::path, lr2ScreenSlotCount> files;
};
SkinThemeView skinThemeView() {
    SkinThemeView view{skinThemes(), {}};
    if (view.names.empty()) return view;
    const auto slots = lr2ScreenSlots();
    const int count = static_cast<int>(view.names.size());
    if (gSkinSelectTheme < 0) {
        const auto current = soluthm::skin::lr2::themeName(*slots[0].file, skinThemeRoots());
        gSkinSelectTheme = 0;
        for (int i = 0; i < count; ++i) if (_wcsicmp(view.names[static_cast<std::size_t>(i)].c_str(), current.c_str()) == 0) gSkinSelectTheme = i;
    }
    gSkinSelectTheme = std::min(gSkinSelectTheme, count - 1);
    for (std::size_t i = 0; i < slots.size(); ++i)
        if (themeFills(slots[i].type))
            view.files[i] = soluthm::skin::lr2::themeSkin(gLr2Skins, skinThemeRoots(), view.names[static_cast<std::size_t>(gSkinSelectTheme)],
                static_cast<int>(slots[i].type), *slots[i].file);
    return view;
}
void syncSkinTheme() {
    const auto view = skinThemeView();
    const auto slots = lr2ScreenSlots();
    std::string screens;
    std::size_t preview = slots.size();
    bool applied = true;
    for (std::size_t i = 0; i < slots.size(); ++i) {
        if (view.files[i].empty()) continue;
        if (preview == slots.size()) preview = i; // slot order starts with the select screen
        screens += (screens.empty() ? "" : ", ") + settingsText(skinSelectUtf8(slots[i].label));
        if (slots[i].file->empty() || !sameLr2SkinFile(view.files[i], *slots[i].file)) applied = false;
    }
    if (preview == slots.size()) {
        gSkinSelectPage.setImage("preview", "");
        gSkinSelectPage.setText("preview-note", settingsText("적용할 테마 폴더가 없습니다"));
        for (const char* id : {"skin-name", "skin-author", "skin-value"}) gSkinSelectPage.setText(id, "");
        gSkinSelectPage.setVisible("theme-apply", false);
        return;
    }
    const auto name = skinSelectUtf8(view.names[static_cast<std::size_t>(gSkinSelectTheme)]);
    showSkinPreview(view.files[preview], slots[preview].type);
    gSkinSelectPage.setText("skin-name", name);
    gSkinSelectPage.setText("skin-author", settingsText("바뀌는 화면:") + " " + screens);
    gSkinSelectPage.setText("skin-value", name + "  (" + std::to_string(gSkinSelectTheme + 1) + "/" + std::to_string(view.names.size()) + ")");
    gSkinSelectPage.setText("theme-apply", settingsText(applied ? "적용됨" : "이 테마 적용 (Enter)"));
}

// What a screen without a chosen file uses.
std::string noSkinName(const Lr2ScreenSlot& slot) {
    return settingsText(slot.type == soluthm::skin::lr2::ScreenType::SoundSet ? "기본 소리" : "Soluthm 내장 스킨");
}
// One screen's page: its skin, the preview, and that skin's option rows.
void syncSkinScreen(const Lr2ScreenSlot& slot) {
    const auto* entry = skinSelectEntry(*slot.file);
    if (slot.file->empty()) {
        gSkinSelectPage.setText("skin-name", noSkinName(slot));
        gSkinSelectPage.setText("skin-author", "");
    } else {
        gSkinSelectPage.setText("skin-name", entry ? entry->header.name : skinSelectUtf8(slot.file->filename().wstring()));
        gSkinSelectPage.setText("skin-author", entry ? entry->header.author : skinSelectUtf8(slot.file->wstring()));
    }
    showSkinPreview(*slot.file, slot.type);
    {
        // The skin line: its name and where it sits among the screen's skins (the Soluthm skin first).
        const auto candidates = skinSelectCandidates(slot.type);
        std::size_t at = 0;
        for (std::size_t i = 0; i < candidates.size(); ++i) if (!slot.file->empty() && sameLr2SkinFile(candidates[i], *slot.file)) at = i;
        const std::string name = slot.file->empty() ? noSkinName(slot) :
            entry ? entry->header.name : skinSelectUtf8(slot.file->stem().wstring());
        gSkinSelectPage.setText("skin-value", name + "  (" + std::to_string(at + 1) + "/" + std::to_string(candidates.size()) + ")");
        gSkinSelectPage.setClass("skin-row", "focused", gSkinSelectRow < 0);
    }
    gSkinSelectRowsShown = skinSelectRows(*slot.file);
}

void syncSkinSelect() {
    if (!gSkinSelectPage.window()) return;
    const auto slots = lr2ScreenSlots();
    gSkinSelectSlot = std::clamp(gSkinSelectSlot, 0, skinSelectThemeSlot);
    const bool themePage = gSkinSelectSlot == skinSelectThemeSlot;
    for (std::size_t i = 0; i < slots.size(); ++i) gSkinSelectPage.setClass("screen-" + std::to_string(i), "selected", static_cast<int>(i) == gSkinSelectSlot);
    gSkinSelectPage.setClass("screen-theme", "selected", themePage);
    gSkinSelectPage.setText("skin-label", skinSelectUtf8(chartUiText(themePage ? L"테마" : L"스킨")));
    gSkinSelectPage.setVisible("theme-apply", themePage);
    if (themePage) {
        gSkinSelectRow = -1;
        gSkinSelectPage.setClass("skin-row", "focused", true);
        gSkinSelectRowsShown.clear();
        syncSkinTheme();
    } else syncSkinScreen(slots[static_cast<std::size_t>(gSkinSelectSlot)]);
    gSkinSelectRow = std::min(gSkinSelectRow, static_cast<int>(gSkinSelectRowsShown.size()) - 1);
    for (int i = 0; i < skinSelectRowSlots; ++i) {
        const auto id = "option-" + std::to_string(i);
        const bool shown = i < static_cast<int>(gSkinSelectRowsShown.size());
        gSkinSelectPage.setVisible(id, shown);
        if (!shown) continue;
        gSkinSelectPage.setText(id + "-label", gSkinSelectRowsShown[static_cast<std::size_t>(i)].label);
        gSkinSelectPage.setText(id + "-value", gSkinSelectRowsShown[static_cast<std::size_t>(i)].value);
        gSkinSelectPage.setClass(id, "focused", i == gSkinSelectRow);
    }
    // Keep the focused row on screen when the arrows move past the visible part of the list.
    if (gSkinSelectRow >= 0) gSkinSelectPage.scrollIntoView("option-" + std::to_string(gSkinSelectRow));
    else gSkinSelectPage.scrollTop("options");
    const bool locked = gLr2CommandLine || gPlaying || gLoading || gShowingResult;
    gSkinSelectPage.setText("status", settingsStatusText(skinSelectUtf8(!gSkinSelectStatus.empty() ? gSkinSelectStatus :
        gLr2CommandLine ? L"명령줄로 지정한 스킨을 쓰는 중이라 바꿀 수 없습니다." : locked ? L"곡 선택 화면에서 바꿀 수 있습니다." :
        gLr2Skins.empty() ? L"Theme 폴더에서 스킨을 찾지 못했습니다." : L"")));
}

// The screen's skin, one step along its candidates, saved. soluthm: the Soluthm skin (no file) is one.
bool cycleScreenSkin(const Lr2ScreenSlot& slot, int direction, bool soluthm) {
    auto candidates = skinSelectCandidates(slot.type);
    if (!soluthm) candidates.erase(candidates.begin());
    if (candidates.empty()) return false;
    std::size_t at = 0;
    for (std::size_t i = 0; i < candidates.size(); ++i) if (!slot.file->empty() && sameLr2SkinFile(candidates[i], *slot.file)) at = i;
    *slot.file = candidates[(at + candidates.size() + static_cast<std::size_t>(direction > 0 ? 1 : candidates.size() - 1)) % candidates.size()];
    writeLr2IniPath(slot.iniKey,*slot.file);
    return true;
}

void applySkinTheme() {
    if (skinSelectLocked()) { syncSkinSelect(); return; }
    const auto view = skinThemeView();
    const auto slots = lr2ScreenSlots();
    int screens = 0;
    for (std::size_t i = 0; i < slots.size(); ++i) {
        if (view.files[i].empty()) continue;
        *slots[i].file = view.files[i];
        writeLr2IniPath(slots[i].iniKey, view.files[i]);
        ++screens;
    }
    if (!screens) return;
    gSkinSelectStatus = L"테마를 " + std::to_wstring(screens) + L"개 화면에 적용했습니다. 나머지 화면은 그대로입니다.";
    applyLr2SkinSettings();
    syncSkinSelect();
    syncLr2SkinSettings();
}

void stepSkinSelectSkin(int direction) {
    if (gSkinSelectSlot == skinSelectThemeSlot) {
        // Looking through themes changes nothing: applying is its own step.
        const int count = static_cast<int>(skinThemeView().names.size());
        if (count) gSkinSelectTheme = (gSkinSelectTheme + count + (direction > 0 ? 1 : -1)) % count;
        syncSkinSelect();
        return;
    }
    if (skinSelectLocked()) { syncSkinSelect(); return; }
    const auto slots = lr2ScreenSlots();
    cycleScreenSkin(slots[static_cast<std::size_t>(gSkinSelectSlot)], direction, true);
    applyLr2SkinSettings();
    gSkinSelectRow = -1;
    syncSkinSelect();
    syncLr2SkinSettings(); // the settings page, when open, shows the same choice
}

// One option of a skin, one step: the next choice, the next file, or the offset by one. Saved; nullopt when
// there was nothing to change, false when it could not be saved.
std::optional<bool> cycleSkinRow(const std::filesystem::path& file, const SkinSelectRow& shown, int direction) {
    if (!file.empty() && beatorajaSkinFile(file)) return cycleBeatorajaSkinRow(file, shown, direction);
    const auto document = file.empty() ? std::nullopt : lr2SkinHeader(file);
    if (!document) return std::nullopt;
    auto choices = lr2SkinChoices(file);
    const auto& header = document->header;
    const auto cycle = [direction](std::size_t current, std::size_t count) {
        return (current + count + static_cast<std::size_t>(direction > 0 ? 1 : count - 1)) % count;
    };
    if (shown.kind == 'o' && shown.item < header.options.size()) {
        const auto& option = header.options[shown.item];
        const auto current = static_cast<std::size_t>(std::max(0, option.selected));
        choices.options[option.name] = option.choices[cycle(std::min(current, option.choices.size() - 1), option.choices.size())];
    } else if (shown.kind == 'f' && shown.item < header.files.size()) {
        const auto stems = soluthm::skin::lr2::listWildcardChoices(document->root, file, header.files[shown.item].pattern);
        if (stems.empty()) return std::nullopt;
        std::size_t current = 0;
        for (std::size_t i = 0; i < stems.size(); ++i) if (stems[i] == shown.value) current = i;
        choices.files[header.files[shown.item].name] = stems[cycle(current, stems.size())];
    } else if (shown.kind == 'k' && shown.item < header.offsets.size() && shown.part < lr2OffsetParts.size()) {
        const auto& offset = header.offsets[shown.item];
        auto& values = choices.offsets.try_emplace(offset.name, offset.values).first->second;
        const int range = lr2OffsetParts[shown.part].range;
        values[shown.part] = std::clamp(values[shown.part] + (direction > 0 ? 1 : -1), -range, range);
    } else return std::nullopt;
    return soluthm::skin::lr2::saveSkinChoices(lr2ChoiceStore(), file, choices);
}

void stepSkinSelectRow(int row, int direction) {
    if (skinSelectLocked() || row < 0 || row >= static_cast<int>(gSkinSelectRowsShown.size())) { syncSkinSelect(); return; }
    const auto slots = lr2ScreenSlots();
    const auto saved = cycleSkinRow(*slots[static_cast<std::size_t>(gSkinSelectSlot)].file,
        gSkinSelectRowsShown[static_cast<std::size_t>(row)], direction);
    if (!saved) return;
    if (!*saved) gSkinSelectStatus = L"스킨 옵션을 저장하지 못했습니다.";
    else { gSkinSelectStatus.clear(); applyLr2SkinSettings(); }
    gSkinSelectRow = row;
    syncSkinSelect();
    syncLr2SkinSettings();
}

void closeSkinSelectScreen() {
    if (gSkinSelectWindow) DestroyWindow(gSkinSelectWindow);
}

void skinSelectChanged(const std::string& id, const std::string&) {
    gSkinSelectStatus.clear();
    if (id == "screen-theme") {
        gSkinSelectSlot = skinSelectThemeSlot;
        gSkinSelectRow = -1;
        syncSkinSelect();
    } else if (id == "theme-apply") applySkinTheme();
    else if (id.starts_with("screen-")) {
        try { gSkinSelectSlot = std::stoi(id.substr(7)); } catch (...) {}
        gSkinSelectRow = -1;
        syncSkinSelect();
    } else if (id == "skin-prev" || id == "skin-next" || id == "skin-dec" || id == "skin-inc")
        stepSkinSelectSkin(id == "skin-next" || id == "skin-inc" ? 1 : -1);
    else if (id == "skin-row") { gSkinSelectRow = -1; syncSkinSelect(); }
    else if (id.starts_with("option-")) {
        int row = -1;
        try { row = std::stoi(id.substr(7)); } catch (...) { return; }
        if (id.ends_with("-dec")) stepSkinSelectRow(row, -1);
        else if (id.ends_with("-inc")) stepSkinSelectRow(row, 1);
        else { gSkinSelectRow = row; syncSkinSelect(); }
    }
}

// Keys the embedded page forwards: arrows move and change, PageUp/PageDown change the screen.
void skinSelectKey(WPARAM key) {
    const int rows = static_cast<int>(gSkinSelectRowsShown.size());
    const int screens = skinSelectThemeSlot + 1;
    switch (key) {
    case VK_UP: gSkinSelectRow = std::max(-1, gSkinSelectRow - 1); syncSkinSelect(); break;
    case VK_DOWN: gSkinSelectRow = std::min(rows - 1, gSkinSelectRow + 1); syncSkinSelect(); break;
    case VK_LEFT: case VK_RIGHT:
        if (gSkinSelectRow < 0) stepSkinSelectSkin(key == VK_RIGHT ? 1 : -1);
        else stepSkinSelectRow(gSkinSelectRow, key == VK_RIGHT ? 1 : -1);
        break;
    case VK_RETURN: if (gSkinSelectSlot == skinSelectThemeSlot) applySkinTheme(); break;
    case VK_PRIOR: case VK_NEXT:
        gSkinSelectSlot = (gSkinSelectSlot + screens + (key == VK_NEXT ? 1 : -1)) % screens;
        gSkinSelectRow = -1; syncSkinSelect(); break;
    }
}

LRESULT CALLBACK skinSelectWindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_SIZE:
        if (gSkinSelectPage.window()) MoveWindow(gSkinSelectPage.window(), 0, 0, LOWORD(lParam), HIWORD(lParam), TRUE);
        return 0;
    case WM_KEYDOWN: skinSelectKey(wParam); return 0;
    case WM_SKIN_PREVIEW_READY: syncSkinSelect(); return 0;
    case WM_CLOSE: DestroyWindow(window); return 0;
    case WM_DESTROY:
        gSkinPreviewRender.clearWindow();
        gSkinSelectPage.close();
        gSkinSelectWindow = nullptr;
        if (IsWindow(gWindow)) { SetForegroundWindow(gWindow); SetFocus(gList ? gList : gWindow); }
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

// The popup or the RmlUi page inside it: the main loop hands their messages straight to them.
bool skinSelectOwns(HWND window) {
    return gSkinSelectWindow && window && (window == gSkinSelectWindow || IsChild(gSkinSelectWindow, window));
}

// A popup over the game window, the size of its client area.
void openSkinSelectPopup() {
    if (gPlaying || gLoading || gShowingResult) return;
    if (gSkinSelectWindow) { SetForegroundWindow(gSkinSelectWindow); return; }
    releaseControls(); // the popup takes the keyboard
    ensureLr2SkinsScanned();
    static bool registered = false;
    if (!registered) {
        WNDCLASSW type{};
        type.lpfnWndProc = skinSelectWindowProc; type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = L"BmsPlayerSkinSelectWindow"; type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        type.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        registered = RegisterClassW(&type) || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    }
    RECT client{};
    GetClientRect(gWindow, &client);
    POINT origin{0, 0};
    ClientToScreen(gWindow, &origin);
    gSkinSelectWindow = CreateWindowExW(0, L"BmsPlayerSkinSelectWindow", L"SKIN SELECT", WS_POPUP | WS_CLIPCHILDREN,
        origin.x, origin.y, client.right, client.bottom, gWindow, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!gSkinSelectWindow) return;
    const auto document = (gRmlSettingsAssetRoot.empty() ? executableFolder() / L"Assets/UI" : gRmlSettingsAssetRoot) / L"skinselect.rml";
    if (!gSkinSelectPage.openEmbedded(gSkinSelectWindow, document, skinSelectChanged, {}, true)) {
        const auto error = gSkinSelectPage.error();
        DestroyWindow(gSkinSelectWindow);
        MessageBoxW(gWindow, (skinWide(settingsText("스킨 선택 화면을 열지 못했습니다.")) + L"\n" + error).c_str(), L"Soluthm", MB_ICONWARNING);
        return;
    }
    gSkinSelectPage.translateDocument(settingsText);
    gSkinSelectPage.setClass("shell","light",gLightUi);
    gSkinSelectPage.forwardKeys({VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_PRIOR, VK_NEXT});
    // Open on the screen the player is looking at: the select skin.
    gSkinSelectSlot = 0; gSkinSelectRow = -1; gSkinSelectTheme = -1; gSkinSelectStatus.clear();
    ShowWindow(gSkinSelectWindow, SW_SHOW);
    SetFocus(gSkinSelectPage.window());
    syncSkinSelect();
}
// ---- the same choices inside a select skin's panel (LR2's skin select numbers) -----------------------
// The screen slot a tab button stands for, -1 for none. LR2's order: 170-177 are 7KEY, 5KEY, 14KEY, 10KEY,
// 9KEY, select, decide and result; 180 is the sound set, 182 / 183 the 7KEY / 5KEY battle and 185 the course result.
int lr2PanelSlot(int tab) {
    constexpr std::array<int, 8> screens{2, 3, 4, 5, 6, 0, 1, 7};
    if (tab >= 170 && tab <= 177) return screens[static_cast<std::size_t>(tab - 170)];
    // Tabs are 170 + the screen type: 178 key config and 179 skin select come from beatoraja's screen.
    return tab == 178 ? 11 : tab == 179 ? 10 : tab == 180 ? 8 : tab == 185 ? 9 : tab == 182 ? 12 : tab == 183 ? 13 : -1;
}
int gLr2PanelTab = 175; // select
int gLr2PanelScroll{}, gLr2PanelVisibleRows{};
struct Lr2PanelCache {
    std::filesystem::path file;
    std::wstring title, maker;
    std::vector<SkinSelectRow> rows;
    SkinPicture picture; // filled only for the skin select screen
};
std::optional<Lr2PanelCache> gLr2PanelCache; // read again only after a change: it parses the skin's header

std::wstring lr2PanelText(const std::string& text) {
    try { return skinWide(text); } catch (const std::exception&) { return {}; }
}
int lr2PanelMaxScroll() {
    return gLr2PanelCache ? std::max(0, static_cast<int>(gLr2PanelCache->rows.size()) - gLr2PanelVisibleRows) : 0;
}

void fillLr2SkinSelector(soluthm::skin::lr2::SelectFrame& frame, int visibleRows) {
    if (visibleRows <= 0) return;
    gLr2PanelVisibleRows = visibleRows;
    frame.skinTab = gLr2PanelTab;
    if (!frame.panel && !gLr2SkinSelectOpen) { gLr2PanelCache.reset(); return; }
    const auto slots = lr2ScreenSlots();
    const auto& file = *slots[static_cast<std::size_t>(lr2PanelSlot(gLr2PanelTab))].file;
    if (!gLr2PanelCache || gLr2PanelCache->file != file) {
        // Only this skin's own header is read: scanning the skin folders here would stall the paint.
        Lr2PanelCache cache{file, lr2PanelText(settingsText("Soluthm 내장 스킨")), L"", skinSelectRows(file)};
        if (!file.empty()) {
            const auto document = lr2SkinHeader(file);
            const auto* entry = skinSelectEntry(file); // the name as the skin lists write it, once they were read
            cache.title = entry ? lr2PanelText(entry->header.name) :
                document ? lr2PanelText(lr2SkinTag + document->header.name) : file.stem().wstring();
            if (document) cache.maker = lr2PanelText(document->header.author);
        }
        gLr2PanelCache = std::move(cache);
    }
    frame.skinTitle = gLr2PanelCache->title;
    frame.skinMaker = gLr2PanelCache->maker;
    const int most = lr2PanelMaxScroll();
    gLr2PanelScroll = std::clamp(gLr2PanelScroll, 0, most);
    for (int i = 0; i < visibleRows && i < frame.skinRowSlots; ++i) {
        const auto row = static_cast<std::size_t>(gLr2PanelScroll + i);
        if (row >= gLr2PanelCache->rows.size()) break;
        frame.skinRowNames[static_cast<std::size_t>(i)] = lr2PanelText(gLr2PanelCache->rows[row].label);
        frame.skinRowValues[static_cast<std::size_t>(i)] = lr2PanelText(gLr2PanelCache->rows[row].value);
    }
    frame.skinScroll = most ? static_cast<float>(gLr2PanelScroll) / static_cast<float>(most) : 0.f;
}

void scrollLr2SkinSelector(float position) {
    gLr2PanelScroll = static_cast<int>(std::lround(position * static_cast<float>(lr2PanelMaxScroll())));
}

void pressLr2SkinSelector(int id, bool increment) {
    if (lr2PanelSlot(id) >= 0) {
        gLr2PanelTab = id;
        gLr2PanelScroll = 0;
        gLr2PanelCache.reset();
        return;
    }
    if (skinSelectLocked()) return;
    ensureLr2SkinsScanned();
    const auto slots = lr2ScreenSlots();
    const auto index = static_cast<std::size_t>(lr2PanelSlot(gLr2PanelTab));
    const int direction = increment ? 1 : -1;
    if (id == 190) {
        // The select skin stays an LR2 one here: switching to Soluthm's would take this panel away with it.
        if (!cycleScreenSkin(slots[index], direction, index != 0)) return;
        gLr2PanelScroll = 0;
    } else {
        const auto row = static_cast<std::size_t>(gLr2PanelScroll + id - 220);
        if (!gLr2PanelCache || row >= gLr2PanelCache->rows.size()) return;
        const auto saved = cycleSkinRow(*slots[index].file, gLr2PanelCache->rows[row], direction);
        if (!saved) return;
        if (!*saved) { setStatus(L"스킨 옵션을 저장하지 못했습니다."); return; }
    }
    gLr2PanelCache.reset();
    if (slots[index].type == soluthm::skin::lr2::ScreenType::Select) gLr2SelectSkinPending = true;
    else {
        // Play and result skins load when their screen starts; only the cached checks and decide scene go.
        gLr2CheckedFile = {};
        gLr2RuntimeErrors = {};
        gLr2DecideScene.reset();
        applyLr2SoundSet();
    }
    syncLr2SkinSettings();
}

void applyPendingLr2SelectSkin() {
    if (!gLr2SelectSkinPending || gLr2SelectPanel || gLr2SkinSelectOpen) return;
    applyLr2SkinSettings();
}
// ---- the skin's own skin select screen (screen type 9) -----------------------------------------------
// Drawn by the game window in place of the select scene, with the panel selector's tabs, rows and picture.
// Esc closes it; F12 swaps it for Soluthm's own screen, which also has what LR2 has no tab for.
std::unique_ptr<soluthm::skin::lr2::PreviewScene> gLr2SkinSelectScene;
std::chrono::steady_clock::time_point gLr2SkinSelectShownAt, gLr2SkinSelectClosingAt;
std::optional<soluthm::skin::lr2::SelectControl> gLr2SkinSelectDrag;

// A beatoraja skin select skin (type 9) in the slot: drawn by its own skin instance over the same panel state.
soluthm::skin::SkinApplication gBeatorajaSkinSelectSkin;
soluthm::skin::SkinDataProvider gBeatorajaSkinSelectData;
std::filesystem::path gBeatorajaSkinSelectSource;
bool gBeatorajaSkinSelectShown{};
std::optional<soluthm::skin::BeatorajaSelectControl> gBeatorajaSkinSelectDrag;
constexpr int beatorajaSkinSelectRows = 6; // text refs 100-105 / 110-115, buttons 220-225

bool lr2SkinSelectShowing() { return gLr2SkinSelectOpen; }
bool lr2SkinSelectHasCursor() { return gLr2SkinSelectScene && gLr2SkinSelectScene->hasMouseCursor(); }
double lr2SkinSelectAge(std::chrono::steady_clock::time_point from) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
}
void endLr2SkinSelectDrag() {
    if (!gLr2SkinSelectDrag) return;
    gLr2SkinSelectDrag.reset();
    if (GetCapture() == gWindow) ReleaseCapture();
}
void dropLr2SkinSelect() {
    if (!gLr2SkinSelectOpen) return;
    gLr2SkinSelectOpen = false;
    gBeatorajaSkinSelectShown = false;
    if (std::exchange(gBeatorajaSkinSelectDrag, std::nullopt) && GetCapture() == gWindow) ReleaseCapture();
    endLr2SkinSelectDrag();
    gLr2SkinSelectScene.reset();
    gLr2PanelCache.reset();
    InvalidateRect(gWindow, nullptr, FALSE);
}
bool openBeatorajaSkinSelect() {
    syncBeatorajaSlotSkin(gBeatorajaSkinSelectSkin, gBeatorajaSkinSelectSource, gLr2SkinSelectFile,
        soluthm::skin::ScreenKind::Select, "skin select");
    if (!gBeatorajaSkinSelectSkin.active()) return false;
    releaseControls();
    gLr2SkinSelectOpen = true;
    gBeatorajaSkinSelectShown = true;
    gLr2SkinSelectShownAt = std::chrono::steady_clock::now();
    gLr2SkinSelectClosingAt = {};
    gLr2PanelScroll = 0;
    gLr2PanelCache.reset();
    gBeatorajaSkinSelectSkin.setBeatorajaTimer(1, false);
    gBeatorajaSkinSelectSkin.setBeatorajaTimer(2, false);
    gBeatorajaSkinSelectSkin.enterScreen(soluthm::skin::ScreenKind::Select);
    InvalidateRect(gWindow, nullptr, FALSE);
    return true;
}
bool openLr2SkinSelect() {
    if (gLr2SkinSelectFile.empty() || !gLr2SelectActive || skinSelectLocked()) return false;
    if (beatorajaSkinFile(gLr2SkinSelectFile)) return openBeatorajaSkinSelect();
    ensureLr2SkinsScanned();
    soluthm::skin::lr2::Options options;
    options.screen = soluthm::skin::lr2::ScreenType::SkinSelect;
    options.initialOptions = lr2SelectLoadOptions();
    gLr2SkinSelectScene = loadLr2Screen(gLr2SkinSelectFile, options, {});
    if (!gLr2SkinSelectScene) return false;
    releaseControls();
    gLr2SkinSelectOpen = true;
    gLr2SkinSelectShownAt = std::chrono::steady_clock::now();
    gLr2SkinSelectClosingAt = {};
    gLr2PanelScroll = 0;
    gLr2PanelCache.reset();
    InvalidateRect(gWindow, nullptr, FALSE);
    return true;
}
// #FADEOUT first, when the skin has one.
void closeLr2SkinSelect() {
    if (!gLr2SkinSelectOpen || gLr2SkinSelectClosingAt != std::chrono::steady_clock::time_point{}) return;
    endLr2SkinSelectDrag();
    const int fadeout = gBeatorajaSkinSelectShown ?
        gBeatorajaSkinSelectSkin.beatorajaSceneTimes(soluthm::skin::ScreenKind::Select).fadeout : gLr2SkinSelectScene->fadeoutMilliseconds();
    if (fadeout <= 0) dropLr2SkinSelect();
    else gLr2SkinSelectClosingAt = std::chrono::steady_clock::now();
}
// beatoraja skin select: tabs 170+type (imageset ref), skin name 50, option names 100-105 and values 110-115,
// option list slider type 7. Clicks go through the same handlers as the LR2 screen.
bool presentBeatorajaSkinSelect(int width, int height) {
    using namespace soluthm::skin;
    auto& skin = gBeatorajaSkinSelectSkin;
    auto& data = gBeatorajaSkinSelectData;
    const auto times = skin.beatorajaSceneTimes(ScreenKind::Select);
    if (gLr2SkinSelectClosingAt != std::chrono::steady_clock::time_point{} &&
        lr2SkinSelectAge(gLr2SkinSelectClosingAt) >= times.fadeout) { dropLr2SkinSelect(); return false; }
    gCompositionPresenter.setModernDrawing(false, true);
    gCompositionPresenter.setDirectComposition(true);
    gCompositionPresenter.setVsync(gTargetFps == vsyncFps);
    if (!gCompositionPresenter.prepare(gWindow, width, height)) return false;
    auto* target = gCompositionPresenter.renderTarget();
    if (!captureSoluthmSkinData(data)) return false;
    data.resetBeatorajaSelectRefs();
    lr2::SelectFrame frame;
    fillLr2SkinSelector(frame, beatorajaSkinSelectRows);
    data.setBeatorajaSelectText(50, frame.skinTitle);
    for (int i = 0; i < beatorajaSkinSelectRows; ++i) {
        data.setBeatorajaSelectText(100 + i, frame.skinRowNames[static_cast<std::size_t>(i)]);
        data.setBeatorajaSelectText(110 + i, frame.skinRowValues[static_cast<std::size_t>(i)]);
    }
    for (int type = 0; type <= 18; ++type) data.setBeatorajaSelectEventIndex(170 + type, gLr2PanelTab == 170 + type ? 1 : 0);
    data.setBeatorajaRate(BeatorajaRate::SkinSelectScroll, frame.skinScroll);
    skin.setBeatorajaTimer(1, lr2SkinSelectAge(gLr2SkinSelectShownAt) >= times.input);
    skin.setBeatorajaTimer(2, gLr2SkinSelectClosingAt != std::chrono::steady_clock::time_point{});
    setBeatorajaSkinPointer(skin);
    if (!target || !skin.prepareGpu(target, data.snapshot())) return false;
    gCompositionPresenter.setFrameOverlay(nullptr);
    gCompositionPresenter.setFrameForeground(nullptr);
    gCompositionPresenter.setFrameIntro(nullptr);
    return gCompositionPresenter.present(gWindow, gBackBufferPixels, width, height, nullptr, 0, 0, 0,
        {[](void*, ID2D1RenderTarget* drawing, int w, int h) {
            drawing->Clear(D2D1::ColorF(D2D1::ColorF::Black));
            gBeatorajaSkinSelectSkin.drawGpuAll(float(w), float(h));
        }, nullptr, true});
}
bool beatorajaSkinSelectMouse(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_MOUSEWHEEL) {
        gLr2PanelScroll = std::clamp(gLr2PanelScroll - GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA, 0, lr2PanelMaxScroll());
        InvalidateRect(gWindow, nullptr, FALSE);
        return true;
    }
    const bool left = message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK;
    const bool right = message == WM_RBUTTONDOWN || message == WM_RBUTTONDBLCLK;
    POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
    if (window != gWindow) MapWindowPoints(window, gWindow, &point, 1);
    const float x = float(point.x), y = float(point.y);
    if (gBeatorajaSkinSelectDrag) {
        if (message == WM_MOUSEMOVE || message == WM_LBUTTONUP) {
            scrollLr2SkinSelector(gBeatorajaSkinSelectDrag->sliderPosition(x, y));
            if (message == WM_LBUTTONUP) { gBeatorajaSkinSelectDrag.reset(); if (GetCapture() == gWindow) ReleaseCapture(); }
            InvalidateRect(gWindow, nullptr, FALSE);
        }
        return true;
    }
    if (!left && !right) return true;
    if (lr2SkinSelectAge(gLr2SkinSelectShownAt) < gBeatorajaSkinSelectSkin.beatorajaSceneTimes(soluthm::skin::ScreenKind::Select).input)
        return true;
    const auto control = gBeatorajaSkinSelectSkin.beatorajaSelectControlAt(x, y);
    if (!control) { if (right) closeLr2SkinSelect(); return true; }
    if (control->slider == static_cast<int>(7)) {
        if (left) {
            gBeatorajaSkinSelectDrag = control;
            SetCapture(gWindow);
            scrollLr2SkinSelector(control->sliderPosition(x, y));
        }
    } else {
        const int id = control->button;
        const bool tab = lr2PanelSlot(id) >= 0;
        const bool option = id == 190 || (id >= 220 && id < 220 + beatorajaSkinSelectRows);
        if (!tab && !option) return true;
        if (tab && !left) return true;
        pressLr2SkinSelector(id, control->direction(x, y, right) > 0);
        triggerSystemSound(bms::SystemSound::OptionChange);
    }
    InvalidateRect(gWindow, nullptr, FALSE);
    return true;
}
bool presentLr2SkinSelect(int width, int height) {
    using namespace soluthm::skin::lr2;
    if (gBeatorajaSkinSelectShown) return presentBeatorajaSkinSelect(width, height);
    SelectFrame frame;
    frame.playerName = displayPlayerName();
    if (gLr2SkinSelectClosingAt != std::chrono::steady_clock::time_point{}) {
        frame.fadeoutAge = lr2SkinSelectAge(gLr2SkinSelectClosingAt);
        if (frame.fadeoutAge >= gLr2SkinSelectScene->fadeoutMilliseconds()) { dropLr2SkinSelect(); return false; }
    }
    const bool fresh = !gLr2PanelCache;
    fillLr2SkinSelector(frame, gLr2SkinSelectScene->skinSelectorRows());
    if (gLr2PanelCache) {
        auto& picture = gLr2PanelCache->picture;
        if (fresh || (picture.shown.empty() && picture.drawing.empty() && !*picture.note)) {
            const auto slot = lr2ScreenSlots()[static_cast<std::size_t>(lr2PanelSlot(gLr2PanelTab))];
            picture = skinPicture(gLr2PanelCache->file, slot.type, nullptr);
        }
        std::error_code ec;
        if (!picture.drawing.empty() && std::filesystem::is_regular_file(picture.drawing, ec)) picture = {picture.drawing};
        frame.banner = picture.shown;
    }
    POINT cursor{};
    if (GetCursorPos(&cursor) && ScreenToClient(gWindow, &cursor)) { frame.mouseX = float(cursor.x); frame.mouseY = float(cursor.y); }
    if (presentLr2Screen(*gLr2SkinSelectScene, lr2SkinSelectAge(gLr2SkinSelectShownAt), width, height, &frame)) return true;
    reportLr2Failure(ScreenType::SkinSelect, gLr2SkinSelectFile, L"GPU 출력 실패");
    dropLr2SkinSelect();
    return false;
}
bool lr2SkinSelectMouse(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_CAPTURECHANGED || message == WM_CANCELMODE) { gLr2SkinSelectDrag.reset(); gBeatorajaSkinSelectDrag.reset(); return false; }
    if (message < WM_MOUSEFIRST || message > WM_MOUSELAST) return false;
    if (gLr2SkinSelectClosingAt != std::chrono::steady_clock::time_point{}) return true;
    if (gBeatorajaSkinSelectShown) return beatorajaSkinSelectMouse(window, message, wParam, lParam);
    if (message == WM_MOUSEWHEEL) {
        gLr2PanelScroll = std::clamp(gLr2PanelScroll - GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA, 0, lr2PanelMaxScroll());
        InvalidateRect(gWindow, nullptr, FALSE);
        return true;
    }
    const bool left = message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK;
    const bool right = message == WM_RBUTTONDOWN || message == WM_RBUTTONDBLCLK;
    if (!left && !right && !(gLr2SkinSelectDrag && (message == WM_MOUSEMOVE || message == WM_LBUTTONUP))) return true;
    POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
    if (window != gWindow) MapWindowPoints(window, gWindow, &point, 1);
    const float x = float(point.x), y = float(point.y);
    if (gLr2SkinSelectDrag) {
        scrollLr2SkinSelector(gLr2SkinSelectDrag->sliderPosition(x, y));
        if (message == WM_LBUTTONUP) endLr2SkinSelectDrag();
        InvalidateRect(gWindow, nullptr, FALSE);
        return true;
    }
    if (soluthm::skin::lr2::sceneInputLocked(gLr2SkinSelectScene->startInputMilliseconds(), lr2SkinSelectAge(gLr2SkinSelectShownAt)))
        return true;
    const auto control = gLr2SkinSelectScene->selectControlAt(x, y);
    if (!control) return true;
    if (control->slider) {
        if (left) {
            gLr2SkinSelectDrag = control;
            SetCapture(gWindow);
            scrollLr2SkinSelector(control->sliderPosition(x, y));
        }
    } else {
        const int id = control->button;
        // A right click only steps backwards; tabs take the left button.
        if (id < 170 || (right && id != 190 && id < 220)) return true;
        pressLr2SkinSelector(id, left && control->increment(x, y));
        triggerSystemSound(bms::SystemSound::OptionChange);
    }
    InvalidateRect(gWindow, nullptr, FALSE);
    return true;
}
// While it is open every key of the game window belongs to it, so the song list underneath stays put.
bool lr2SkinSelectKey(const MSG& message) {
    if (!gLr2SkinSelectOpen || (message.message != WM_KEYDOWN && message.message != WM_KEYUP && message.message != WM_CHAR)) return false;
    if (message.hwnd != gWindow && !IsChild(gWindow, message.hwnd)) return false;
    if (message.message != WM_KEYDOWN) return true;
    const bool repeat = (message.lParam & (1LL << 30)) != 0;
    if (message.wParam == VK_ESCAPE && !repeat) closeLr2SkinSelect();
    else if (message.wParam == VK_F12 && !repeat) { dropLr2SkinSelect(); openSkinSelectPopup(); }
    else if (message.wParam == VK_UP || message.wParam == VK_DOWN) {
        gLr2PanelScroll = std::clamp(gLr2PanelScroll + (message.wParam == VK_DOWN ? 1 : -1), 0, lr2PanelMaxScroll());
        InvalidateRect(gWindow, nullptr, FALSE);
    }
    return true;
}
// The skin's own screen when one is chosen and can be drawn, else Soluthm's.
void openSkinSelectScreen() {
    if (gPlaying || gLoading || gShowingResult || gLr2SkinSelectOpen) return;
    if (!gSkinSelectWindow && openLr2SkinSelect()) return;
    openSkinSelectPopup();
}
#else
HWND gSkinSelectWindow{}; // never opened without LR2 skins
bool gLr2SkinSelectOpen{};
bool lr2SkinSelectKey(const MSG&) { return false; }
void openSkinSelectScreen() {}
bool skinSelectOwns(HWND) { return false; }
#endif
