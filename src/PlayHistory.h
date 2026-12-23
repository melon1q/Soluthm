#pragma once
// Every play, one row each, in a per-profile SQLite file (history.sqlite). It only adds to what the
// best-record ini files keep: those stay the source of truth for lamps and bests, and a failure here
// never stops them being written. One connection per thread; the host writes from one worker thread.
//
// Rows: source 'play' for a play saved here, 'migrated' for one best record copied in once per rule the
// first time that rule is opened (played_at 0, so it never counts as played today). rule is the record
// file suffix (LN mode, assists, trainer); an empty rule is the standard one.
#include <windows.h>
#include <winsqlite/winsqlite3.h>
#pragma comment(lib,"winsqlite3.lib")
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace bms::history {

inline constexpr int schemaVersion = 1;
inline constexpr int replaysKeptPerChart = 20;
// Over every chart: replays measured about 24 KB on average (79 KB at most), so about 50 MB typically.
inline constexpr int replaysKeptInAll = 2000;

struct Play {
    long long id{};
    std::wstring chart, rule;
    long long playedAt{};             // Unix seconds; 0 for a migrated best record.
    bool migrated{};
    int ex{}, notes{}, miss{}, combo{};
    int lamp{-1};                     // RecordClearLamp as an int, -1 unknown.
    bool cleared{}, abandoned{};
    std::array<int,5> judgements{};   // PG, GR, GD, BD, PR
    int emptyPoors{};                 // Written and summed by recentStats; not filled when rows are read back.
    int keyPresses{};
    std::wstring gauge, lane;
    bool improvedScore{}, improvedLamp{};
    std::string replay;               // serializeReplay text; empty when none is kept.
    bool hasReplay{};                 // Set on reads: the row still holds its replay.
};
struct Day { long long start{}; int plays{}, keyPresses{}; };
// The plays since a moment summed up, with the charts last played (newest first, a repeat right after itself left out).
struct RecentStats {
    static constexpr size_t chartLimit = 10;
    int plays{}, clears{};
    std::array<long long,5> judgements{}; // PG, GR, GD, BD, PR
    long long ex{}, emptyPoors{};
    std::vector<std::wstring> charts;
    void add(const Play& p) {
        ++plays;clears+=p.cleared;ex+=p.ex;emptyPoors+=p.emptyPoors;
        for(size_t i=0;i<judgements.size();++i)judgements[i]+=p.judgements[i];
        if(charts.empty()||charts.front()!=p.chart)charts.insert(charts.begin(),p.chart);
        if(charts.size()>chartLimit)charts.resize(chartLimit);
    }
};

inline constexpr int nearGaugeProgress = 95;
inline constexpr int nearGaugeChartLimit = 100'000;
using NearGaugeCharts = std::array<std::unordered_map<std::wstring,int>, 2>; // HARD, EX-HARD, by chart and note count

inline void rememberNearGaugeAttempt(NearGaugeCharts& charts, const Play& play) {
    if (play.cleared || play.abandoned || play.migrated || play.notes <= 0) return;
    const int slot = play.gauge == L"HARD" ? 0 : play.gauge == L"EX-HARD" ? 1 : -1;
    if (slot < 0) return;
    int64_t judged{};
    for (int count : play.judgements) judged += count;
    if (judged * 100 >= nearGaugeProgress * int64_t{play.notes} &&
        (charts[0].size() + charts[1].size() < nearGaugeChartLimit || charts[slot].contains(play.chart)))
        charts[slot][play.chart] = play.notes;
}

inline std::string utf8(const std::wstring& text) {
    if(text.empty())return {};
    const int n=WideCharToMultiByte(CP_UTF8,0,text.data(),int(text.size()),nullptr,0,nullptr,nullptr);
    std::string out(size_t(n),'\0');
    WideCharToMultiByte(CP_UTF8,0,text.data(),int(text.size()),out.data(),n,nullptr,nullptr);
    return out;
}
inline std::wstring wide(const unsigned char* text) {
    if(!text||!*text)return {};
    const auto* s=reinterpret_cast<const char*>(text);
    const int n=MultiByteToWideChar(CP_UTF8,0,s,-1,nullptr,0);
    std::wstring out(size_t(n>0?n-1:0),L'\0');
    if(n>1)MultiByteToWideChar(CP_UTF8,0,s,-1,out.data(),n);
    return out;
}

class Store {
    using Statement=std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)>;
    std::unique_ptr<sqlite3,decltype(&sqlite3_close)> db_{nullptr,sqlite3_close};
    std::filesystem::path file_;

    Statement prepare(const char* sql) const {
        sqlite3_stmt* raw=nullptr;
        if(db_)sqlite3_prepare_v2(db_.get(),sql,-1,&raw,nullptr);
        return Statement(raw,sqlite3_finalize);
    }
    bool exec(const char* sql) const { return db_&&sqlite3_exec(db_.get(),sql,nullptr,nullptr,nullptr)==SQLITE_OK; }
    static void text(sqlite3_stmt* s,int i,const std::wstring& v){const auto u=utf8(v);sqlite3_bind_text(s,i,u.c_str(),int(u.size()),SQLITE_TRANSIENT);}
    static Play row(sqlite3_stmt* s) {
        Play p;
        p.id=sqlite3_column_int64(s,0);p.chart=wide(sqlite3_column_text(s,1));p.rule=wide(sqlite3_column_text(s,2));
        p.playedAt=sqlite3_column_int64(s,3);p.migrated=sqlite3_column_int(s,4)!=0;
        p.ex=sqlite3_column_int(s,5);p.notes=sqlite3_column_int(s,6);p.miss=sqlite3_column_int(s,7);p.combo=sqlite3_column_int(s,8);
        p.lamp=sqlite3_column_int(s,9);p.cleared=sqlite3_column_int(s,10)!=0;p.abandoned=sqlite3_column_int(s,11)!=0;
        for(int i=0;i<5;++i)p.judgements[size_t(i)]=sqlite3_column_int(s,12+i);
        p.keyPresses=sqlite3_column_int(s,17);p.gauge=wide(sqlite3_column_text(s,18));p.lane=wide(sqlite3_column_text(s,19));
        p.improvedScore=sqlite3_column_int(s,20)!=0;p.improvedLamp=sqlite3_column_int(s,21)!=0;p.hasReplay=sqlite3_column_int(s,22)!=0;
        return p;
    }
    static constexpr const char* columns=
        "id,chart,rule,played_at,source='migrated',ex,notes,miss,combo,lamp,cleared,abandoned,pg,gr,gd,bd,pr,"
        "key_presses,gauge,lane,improved_score,improved_lamp,replay IS NOT NULL";

public:
    explicit Store(std::filesystem::path file) : file_(std::move(file)) {}
    const std::filesystem::path& file() const { return file_; }
    bool isOpen() const { return bool(db_); }

    // Creates the file and its tables, upgrading an older schema after copying the file to .bak.
    bool open() {
        if(db_)return true;
        const bool memory=file_==L":memory:";
        std::error_code ec;
        if(!memory&&!file_.parent_path().empty())std::filesystem::create_directories(file_.parent_path(),ec);
        sqlite3* raw=nullptr;
        const auto name=memory?std::string(":memory:"):utf8(file_.wstring());
        if(sqlite3_open_v2(name.c_str(),&raw,SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE,nullptr)!=SQLITE_OK){sqlite3_close(raw);return false;}
        db_.reset(raw);
        sqlite3_busy_timeout(raw,2000);
        exec("PRAGMA trusted_schema=OFF");
        if(!memory)exec("PRAGMA journal_mode=WAL");
        int version=0;
        if(auto s=prepare("PRAGMA user_version");s&&sqlite3_step(s.get())==SQLITE_ROW)version=sqlite3_column_int(s.get(),0);
        if(version>schemaVersion){db_.reset();return false;} // written by a newer build: leave it alone
        if(version>0&&version<schemaVersion&&!memory){
            auto backup=file_;backup+=L".v"+std::to_wstring(version)+L".bak";
            std::filesystem::copy_file(file_,backup,std::filesystem::copy_options::skip_existing,ec);
            if(ec){db_.reset();return false;}
        }
        // empty_poor came later. It is added without a new schema version, so older builds keep opening the file:
        // they name their columns, and the rows they write leave it NULL.
        const auto emptyPoorColumn=[&]{
            return bool(prepare("SELECT empty_poor FROM plays LIMIT 0"))||exec("ALTER TABLE plays ADD COLUMN empty_poor INTEGER");
        };
        const bool ok=exec("BEGIN IMMEDIATE")&&
            exec("CREATE TABLE IF NOT EXISTS plays(id INTEGER PRIMARY KEY,chart TEXT NOT NULL,rule TEXT NOT NULL,"
                 "played_at INTEGER NOT NULL,source TEXT NOT NULL,ex INTEGER,notes INTEGER,miss INTEGER,combo INTEGER,"
                 "lamp INTEGER,cleared INTEGER,abandoned INTEGER,pg INTEGER,gr INTEGER,gd INTEGER,bd INTEGER,pr INTEGER,"
                 "key_presses INTEGER,gauge TEXT,lane TEXT,improved_score INTEGER,improved_lamp INTEGER,replay BLOB,empty_poor INTEGER)")&&
            emptyPoorColumn()&&
            exec("CREATE INDEX IF NOT EXISTS plays_chart ON plays(chart,rule,played_at)")&&
            exec("CREATE INDEX IF NOT EXISTS plays_time ON plays(played_at)")&&
            exec("CREATE TABLE IF NOT EXISTS migrated_rules(rule TEXT PRIMARY KEY)")&&
            exec(("PRAGMA user_version="+std::to_string(schemaVersion)).c_str())&&exec("COMMIT");
        if(!ok){exec("ROLLBACK");db_.reset();}
        return ok;
    }

    // Copies the best records of one rule in once; false only on a write failure.
    bool migrate(const std::wstring& rule,const std::vector<Play>& bests) {
        if(!db_)return false;
        auto seen=prepare("SELECT 1 FROM migrated_rules WHERE rule=?");
        if(!seen)return false;
        text(seen.get(),1,rule);
        if(sqlite3_step(seen.get())==SQLITE_ROW)return true;
        if(!exec("BEGIN"))return false;
        bool ok=true;
        for(auto p:bests){p.rule=rule;p.playedAt=0;p.migrated=true;p.replay.clear();ok=ok&&insertRow(p);}
        auto mark=prepare("INSERT INTO migrated_rules(rule) VALUES(?)");
        if(mark){text(mark.get(),1,rule);ok=ok&&sqlite3_step(mark.get())==SQLITE_DONE;}else ok=false;
        if(ok&&exec("COMMIT"))return true;
        exec("ROLLBACK");
        return false;
    }

    bool insert(Play& p,int keptInAll=replaysKeptInAll) {
        if(!db_||p.migrated)return false;
        if(!insertRow(p))return false;
        if(!p.replay.empty()){
            // Only the newest replays of a chart and rule stay; older rows keep their numbers.
            auto trim=prepare("UPDATE plays SET replay=NULL WHERE chart=?1 AND rule=?2 AND replay IS NOT NULL AND id NOT IN "
                              "(SELECT id FROM plays WHERE chart=?1 AND rule=?2 AND replay IS NOT NULL ORDER BY id DESC LIMIT ?3)");
            if(trim){text(trim.get(),1,p.chart);text(trim.get(),2,p.rule);sqlite3_bind_int(trim.get(),3,replaysKeptPerChart);sqlite3_step(trim.get());}
            auto all=prepare("UPDATE plays SET replay=NULL WHERE replay IS NOT NULL AND id NOT IN "
                             "(SELECT id FROM plays WHERE replay IS NOT NULL ORDER BY id DESC LIMIT ?)");
            if(all){sqlite3_bind_int(all.get(),1,keptInAll);sqlite3_step(all.get());}
        }
        return true;
    }

    // Newest first. Migrated rows come last (their time is 0).
    std::vector<Play> chartPlays(const std::wstring& chart,const std::wstring& rule,int limit=50) const {
        std::vector<Play> out;
        auto s=prepare((std::string("SELECT ")+columns+" FROM plays WHERE chart=? AND rule=? ORDER BY played_at DESC,id DESC LIMIT ?").c_str());
        if(!s)return out;
        text(s.get(),1,chart);text(s.get(),2,rule);sqlite3_bind_int(s.get(),3,limit);
        while(sqlite3_step(s.get())==SQLITE_ROW)out.push_back(row(s.get()));
        return out;
    }
    // The plays saved here over every chart and rule, newest first (migrated best records left out).
    std::vector<Play> recentPlays(int limit) const {
        std::vector<Play> out;
        auto s=prepare((std::string("SELECT ")+columns+" FROM plays WHERE source='play' ORDER BY played_at DESC,id DESC LIMIT ?").c_str());
        if(!s)return out;
        sqlite3_bind_int(s.get(),1,limit);
        while(sqlite3_step(s.get())==SQLITE_ROW)out.push_back(row(s.get()));
        return out;
    }
    // The last play of the same chart and rule saved before this one; one that was quit says nothing to compare with.
    std::optional<Play> playBefore(const Play& play) const {
        auto s=prepare((std::string("SELECT ")+columns+" FROM plays WHERE chart=? AND rule=? AND source='play' AND NOT abandoned AND id<? ORDER BY id DESC LIMIT 1").c_str());
        if(!s)return std::nullopt;
        text(s.get(),1,play.chart);text(s.get(),2,play.rule);sqlite3_bind_int64(s.get(),3,play.id);
        if(sqlite3_step(s.get())!=SQLITE_ROW)return std::nullopt;
        return row(s.get());
    }
    std::optional<std::string> replay(long long id) const {
        auto s=prepare("SELECT replay FROM plays WHERE id=? AND replay IS NOT NULL");
        if(!s)return std::nullopt;
        sqlite3_bind_int64(s.get(),1,id);
        if(sqlite3_step(s.get())!=SQLITE_ROW)return std::nullopt;
        const auto* data=static_cast<const char*>(sqlite3_column_blob(s.get(),0));
        return std::string(data?data:"",size_t(sqlite3_column_bytes(s.get(),0)));
    }
    // Charts of a rule played since `since` (Unix seconds); improvedOnly keeps those whose score or lamp rose.
    std::unordered_set<std::wstring> chartsSince(const std::wstring& rule,long long since,bool improvedOnly) const {
        std::unordered_set<std::wstring> out;
        auto s=prepare(improvedOnly?
            "SELECT DISTINCT chart FROM plays WHERE rule=? AND source='play' AND played_at>=? AND (improved_score OR improved_lamp)":
            "SELECT DISTINCT chart FROM plays WHERE rule=? AND source='play' AND played_at>=?");
        if(!s)return out;
        text(s.get(),1,rule);sqlite3_bind_int64(s.get(),2,since);
        while(sqlite3_step(s.get())==SQLITE_ROW)out.insert(wide(sqlite3_column_text(s.get(),0)));
        return out;
    }

    NearGaugeCharts nearGaugeCharts(const std::wstring& rule) const {
        NearGaugeCharts out;
        // SQLite takes notes from the row having MAX(id): the latest qualifying attempt for that chart and gauge.
        auto s=prepare("SELECT chart,gauge,notes,MAX(id) FROM plays WHERE rule=?1 AND source='play' AND NOT cleared AND NOT abandoned "
                       "AND gauge IN ('HARD','EX-HARD') AND notes>0 AND (pg+gr+gd+bd+pr)*100>=notes*?2 "
                       "GROUP BY chart,gauge ORDER BY MAX(id) DESC LIMIT ?3");
        if(!s)return out;
        text(s.get(),1,rule);
        sqlite3_bind_int(s.get(),2,nearGaugeProgress);
        sqlite3_bind_int(s.get(),3,nearGaugeChartLimit);
        while(sqlite3_step(s.get())==SQLITE_ROW) {
            const auto gauge=wide(sqlite3_column_text(s.get(),1));
            out[gauge==L"HARD"?0:1].emplace(wide(sqlite3_column_text(s.get(),0)),sqlite3_column_int(s.get(),2));
        }
        return out;
    }
    // Every rule's plays per local day, newest day first. dayOffset: seconds to add to UTC (local bias).
    std::vector<Day> days(long long dayOffset,int limit=30) const {
        std::vector<Day> out;
        auto s=prepare("SELECT ((played_at+?1)/86400)*86400-?1 AS d,COUNT(*),SUM(key_presses) FROM plays "
                       "WHERE source='play' GROUP BY d ORDER BY d DESC LIMIT ?2");
        if(!s)return out;
        sqlite3_bind_int64(s.get(),1,dayOffset);sqlite3_bind_int(s.get(),2,limit);
        while(sqlite3_step(s.get())==SQLITE_ROW)out.push_back({sqlite3_column_int64(s.get(),0),sqlite3_column_int(s.get(),1),sqlite3_column_int(s.get(),2)});
        return out;
    }
    RecentStats recentStats(long long since) const {
        RecentStats out;
        // A row without empty_poor: miss is BAD + POOR + unreached notes + empty POORs, so taking the notes that did not
        // miss off leaves the empty POORs (at most one short, as split long notes are rounded per judgement).
        if(auto s=prepare("SELECT COUNT(*),SUM(cleared!=0),SUM(pg),SUM(gr),SUM(gd),SUM(bd),SUM(pr),SUM(ex),"
                          "SUM(COALESCE(empty_poor,MAX(0,miss-notes+pg+gr+gd))) FROM plays "
                          "WHERE source='play' AND played_at>=?")) {
            sqlite3_bind_int64(s.get(),1,since);
            if(sqlite3_step(s.get())==SQLITE_ROW) {
                out.plays=sqlite3_column_int(s.get(),0);out.clears=sqlite3_column_int(s.get(),1);
                for(int i=0;i<5;++i)out.judgements[size_t(i)]=sqlite3_column_int64(s.get(),2+i);
                out.ex=sqlite3_column_int64(s.get(),7);out.emptyPoors=sqlite3_column_int64(s.get(),8);
            }
        }
        if(auto s=prepare("SELECT chart FROM plays WHERE source='play' AND played_at>=? ORDER BY played_at DESC,id DESC LIMIT 1000")) {
            sqlite3_bind_int64(s.get(),1,since);
            while(out.charts.size()<RecentStats::chartLimit&&sqlite3_step(s.get())==SQLITE_ROW) {
                auto chart=wide(sqlite3_column_text(s.get(),0));
                if(out.charts.empty()||out.charts.back()!=chart)out.charts.push_back(std::move(chart));
            }
        }
        return out;
    }
    // Total plays and key presses saved here (migrated rows excluded).
    std::pair<long long,long long> totals() const {
        auto s=prepare("SELECT COUNT(*),COALESCE(SUM(key_presses),0) FROM plays WHERE source='play'");
        if(!s||sqlite3_step(s.get())!=SQLITE_ROW)return {};
        return {sqlite3_column_int64(s.get(),0),sqlite3_column_int64(s.get(),1)};
    }

private:
    bool insertRow(Play& p) {
        auto s=prepare("INSERT INTO plays(chart,rule,played_at,source,ex,notes,miss,combo,lamp,cleared,abandoned,pg,gr,gd,bd,pr,"
                       "key_presses,gauge,lane,improved_score,improved_lamp,replay,empty_poor) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
        if(!s)return false;
        auto* st=s.get();
        text(st,1,p.chart);text(st,2,p.rule);sqlite3_bind_int64(st,3,p.migrated?0:p.playedAt);
        sqlite3_bind_text(st,4,p.migrated?"migrated":"play",-1,SQLITE_STATIC);
        sqlite3_bind_int(st,5,p.ex);sqlite3_bind_int(st,6,p.notes);sqlite3_bind_int(st,7,p.miss);sqlite3_bind_int(st,8,p.combo);
        sqlite3_bind_int(st,9,p.lamp);sqlite3_bind_int(st,10,p.cleared);sqlite3_bind_int(st,11,p.abandoned);
        for(int i=0;i<5;++i)sqlite3_bind_int(st,12+i,p.judgements[size_t(i)]);
        sqlite3_bind_int(st,17,p.keyPresses);text(st,18,p.gauge);text(st,19,p.lane);
        sqlite3_bind_int(st,20,p.improvedScore);sqlite3_bind_int(st,21,p.improvedLamp);
        if(p.replay.empty())sqlite3_bind_null(st,22);else sqlite3_bind_blob(st,22,p.replay.data(),int(p.replay.size()),SQLITE_TRANSIENT);
        if(p.migrated)sqlite3_bind_null(st,23);else sqlite3_bind_int(st,23,p.emptyPoors);
        if(sqlite3_step(st)!=SQLITE_DONE)return false;
        p.id=sqlite3_last_insert_rowid(db_.get());
        return true;
    }
};

}
