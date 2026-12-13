// Read a fixed projection only. Each source and LN rule owns a separate, read-only
// selection view. Never feed these records to local best updates or IR submission.
#include <winsqlite/winsqlite3.h>
#pragma comment(lib,"winsqlite3.lib")

constexpr const wchar_t* sourceNames[]={L"Soluthm",L"LR2",L"beatoraja-LN",L"beatoraja-CN",L"beatoraja-HCN"};
std::filesystem::path sourceFile(int source){
    return gOriginalRecords.parent_path()/(std::wstring(L"import-v2-")+sourceNames[source]+L".ini");
}
void selectScoreSource(int source){
    gScoreSource=source;
    gImported.file=source?sourceFile(source):std::filesystem::path{};
    gImported.load();
    invalidateBeatorajaFolderStats();
    rebuildSongRows(selectedGroupIndex());
    setStatus(std::wstring(L"기록 보기 · ")+sourceNames[source]+L"  "+std::to_wstring(gImported.records.size()));
}
void importScores(){
    wchar_t path[32768]{};
    OPENFILENAMEW file{sizeof(file)};
    file.hwndOwner=gWindow;
    file.lpstrFile=path;file.nMaxFile=std::size(path);
    file.lpstrFilter=L"LR2 / beatoraja\0*.db;*.sqlite;*.sqlite3\0All\0*.*\0";
    file.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
    if(!GetOpenFileNameW(&file))return;
    sqlite3* raw=nullptr;
    const auto name=std::filesystem::path(path).u8string();
    const int rc=sqlite3_open_v2(reinterpret_cast<const char*>(name.c_str()),&raw,SQLITE_OPEN_READONLY,nullptr);
    std::unique_ptr<sqlite3,decltype(&sqlite3_close)> db(raw,sqlite3_close);
    if(rc!=SQLITE_OK){setStatus(L"DB 열기 실패");return;}
    sqlite3_exec(raw,"PRAGMA trusted_schema=OFF",nullptr,nullptr,nullptr);
    sqlite3_stmt* query=nullptr;
    auto prepare=[&](const char* sql){return sqlite3_prepare_v2(raw,sql,-1,&query,nullptr)==SQLITE_OK;};
    const bool lr=prepare("SELECT hash,clear,2*perfect+great,minbp,maxcombo,totalnotes,playcount,clearcount,0,0 FROM score");
    if(!lr&&!prepare("SELECT sha256,clear,2*(epg+lpg)+egr+lgr,minbp,combo,notes,playcount,clearcount,date,mode FROM score")){
        setStatus(L"지원하지 않는 기록 DB 구조");return;
    }
    std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> statement(query,sqlite3_finalize);
    std::unordered_map<std::wstring,size_t> charts;
    for(size_t i=0;i<gCharts.size();++i){
        const auto& c=gCharts[i];
        if(c.playable&&isRecordSha256(c.sha256)&&(!lr||c.md5.size()==32))charts.emplace(lr?c.md5:c.sha256,i);
    }
    std::array<PlayRecordStore,5> views;
    std::array<int,5> matched{};
    for(int s=1;s<=4;++s){views[s].file=sourceFile(s);views[s].load();}
    int step, skipped=0;
    while((step=sqlite3_step(query))==SQLITE_ROW){
        ++skipped;
        if(sqlite3_column_bytes(query,0)!=(lr?32:64))continue;
        const auto* hash=static_cast<const wchar_t*>(sqlite3_column_text16(query,0));
        if(!hash)continue;
        auto it=charts.find(bms::toLower(hash));
        if(it==charts.end())continue;
        const auto& chart=gCharts[it->second];
        auto number=[&](int i)->int{
            if(sqlite3_column_type(query,i)!=SQLITE_INTEGER)return -1;
            auto n=sqlite3_column_int64(query,i);
            return n>=0&&n<INT_MAX?int(n):-1;
        };
        int lamp=number(1),ex=number(2),bp=number(3),combo=number(4),notes=number(5),mode=number(9);
        if(mode<0||mode>2||lamp<1||lamp>(lr?6:10)||notes<=0||notes>10000000||ex<0||ex>notes*2||combo<0)continue;
        if(!lr && lamp<4 && lamp!=1)continue; // No equivalent assisted lamp.
        const int source=lr?1:2+mode;
        constexpr int lrLamp[]={0,0,2,3,4,6,7};
        lamp=lr?lrLamp[lamp]:lamp==1?0:lamp-2;
        auto& record=views[source].records[chartRecordId(chart).key];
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
    if(step!=SQLITE_DONE){setStatus(L"기록 읽기 실패");return;}
    std::wstring summary=L"기존 Soluthm 기록은 유지합니다. 출처별 최고 기록을 병합합니다.\n";
    int first=0;
    for(int s=1;s<=4;++s)if(matched[s]){
        if(!first)first=s;
        summary+=std::wstring(sourceNames[s])+L"  "+std::to_wstring(matched[s])+L"\n";
    }
    summary+=L"제외 "+std::to_wstring(skipped)+L"건\n기존 가져오기 파일을 백업하고 진행할까요?";
    if(!first){setStatus(L"호환되는 기록 없음");return;}
    if(MessageBoxW(gWindow,summary.c_str(),L"Soluthm",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
    std::error_code ec;
    for(int s=1;s<=4;++s)if(matched[s]){
        auto& target=views[s].file;
        if(std::filesystem::exists(target,ec)){
            auto backup=target;backup+=L"."+std::to_wstring(GetTickCount64())+L".bak";
            if(!std::filesystem::copy_file(target,backup,ec)){setStatus(L"백업 실패");return;}
        }else if(ec){setStatus(L"백업 경로 확인 실패");return;}
    }
    for(int s=1;s<=4;++s)if(matched[s]&&!views[s].flush()){setStatus(L"일부 기록 저장 실패 · 백업 확인 필요");return;}
    selectScoreSource(first);
}
