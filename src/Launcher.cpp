#include "SharedStartupSettings.h"
#include "UpdateLaunch.h"
#include "AppVersion.h"
#include "skin/SkinPackage.h"
#include "skin/beatoraja/BeatorajaSkin.h"
#include "skin/lr2/Lr2SkinLibrary.h"
#include "skin/lr2/Lr2SkinConfig.h"
#include <wrl/client.h>
#include "SongLibrarySources.h"
#include "SongScanner.h"
#include "SongImportDialog.h"
#include <commctrl.h>
#include <shellapi.h>
#include <thread>
#include <atomic>
#include <mutex>
#include <set>
#include <tuple>
#include <array>
#include <map>
#include <optional>

namespace {
std::filesystem::path base,config;HWND window,tab,statusText,startButton;
HFONT launcherFont;HANDLE gameProcess{};std::thread worker;std::atomic_bool cancelScan{},scanning{};
std::mutex resultMutex;std::wstring resultText;
bms::SongLibrarySources sources;std::vector<std::filesystem::path> originalRoots;
struct Monitor{std::wstring name,label;bool primary{};};std::vector<Monitor> monitors;
std::vector<std::pair<int,int>> resolutions;
struct Field{HWND control;std::wstring section,key,baseline;};std::vector<Field> fields;
std::vector<std::pair<HWND,int>> pages;HWND monitorChoice,resolutionChoice,modeChoice,fpsChoice,bgaCheck,bufferChoice,rootList,updateChoice;
bool installedCopy{};
soluthm::StartupSettings initial;
std::wstring widthBaseline,heightBaseline;
constexpr UINT complete=WM_APP+100;
constexpr int songsPage=1,othersPage=3;
constexpr std::array<const wchar_t*,11> launcherFpsLabels{L"60 FPS",L"144 FPS",L"240 FPS",L"400 FPS",L"600 FPS",L"800 FPS",L"1000 FPS",L"Unlimited (max 1500)",L"VSync",L"Custom",L"Uncapped (test)"};
int scaled(int value){return MulDiv(value,int(GetDpiForSystem()),96);}
void scrollTo(int position){SCROLLINFO info{sizeof(info),SIF_ALL};GetScrollInfo(window,SB_VERT,&info);int before=info.nPos;info.fMask=SIF_POS;info.nPos=position;SetScrollInfo(window,SB_VERT,&info,TRUE);GetScrollInfo(window,SB_VERT,&info);ScrollWindowEx(window,0,before-info.nPos,nullptr,nullptr,nullptr,nullptr,SW_SCROLLCHILDREN|SW_INVALIDATE|SW_ERASE);}

HWND control(const wchar_t* type,const wchar_t* text,int x,int y,int w,int h,int id,int page,DWORD style=0) {
    HWND c=CreateWindowExW(0,type,text,WS_CHILD|WS_VISIBLE|style,scaled(x),scaled(y),scaled(w),scaled(h),window,reinterpret_cast<HMENU>(INT_PTR(id)),nullptr,nullptr);
    SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(launcherFont),TRUE);if(page>=0)pages.emplace_back(c,page);return c;
}
HWND choice(int x,int y,int id,int page,int w=610){return control(L"COMBOBOX",L"",x,y,w,240,id,page,CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP);}
void add(HWND c,const std::wstring& text){SendMessageW(c,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(text.c_str()));}
int selected(HWND c){return int(SendMessageW(c,CB_GETCURSEL,0,0));}
void select(HWND c,int i){SendMessageW(c,CB_SETCURSEL,i,0);}
void message(const std::wstring& text){SetWindowTextW(statusText,text.c_str());}
void showPage(){int n=TabCtrl_GetCurSel(tab);for(auto [c,p]:pages)ShowWindow(c,p==n?SW_SHOW:SW_HIDE);}
void label(const wchar_t* text,int y,int page){control(L"STATIC",text,35,y+4,215,24,0,page);}
void labelAt(const wchar_t* text,int x,int y,int w,int page){control(L"STATIC",text,x,y,w,24,0,page);}
#include "LauncherSkinSettings.inl"
void refreshRoots(){SendMessageW(rootList,LB_RESETCONTENT,0,0);if(sources.roots.empty())SendMessageW(rootList,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"(none)"));EnableWindow(GetDlgItem(window,32),!sources.roots.empty());EnableWindow(GetDlgItem(window,33),!sources.roots.empty());EnableWindow(GetDlgItem(window,35),!sources.roots.empty());for(size_t i=0;i<sources.roots.size();++i){std::error_code ec;auto text=sources.roots[i].wstring()+(std::filesystem::is_directory(sources.roots[i],ec)?L"":L" [missing]");SendMessageW(rootList,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(text.c_str()));}SendMessageW(rootList,LB_SETHORIZONTALEXTENT,4000,0);}
void refreshResolutions(int width=0,int height=0){
    resolutions={{0,0}};SendMessageW(resolutionChoice,CB_RESETCONTENT,0,0);add(resolutionChoice,L"Auto (monitor default)");
    const int m=selected(monitorChoice);std::set<std::pair<int,int>> modes;
    if(m>=0&&m<int(monitors.size())) {
        DEVMODEW desktop{};desktop.dmSize=sizeof(desktop);
        if(EnumDisplaySettingsW(monitors[m].name.c_str(),ENUM_CURRENT_SETTINGS,&desktop))
            for(DWORD i=0;i<512;++i){DEVMODEW mode{};mode.dmSize=sizeof(mode);
                if(!EnumDisplaySettingsW(monitors[m].name.c_str(),i,&mode))break;
                if(mode.dmPelsWidth>0&&mode.dmPelsHeight>0&&mode.dmPelsWidth<=desktop.dmPelsWidth&&mode.dmPelsHeight<=desktop.dmPelsHeight)
                    modes.emplace(int(mode.dmPelsWidth),int(mode.dmPelsHeight));
            }
    }
    int index=0;for(auto [w,h]:modes){if(w==width&&h==height)index=int(resolutions.size());resolutions.emplace_back(w,h);add(resolutionChoice,std::to_wstring(w)+L" × "+std::to_wstring(h));}select(resolutionChoice,index);
}
void captureBaseline(){widthBaseline=soluthm::iniText(config,L"Display",L"ResolutionWidth");heightBaseline=soluthm::iniText(config,L"Display",L"ResolutionHeight");fields.clear();for(auto [c,section,key]:{std::tuple{monitorChoice,L"Display",L"Monitor"},std::tuple{modeChoice,L"Display",L"ScreenMode"},std::tuple{fpsChoice,L"Display",L"FPS"},std::tuple{bgaCheck,L"Display",L"Brightness"},std::tuple{bufferChoice,L"Sound",L"BufferFrames"},std::tuple{updateChoice,L"Update",L"Mode"}})fields.push_back({c,section,key,soluthm::iniText(config,section,key)});}
// 0 automatic, 1 manual. Without a saved choice nothing is checked on its own.
int updateIndex(){return soluthm::iniText(config,L"Update",L"Mode")==L"auto"?0:1;}
bool save(){
    if(scanning){message(L"Apply after indexing finishes or is cancelled.");return false;}
    struct Change{std::wstring section,key,expected,value;};std::vector<Change> changes;
    auto change=[&](const wchar_t* section,const wchar_t* key,std::wstring value,bool dirty){if(dirty)changes.push_back({section,key,std::wstring(key)==L"ResolutionWidth"?widthBaseline:heightBaseline,std::move(value)});};
    // Baselines represent what this window originally read. Same-key conflicts
    // reject the transaction; untouched keys always come from the latest file.
    auto field=[&](HWND c,std::wstring value,bool dirty){if(!dirty)return;for(const auto& f:fields)if(f.control==c)changes.push_back({f.section,f.key,f.baseline,std::move(value)});};
    int m=selected(monitorChoice);auto monitor=m>=0&&m<int(monitors.size())?monitors[m].name:L"";
    field(monitorChoice,monitor,monitor!=fields[0].baseline);
    field(modeChoice,std::to_wstring(selected(modeChoice)),selected(modeChoice)!=initial.mode);
    int fps=frameRateValues[std::clamp(selected(fpsChoice),0,int(frameRateValues.size())-1)];if(fps==-2){BOOL valid;fps=GetDlgItemInt(window,69,&valid,FALSE);if(!valid||fps<1||fps>1500){message(L"Custom FPS must be 1~1500.");return false;}}field(fpsChoice,std::to_wstring(fps),fps!=initial.fps);
    const int brightness=SendMessageW(bgaCheck,BM_GETCHECK,0,0)==BST_CHECKED?(initial.brightness?initial.brightness:50):0;
    field(bgaCheck,std::to_wstring(brightness),brightness!=initial.brightness);
    int buffer=soluthm::startupBuffers[std::clamp(selected(bufferChoice),0,int(soluthm::startupBuffers.size())-1)];field(bufferChoice,std::to_wstring(buffer),buffer!=initial.buffer);
    auto resolution=resolutions[std::clamp(selected(resolutionChoice),0,int(resolutions.size())-1)];
    change(L"Display",L"ResolutionWidth",std::to_wstring(resolution.first),resolution.first!=initial.width||resolution.second!=initial.height);
    change(L"Display",L"ResolutionHeight",std::to_wstring(resolution.second),resolution.first!=initial.width||resolution.second!=initial.height);
    if(installedCopy){const std::wstring mode=selected(updateChoice)==0?L"auto":L"manual";field(updateChoice,mode,selected(updateChoice)!=updateIndex());}
    for(const auto& f:skinFields){
        auto value=skinFieldValue(f);
        if(value==f.initial)continue;
        if(f.numeric&&!validSkinNumber(value,f.minimum,f.maximum)){
            message(L"Check the numeric ranges in Skin and Player.");return false;
        }
        if(f.folder&&!value.empty()){std::error_code ec;if(!std::filesystem::is_directory(std::filesystem::path(value),ec)){message(L"BGM / Sounds folder does not exist: "+value);return false;}}
        if(value!=f.baseline)changes.push_back({f.section,f.key,f.baseline,std::move(value)});
    }
    for(size_t i=0;i<slotState.size();++i){
        auto value=slotValue(i);
        if(value!=slotState[i].initial)changes.push_back({L"LR2Skin",launcherSkinSlots[i].key,slotState[i].baseline,std::move(value)});
    }
    bool ok=soluthm::atomicSettingsUpdate(config,[&](const auto& temp){
        if(!soluthm::seedLr2SetupForNewSettings(config,temp))return false;
        for(const auto& c:changes){if(soluthm::iniText(temp,c.section.c_str(),c.key.c_str())!=c.expected)return false;if(!WritePrivateProfileStringW(c.section.c_str(),c.key.c_str(),c.value.c_str(),temp.c_str()))return false;}
        if(sources.roots!=originalRoots){bms::SongLibrarySources current;current.initialize(base/L"Songs",temp);if(current.roots!=originalRoots)return false;current.roots=sources.roots;if(!current.save())return false;}
        if(!writeCustomStates())return false;
        return WritePrivateProfileStringW(L"Soluthm",L"SettingsVersion",L"1",temp.c_str())!=FALSE;
    });
    if(!ok){message(L"Save failed: game or indexing is running, or settings changed elsewhere. Close the game and reopen the launcher.");return false;}
    const int oldRootIndex=int(SendMessageW(rootList,LB_GETCURSEL,0,0));
    const auto selectedRoot=oldRootIndex>=0&&oldRootIndex<int(sources.roots.size())?sources.roots[size_t(oldRootIndex)]:std::filesystem::path{};
    reloadSkinFields();
    initial=soluthm::readStartupSettings(config);sources.initialize(base/L"Songs",config);originalRoots=sources.roots;
    select(modeChoice,initial.mode);select(fpsChoice,frameRateIndex(initial.fps));
    for(size_t i=0;i<soluthm::startupBuffers.size();++i)if(soluthm::startupBuffers[i]==initial.buffer)select(bufferChoice,int(i));
    SendMessageW(bgaCheck,BM_SETCHECK,initial.brightness?BST_CHECKED:BST_UNCHECKED,0);
    const auto currentMonitor=soluthm::iniText(config,L"Display",L"Monitor");for(size_t i=0;i<monitors.size();++i)if(monitors[i].name==currentMonitor)select(monitorChoice,int(i));
    refreshResolutions(initial.width,initial.height);refreshRoots();select(updateChoice,updateIndex());
    for(size_t i=0;i<sources.roots.size();++i)if(sources.roots[i]==selectedRoot)SendMessageW(rootList,LB_SETCURSEL,i,0);
    captureBaseline();message(L"Applied.");return true;
}
void scan(bool all){
    if(scanning){cancelScan=true;message(L"Cancelling...");return;}if(!save())return;
    if(worker.joinable())worker.join();cancelScan=false;scanning=true;
    auto copy=sources;auto root=std::filesystem::path{};const int index=int(SendMessageW(rootList,LB_GETCURSEL,0,0));
    if(!all){if(index<0||index>=int(copy.roots.size())){scanning=false;message(L"Select a folder to rescan.");return;}root=copy.roots[index];}
    message(L"Indexing... press the button again to cancel.");
    worker=std::thread([copy,root]{std::wstring text;try{soluthm::SettingsGate gate(soluthm::settingsPath());if(!gate.acquire())text=L"Game or another indexing is running.";else{
        auto previous=root.empty()?std::vector<bms::Chart>{}:bms::snapshotSongLibraries(copy,&cancelScan);
        auto result=bms::scanSongLibraries(copy,&cancelScan,{},root,std::move(previous));
        size_t errors=result.warnings.size();for(const auto& c:result.charts)if(!c.playable)++errors;
        text=cancelScan?L"Indexing cancelled.":L"Done: "+std::to_wstring(result.charts.size())+L" charts · "+std::to_wstring(errors)+L" errors/warnings";
    }}catch(...){text=L"Indexing failed: check paths and permissions.";}
    {std::lock_guard lock(resultMutex);resultText=text;}scanning=false;PostMessageW(window,complete,0,0);});
}
void checkForUpdate(){
    if(!save())return;
    const auto exe=base/L"SoluthmMaintenance.exe";
    std::wstring command=L"\""+exe.wstring()+L"\" --check --app SoluthmLauncher.exe --wait-pid "+std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION process{};
    if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,base.c_str(),&startup,&process)){message(L"Update check failed: installed copies only.");return;}
    CloseHandle(process.hThread);CloseHandle(process.hProcess);message(L"Checking for updates...");
}
void launch(){
    if(gameProcess&&WaitForSingleObject(gameProcess,0)==WAIT_TIMEOUT){message(L"Game is already running.");return;}
    if(!save())return;const auto exe=base/L"Soluthm.exe";
    std::wstring command=L"\""+exe.wstring()+L"\"";STARTUPINFOW startup{};startup.cb=sizeof(startup);PROCESS_INFORMATION process{};
    if(!CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,FALSE,0,nullptr,base.c_str(),&startup,&process)){message(L"Launch failed: check Soluthm.exe.");return;}
    CloseHandle(process.hThread);if(gameProcess)CloseHandle(gameProcess);gameProcess=process.hProcess;message(L"Game started.");
}
LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l){switch(msg){
case WM_CREATE:{window=hwnd;launcherFont=CreateFontW(-scaled(16),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,DEFAULT_PITCH,L"Segoe UI");
    tab=control(WC_TABCONTROLW,L"",15,15,900,490,1,-1,WS_TABSTOP);int i=0;for(auto text:{L"Player",L"Songs",L"Skin",L"Others"}){TCITEMW item{};item.mask=TCIF_TEXT;item.pszText=const_cast<wchar_t*>(text);TabCtrl_InsertItem(tab,i++,&item);}
    // [Player] gameplay and player options.
    createPlayerSettings();
    // [Songs] song folders and chart files.
    rootList=control(L"LISTBOX",L"",35,65,830,270,30,songsPage,LBS_NOTIFY|WS_BORDER|WS_VSCROLL|WS_HSCROLL|WS_TABSTOP);
    int x=35;for(auto [text,id]:{std::pair{L"Add",31},{L"Remove",32},{L"Edit",35},{L"Rescan",33},{L"Rescan All",34}}){control(L"BUTTON",text,x,355,158,35,id,songsPage,WS_TABSTOP);x+=168;}refreshRoots();
    // [Skin] LR2 and beatoraja skins.
    createSkinSettings();
    createSongSoundSettings();
    // [Others] display, BGA, audio and update.
    sectionHeader(othersPage,L"DISPLAY",35,52);
    labelAt(L"Monitor",35,90,115,othersPage);monitorChoice=choice(150,85,10,othersPage,285);
    DISPLAY_DEVICEW device{};for(DWORD n=0;;++n){device.cb=sizeof(device);if(!EnumDisplayDevicesW(nullptr,n,&device,0))break;if(device.StateFlags&DISPLAY_DEVICE_ATTACHED_TO_DESKTOP){monitors.push_back({device.DeviceName,device.DeviceString,(device.StateFlags&DISPLAY_DEVICE_PRIMARY_DEVICE)!=0});add(monitorChoice,std::wstring(device.DeviceName)+L" · "+device.DeviceString);}}
    int monitorIndex=0;for(size_t n=0;n<monitors.size();++n)if(monitors[n].primary)monitorIndex=int(n);auto wanted=soluthm::iniText(config,L"Display",L"Monitor");for(size_t n=0;n<monitors.size();++n)if(monitors[n].name==wanted)monitorIndex=int(n);select(monitorChoice,monitorIndex);
    labelAt(L"Resolution",470,90,120,othersPage);resolutionChoice=choice(590,85,11,othersPage,275);refreshResolutions(initial.width,initial.height);
    labelAt(L"Screen mode",35,130,115,othersPage);modeChoice=choice(150,125,12,othersPage,285);for(auto text:{L"Windowed",L"Borderless",L"Fullscreen"})add(modeChoice,text);select(modeChoice,initial.mode);
    labelAt(L"Max FPS",470,130,120,othersPage);fpsChoice=choice(590,125,13,othersPage,275);for(auto text:launcherFpsLabels)add(fpsChoice,text);select(fpsChoice,frameRateIndex(initial.fps));
    labelAt(L"Custom FPS",35,170,115,othersPage);customFps=control(L"EDIT",std::to_wstring(initial.fps>0?initial.fps:1000).c_str(),150,165,120,28,69,othersPage,WS_BORDER|ES_NUMBER|WS_TABSTOP);
    labelAt(L"Update",470,170,120,othersPage);updateChoice=choice(590,165,120,othersPage,120);add(updateChoice,L"Auto");add(updateChoice,L"Manual");select(updateChoice,updateIndex());
    control(L"BUTTON",L"Check",720,165,145,28,121,othersPage,WS_TABSTOP);EnableWindow(updateChoice,installedCopy);EnableWindow(GetDlgItem(window,121),installedCopy);
    sectionHeader(othersPage,L"BGA",35,207);
    bgaCheck=control(L"BUTTON",L"BGA",35,237,200,28,14,othersPage,BS_AUTOCHECKBOX|WS_TABSTOP);SendMessageW(bgaCheck,BM_SETCHECK,initial.brightness?BST_CHECKED:BST_UNCHECKED,0);
    settingCheck(othersPage,L"Autoplay only",470,237,300,180,L"Display",L"BgaAutoplayOnly",L"0");
    settingCheck(othersPage,L"BGA extend",35,272,200,181,L"LR2Skin",L"BgaExtend",L"0");
    sectionHeader(othersPage,L"AUDIO",35,312);
    labelAt(L"Audio buffer",35,347,115,othersPage);bufferChoice=choice(150,342,20,othersPage,120);i=0;for(auto value:soluthm::startupBuffers){add(bufferChoice,value?std::to_wstring(value):L"Auto");if(value==initial.buffer)select(bufferChoice,i);++i;}
    const auto musicVolume=soluthm::iniText(config,L"Sound",L"MusicVolume");
    settingEdit(othersPage,L"Master volume",470,342,100,182,L"Sound",L"MasterVolume",L"100",0,100,150);
    settingEdit(othersPage,L"BGM volume",35,380,100,183,L"Sound",L"MusicVolume",L"100",0,100,125);
    settingEdit(othersPage,L"Key volume",470,380,100,184,L"Sound",L"KeyVolume",L"100",0,100,150);
    settingEdit(othersPage,L"Effect volume",35,418,100,185,L"Sound",L"SfxVolume",L"100",0,100,125);
    settingEdit(othersPage,L"Select BGM volume",470,418,100,186,L"Sound",L"SelectBgmVolume",musicVolume.empty()?L"100":musicVolume.c_str(),0,100,150);
    settingEdit(othersPage,L"Preview volume",35,456,100,187,L"Sound",L"PreviewVolume",L"50",0,100,125);
    settingCheck(othersPage,L"Song preview",470,456,300,188,L"Sound",L"SongPreview",L"1");
    reloadSkinFields();
    statusText=control(L"STATIC",L"Ready",25,520,870,55,0,-1);
    control(L"BUTTON",L"Reset Others",25,595,210,40,40,-1,WS_TABSTOP);control(L"BUTTON",L"Apply",600,595,140,40,41,-1,WS_TABSTOP);startButton=control(L"BUTTON",L"Start Game",755,595,145,40,42,-1,WS_TABSTOP);
    captureBaseline();showPage();return 0;}
case WM_SIZE:{SCROLLINFO info{sizeof(info),SIF_RANGE|SIF_PAGE};info.nMax=scaled(660)-1;info.nPage=HIWORD(l);SetScrollInfo(hwnd,SB_VERT,&info,TRUE);return 0;}
case WM_VSCROLL:{SCROLLINFO info{sizeof(info),SIF_ALL};GetScrollInfo(hwnd,SB_VERT,&info);int position=info.nPos;switch(LOWORD(w)){case SB_LINEUP:position-=scaled(30);break;case SB_LINEDOWN:position+=scaled(30);break;case SB_PAGEUP:position-=info.nPage;break;case SB_PAGEDOWN:position+=info.nPage;break;case SB_THUMBTRACK:position=info.nTrackPos;break;}scrollTo(position);return 0;}
case WM_MOUSEWHEEL:{SCROLLINFO info{sizeof(info),SIF_POS};GetScrollInfo(hwnd,SB_VERT,&info);scrollTo(info.nPos-GET_WHEEL_DELTA_WPARAM(w)/WHEEL_DELTA*scaled(60));return 0;}
case WM_NOTIFY:if(reinterpret_cast<NMHDR*>(l)->hwndFrom==tab){showPage();if(TabCtrl_GetCurSel(tab)==skinPage)showSkinTab();return 0;}break;
case WM_COMMAND:{int id=LOWORD(w);if(id==categoryId&&HIWORD(w)==CBN_SELCHANGE){refreshSkinChoice();rebuildSkinPanel();}if(id==skinChoiceId&&HIWORD(w)==CBN_SELCHANGE)skinChoiceChanged();if(id==skinBrowseId)pickSkinFile();if(id==skinUpdateId){const auto cursor=SetCursor(LoadCursorW(nullptr,IDC_WAIT));scanSkinCatalog();refreshSkinChoice();rebuildSkinPanel();SetCursor(cursor);}if(id==bgmBrowseId)pickSkinFolder(158);if(id==soundBrowseId)pickSkinFolder(159);if(id==bgmClearId)SetWindowTextW(GetDlgItem(window,158),L"");if(id==soundClearId)SetWindowTextW(GetDlgItem(window,159),L"");if(id==10&&HIWORD(w)==CBN_SELCHANGE)refreshResolutions();
    if(id==31&&!scanning){std::vector<std::filesystem::path> paths;if(bms::ui::chooseSongSources(window,base,paths)){for(auto path:paths){std::error_code ec;if(!std::filesystem::is_directory(path,ec))path=path.parent_path();sources.add(path);}refreshRoots();}}
    if(id==32&&!scanning){int index=int(SendMessageW(rootList,LB_GETCURSEL,0,0));if(index>=0)sources.remove(size_t(index));refreshRoots();}
    if(id==35&&!scanning){const int index=int(SendMessageW(rootList,LB_GETCURSEL,0,0));if(index<0||index>=int(sources.roots.size()))message(L"Select a path to edit.");else{std::vector<std::filesystem::path> paths;if(bms::ui::chooseSongSources(window,base,paths)&&!paths.empty()){auto path=paths.front();std::error_code ec;if(!std::filesystem::is_directory(path,ec))path=path.parent_path();if(sources.add(path)){sources.remove(size_t(index));refreshRoots();SendMessageW(rootList,LB_SETCURSEL,sources.roots.size()-1,0);}else message(L"That path is already registered.");}}}
    if(id==33||id==34)scan(id==34);
    if(id==40){select(modeChoice,0);select(fpsChoice,2);select(bufferChoice,3);select(resolutionChoice,0);SendMessageW(bgaCheck,BM_SETCHECK,BST_CHECKED,0);}
    if(id==121)checkForUpdate();
    if(id==41)save();if(id==42)launch();return 0;}
case complete:{if(scanning)return 0;if(worker.joinable())worker.join();std::lock_guard lock(resultMutex);message(resultText);return 0;}
case WM_CLOSE:DestroyWindow(hwnd);return 0;
case WM_DESTROY:cancelScan=true;if(worker.joinable())worker.join();if(gameProcess)CloseHandle(gameProcess);if(launcherFont)DeleteObject(launcherFont);if(skinPanelBold)DeleteObject(skinPanelBold);PostQuitMessage(0);return 0;
}return DefWindowProcW(hwnd,msg,w,l);}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int show){
    try{SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    wchar_t path[32768]{};GetModuleFileNameW(nullptr,path,32768);base=std::filesystem::path(path).parent_path();config=soluthm::activeSettingsPath();{std::error_code ec;installedCopy=std::filesystem::is_regular_file(base/L"install-manifest.txt",ec)&&std::filesystem::is_regular_file(base/L"SoluthmMaintenance.exe",ec);}
    if(soluthm::update::runStartupCheck(base,config,L"SoluthmLauncher.exe"))return 0;
    initial=soluthm::readStartupSettings(config);sources.initialize(base/L"Songs",config);originalRoots=sources.roots;
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_TAB_CLASSES|ICC_UPDOWN_CLASS};InitCommonControlsEx(&controls);WNDCLASSW cls{};cls.lpfnWndProc=proc;cls.hInstance=instance;cls.lpszClassName=L"SoluthmLauncher";cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_BTNFACE+1);RegisterClassW(&cls);
    auto hwnd=CreateWindowExW(WS_EX_CONTROLPARENT,cls.lpszClassName,L"SOLUTHM LAUNCHER " SOLUTHM_VERSION_WTEXT,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_VSCROLL,CW_USEDEFAULT,CW_USEDEFAULT,scaled(950),std::min(scaled(700),GetSystemMetrics(SM_CYSCREEN)-50),nullptr,nullptr,instance,nullptr);if(!hwnd)return 1;ShowWindow(hwnd,show);
    MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0)if(!IsDialogMessageW(hwnd,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}CoUninitialize();return int(msg.wParam);
    }catch(...){MessageBoxW(nullptr,L"Launcher init failed: check the settings path and permissions.",L"Soluthm Launcher",MB_ICONERROR);return 1;}
}
