#pragma once
// Results of the pattern analysis, kept in a file of their own (pattern-cache.sqlite). It holds nothing that cannot
// be worked out again, so a file or row that does not read right is dropped. The play history is not touched: older
// builds refuse a history file with a newer schema. One connection per thread.
#include "PatternAnalysis.h"
#include "PlayHistory.h"
#include <cmath>
#include <cstring>

namespace bms::pattern {

// What was analysed: a chart by its record key (the hash of its file), either as its author wrote it or as the lane
// options of one play arranged it (replayLayoutFingerprint). The two never share a row.
struct CacheKey {
    std::wstring chart;
    std::optional<std::uint64_t> layout; // empty for the original
};

// The original chart. #RANDOM branches normally follow a seed that differs by session and folder; a fixed one gives
// the same chart the same analysis everywhere. It is one branch of several, which the window says.
inline Chart originalChart(const std::filesystem::path& path) {
    BmsParser parser(false, 0, false);
    parser.useSeeds(1, 1);
    return parser.parse(path).chart;
}

template <class Value, class Do> void visitFields(Value& a, Do&& field) {
    field(a.notes); field(a.seconds); field(a.densityMaximum); field(a.densityHigh); field(a.speedDistance);
    field(a.speedChanges); field(a.stops); field(a.branches);
    for (auto& m : a.metrics) {
        field(m.raw); field(m.burst); field(m.sustained); field(m.average); field(m.peak); field(m.activeSeconds);
        field(m.longestSeconds); field(m.fastestMs); field(m.count); field(m.chain); field(m.curve);
    }
}
inline std::string pack(const Analysis& analysis) {
    const int mode = static_cast<int>(analysis.mode);
    std::string out(reinterpret_cast<const char*>(&mode), sizeof mode);
    visitFields(analysis, [&out](const auto& value) { out.append(reinterpret_cast<const char*>(&value), sizeof value); });
    return out;
}
// Empty unless the size is right and every number is finite.
inline std::optional<Analysis> unpack(const void* data, std::size_t size) {
    Analysis out;
    int mode = 0;
    std::size_t need = sizeof mode;
    visitFields(out, [&need](auto& value) { need += sizeof value; });
    if (!data || size != need) return std::nullopt;
    const char* from = static_cast<const char*>(data);
    std::memcpy(&mode, from, sizeof mode);
    from += sizeof mode;
    if (mode < 0 || mode > static_cast<int>(lastChartMode)) return std::nullopt;
    out.mode = static_cast<ChartMode>(mode);
    bool good = true;
    visitFields(out, [&](auto& value) {
        std::memcpy(&value, from, sizeof value);
        from += sizeof value;
        if constexpr (std::is_arithmetic_v<std::remove_reference_t<decltype(value)>>) good = good && std::isfinite(static_cast<double>(value)) && value >= 0;
        else for (const auto x : value) good = good && std::isfinite(x) && x >= 0;
    });
    return good ? std::optional(out) : std::nullopt;
}

class Cache {
    using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;
    std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db_{nullptr, sqlite3_close};
    int limit_;

    Statement prepare(const char* sql) const {
        sqlite3_stmt* raw = nullptr;
        if (db_) sqlite3_prepare_v2(db_.get(), sql, -1, &raw, nullptr);
        return Statement(raw, sqlite3_finalize);
    }
    bool exec(const char* sql) const { return db_ && sqlite3_exec(db_.get(), sql, nullptr, nullptr, nullptr) == SQLITE_OK; }
    static void bind(sqlite3_stmt* statement, const CacheKey& key, std::uint64_t engine) {
        const auto chart = history::utf8(key.chart);
        const auto layout = key.layout ? std::to_string(*key.layout) : std::string{};
        sqlite3_bind_text(statement, 1, chart.c_str(), static_cast<int>(chart.size()), SQLITE_TRANSIENT);
        sqlite3_bind_text(statement, 2, layout.c_str(), static_cast<int>(layout.size()), SQLITE_TRANSIENT);
        sqlite3_bind_int64(statement, 3, static_cast<sqlite3_int64>(engine));
    }
    bool openOnce(const std::filesystem::path& file) {
        sqlite3* raw = nullptr;
        const bool opened = sqlite3_open_v2(history::utf8(file.wstring()).c_str(), &raw, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) == SQLITE_OK;
        db_.reset(raw);
        if (!opened) { db_.reset(); return false; }
        sqlite3_busy_timeout(raw, 1000);
        exec("PRAGMA trusted_schema=OFF");
        exec("PRAGMA journal_mode=WAL");
        exec("PRAGMA synchronous=NORMAL");
        if (exec("CREATE TABLE IF NOT EXISTS results(chart TEXT NOT NULL,layout TEXT NOT NULL,engine INTEGER NOT NULL,data BLOB NOT NULL,UNIQUE(chart,layout))") &&
            prepare("SELECT chart,layout,engine,data FROM results LIMIT 0")) {
            // What single plays got (SkillProfile.h). Without this table only the skill profile works everything out anew.
            exec("CREATE TABLE IF NOT EXISTS plays(play TEXT PRIMARY KEY,engine INTEGER NOT NULL,data BLOB NOT NULL)");
            return true;
        }
        db_.reset();
        return false;
    }

public:
    static constexpr int rowLimit = 2000; // about 4 KB each
    explicit Cache(int limit = rowLimit) : limit_(limit) {}
    bool isOpen() const { return static_cast<bool>(db_); }

    // Rows of another engine go at once: they can never be read again.
    bool open(const std::filesystem::path& file, std::uint64_t engine = engineFingerprint()) {
        if (!openOnce(file)) {
            // Only a file that is there and is no usable database is replaced; one that another program holds stays.
            std::error_code error;
            for (const auto* suffix : {L"", L"-wal", L"-shm"}) { auto part = file; part += suffix; std::filesystem::remove(part, error); }
            if (!openOnce(file)) return false;
        }
        for (const auto* sql : {"DELETE FROM results WHERE engine<>?", "DELETE FROM plays WHERE engine<>?"}) if (auto old = prepare(sql)) {
            sqlite3_bind_int64(old.get(), 1, static_cast<sqlite3_int64>(engine));
            sqlite3_step(old.get());
        }
        return true;
    }
    std::optional<Analysis> load(const CacheKey& key, std::uint64_t engine = engineFingerprint()) const {
        auto find = prepare("SELECT data FROM results WHERE chart=? AND layout=? AND engine=?");
        if (!find) return std::nullopt;
        bind(find.get(), key, engine);
        if (sqlite3_step(find.get()) != SQLITE_ROW) return std::nullopt;
        const void* data = sqlite3_column_blob(find.get(), 0);
        return unpack(data, static_cast<std::size_t>(sqlite3_column_bytes(find.get(), 0)));
    }
    bool save(const CacheKey& key, const Analysis& analysis, std::uint64_t engine = engineFingerprint()) const {
        if (key.chart.empty()) return false;
        auto put = prepare("INSERT OR REPLACE INTO results(chart,layout,engine,data) VALUES(?,?,?,?)");
        if (!put) return false;
        const auto data = pack(analysis);
        bind(put.get(), key, engine);
        sqlite3_bind_blob(put.get(), 4, data.data(), static_cast<int>(data.size()), SQLITE_TRANSIENT);
        if (sqlite3_step(put.get()) != SQLITE_DONE) return false;
        if (auto trim = prepare("DELETE FROM results WHERE rowid<=(SELECT MAX(rowid) FROM results)-?")) {
            sqlite3_bind_int(trim.get(), 1, limit_);
            sqlite3_step(trim.get());
        }
        return true;
    }
    // Single plays under a name of the caller's, packed by it.
    std::optional<std::string> loadPlay(const std::wstring& play, std::uint64_t engine = engineFingerprint()) const {
        auto find = prepare("SELECT data FROM plays WHERE play=? AND engine=?");
        if (!find) return std::nullopt;
        const auto name = history::utf8(play);
        sqlite3_bind_text(find.get(), 1, name.c_str(), static_cast<int>(name.size()), SQLITE_TRANSIENT);
        sqlite3_bind_int64(find.get(), 2, static_cast<sqlite3_int64>(engine));
        if (sqlite3_step(find.get()) != SQLITE_ROW) return std::nullopt;
        const auto* data = static_cast<const char*>(sqlite3_column_blob(find.get(), 0));
        return data ? std::string(data, static_cast<std::size_t>(sqlite3_column_bytes(find.get(), 0))) : std::string{};
    }
    bool savePlays(const std::vector<std::pair<std::wstring, std::string>>& plays, std::uint64_t engine = engineFingerprint()) const {
        if (!exec("BEGIN IMMEDIATE")) return false;
        bool good = true;
        for (const auto& [play, data] : plays) {
            auto put = prepare("INSERT OR REPLACE INTO plays(play,engine,data) VALUES(?,?,?)");
            if (!put) { good = false; break; }
            const auto name = history::utf8(play);
            sqlite3_bind_text(put.get(), 1, name.c_str(), static_cast<int>(name.size()), SQLITE_TRANSIENT);
            sqlite3_bind_int64(put.get(), 2, static_cast<sqlite3_int64>(engine));
            sqlite3_bind_blob(put.get(), 3, data.data(), static_cast<int>(data.size()), SQLITE_TRANSIENT);
            good = good && sqlite3_step(put.get()) == SQLITE_DONE;
        }
        if (auto trim = prepare("DELETE FROM plays WHERE rowid<=(SELECT MAX(rowid) FROM plays)-?")) {
            sqlite3_bind_int(trim.get(), 1, limit_);
            sqlite3_step(trim.get());
        }
        if (good && exec("COMMIT")) return true;
        exec("ROLLBACK");
        return false;
    }
    int rows() const {
        auto count = prepare("SELECT COUNT(*) FROM results");
        return count && sqlite3_step(count.get()) == SQLITE_ROW ? sqlite3_column_int(count.get(), 0) : 0;
    }
};

} // namespace bms::pattern
