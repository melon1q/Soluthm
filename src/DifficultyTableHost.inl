// Difficulty tables on the select screen (data and parsing: DifficultyTable.h, download: DifficultyTableFetch.h).
// Tables appear as folders at the library root; a table opens on its levels, a level on the library's
// charts that the table lists (matched by MD5 or SHA-256). Charts the library lacks only count toward
// the "owned/total" in the level's name. Tables download only when the player presses Refresh.
// DifficultyTableFetch.h is included at the top of Main.cpp, with the other headers.
#include <mutex>
#include <thread>

constexpr UINT WM_TABLES_UPDATED = WM_APP + 98;
constexpr int tableRowBase = -1000000, levelRowBase = -2000000; // list IDs: below every real folder row

struct LoadedTable {
    bms::table::Table table;               // empty name until downloaded once
    std::vector<bms::table::LevelView> levels;
    std::wstring status;                   // last refresh result, for the settings page
};
std::vector<LoadedTable> gTables;          // one per registered URL, in the order they were added
int gTableView = -1, gTableLevel = -1;     // select screen: inside a table, and one of its levels
int gTableSelection = 0;                   // settings page: the table the buttons act on

std::filesystem::path tableCacheFolder() {
    return (gSettingsFile.empty() ? executableFolder() : soluthm::sharedDataFolder(gSettingsFile)) / L"tables"; // shared by profiles
}
std::wstring tableDisplayName(const LoadedTable& loaded) {
    return loaded.table.name.empty() ? loaded.table.url : loaded.table.name;
}

void saveTableUrls() {
    if (gSettingsFile.empty()) return;
    WritePrivateProfileStringW(L"DifficultyTables", nullptr, nullptr, gSettingsFile.c_str());
    WritePrivateProfileStringW(L"DifficultyTables", L"Count", std::to_wstring(gTables.size()).c_str(), gSettingsFile.c_str());
    for (size_t i = 0; i < gTables.size(); ++i)
        WritePrivateProfileStringW(L"DifficultyTables", (L"Url" + std::to_wstring(i)).c_str(), gTables[i].table.url.c_str(), gSettingsFile.c_str());
}

// Registered URLs and their last download. Owned counts follow on the next song list build.
void loadDifficultyTables() {
    gTables.clear();
    if (gSettingsFile.empty()) return;
    const int count = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"DifficultyTables", L"Count", 0, gSettingsFile.c_str())), 0, 64);
    for (int i = 0; i < count; ++i) {
        std::vector<wchar_t> buffer(4096, L'\0');
        GetPrivateProfileStringW(L"DifficultyTables", (L"Url" + std::to_wstring(i)).c_str(), L"", buffer.data(), static_cast<DWORD>(buffer.size()), gSettingsFile.c_str());
        const auto url = bms::table::trimmed(buffer.data());
        if (url.empty()) continue;
        LoadedTable loaded;
        if (auto cached = bms::table::loadCache(tableCacheFolder(), url)) loaded.table = std::move(*cached);
        else { loaded.table.url = url; loaded.status = L"아직 내려받지 않음"; }
        gTables.push_back(std::move(loaded));
    }
}

// The table a chart is listed in, for skins (texts 1001-1003): by MD5 and SHA-256, only charts the library has.
struct ChartTableEntry { size_t table{}; std::wstring level; };
std::unordered_map<std::wstring, ChartTableEntry> gChartTables; // the first registered table that lists the chart
std::uint64_t gChartTablesRevision{};
struct ChartTableText { std::wstring name, level; }; // level with the table's symbol; both empty when unlisted

// Owned counts per level, recomputed when the library or the tables change.
void rebuildTableLevels(bool force = false) {
    static const bms::Chart* lastData{}; static size_t lastSize = size_t(-1), lastTables = size_t(-1);
    if (!force && lastData == gCharts.data() && lastSize == gCharts.size() && lastTables == gTables.size()) return;
    lastData = gCharts.data(); lastSize = gCharts.size(); lastTables = gTables.size();
    std::set<std::wstring> md5, sha256;
    for (const auto& chart : gCharts) { if (!chart.md5.empty()) md5.insert(chart.md5); if (!chart.sha256.empty()) sha256.insert(chart.sha256); }
    gCourseLibrary.clear();
    for (size_t i = 0; i < gCharts.size(); ++i) gCourseLibrary.add(static_cast<int>(i), gCharts[i].md5, gCharts[i].sha256, gCharts[i].playable);
    for (auto& loaded : gTables) loaded.levels = bms::table::levelViews(loaded.table, md5, sha256);
    gChartTables.clear();
    ++gChartTablesRevision;
    for (size_t i = 0; i < gTables.size(); ++i)
        for (const auto& entry : gTables[i].table.entries) {
            if (!entry.md5.empty() && md5.contains(entry.md5)) gChartTables.try_emplace(entry.md5, ChartTableEntry{i, entry.level});
            if (!entry.sha256.empty() && sha256.contains(entry.sha256)) gChartTables.try_emplace(entry.sha256, ChartTableEntry{i, entry.level});
        }
    if (gTableView >= static_cast<int>(gTables.size())) gTableView = gTableLevel = -1;
    if (gTableView >= 0 && gTableLevel >= static_cast<int>(gTables[static_cast<size_t>(gTableView)].levels.size())) gTableLevel = -1;
}

// The level the song list shows, or nullptr outside a table level.
const bms::table::LevelView* currentTableLevel() {
    if (gTableView < 0 || gTableLevel < 0 || gTableView >= static_cast<int>(gTables.size())) return nullptr;
    const auto& levels = gTables[static_cast<size_t>(gTableView)].levels;
    return gTableLevel < static_cast<int>(levels.size()) ? &levels[static_cast<size_t>(gTableLevel)] : nullptr;
}
bool chartInTableLevel(const bms::Chart& chart) {
    const auto* level = currentTableLevel();
    return !level || bms::table::levelHas(*level, chart.md5, chart.sha256);
}
// The open table when it lists the chart, else the first registered one that does. Looked up once per chart.
const ChartTableText& chartTableText(const bms::Chart& chart) {
    static ChartTableText text;
    static std::wstring md5, sha256;
    static std::uint64_t revision = ~std::uint64_t{};
    static int view = -1;
    if (revision == gChartTablesRevision && view == gTableView && md5 == chart.md5 && sha256 == chart.sha256) return text;
    revision = gChartTablesRevision; view = gTableView; md5 = chart.md5; sha256 = chart.sha256;
    text = {};
    const auto set = [&](const LoadedTable& loaded, const std::wstring& level) {
        text = {tableDisplayName(loaded), loaded.table.symbol + level};
    };
    if (view >= 0 && view < static_cast<int>(gTables.size())) {
        const auto& loaded = gTables[static_cast<size_t>(view)];
        for (const auto& level : loaded.levels)
            if (bms::table::levelHas(level, md5, sha256)) { set(loaded, level.level); return text; }
    }
    for (const auto* hash : {&md5, &sha256}) {
        const auto found = hash->empty() ? gChartTables.end() : gChartTables.find(*hash);
        if (found == gChartTables.end() || found->second.table >= gTables.size()) continue;
        set(gTables[found->second.table], found->second.level);
        break;
    }
    return text;
}
std::wstring tableLevelLabel(const LoadedTable& loaded, const bms::table::LevelView& level) {
    return loaded.table.symbol + level.level + L"  (" + std::to_wstring(level.owned) + L"/" + std::to_wstring(level.total) + L")";
}
std::wstring tableLocationText() {
    if (gTableView < 0 || gTableView >= static_cast<int>(gTables.size())) return {};
    const auto& loaded = gTables[static_cast<size_t>(gTableView)];
    std::wstring text = uiFormat(L"난이도표: {0}", tableDisplayName(loaded));
    if (const auto* level = currentTableLevel()) text += L" / " + loaded.table.symbol + level->level;
    return text;
}

// ---- background refresh ------------------------------------------------------------------------
struct TableRefresh {
    struct Request {
        std::atomic_bool cancel{false}, running{true};
        std::mutex mutex;
        HWND window{};
        std::vector<bms::table::FetchResult> results;
    };
    std::shared_ptr<Request> request;
    bool running() const { return request && request->running; }
    void stop() {
        auto current = std::move(request);
        if (!current) return;
        current->cancel = true;
        std::lock_guard lock(current->mutex);
        current->window = nullptr;
    }
    ~TableRefresh() { stop(); }
} gTableRefresh;

void applyTableResults();

bool refreshDifficultyTables(int only=-1) {
    if (gTableRefresh.running() || gTables.empty()) return false;
    applyTableResults();
    std::vector<std::wstring> urls;
    for (auto& loaded : gTables) { if(only>=0 && &loaded!=gTables.data()+only)continue; urls.push_back(loaded.table.url); loaded.status = L"내려받는 중..."; }
    auto request = std::make_shared<TableRefresh::Request>();
    request->window = gWindow;
    // A blocking WinHTTP call may outlive the window. Only this per-request
    // state is retained by the worker, and stop() removes its notification target.
    std::thread([urls = std::move(urls), request] {
        try {
            for (const auto& url : urls) {
                if (request->cancel) break;
                auto result = bms::table::fetchTable(url, &request->cancel);
                std::lock_guard lock(request->mutex);
                if (request->cancel) break;
                request->results.push_back(std::move(result));
                if (request->window) PostMessageW(request->window, WM_TABLES_UPDATED, 0, 0);
            }
        } catch (...) {}
        std::lock_guard lock(request->mutex);
        request->running = false;
        if (request->window) PostMessageW(request->window, WM_TABLES_UPDATED, 1, 0);
    }).detach();
    gTableRefresh.request = std::move(request);
    return true;
}

void syncTableSettings(const std::wstring& status = L"");
void rebuildSongRows(int preferred);

// UI thread: takes finished downloads, saves them and refreshes the song list and settings page.
void applyTableResults() {
    std::vector<bms::table::FetchResult> results;
    if (!gTableRefresh.request) return;
    { std::lock_guard lock(gTableRefresh.request->mutex); results.swap(gTableRefresh.request->results); }
    for (auto& result : results) {
        const auto found = std::find_if(gTables.begin(), gTables.end(), [&](const LoadedTable& t) { return t.table.url == result.table.url; });
        if (found == gTables.end()) continue; // removed while downloading
        if (result.ok) {
            const bool saved = bms::table::saveCache(tableCacheFolder(), result.table, result.header, result.data);
            found->table = std::move(result.table);
            found->status = L"차트 " + std::to_wstring(found->table.entries.size()) + L"개" + (saved ? L"" : L" (저장 실패)");
        } else found->status = L"실패: " + result.error;
    }
    rebuildTableLevels(true);
    if (!gPlaying && !gLoading && !gShowingResult && gList) rebuildSongRows(gSongSelection.selectedGroupIndex());
    syncTableSettings(gTableRefresh.running() ? L"" : L"새로고침을 마쳤습니다.");
}
