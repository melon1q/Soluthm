#pragma once
#include <string>
namespace bms::ui {
enum class SongEntryKind { Song, Folder, ParentFolder, AllSongs, LibraryRoot, Settings, SettingItem, RandomSelect };
// List ID of the RANDOM row inside a song folder: below every folder row (-3 and down), above the difficulty table rows.
constexpr int randomSelectRowId = -900000;
constexpr int customRandomSelectRowId = randomSelectRowId - 1;
inline bool isRandomSelectRow(int id) { return id == randomSelectRowId || id == customRandomSelectRowId; }
// List ID of the ROOT "SETTINGS" row: below every folder, table, course and favorite row ID.
constexpr int settingsRowId = -7000000; // the SETTINGS categories are the IDs right below it
constexpr int settingsItemRowBase = -7100000; // setting rows, downwards
inline SongEntryKind navigationEntryKind(int id){return id<=settingsItemRowBase?SongEntryKind::SettingItem:id==settingsRowId?SongEntryKind::Settings:isRandomSelectRow(id)?SongEntryKind::RandomSelect:id==-1?SongEntryKind::ParentFolder:id==-2?SongEntryKind::AllSongs:SongEntryKind::Folder;}
inline const wchar_t* entryTypeLabel(SongEntryKind kind){switch(kind){case SongEntryKind::Folder:return L"DIR";case SongEntryKind::LibraryRoot:return L"LIB";case SongEntryKind::ParentFolder:return L"..";case SongEntryKind::Settings:return L"SET";case SongEntryKind::RandomSelect:return L"RND";default:return L"";}}
// Splits a setting row's "Name : value" for the lists that have a level column: a numeric value
// (100%, 2.50x, -12 ms) goes there and its word unit joins the name. Other values stay in the title.
struct SettingRowParts { std::wstring title, value; };
inline SettingRowParts splitSettingRow(const std::wstring& text) {
    const auto colon=text.find(L" : ");
    if(colon==std::wstring::npos)return{text,{}};
    std::wstring name=text.substr(0,colon), shown=text.substr(colon+3), note;
    if(const auto at=shown.find(L" (Unavailable)");at!=std::wstring::npos){note=shown.substr(at);shown.resize(at);}
    const size_t first=!shown.empty()&&shown[0]==L'-'?1:0;
    size_t end=first;
    while(end<shown.size()&&((shown[end]>=L'0'&&shown[end]<=L'9')||shown[end]==L'.'))++end;
    if(end==first)return{text,{}};
    const std::wstring unit=shown.substr(end);
    std::wstring value=shown.substr(0,end);
    if(unit==L"%"||unit==L"x")value+=unit;
    else if(unit==L" ms"||unit==L" px"||unit==L" FPS"||unit==L" frames") {
        if(name.find(unit.substr(1))==std::wstring::npos)name+=L" ("+unit.substr(1)+L")";
    } else if(!unit.empty())return{text,{}};
    return{name+note,value};
}
}
