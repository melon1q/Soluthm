// Read a fixed projection only. Each source and LN rule owns a separate, read-only
// selection view. Never feed these records to local best updates or IR submission.
#include "ScoreImport.h"

std::filesystem::path sourceFile(int source){
    return gOriginalRecords.parent_path()/(std::wstring(L"import-v2-")+sourceNames[source]+L".ini");
}
void selectScoreSource(int source){
    gScoreSource=source;
    gImported.file=source?sourceFile(source):std::filesystem::path{};
    gImported.load();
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
    std::array<PlayRecordStore,5> views;
    std::array<int,5> matched{};
    int skipped=0;
    for(int i=1;i<=4;++i){views[i].file=sourceFile(i);views[i].load();}
    if(!readScoreRows(raw,gCharts,views,matched,skipped)){
        setStatus(L"기록 읽기 실패 · DB 형식과 score 테이블을 확인하세요");
        return;
    }
    db.reset();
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
