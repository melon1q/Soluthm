#pragma once
#include <memory>
#include "PlayRecordStore.h"
#include "ChartRules.h"
#include <winsqlite/winsqlite3.h>
#pragma comment(lib,"winsqlite3.lib")

inline constexpr const wchar_t* sourceNames[]={L"Soluthm",L"LR2",L"beatoraja-LN",L"beatoraja-CN",L"beatoraja-HCN"};

// Only fixed SQL identifiers enter the query. Optional columns vary across player versions.
inline bool readScoreRows(sqlite3* db,const std::vector<bms::Chart>& library,
                          std::array<PlayRecordStore,5>& views,std::array<int,5>& matched,int& skipped){
    sqlite3_stmt* query=nullptr;
    if(sqlite3_prepare_v2(db,"SELECT * FROM score LIMIT 0",-1,&query,nullptr)!=SQLITE_OK)return false;
    std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> statement(query,sqlite3_finalize);
    auto has=[&](const char* column){
        for(int i=0;i<sqlite3_column_count(query);++i){
            const char* name=sqlite3_column_name(query,i);
            if(name&&sqlite3_stricmp(name,column)==0)return true;
        }
        return false;
    };
    const bool lr=has("hash");
    if(lr==has("sha256"))return false;
    std::string sql=lr?"SELECT hash,clear,2*perfect+great,minbp,maxcombo,totalnotes":
                       "SELECT sha256,clear,2*(epg+lpg)+egr+lgr,minbp,combo,notes";
    for(auto column:{"playcount","clearcount","date"}){
        sql+=',';
        sql+=has(column)?column:"NULL";
    }
    sql+=lr?",0 FROM score":",mode FROM score";
    statement.reset();
    if(sqlite3_prepare_v2(db,sql.c_str(),-1,&query,nullptr)!=SQLITE_OK)return false;
    statement.reset(query);
    std::unordered_map<std::wstring,size_t> charts;
    for(size_t i=0;i<library.size();++i){
        const auto& c=library[i];
        if(c.playable&&isRecordSha256(c.sha256)&&(!lr||c.md5.size()==32))charts.emplace(lr?c.md5:c.sha256,i);
    }
    int step;
    while((step=sqlite3_step(query))==SQLITE_ROW){
        ++skipped;
        if(sqlite3_column_bytes(query,0)!=(lr?32:64))continue;
        const auto* hash=static_cast<const wchar_t*>(sqlite3_column_text16(query,0));
        if(!hash)continue;
        auto it=charts.find(bms::toLower(hash));
        if(it==charts.end())continue;
        const auto& chart=library[it->second];
        auto number=[&](int i)->int{
            if(sqlite3_column_type(query,i)!=SQLITE_INTEGER)return -1;
            auto n=sqlite3_column_int64(query,i);
            return n>=0&&n<INT_MAX?int(n):-1;
        };
        int lamp=number(1),ex=number(2),bp=number(3),combo=number(4),notes=number(5),mode=number(9);
        if(mode<0||mode>2||lamp<1||lamp>(lr?6:10)||notes<=0||notes>10000000||ex<0||ex>notes*2||combo<0)continue;
        const auto facts=bms::selectionSummary(chart,mode);
        // LR2 counts one head per LN. beatoraja scores a CN/HCN tail separately.
        const int expected=facts.judgementNotes-(lr?facts.chargeTailCount:0);
        if(notes!=expected)continue;
        if(!lr && lamp<4 && lamp!=1)continue; // No equivalent assisted lamp.
        const int source=lr?1:2+mode;
        constexpr int lrLamp[]={0,0,2,3,4,6,7};
        lamp=lr?lrLamp[lamp]:lamp==1?0:lamp-2;
        auto& record=views[source].records[recordChartId(chart.path,chart.md5,chart.sha256).key];
        if(record.noteCount&&*record.noteCount!=notes)continue;
        record.noteCount=notes;record.md5=chart.md5;record.sha256=chart.sha256;record.path=chart.path.wstring();
        record.played=true;record.cleared|=lamp>0;
        if(!record.bestKnownClear||int(record.bestKnownClear->lamp)<lamp)
            record.bestKnownClear=RecordClearInfo{static_cast<RecordClearLamp>(lamp),sourceNames[source],L""};
        record.bestExScore=std::max(record.bestExScore.value_or(0),ex);
        record.maxCombo=std::max(record.maxCombo,unsigned(combo));
        if(bp>=0)record.minMissCount=std::min(record.minMissCount.value_or(INT_MAX),bp);
        if(number(6)>=0)record.playCount=std::max(record.playCount.value_or(0),number(6));
        if(number(7)>=0&&number(7)<=number(6))record.clearCount=std::max(record.clearCount.value_or(0),number(7));
        record.importDate=std::max(record.importDate,number(8));
        ++matched[source];--skipped;
    }
    return step==SQLITE_DONE;
}
