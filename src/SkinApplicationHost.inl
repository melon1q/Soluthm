// Included inside Main.cpp's UI owner namespace, with BMS_ENABLE_SKIN_BINDINGS.
constexpr int ID_SKIN_ANIMATION=1292, ID_SKIN_RETRY=1293;
// Appends one line to skin-render.log. Past 1 MiB the log starts over and one older file is kept.
void appendSkinLog(const std::string& line) {
    const auto file = gSettingsFile.parent_path() / L"skin-render.log";
    std::error_code ec;
    if (const auto size = std::filesystem::file_size(file, ec); !ec && size > (1u << 20))
        MoveFileExW(file.c_str(), (gSettingsFile.parent_path() / L"skin-render.old.log").c_str(), MOVEFILE_REPLACE_EXISTING);
    std::ofstream(file, std::ios::app) << line << '\n';
}
void logSkinWarning(const std::wstring& text) {
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string line(static_cast<std::size_t>(std::max(size, 0)), '\0');
    if (size > 0) WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), line.data(), size, nullptr, nullptr);
    appendSkinLog(line);
    OutputDebugStringA((line + "\n").c_str());
}
std::map<int, TurntableImage> gSkinHitEffects;
std::map<int, int> gSkinHitEffectFrames;
int gSkinHitEffect{};

bool selectSkinHitEffect(int number) {
    const auto found = gSkinHitEffects.find(number);
    if (found == gSkinHitEffects.end()) return false;
    const auto& image = found->second;
    if (!gFeedback.setSpriteSheet(image.width(), image.height(), image.pixels(), gSkinHitEffectFrames[number])) return false;
    gSkinHitEffect = number;
    return true;
}


void loadSkinHitEffects(const std::filesystem::path& root, const std::shared_ptr<const soluthm::skin::Bytes>& packaged = {}) {
    gSkinHitEffects.clear();
    gSkinHitEffectFrames.clear();
    gSkinHitEffect = 0;
    if (!root.empty() && gGdiPlusToken) {
        std::vector<std::wstring> issues;
        for (const auto& [number,path] : skinHitEffectFiles(root, &issues)) {
            const auto name = L"HitEffects/" + path.filename().wstring();
            const int frames = skinHitEffectFrames(path);
            TurntableImage image;
            if (frames < 1 || frames > PlayFeedback::maxSpriteFrames) {
                issues.push_back(name + L" ignored: Frames must be 1-" + std::to_wstring(PlayFeedback::maxSpriteFrames) + L".");
            } else if (!loadRasterPngFile(path, image)) {
                issues.push_back(name + L" ignored: the PNG could not be decoded.");
            } else if (image.width() % frames != 0) {
                issues.push_back(name + L" ignored: the width (" + std::to_wstring(image.width()) +
                    L") must be a multiple of the frame count (" + std::to_wstring(frames) + L").");
            } else {
                gSkinHitEffects.emplace(number, std::move(image));
                gSkinHitEffectFrames[number] = frames;
            }
        }
        for (const auto& issue : issues) logSkinWarning(issue);
    }
    if (!gSkinHitEffects.empty()) {
        const int saved = static_cast<int>(GetPrivateProfileIntW(L"Skin", L"HitEffect", 0, gSettingsFile.c_str()));
        selectSkinHitEffect(gSkinHitEffects.contains(saved) ? saved : gSkinHitEffects.begin()->first);
    } else {
        TurntableImage image;
        if (packaged && gGdiPlusToken) {
            Microsoft::WRL::ComPtr<IStream> stream;
            stream.Attach(SHCreateMemStream(packaged->data(), static_cast<UINT>(packaged->size())));
            if (stream) {
                Gdiplus::Bitmap bitmap(stream.Get());
                loadRasterBitmap(bitmap, image, 0, 0);
            }
        }
        if (!gFeedback.setSpriteSheet(image.width(), image.height(), image.pixels()))
            gFeedback.useDefaultSprites();
    }
}
soluthm::skin::SkinApplication gSkinApplication;
// Optional Beatoraja result skin (type 7), loaded separately; it replaces only the result screen.
soluthm::skin::SkinApplication gBeatorajaResultSkin;
std::filesystem::path gBeatorajaResultSource;
bool gBeatorajaResultBuiltOnline{}; // the sign-in state the result skin was built with
bool gBeatorajaResultReadsState{},gBeatorajaCourseResultReadsState{}; // built from the play: rebuilt for each result
// Beatoraja course result (type 15) from the LR2 course result slot.
soluthm::skin::SkinApplication gBeatorajaCourseResultSkin;
std::filesystem::path gBeatorajaCourseResultSource;
soluthm::skin::SkinDataProvider gSkinData;
void restartSongInformationEntrance(){gSkinApplication.enterScreen(soluthm::skin::ScreenKind::SongInformation);}
BrowseBackdrop gSkinTitleBackdrop, gSkinBgaBackdrop, gSkinHybridBackdrop;
uint64_t gSkinTitleRevision=0, gSkinBgaRevision=0, gSkinHybridRevision=0;
int gSkinBoxWidth=0, gSkinBoxHeight=0;
std::filesystem::path gSkinSource;
std::wstring gSkinStatus=L"기본 화면 사용 중";
HWND gSkinNativeStatus{};
std::filesystem::path gSkinWanted;
bool gSkinRetryPending=false;
// The skin file as it was when it failed to load, to tell whether a retry can end differently.
struct SkinFileStamp {
    std::uintmax_t size{};std::filesystem::file_time_type time{};
    bool operator==(const SkinFileStamp&) const=default;
};
SkinFileStamp skinFileStamp(const std::filesystem::path& file){
    std::error_code ec;SkinFileStamp stamp;
    stamp.size=std::filesystem::file_size(file,ec);
    if(ec)return {};
    stamp.time=std::filesystem::last_write_time(file,ec);
    return stamp;
}
SkinFileStamp gSkinRetryStamp;int gSkinRetryTicks{};
std::filesystem::path defaultSkinPath(){
    const auto skins=executableFolder()/L"Assets/Skins";
    const auto current=skins/L"DefaultSkin/DefaultReference.semaskin";
    std::error_code ec;
    return std::filesystem::is_regular_file(current,ec)?current:skins/L"DefaultReference.semaskin";
}
void skinVisibility(bool ready){if(!ready){for(HWND child:{gList,gFolder,gInfo,gStatus,gHiddenSongs,gResultNext})if(IsWindow(child))ShowWindow(child,SW_HIDE);}else{if(IsWindow(gList))ShowWindow(gList,!gPlaying&&!gShowingResult&&!gStartupSplash?SW_SHOWNA:SW_HIDE);updateHiddenSongsVisibility();syncNativeResultNext();}}
void unloadSkinSelection(){if(IsWindow(gWindow)){KillTimer(gWindow,ID_SKIN_RETRY);KillTimer(gWindow,ID_SKIN_ANIMATION);}gCompositionPresenter.setFrameOverlay(nullptr);gCompositionPresenter.setFrameForeground(nullptr);gSkinApplication.clear();gNoteImages.clear();gSkinData.clear();gSkinRetryPending=false;gSkinWanted.clear();}


std::wstring skinWide(const std::string& value) {
    const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0);
    std::wstring result(static_cast<std::size_t>(count),L'\0');
    if(count)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),result.data(),count);
    return result;
}
std::wstring skinSummary() {
    std::wstring summary=uiText(gSkinStatus);
    if(const auto* m=gSkinApplication.manifest()) {
        summary+=L"\n"+uiText(L"지원 화면: ");
        for(const auto kind:m->supportedScreens) {
            if(kind==soluthm::skin::ScreenKind::Select)summary+=uiText(L"곡 선택")+L"  ";
            else if(kind==soluthm::skin::ScreenKind::Play)summary+=uiText(L"플레이")+L"  ";
            else summary+=uiText(L"리절트")+L"  ";
        }
    }
    if(gSkinApplication.error())summary+=L"\n"+uiFormat(L"최근 스킨 오류: {0}",uiText(skinWide(gSkinApplication.error()->message)));
    return summary;
}
bool saveSkinPathSetting(const wchar_t* key,const std::wstring& source) {
    // Existing INI files can be ANSI. Keep paths lossless across Windows code pages.
    if(source.empty())return WritePrivateProfileStringW(L"Skin",key,L"",gSettingsFile.c_str())!=0;
    const auto size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,source.data(),static_cast<int>(source.size()),nullptr,0,nullptr,nullptr);
    if(!size||size>16380)return false;
    std::string utf8(static_cast<std::size_t>(size),'\0');WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,source.data(),static_cast<int>(source.size()),utf8.data(),size,nullptr,nullptr);
    constexpr wchar_t hex[]=L"0123456789abcdef";std::wstring encoded=L"utf8:";encoded.reserve(5+utf8.size()*2);
    for(unsigned char c:utf8){encoded.push_back(hex[c>>4]);encoded.push_back(hex[c&15]);}
    return WritePrivateProfileStringW(L"Skin",key,encoded.c_str(),gSettingsFile.c_str())!=0;
}
bool saveSkinSelection(){return saveSkinPathSetting(L"PackagePath",gSkinSource.wstring());}
std::optional<std::wstring> readSkinPathSetting(const wchar_t* key) {
    std::wstring path(32768,L'\0');
    const auto count=GetPrivateProfileStringW(L"Skin",key,L"",path.data(),static_cast<DWORD>(path.size()),gSettingsFile.c_str());
    if(count>=path.size()-1)return {};
    path.resize(count);if(!path.starts_with(L"utf8:"))return path; // Legacy/manual absolute paths.
    if((path.size()-5)%2)return {};
    const auto digit=[](wchar_t c)->int {return c>=L'0'&&c<=L'9'?c-L'0':c>=L'a'&&c<=L'f'?c-L'a'+10:-1;};
    std::string bytes;bytes.reserve((path.size()-5)/2);
    for(std::size_t i=5;i<path.size();i+=2){const int hi=digit(path[i]),lo=digit(path[i+1]);if(hi<0||lo<0)return {};bytes.push_back(static_cast<char>((hi<<4)|lo));}
    if(bytes.find('\0')!=std::string::npos)return {};
    const auto decoded=skinWide(bytes);if(!bytes.empty()&&decoded.empty())return {};return decoded;
}
std::optional<std::wstring> readSkinSelection(){return readSkinPathSetting(L"PackagePath");}
// beatoraja builds a result skin as the result opens, so a skin may lay itself out by the play (mz-select and
// Luxez-Flat do). Such a skin is built again here with this play's values; one that never asked is left alone,
// unless the player signed in or out since, which decides its ranking parts. A failure keeps what was loaded.
void rebuildBeatorajaResultSkin(bool course) {
    auto& skin=course?gBeatorajaCourseResultSkin:gBeatorajaResultSkin;
    auto& reads=course?gBeatorajaCourseResultReadsState:gBeatorajaResultReadsState;
    const bool online=!gIrSessionToken.empty();
    if(!skin.active()||(!reads&&(course||gBeatorajaResultBuiltOnline==online)))return;
    std::error_code ec;
    const auto file=std::filesystem::absolute(course?gBeatorajaCourseResultSource:gBeatorajaResultSource,ec);
    if(ec||!captureSoluthmSkinData(gSkinData))return;
    const auto started=std::chrono::steady_clock::now();
    const soluthm::skin::beatoraja::LoadStateScope play(&gSkinData.snapshot());
    const auto error=skin.load(file,std::max(1,gWindowWidth),std::max(1,gWindowHeight),soluthm::skin::ScreenKind::Result);
    if(error){
        appendSkinLog("beatoraja result (this play): "+error->path+": "+error->message);
        return;
    }
    if(!course)gBeatorajaResultBuiltOnline=online;
    const auto spent=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count();
    OutputDebugStringW((L"Soluthm: result skin built for this play in "+std::to_wstring(spent)+L" ms\n").c_str());
}
// Loads (or with an empty path clears) the Beatoraja result skin. Failure keeps the main skin untouched.
bool applyBeatorajaResultSkin(const std::filesystem::path& file,bool persist=true) {
    gBeatorajaResultSkin.clear();gBeatorajaResultSource.clear();
    if(file.empty()){if(persist)saveSkinPathSetting(L"BeatorajaResultPath",L"");return true;}
    std::error_code ec;const auto absolute=std::filesystem::absolute(file,ec);
    std::optional<soluthm::skin::SkinError> error;
    if(ec)error=soluthm::skin::SkinError{soluthm::skin::ErrorCode::Io,"","Cannot resolve the result skin path"};
    else {
        const soluthm::skin::beatoraja::LoadStateScope noPlay(nullptr);
        gBeatorajaResultBuiltOnline=!gIrSessionToken.empty();
        soluthm::skin::beatoraja::setLoadOnline(gBeatorajaResultBuiltOnline);
        error=gBeatorajaResultSkin.load(absolute,std::max(1,gWindowWidth),std::max(1,gWindowHeight),soluthm::skin::ScreenKind::Result);
        soluthm::skin::beatoraja::setLoadOnline(false);
        gBeatorajaResultReadsState=soluthm::skin::beatoraja::loadReadState();
    }
    if(error){
        appendSkinLog("beatoraja result: "+error->path+": "+error->message);
        gBeatorajaResultSkin.clear();return false;
    }
    for(const auto& warning:gBeatorajaResultSkin.warnings())logSkinWarning(warning);
    gBeatorajaResultSource=absolute;
    if(persist)saveSkinPathSetting(L"BeatorajaResultPath",absolute.wstring());
    if(gShowingResult&&!gCourseResultShown)rebuildBeatorajaResultSkin(false); // chosen while a result is up
    return true;
}
void restoreBeatorajaResultSkin() {
    const auto path=readSkinPathSetting(L"BeatorajaResultPath");
    if(path&&!path->empty()&&std::filesystem::path(*path).is_absolute())applyBeatorajaResultSkin(*path,false);
    else gBeatorajaResultSkin.clear();
}
// Whether a result skin moves is known once its first frame has prepared a renderer.
bool gResultAnimationPending{};
void startResultAnimation(const soluthm::skin::SkinApplication& skin) {
    if(!std::exchange(gResultAnimationPending,false))return;
    if(skin.animating()&&IsWindow(gWindow))SetTimer(gWindow,ID_SKIN_ANIMATION,16,nullptr);
}
void enterBeatorajaResultSkinScreen() {
    if(!gBeatorajaResultSkin.active())return;
    gBeatorajaResultSkin.enterScreen(soluthm::skin::ScreenKind::Result);
    gResultAnimationPending=true;
}
bool applySkinFile(const std::filesystem::path& file,bool persist=true) {
    std::error_code ec;const auto absolute=std::filesystem::absolute(file,ec);
    if(ec){gSkinStatus=L"스킨 경로를 읽을 수 없습니다. 기존 선택을 유지합니다.";return false;}
    gSkinWanted=absolute;gSkinRetryStamp=skinFileStamp(absolute);gSkinRetryTicks=0;
    auto error=gSkinApplication.setHudModes(gSkinJudgementMode,gSkinComboMode);
    if(!error)error=gSkinApplication.load(absolute,std::max(1,gWindowWidth),std::max(1,gWindowHeight));
    if(error) {
        static std::string lastLoggedError;const auto message=error->path+": "+error->message;
        if(message!=lastLoggedError){appendSkinLog(message);OutputDebugStringA(message.c_str());lastLoggedError=message;}
        gSkinApplication.clear();gNoteImages.clear();loadSkinHitEffects({});gSkinRetryPending=true;skinVisibility(false);SetTimer(gWindow,ID_SKIN_RETRY,1000,nullptr);InvalidateRect(gWindow,nullptr,FALSE);
        gSkinStatus=L"스킨을 불러오지 못했습니다. 빈 화면에서 1초 간격으로 재시도합니다.\n"+skinWide(error->path)+L": "+skinWide(error->message);
        return false;
    }
    if (gGdiPlusToken) {
        wchar_t sheet[1024]{};
        GetPrivateProfileStringW(L"Skin", L"NoteGroup", L"", sheet, 1024, gSettingsFile.c_str());
        const bool bundledSkin = std::filesystem::equivalent(absolute, defaultSkinPath(), ec);
        for (const auto& warning : gNoteImages.load(absolute, skinSettingDecode(sheet), bundledSkin)) logSkinWarning(warning);
        if (const auto* package=gSkinApplication.playfieldPackage())
            for (const auto& warning : gNoteImages.loadPlayfield(*package)) logSkinWarning(warning);
    }
    for (const auto& warning : gSkinApplication.warnings()) logSkinWarning(warning);
    loadSkinHitEffects(absolute.parent_path(), gSkinApplication.hitSplash());
    gSkinRetryPending=false;gSkinTitleRevision=0;gSkinBgaRevision=0;gSkinBoxWidth=0;gSkinBoxHeight=0;KillTimer(gWindow,ID_SKIN_RETRY);skinVisibility(true);
    gSkinSource=absolute;gSkinData.clear();KillTimer(gWindow,ID_SKIN_ANIMATION);if(gSkinApplication.animating())SetTimer(gWindow,ID_SKIN_ANIMATION,16,nullptr);
    gSkinStatus=L"적용 중: "+skinWide(gSkinApplication.manifest()->name);
    if(!gSkinApplication.diagnostics().empty()){
        for(const auto& warning:gSkinApplication.diagnostics())appendSkinLog(warning.element+" / "+warning.binding+": "+warning.message);
        gSkinStatus+=L" (리소스 경고: skin-render.log 확인)";
    }
    if(persist&&!saveSkinSelection())gSkinStatus+=L" (설정을 저장하지 못했습니다.)";
    InvalidateRect(gWindow,nullptr,FALSE);return true;
}
void clearSkinSelection(bool persist=true) {
    unloadSkinSelection();gSkinSource.clear();if(persist)saveSkinSelection();
    applySkinFile(defaultSkinPath(),false);
}
void syncBeatorajaSkinSlots(bool retryFailed=true);
void restoreMainSkinSelection() {
    unloadSkinSelection();gSkinSource.clear();const auto path=readSkinSelection();
    if(path&&!path->empty()&&std::filesystem::path(*path).is_absolute()){
        auto selected=std::filesystem::path(*path);std::error_code ec;
        if(!std::filesystem::exists(selected,ec)&&selected.filename()==L"DefaultReference.semaskin"&&selected.parent_path().filename()==L"Skins")selected=selected.parent_path()/L"DefaultSkin"/selected.filename();
        applySkinFile(selected,false);
    }
    else applySkinFile(defaultSkinPath(),false);
}
void restoreSkinSelection() {
    restoreMainSkinSelection();
    restoreBeatorajaResultSkin();
    syncBeatorajaSkinSlots();
}
// Beatoraja skins chosen on the skin select screen live in the LR2 7KEY play / result slots. They override the
// launcher's skin package and result skin for this run without rewriting those settings; choosing an LR2 skin
// or the Soluthm skin again restores them.
// A play slot skin that cannot be loaded leaves the main skin on screen; it is tried again when a skin setting
// changes or its file does, not at every song start.
std::filesystem::path gBeatorajaPlayFailed;SkinFileStamp gBeatorajaPlayFailedStamp;
bool gBeatorajaPlayFromSlot=false,gBeatorajaResultFromSlot=false;
bool sameSkinPath(const std::filesystem::path& a,const std::filesystem::path& b) {
    return _wcsicmp(a.lexically_normal().make_preferred().c_str(),b.lexically_normal().make_preferred().c_str())==0;
}
void syncBeatorajaSlotSkin(soluthm::skin::SkinApplication& skin,std::filesystem::path& source,const std::filesystem::path& file,
        soluthm::skin::ScreenKind screen,const char* tag);
void syncBeatorajaSkinSlots(bool retryFailed) {
    const auto screen=lr2PlayScreen(gBeatorajaPlayMode,gBeatorajaPlayBattle);
    const auto& playFile=screen?lr2PlayFile(*screen):gLr2PlayFile;
    if(beatorajaSkinFile(playFile)) {
        const auto stamp=skinFileStamp(playFile);
        const bool failedBefore=!retryFailed&&!gBeatorajaPlayFailed.empty()&&sameSkinPath(gBeatorajaPlayFailed,playFile)&&stamp==gBeatorajaPlayFailedStamp;
        if(failedBefore) {
            if(gBeatorajaPlayFromSlot){gBeatorajaPlayFromSlot=false;restoreMainSkinSelection();} // another key mode's slot skin was up
        } else if(!gBeatorajaPlayFromSlot||!sameSkinPath(gSkinSource,playFile)) {
            gBeatorajaPlayFromSlot=applySkinFile(playFile,false);
            if(gBeatorajaPlayFromSlot)gBeatorajaPlayFailed.clear();
            else {
                const auto failure=gSkinStatus;
                gBeatorajaPlayFailed=playFile;gBeatorajaPlayFailedStamp=stamp;
                restoreMainSkinSelection();
                if(gSkinApplication.active())
                    gSkinStatus=L"플레이 스킨을 불러오지 못해 메인 스킨을 표시합니다."+(failure.find(L'\n')==std::wstring::npos?std::wstring{}:failure.substr(failure.find(L'\n')));
            }
        }
    } else if(gBeatorajaPlayFromSlot) {
        gBeatorajaPlayFromSlot=false;
        restoreMainSkinSelection();
    }
    if(beatorajaSkinFile(gLr2ResultFile)) {
        if(!gBeatorajaResultFromSlot||!sameSkinPath(gBeatorajaResultSource,gLr2ResultFile))gBeatorajaResultFromSlot=applyBeatorajaResultSkin(gLr2ResultFile,false);
    } else if(gBeatorajaResultFromSlot) {
        gBeatorajaResultFromSlot=false;
        restoreBeatorajaResultSkin();
    }
    syncBeatorajaSlotSkin(gBeatorajaCourseResultSkin,gBeatorajaCourseResultSource,gLr2CourseResultFile,soluthm::skin::ScreenKind::Result,"course result");
}
// Loads a beatoraja skin chosen in an LR2 screen slot into its own instance; failure leaves it cleared.
void syncBeatorajaSlotSkin(soluthm::skin::SkinApplication& skin,std::filesystem::path& source,const std::filesystem::path& file,
        soluthm::skin::ScreenKind screen,const char* tag) {
    if(!beatorajaSkinFile(file)){if(!source.empty()){skin.clear();source.clear();}return;}
    if(!source.empty()&&sameSkinPath(source,file)&&skin.active())return;
    skin.clear();source=file;
    std::error_code ec;const auto absolute=std::filesystem::absolute(file,ec);
    const soluthm::skin::beatoraja::LoadStateScope noPlay(nullptr);
    const auto error=ec?std::optional<soluthm::skin::SkinError>{soluthm::skin::SkinError{soluthm::skin::ErrorCode::Io,"","Cannot resolve the skin path"}}:
        skin.load(absolute,std::max(1,gWindowWidth),std::max(1,gWindowHeight),screen);
    if(error){
        appendSkinLog(std::string("beatoraja ")+tag+": "+error->path+": "+error->message);
        skin.clear();return;
    }
    if(&skin==&gBeatorajaCourseResultSkin)gBeatorajaCourseResultReadsState=soluthm::skin::beatoraja::loadReadState();
    for(const auto& warning:skin.warnings())logSkinWarning(warning);
}
// Once a second: loads at once when the file changed, otherwise only every tenth time (a file it uses may have been
// restored), because a full load runs on the UI thread.
void retrySkinSelection(){
    if(!gSkinRetryPending||gSkinWanted.empty()||(skinFileStamp(gSkinWanted)==gSkinRetryStamp&&++gSkinRetryTicks<10))return;
    const auto path=gSkinWanted;applySkinFile(path,false);
}
std::string settingsText(std::string_view source); // SettingsLocalization.inl
void drawSkinFailureNotice(HDC dc,RECT area){
    if(!gSkinRetryPending)return;
    const auto text=skinWide(settingsText("스킨을 불러오지 못했습니다. 설정에서 다른 스킨을 선택하거나 스킨 파일을 확인하세요."));
    InflateRect(&area,-24,0);area.top=(area.top+area.bottom)/2-24;
    const auto font=SelectObject(dc,GetStockObject(DEFAULT_GUI_FONT));
    SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(200,200,200));
    DrawTextW(dc,text.c_str(),-1,&area,DT_CENTER|DT_TOP|DT_WORDBREAK|DT_NOPREFIX);
    SelectObject(dc,font);
}
bool drawAppliedSkinDc(HDC dc,soluthm::skin::SkinDrawPass pass=soluthm::skin::SkinDrawPass::All);
void releaseBeatorajaResultGpu() {
    gBeatorajaResultSkin.releaseGpu();
    gBeatorajaCourseResultSkin.releaseGpu();
}
void setBeatorajaSkinPointer(soluthm::skin::SkinApplication& skin);
bool presentBeatorajaResult(int width,int height,ResultFade::Clock::time_point fadeNow=ResultFade::Clock::now()) {
    using namespace soluthm::skin;
    if(!gShowingResult||gPlaying||gLoading||gStartupSplash||gResultFade.outgoing(fadeNow)||
       !gCompositionEnabled||gGpuUnavailable||!gBackBufferPixels||!gBackBufferDc||width<=0||height<=0)return false;
    auto& skin=gCourseResultShown?gBeatorajaCourseResultSkin:gBeatorajaResultSkin;
    if(!skin.active())return false;
    if(!gCourseResultShown)irSkinTimers(skin);
    if(!captureSoluthmSkinData(gSkinData))return false;
    setBeatorajaSkinPointer(skin);
    const auto fallback=[&]{skin.releaseGpu();gCompositionPresenter.reset();gGpuUnavailable=true;gResultAnimationPending=true;return false;};
    gCompositionPresenter.setModernDrawing(false,true);
    // A child swap chain leaves the native Next button above the result skin.
    gCompositionPresenter.setDirectComposition(false);
    gCompositionPresenter.setVsync(gTargetFps==vsyncFps);
    if(!gCompositionPresenter.prepare(gWindow,width,height)||
       !skin.prepareGpu(gCompositionPresenter.renderTarget(),gSkinData.snapshot()))return fallback();
    gCompositionPresenter.setFrameOverlay(nullptr);
    gCompositionPresenter.setFrameForeground(nullptr);
    gCompositionPresenter.setFrameIntro(nullptr);
    recordResourceFrame(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count());
    gGpuFrame=true;
    drawResourceUsageOverlay(gBackBufferDc);
    gGpuFrame=false;
    gCompositionPresenter.rectangle(0,0,float(width),float(height),RGB(0,0,0),gResultFade.alpha(fadeNow)/255.f);
    gCompositionPresenter.setGpuTimingEnabled(gProfileRendering||gShowResourceUsage);
    struct ResultDraw {SkinApplication& skin;bool failed{};} draw{skin};
    const auto previous=gCompositionPresenter.submittedFrames();
    const bool presented=gCompositionPresenter.present(gWindow,gBackBufferPixels,width,height,nullptr,0,0,0,
        {[](void* payload,ID2D1RenderTarget* target,int w,int h){
            auto& result=*static_cast<ResultDraw*>(payload);
            target->Clear(D2D1::ColorF(D2D1::ColorF::Black));
            result.failed=!result.skin.drawGpuResult(w,h);
        },&draw,true});
    if(!presented||draw.failed)return fallback();
    startResultAnimation(skin);
    notePresentWork();
    if(gCompositionPresenter.submittedFrames()!=previous)notePresentSubmitted(true);
    return true;
}
void setBeatorajaSkinPointer(soluthm::skin::SkinApplication& skin);
bool drawSkinOnly(HDC dc){
    fillRect(dc,{0,0,gWindowWidth,gWindowHeight},RGB(0,0,0));
    const auto drawResult=[&](soluthm::skin::SkinApplication& skin){
        if(!captureSoluthmSkinData(gSkinData))return false;
        setBeatorajaSkinPointer(skin);
        if(!skin.drawDc(dc,gWindowWidth,gWindowHeight,gSkinData.snapshot()))return false;
        startResultAnimation(skin);
        return true;
    };
    if(gShowingResult&&gCourseResultShown&&!gPlaying&&!gLoading&&!gStartupSplash&&gBeatorajaCourseResultSkin.active()&&
       drawResult(gBeatorajaCourseResultSkin))return true;
    if(gShowingResult&&!gCourseResultShown&&gBeatorajaResultSkin.active())irSkinTimers(gBeatorajaResultSkin);
    if(gShowingResult&&!gPlaying&&!gLoading&&!gStartupSplash&&gBeatorajaResultSkin.active()&&
       drawResult(gBeatorajaResultSkin))return true;
    if(gSkinRetryPending||!gSkinApplication.active())return false;
    drawAppliedSkinDc(dc);return true;
}
// Key names the skin's gear-key-guide elements show; rebuilt only when the mode or a binding changes.
std::shared_ptr<const std::array<std::string,bms::maxLanes>> skinKeyLabels(bms::ChartMode mode) {
    static std::shared_ptr<const std::array<std::string,bms::maxLanes>> labels;
    static std::array<UINT,bms::maxLanes> codes{};
    static bms::ChartMode cachedMode=bms::ChartMode::Other;
    std::array<UINT,bms::maxLanes> current{};
    for(int lane=0;lane<bms::maxLanes;++lane)current[static_cast<size_t>(lane)]=laneKey(lane);
    if(labels&&cachedMode==mode&&current==codes)return labels;
    auto next=std::make_shared<std::array<std::string,bms::maxLanes>>();
    for(int lane=0;lane<bms::maxLanes;++lane){
        if(!current[static_cast<size_t>(lane)])continue;
        const auto text=keyName(current[static_cast<size_t>(lane)]);
        const int length=WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),nullptr,0,nullptr,nullptr);
        if(length<=0)continue;
        (*next)[static_cast<size_t>(lane)].resize(static_cast<size_t>(length));
        WideCharToMultiByte(CP_UTF8,0,text.data(),static_cast<int>(text.size()),(*next)[static_cast<size_t>(lane)].data(),length,nullptr,nullptr);
    }
    codes=current;cachedMode=mode;labels=std::move(next);
    return labels;
}
// Skin elements bound to play.keyGuide are shown while the song loads and until playback starts.
bool skinKeyGuideShown() {return gPlaybackLoad.preparing()||!gPlaying||gPlayhead<0;}
void updateSkinJudgementAnchor() {
    if((!gPlaying&&!gPlaybackLoad.preparing()) || gActiveChartIndex<0 || gActiveChartIndex>=static_cast<int>(gCharts.size()))return;
    const auto& chart=gCharts[static_cast<size_t>(gActiveChartIndex)];
    const auto widths=bms::chartDeckWidths(chart,gUiScale),designWidths=bms::chartDeckWidths(chart);
    const int lane=widths.key,scratch=widths.scratch;
    const int width=bms::chartLayout(chart,0,lane,scratch).totalWidth();
    // The skin gear is authored for the FHD deck; scale it to the deck the engine actually draws.
    const int designWidth=bms::chartLayout(chart,0,designWidths.key,designWidths.scratch).totalWidth();
    const int available=std::max(0,gWindowWidth-width),edge=std::min(ui(64),available/2);
    const int left=gGearPosition==0?edge:gGearPosition==2?std::max(edge,available-edge):available/2;
    const int line=bms::optionJudgeLine(gChartOptions,gPlayhead,judgementLineY(gWindowHeight),gWindowHeight);
    gTimingHintScale=gUiScale;gTimingHintX=left+width/2.0;gTimingHintY=line+(-200+gJudgementTextYOffset-24)*gTimingHintScale;
    gSkinApplication.setJudgementAnchor(left+width/2.0,line,gWindowWidth,gWindowHeight);
    soluthm::skin::SkinGearState gear;gear.judgementColor=gJudgementColor;gear.judgementScale=gJudgementPop.scale();gear.position=gGearPosition;gear.mirrorUi=gSkinMirrorUi;gear.mode=bms::gearModeIndex(chart.mode);gear.active=gear.mode==0||gSkinApplication.supportsGearMode(gear.mode);gear.suppressNativeGear=!gear.active;gear.centerX=left+width/2.0;gear.lineY=line;gear.scale=designWidth>0?double(width)/designWidth:gUiScale;gear.gauge=gGrooveGauge.value();gear.speed=gNoteSpeed;gear.rotation=gScratchDisc.angle()*180/3.141592653589793;gear.pressed=gPressed;gear.keyLabels=skinKeyLabels(chart.mode);gear.keyGuide=skinKeyGuideShown();gSkinApplication.setGearState(gear);
}
bool drawAppliedSkinDc(HDC dc,soluthm::skin::SkinDrawPass pass) {
    if(gPlaybackLoad.preparing()){
        // Keep prepared GPU resources; do not run browse-media decoders here.
        return captureSoluthmSkinData(gSkinData)&&gSkinApplication.drawDc(dc,gWindowWidth,gWindowHeight,gSkinData.snapshot(),pass);
    }
    if(gGpuFrame||gLoading||gStartupSplash||!gSkinApplication.active())return false;
    gSkinApplication.releaseGpu();
    gNoteImages.releaseGpu();
    if(!captureSoluthmSkinData(gSkinData))return false;
    const bool boxResized=gSkinBoxWidth!=gWindowWidth||gSkinBoxHeight!=gWindowHeight;
    if(!gPlaying&&!gShowingResult) {
        const int index=selectedIndex();
        const auto* chart=index>=0&&index<static_cast<int>(gCharts.size())?&gCharts[static_cast<size_t>(index)]:nullptr;
        double time=std::chrono::duration<double>(std::chrono::steady_clock::now()-gBrowseSelectedAt).count();
        if(chart){const double start=chart->previewStartSeconds<chart->durationSeconds?chart->previewStartSeconds:0;const double length=std::max(1.0,std::min(chart->previewDurationSeconds,chart->durationSeconds-start));time=start+std::fmod(std::max(0.0,time),length);}
        time=gSongPreview.chartTime(time);
        const int w=std::clamp(gWindowWidth,1,1920),h=std::clamp(gWindowHeight,1,1080);
        if(gSkinBoxWidth!=gWindowWidth||gSkinBoxHeight!=gWindowHeight){gSkinTitleRevision=0;gSkinBgaRevision=0;gSkinBoxWidth=gWindowWidth;gSkinBoxHeight=gWindowHeight;}
        for(auto mode:{std::string_view("title"),std::string_view("bga"),std::string_view("hybrid")})if(gSkinApplication.hasBox(mode)) {
            auto& backdrop=mode=="title"?gSkinTitleBackdrop:mode=="hybrid"?gSkinHybridBackdrop:gSkinBgaBackdrop;
            if((mode=="bga"||(mode=="hybrid"&&gBrowseBackgroundMode==1))&&std::chrono::steady_clock::now()-gBrowseSelectedAt<std::chrono::milliseconds(500)){
                backdrop.reset();const std::uint32_t gray=0xff404040;gSkinApplication.updateBox(mode,&gray,1,1);
                if(mode=="bga")gSkinBgaRevision=0;else gSkinHybridRevision=0;
                continue;
            }
            const auto& pixels=backdrop.render(chart,mode=="hybrid"?gBrowseBackgroundMode:mode=="title"?2:1,mode=="hybrid"&&!gCustomBackgroundName.empty()?executableFolder()/L"Assets"/gCustomBackgroundName:std::filesystem::path{},gBackgroundBlur,gBackgroundOpacity,w,h,time);
            auto& revision=mode=="title"?gSkinTitleRevision:mode=="hybrid"?gSkinHybridRevision:gSkinBgaRevision;
            if(revision!=backdrop.revision()){
                if(!pixels.empty())gSkinApplication.updateBox(mode,pixels.data(),w,h);
                else {const std::uint32_t gray=0xff404040;gSkinApplication.updateBox(mode,&gray,1,1);}
                revision=backdrop.revision();
            }
        }
    }
    gSkinApplication.setJudgementRainbow(gJudgementRainbow && std::chrono::steady_clock::now()<gJudgementUntil);
    updateSkinJudgementAnchor();
    gSkinApplication.setJudgementOffset(gJudgementTextYOffset);
    const bool drawn=gSkinApplication.drawDc(dc,gWindowWidth,gWindowHeight,gSkinData.snapshot(),pass);
    if(!gPlaying&&!gShowingResult){
        gBrowseTextOverflow=gSkinApplication.scrolling()||(gSkinApplication.hasBox("bga")||gSkinApplication.hasBox("hybrid"));
        if(boxResized){gSkinTitleRevision=0;gSkinBgaRevision=0;InvalidateRect(gWindow,nullptr,FALSE);}
    }
    return drawn;
}
bool beatorajaPlayfieldActive() {
    return gActiveChartIndex>=0&&gActiveChartIndex<static_cast<int>(gCharts.size())&&
        gSkinApplication.playfieldPackage()&&
        gSkinApplication.screenLayout(soluthm::skin::ScreenKind::Play)->playfield->keyMode==beatorajaKeyMode(gCharts[gActiveChartIndex].mode);
}
void drawAppliedSkinGpu(ID2D1RenderTarget*,int width,int height) {
    gSkinApplication.drawGpu(float(width),float(height));
    // Pause commands are queued after this background pass; keep judgement below them.
    if(gPaused&&!beatorajaPlayfieldActive())gSkinApplication.drawGpuForeground(float(width),float(height));
}
void drawAppliedSkinForeground(ID2D1RenderTarget* target,int width,int height) {
    gSkinApplication.drawGpuForeground(float(width),float(height));
    static Microsoft::WRL::ComPtr<ID2D1RenderTarget> owner;
    static Microsoft::WRL::ComPtr<ID2D1Bitmap> fast,slow;
    if(owner.Get()!=target){owner=target;fast.Reset();slow.Reset();
        const auto load=[&](const TurntableImage& image,Microsoft::WRL::ComPtr<ID2D1Bitmap>& bitmap){if(image.loaded())target->CreateBitmap(D2D1::SizeU(image.width(),image.height()),image.pixels(),image.width()*4,D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED)),&bitmap);};
        load(gFastHintImage,fast);load(gSlowHintImage,slow);
    }
    if(!gPaused&&gTimingHint&&std::chrono::steady_clock::now()<gJudgementUntil){auto* bitmap=gTimingHint<0?fast.Get():slow.Get();if(bitmap){const float w=float(90*gTimingHintScale),h=float(32*gTimingHintScale);target->DrawBitmap(bitmap,D2D1::RectF(float(gTimingHintX)-w/2,float(gTimingHintY)-h/2,float(gTimingHintX)+w/2,float(gTimingHintY)+h/2));}}
}
// beatoraja mouseRect objects (hover highlights) need the pointer in window pixels; none while the window is
// in the background or the pointer is outside it.
void setBeatorajaSkinPointer(soluthm::skin::SkinApplication& skin) {
    POINT cursor{};RECT client{};
    const bool inside=GetForegroundWindow()==gWindow&&GetCursorPos(&cursor)&&ScreenToClient(gWindow,&cursor)&&
        GetClientRect(gWindow,&client)&&PtInRect(&client,cursor);
    skin.setPointer(inside?float(cursor.x):-1.f,inside?float(cursor.y):-1.f);
}
bool prepareAppliedSkinGpu(bool preview=false) {
    HUD_SCOPE(SkinHostPrepare);FRAME_STAGE(Prepare);
    gCompositionPresenter.setFrameOverlay(nullptr);gCompositionPresenter.setFrameForeground(nullptr);
    if(gGpuFrame&&gPlaying&&gLr2PlayScene&&!gLr2GpuFailed&&gLr2PlayScene->playLanes(gWindowWidth,gWindowHeight)) {
        gNoteImages.prepareGpu(gCompositionPresenter.renderTarget());
        return true;
    }
    if(!gGpuFrame||!gSkinApplication.active())return false;
    if (!hybridRendererEnabled || gGpuNotes || gSkinApplication.playfieldPackage())
        gNoteImages.prepareGpu(gCompositionPresenter.renderTarget());
    gSkinApplication.setJudgementRainbow(gJudgementRainbow && std::chrono::steady_clock::now()<gJudgementUntil);
    updateSkinJudgementAnchor();
    gSkinApplication.setJudgementOffset(gJudgementTextYOffset);
    if(!gPlaying)setBeatorajaSkinPointer(gSkinApplication); // result screen hover highlights; none during play
    if(!captureSoluthmSkinData(gSkinData)||!gSkinApplication.prepareGpu(gCompositionPresenter.renderTarget(),gSkinData.snapshot()))return false;
    if(preview)gCompositionPresenter.setFrameOverlay([](ID2D1RenderTarget*,int width,int height){
        gSkinApplication.drawGpuAll(float(width),float(height));
    });
    else {
        gCompositionPresenter.setFrameOverlay(drawAppliedSkinGpu);
        if(!gPaused||beatorajaPlayfieldActive())gCompositionPresenter.setFrameForeground(drawAppliedSkinForeground);
    }
    return true;
}
