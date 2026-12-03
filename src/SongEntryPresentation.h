#pragma once
namespace bms::ui {
enum class SongEntryKind { Song, Folder, ParentFolder, AllSongs, LibraryRoot, Settings, SettingItem };
// List ID of the ROOT "SETTINGS" row: below every folder, table, course and favorite row ID.
constexpr int settingsRowId = -7000000; // the SETTINGS categories are the six IDs below it
constexpr int settingsItemRowBase = -7100000; // setting rows, downwards
inline SongEntryKind navigationEntryKind(int id){return id<=settingsItemRowBase?SongEntryKind::SettingItem:id==settingsRowId?SongEntryKind::Settings:id==-1?SongEntryKind::ParentFolder:id==-2?SongEntryKind::AllSongs:SongEntryKind::Folder;}
inline const wchar_t* entryTypeLabel(SongEntryKind kind){switch(kind){case SongEntryKind::Folder:return L"DIR";case SongEntryKind::LibraryRoot:return L"LIB";case SongEntryKind::ParentFolder:return L"..";case SongEntryKind::Settings:return L"SET";default:return L"";}}
}
