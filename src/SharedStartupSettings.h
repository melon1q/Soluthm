#pragma once
#include "FrameRateSettings.h"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <string_view>
#include <vector>
#include <fstream>
#include <windows.h>
#include <string>
#include <cwctype>
#include <cstdint>
#include <stdexcept>

namespace soluthm {
// Settings files are UTF-16LE with a BOM. Without one, the profile API reads the file as ANSI until
// Windows' text detection takes long "utf8:<hex>" values for UTF-16; it then cannot see the ANSI
// sections and appends UTF-16 copies of them, leaving two [LR2Skin] sections with different values.
namespace detail {
inline std::wstring settingsAnsiText(const std::string& bytes) {
    if(bytes.empty())return {};
    const int length=MultiByteToWideChar(CP_ACP,0,bytes.data(),int(bytes.size()),nullptr,0);
    std::wstring text(std::size_t(length>0?length:0),L'\0');
    if(length>0)MultiByteToWideChar(CP_ACP,0,bytes.data(),int(bytes.size()),text.data(),length);
    return text;
}
// Merges INI text section by section; a key written later replaces the earlier value in place.
inline std::wstring mergeSettingsText(std::initializer_list<std::wstring_view> parts) {
    struct Section{std::wstring name;std::vector<std::wstring> lines;};
    std::vector<Section> sections{{}};
    const auto same=[](std::wstring_view a,std::wstring_view b){
        return a.size()==b.size()&&CompareStringOrdinal(a.data(),int(a.size()),b.data(),int(b.size()),TRUE)==CSTR_EQUAL;
    };
    const auto key=[](std::wstring_view line){const auto equal=line.find(L'=');return equal==line.npos?std::wstring_view{}:line.substr(0,equal);};
    for(const auto part:parts) {
        std::size_t current=0;
        for(std::size_t begin=0;begin<part.size();) {
            auto end=part.find(L'\n',begin);if(end==part.npos)end=part.size();
            auto line=part.substr(begin,end-begin);begin=end+1;
            while(!line.empty()&&(line.back()==L'\r'||line.back()==L'\0'))line.remove_suffix(1);
            if(line.empty())continue;
            if(line.front()==L'['&&line.back()==L']') {
                const auto name=line.substr(1,line.size()-2);
                const auto found=std::find_if(sections.begin()+1,sections.end(),[&](const auto& s){return same(s.name,name);});
                current=found==sections.end()?(sections.push_back({std::wstring(name),{}}),sections.size()-1):std::size_t(found-sections.begin());
                continue;
            }
            auto& lines=sections[current].lines;
            const auto name=key(line);
            const auto found=name.empty()?lines.end():std::find_if(lines.begin(),lines.end(),[&](const auto& l){return same(key(l),name);});
            if(found==lines.end())lines.emplace_back(line);else *found=line;
        }
    }
    std::wstring out;
    for(const auto& s:sections) {
        if(s.name.empty()&&s.lines.empty())continue;
        if(!s.name.empty())out+=L"["+s.name+L"]\r\n";
        for(const auto& l:s.lines)out+=l+L"\r\n";
    }
    return out;
}
}
// Gives an existing settings file a UTF-16LE BOM: an ANSI file is converted, and one that already
// had UTF-16 sections appended is merged (the appended values are the newer ones). A missing file
// is created empty only when `createMissing` is set. Returns false when the file could not be fixed.
inline bool ensureUnicodeSettingsFile(const std::filesystem::path& file,bool createMissing) {
    if(file.empty())return false;
    std::error_code error;
    WritePrivateProfileStringW(nullptr,nullptr,nullptr,file.c_str());
    if(!std::filesystem::exists(file,error)) {
        if(error||!createMissing)return !error;
        std::filesystem::create_directories(file.parent_path(),error);
        std::ofstream stream(file,std::ios::binary);stream.write("\xff\xfe",2);
        return bool(stream);
    }
    std::string bytes;
    {std::ifstream stream(file,std::ios::binary);if(!stream)return false;bytes.assign(std::istreambuf_iterator<char>(stream),{});}
    const auto starts=[&](std::string_view prefix){return std::string_view(bytes).starts_with(prefix);};
    if(starts("\xff\xfe")||starts("\xef\xbb\xbf"))return true;
    std::wstring text;
    const auto nul=bytes.find('\0');
    if(nul==bytes.npos)text=detail::settingsAnsiText(bytes);
    else {
        // ANSI text, then UTF-16LE text whose first character is the byte before the first NUL.
        if(nul==0||(bytes.size()-(nul-1))%2)return false;
        const auto ansi=detail::settingsAnsiText(bytes.substr(0,nul-1));
        std::wstring wide((bytes.size()-(nul-1))/2,L'\0');
        std::memcpy(wide.data(),bytes.data()+nul-1,wide.size()*2);
        text=detail::mergeSettingsText({ansi,wide});
    }
    auto temp=file;temp+=L".unicode-"+std::to_wstring(GetCurrentProcessId())+L".tmp";
    {
        std::ofstream stream(temp,std::ios::binary|std::ios::trunc);
        stream.write("\xff\xfe",2);
        stream.write(reinterpret_cast<const char*>(text.data()),std::streamsize(text.size()*2));
        if(!stream){stream.close();std::filesystem::remove(temp,error);return false;}
    }
    const bool moved=MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
    if(!moved)std::filesystem::remove(temp,error);
    WritePrivateProfileStringW(nullptr,nullptr,nullptr,file.c_str());
    return moved;
}

// The launcher may create the profile before the game starts.
inline bool seedLr2SetupForNewSettings(const std::filesystem::path& settings,
                                      const std::filesystem::path& destination) {
    std::error_code error;
    const auto status=std::filesystem::symlink_status(settings,error);
    if(status.type()!=std::filesystem::file_type::not_found)return !error;
    if(!ensureUnicodeSettingsFile(destination,true))return false;
    return WritePrivateProfileStringW(L"LR2Skin",L"SetupPending",L"1",destination.c_str())!=FALSE;
}

inline std::filesystem::path settingsPath() {
    wchar_t text[32768]{};
    auto n=GetEnvironmentVariableW(L"BMS_PLAYER_CONFIG_PATH",text,32768);
    if(n&&n<32768&&std::filesystem::path(text).is_absolute())return text;
    n=GetEnvironmentVariableW(L"APPDATA",text,32768);
    std::filesystem::path folder;
    if(n&&n<32768&&std::filesystem::path(text).is_absolute())folder=std::filesystem::path(text)/L"BmsPlayer";
    else {if(!GetModuleFileNameW(nullptr,text,32768))throw std::runtime_error("executable path unavailable");folder=std::filesystem::path(text).parent_path()/L"Config";}
    std::error_code error;std::filesystem::create_directories(folder,error);return folder/L"keybindings.ini";
}
// ---- player profiles ----
// The default profile is settingsPath() itself, so an install without profiles is unchanged. Other profiles
// live in players\<id>\ beside it, each with its own settings, records, replays and favorites; players.ini
// there names the one in use. BMS_PLAYER_CONFIG_PATH (tests, diagnostics) turns profiles off.
inline bool validProfileId(std::wstring_view id) {
    if(id.empty()||id.size()>16)return false;
    return std::all_of(id.begin(),id.end(),[](wchar_t c){return (c>=L'a'&&c<=L'z')||(c>=L'0'&&c<=L'9');});
}
inline std::filesystem::path profilesFile(const std::filesystem::path& root){return root.parent_path()/L"players.ini";}
inline std::filesystem::path profileSettingsPath(const std::filesystem::path& root,const std::wstring& id) {
    return id.empty()?root:root.parent_path()/L"players"/id/L"keybindings.ini";
}
inline bool profilesEnabled(){return GetEnvironmentVariableW(L"BMS_PLAYER_CONFIG_PATH",nullptr,0)==0;}
// The profile in use: empty for the default one, also when the named one is gone.
inline std::wstring currentProfileId(const std::filesystem::path& root) {
    if(!profilesEnabled()||root.empty())return {};
    wchar_t id[64]{};
    GetPrivateProfileStringW(L"Profiles",L"Current",L"",id,64,profilesFile(root).c_str());
    std::error_code error;
    if(!validProfileId(id)||!std::filesystem::is_regular_file(profileSettingsPath(root,id),error))return {};
    return id;
}
inline std::filesystem::path activeSettingsPath() {
    const auto root=settingsPath();
    return profileSettingsPath(root,currentProfileId(root));
}
// The folder every profile shares (song index, difficulty table downloads, skin previews).
inline std::filesystem::path sharedDataFolder(const std::filesystem::path& settings) {
    auto folder=settings.parent_path();
    if(_wcsicmp(folder.parent_path().filename().c_str(),L"players")==0)folder=folder.parent_path().parent_path();
    return folder;
}

inline std::wstring iniText(const std::filesystem::path& file,const wchar_t* section,const wchar_t* key) {
    std::wstring out(32768,L'\0');out.resize(GetPrivateProfileStringW(section,key,L"",out.data(),DWORD(out.size()),file.c_str()));return out;
}
// Game owns this mutex for its lifetime. Launcher takes it only for saves or
// cache writes. Other launchers and directly started games use the same gate.
class SettingsGate {
    HANDLE handle_{};bool owned_{};
public:
    explicit SettingsGate(const std::filesystem::path& file) {
        uint64_t hash=14695981039346656037ull;
        for(auto c:std::filesystem::absolute(file.empty()?std::filesystem::path(L"default-settings"):file).lexically_normal().wstring())hash=(hash^uint16_t(towlower(c)))*1099511628211ull;
        handle_=CreateMutexW(nullptr,FALSE,(L"Local\\Soluthm.Settings."+std::to_wstring(hash)).c_str());
    }
    bool acquire(){if(owned_)return true;if(!handle_)return false;auto r=WaitForSingleObject(handle_,0);return owned_=r==WAIT_OBJECT_0||r==WAIT_ABANDONED;}
    ~SettingsGate(){if(owned_)ReleaseMutex(handle_);if(handle_)CloseHandle(handle_);}
    SettingsGate(const SettingsGate&)=delete;
};
inline constexpr std::array<int,7> startupBuffers{32,64,128,256,512,1024,0};
struct StartupSettings {
    int fps=240,mode=0,width=0,height=0,brightness=50,buffer=256;
};
inline StartupSettings readStartupSettings(const std::filesystem::path& file) {
    StartupSettings s;
    auto get=[&](const wchar_t* section,const wchar_t* key,int fallback){return int(GetPrivateProfileIntW(section,key,fallback,file.c_str()));};
    s.fps=get(L"Display",L"FPS",240);if(!validFpsSetting(s.fps))s.fps=240;
    s.mode=std::clamp(get(L"Display",L"ScreenMode",0),0,2);
    s.width=get(L"Display",L"ResolutionWidth",0);s.height=get(L"Display",L"ResolutionHeight",0);
    if(s.width<=0||s.height<=0){s.width=s.height=0;}
    auto old=std::clamp(get(L"Display",L"BGADarkness",50),0,100);
    s.brightness=(std::clamp(get(L"Display",L"Brightness",100-old),0,100)+5)/10*10;
    s.buffer=get(L"Sound",L"BufferFrames",256);
    if(std::find(startupBuffers.begin(),startupBuffers.end(),s.buffer)==startupBuffers.end())s.buffer=256;
    return s;
}
inline bool atomicSettingsUpdate(const std::filesystem::path& file,const std::function<bool(const std::filesystem::path&)>& edit) {
    SettingsGate gate(file);if(!gate.acquire())return false;
    auto temp=file;temp+=L".launcher-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64())+L".ini";
    bool success=false;
    try {
        std::filesystem::create_directories(file.parent_path());
        WritePrivateProfileStringW(nullptr,nullptr,nullptr,file.c_str());
        if(std::filesystem::exists(file)&&!ensureUnicodeSettingsFile(file,false))return false;
        if(std::filesystem::exists(file))std::filesystem::copy_file(file,temp);
        else {std::ofstream stream(temp,std::ios::binary);stream.write("\xff\xfe",2);}
        if(edit(temp)){
            WritePrivateProfileStringW(nullptr,nullptr,nullptr,temp.c_str());
            success=MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
            WritePrivateProfileStringW(nullptr,nullptr,nullptr,file.c_str());
        }
    }catch(...){}
    std::error_code error;std::filesystem::remove(temp,error);return success;
}
inline void placeConfiguredMonitor(HWND window,const std::filesystem::path& file) {
    struct Context{HWND window;std::wstring name;};Context context{window,iniText(file,L"Display",L"Monitor")};
    if(context.name.empty())return;
    EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR monitor,HDC,LPRECT,LPARAM data)->BOOL{
        auto& c=*reinterpret_cast<Context*>(data);MONITORINFOEXW info{};info.cbSize=sizeof(info);
        if(GetMonitorInfoW(monitor,&info)&&c.name==info.szDevice){SetWindowPos(c.window,nullptr,info.rcWork.left,info.rcWork.top,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);return FALSE;}return TRUE;
    },reinterpret_cast<LPARAM>(&context));
}
}
