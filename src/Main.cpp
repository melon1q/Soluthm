#include "AudioEngine.h"
#include "PitchSettings.h"
#include "AppVersion.h"
#include "CrashReporter.h"
#include "PlaybackLoadState.h"
#include "PlaybackLoadJob.h"
#include "DiscordPresence.h"
#include <psapi.h>
#include <future>
#include <random>
#include "ControllerDialog.h"
// Plain ranking data: the IR host keeps it with or without skin bindings (test builds have none).
#include "skin/IrRankingView.h"
#ifdef BMS_ENABLE_SKIN_BINDINGS
#include "skin/SoluthmSkinData.h"
#include "skin/SkinApplication.h"
#include "skin/SkinAnchors.h"
#include "skin/lr2/Lr2Thumbnail.h"
#include "skin/beatoraja/BeatorajaSkin.h"
void emitSoluthmSkinEvent(std::string_view event);
void enterBeatorajaResultSkin();
void showBeatorajaResultSkin();
bool enterBeatorajaCourseResultSkin();
bool beatorajaResultSkinActive();
void setBeatorajaSkinTimer(int id,bool enabled,bool restart=false);
void setSoluthmSkinAnimationPaused(bool paused);
bool beatorajaSkinActive();
int beatorajaPlayEndingMilliseconds(bool failed);
bool skinOwnsHud();
bool skinOwnsJudgement();
int selectSkinShortcutAt(int x,int y);
bool skinNeedsJudgementText();
void prepareSkinForPlayback();
extern bool gBeatorajaResultSkinDue;
bool preparingSkinAnimated();
bool drawPreparingSkin(HDC);
bool skinCoversLegacySlots(int left,int top,int right,int bottom);
bool skinDrawsKeyGuides(int gearMode);
bool skinGearForMode(int gearMode);
#else
// Builds without skins (several tests) have no result skin and no skin arguments.
constexpr bool beatorajaResultSkinActive() { return false; }
constexpr bool gLr2CommandLine = false;
#endif
#include "BmsParser.h"
#include "GameplayModePolicy.h"
#include "KeyModeFilter.h"
#include "TargetScore.h"
#include "LaneOption.h"
#include "Course.h"
#include "Favorites.h"
#include "SongMemo.h"
#include <imm.h>
#pragma comment(lib, "imm32.lib")
#include "Replay.h"
#include "DifficultyTableFetch.h"
#include "KeyProfiles.h"
#include "KeyLaneMap.h"
#include "LogicalInput.h"
#include "SongCatalog.h"
#include "ChartRules.h"
#include "BpmChangePreview.h"
#include "ResolutionScale.h"
#include "ChartOptions.h"
#include "NoteEffects.h"
#include "skin/NoteImages.h"
#include "SkinHitEffectFiles.h"
#include "SkinRasterImage.h"
#include "ScrollTimeline.h"
#include "FloatingSpeed.h"
#include "BgaTimeline.h"
#include "PlayBgaOutput.h"
#include "BgaKeyViewer.h"
#include "UniversalBgaOutput.h"
#include "WebcamBgaOutput.h"
#include "ChartOrdering.h"
#include "CustomRandom.h"
#include "SongLibrary.h"
#include "SharedStartupSettings.h"
#include "UpdateLaunch.h"
#include "SongImportDialog.h"
#include "DropImport.h"
#include "GoalFolders.h"
#include "SystemSoundSet.h"
#ifdef BMS_ENABLE_SKIN_BINDINGS
#include "skin/lr2/Lr2SoundSet.h"
#endif
#include "SongSelection.h"
#include "SongGrouping.h"
#include "PreviewTiming.h"
#include "SongFolderNavigation.h"
#include "SongMetadataCache.h"
#include "SongIndexWorker.h"
bms::SongIndexWorker gSongIndexWorker;
bms::SongLibrarySources gLibrarySources;
size_t gLibrarySourceSelection{};
constexpr UINT WM_LIBRARY_ACTION=WM_APP+96;
constexpr UINT WM_LIBRARY_PROGRESS=WM_APP+97;
std::wstring gLibraryIndexStatus;
constexpr UINT WM_LIBRARY_INDEX=WM_APP+95;
bool gForceLibraryRescan{};
bms::ui::SongFolderNavigation gSongFolders;
#include "RmlSongListRenderer.h"
#include "RmlSettingsHost.h"
#include "SongDocument.h"
#include "TopMenuBar.h"
#include "LibraryTools.h"
#include "ChartPlayOptions.h"
#include "ProfileUpdate.h"
#include "SettingsController.h"
#include "TextMarquee.h"
#include "FramePacer.h"
#include "GpuSubmitLimiter.h"
#include "HiSpeedFix.h"
#include "IidxSpeedNumbers.h"
#include "SelectFrameClock.h"
#include "ResultFade.h"
#include "FrameProfiler.h"
#include "FrameStatistics.h"
#include "LongNoteHold.h"
#include "Judgement.h"
#include "AccuracyLimit.h"
#include "PerformanceTrace.h"
#include "HudFrameProbe.h"
#include "ExperimentProfile.h"
#include "BgaRaster.h"
#include "AsyncBgaRaster.h"
#include "VideoBga.h"
#include "AsyncVideoBga.h"
#include "BgaVideoLayers.h"
#include "VideoComposite.h"
#include "BgaSwitchState.h"
#include "BrowseBackdrop.h"
#include "SongPreview.h"
#include "PlayTools.h"
#include "NoteDensity.h"
#include "PlayHistory.h"
#include "TimingStats.h"
#include "PlayAnalysis.h"
#include "PatternAnalysis.h"
#include "PatternCache.h"
#include "SkillProfile.h"
#include "AdaptiveRandom.h"
#include "TimingOffsets.h"
#include "TimingCalibration.h"
#include "UserBackground.h"
#include "PlayFeedback.h"
#include "TextPopAnimation.h"
#include "TextRasterCache.h"
#include "HudTextStyle.h"
#include "TextMask.h"
#include "GrooveGauge.h"
#include "PlayOutcome.h"
#include "PlaybackGauge.h"
#include "GaugeTrialOptions.h"
#include "ResultScore.h"
#include "BattleTally.h"
#include "GhostBattle.h"
#include "PlayRecordStore.h"
#include "InternetRanking.h"
#include "InternetRankingAccount.h"
#include "ChartRegistration.h"
#include "InternetRankingDialogIds.h"
#include "PracticeMode.h"
#include "AutoPlay.h"
#include "KeyBeams.h"
#include "KeyDeck.h"
#include "TurntableImage.h"
#include "CompositionPresenter.h"
#include "Lr2FrameHold.h"
#ifdef BMS_ENABLE_SKIN_BINDINGS
#include "skin/lr2/Lr2PreviewWindow.inl"
#include "skin/lr2/Lr2SkinLibrary.h"
#include "skin/lr2/Lr2PlayTimeline.h"
#endif
#include "PresentationDiagnostics.h"
#include "HybridFrame.h"
#include "SystemResources.h"
#include <thread>
#include <tuple>
#include <atomic>
#include <numbers>

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <windows.h>
#include <dwrite.h>
#include <uxtheme.h>
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "msimg32.lib")
#include <gdiplus.h>
#include <mmsystem.h>
#include "Screenshot.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>
#include <mfapi.h>
#include <dwmapi.h>

#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dcomp.lib")
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwmapi.lib")

#pragma comment(lib, "comctl32.lib")
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {
// The game's own text in the settings window's language (UiText.inl). The Korean text is the key; {0}, {1}... in it are
// values put in after it is translated. Texts from users, charts and files are values and never keys.
std::wstring uiText(std::wstring_view korean);
std::wstring uiParts(std::wstring_view korean, std::wstring_view separator);
std::wstring uiFill(std::wstring_view korean, std::span<const std::wstring> values);
template <class T> std::wstring uiValue(const T& value) {
    if constexpr (std::is_integral_v<T>) return std::to_wstring(value);
    else return std::wstring(value);
}
template <class... T> std::wstring uiFormat(std::wstring_view korean, const T&... values) {
    const std::wstring list[]{uiValue(values)...};
    return uiFill(korean, list);
}
std::wstring uiInsert(std::wstring_view text, std::span<const std::wstring> values);
int uiMessageBox(HWND owner, std::wstring_view text, std::wstring_view caption, UINT flags);
void beginPresentDiagnostics();void finishPresentDiagnostics();void prewarmPlayText();bool prewarmPlayTextStep();bool gPrewarmTextPending=false;
void applyPresentTuning();void updateVblankAlignment();
// Pacing toggles (env, read at startup):
//   SOLUTHM_CAP_VBLANK_PACING=0/1    FPS caps at a refresh multiple (default 1)
//   SOLUTHM_VSYNC_VBLANK_PACING=0/1  VSync mode (default 0)
//   SOLUTHM_VSYNC_READY_WAKE=0/1     VSync+aligned: on a busy queue, fall back to ready-signal
//                                       painting for a while instead of waiting a refresh (default 1)
//   SOLUTHM_ALIGNED_STALL_CLASSIFIER=0/1  diagnostics: aligned loop-stall threshold (default 1)
//   SOLUTHM_VBLANK_PACING=1/0        legacy: both pacing toggles on/off
bool gCapVblankPacing = true, gVsyncVblankPacing = false, gVsyncReadyWake = true, gAlignedStallClassifier = true;
std::chrono::nanoseconds gVblankLead{std::chrono::microseconds(2000)};
bool vblankPacingForMode();
// No-input benchmark (SOLUTHM_NO_INPUT_BENCHMARK=1): lane input ignored, every note MISS,
// keysounds triggered at note time, gauge never ends the play, nothing is saved.
bool gNoInputBenchmark = false;size_t gBenchmarkSoundIndex = 0;
// Benchmark repeat: a chart the user starts is played SOLUTHM_BENCH_REPEAT times in a row
// (default 2, 0 = off), then the game closes itself (SOLUTHM_BENCH_EXIT, default 1).
int gBenchmarkRepeat = 2, gBenchmarkPlays = 0;bool gBenchmarkExit = true, gBenchmarkAutoStarting = false;
std::filesystem::path gBenchmarkChart;

constexpr int ID_OPEN = 1001;
constexpr wchar_t BROWSE_SHORTCUT_HINT[] = L"[Enter] 플레이   [1·3·5·7번 건반] 플레이·연습·오토·리플레이   [Q / W] 옵션   [F2] 다시 검색   [F11] IR   설정: SETTINGS 폴더";
constexpr int IDI_APP_ICON = 1;
constexpr int ID_PLAY = 1003;
constexpr int ID_RESCAN = 1004;
constexpr int ID_LIST = 1005;
constexpr int ID_FOLDER = 1006;
constexpr int ID_STATUS = 1007;
constexpr int ID_INFO = 1008;
constexpr int ID_HELP = 1009;
constexpr int ID_BIND = 1010;
constexpr int ID_SETTINGS = 1011;
constexpr int ID_FPS = 1012;
constexpr int ID_SPEED = 1013;
constexpr int ID_CLOSE_SETTINGS = 1014;
constexpr int ID_RESET_KEYS = 1015;
constexpr int ID_SETTINGS_STATUS = 1016;
constexpr int ID_SETTINGS_KEYS = 1017;
constexpr int ID_JUDGE_POSITION = 1018;
constexpr int ID_LANE_TRANSPARENCY = 1020;
constexpr int ID_BGA_DARKNESS = 1021;
constexpr int ID_LANE_COVER = 1022;
constexpr int ID_LANE_HIDDEN = 1276; // HIDDEN cover over the bottom of the lanes, percent of the judge line height
constexpr int ID_SCREEN_MODE = 1023;
constexpr int ID_GEAR_POSITION = 1024;
constexpr int ID_COMPOSITION = 1025;
constexpr int ID_DIRECT_COMPOSITION = 1273;
constexpr int ID_LR2_ASPECT = 1274;
constexpr int ID_LR2_UPSCALE = 1275;
constexpr int ID_JUDGEMENT_PROFILE = 1026;
constexpr int ID_NOTE_HEIGHT = 1027;
constexpr int ID_HIDDEN_SONGS = 1028;
constexpr int ID_GROOVE_GAUGE = 1029;
constexpr int ID_SOUND_BUFFER = 1034;
constexpr int ID_AUDIO_OUTPUT_MODE = 1053;
constexpr int ID_SELECT_BGM_VOLUME = 1054;
constexpr int ID_AUDIO_LATENCY = 1055;
constexpr int ID_NOTE_DISPLAY_OFFSET = 1056;
constexpr int ID_JUDGE_TIMING_OFFSET = 1057;
constexpr int ID_AUTO_JUDGE_MODE = 1058;
constexpr int ID_EQUALIZER = 1059; // on/off only; the bands are set on the LR2 select screen
constexpr int ID_EFFECTOR = 1067;  // on/off over the three FX slots, likewise
constexpr int ID_PITCH = 1068;     // pitch on/off, likewise (type and amount are on the panel)
constexpr int ID_BROWSE_BACKGROUND = 1035;
constexpr int ID_CUSTOM_BACKGROUND = 1036;
constexpr int ID_BACKGROUND_BLUR = 1037;
constexpr int ID_BACKGROUND_OPACITY = 1038;
constexpr int ID_SONG_PREVIEW = 1039;
constexpr int ID_PREVIEW_VOLUME = 1040;
constexpr int ID_CPU_LIMIT = 1041;
constexpr int ID_MEMORY_LIMIT = 1042;
constexpr int ID_GPU_LIMIT = 1043;
constexpr int ID_NOTE_SUBPIXEL = 1270;
constexpr int ID_NOTE_ANTIALIAS = 1271;
constexpr int ID_LOW_LATENCY = 1272;
constexpr int ID_RESOURCE_USAGE = 1044;
constexpr int ID_COMBO_TEXT_Y = 1045;
constexpr int ID_JUDGEMENT_TEXT_Y = 1046;
constexpr int ID_CPU_PERFORMANCE = 1047;
constexpr int ID_PRACTICE_PLAY = 1048;
constexpr int ID_CATEGORY_BASE = 1060;
constexpr int ID_VOLUME_BASE = 1030;
constexpr UINT WM_PLAY_CHART_READY=WM_APP+48;
constexpr UINT WM_AUTO_JUDGE_SUGGEST=WM_APP+110;
constexpr UINT WM_LOAD_FINISHED = WM_APP + 20;
constexpr UINT WM_LOAD_PROGRESS = WM_APP + 21;
constexpr UINT WM_APPLY_SETTINGS = WM_APP + 42;
constexpr UINT WM_RML_SETTINGS_NAVIGATE = WM_APP + 43;
constexpr UINT WM_RML_SETTINGS_FALLBACK = WM_APP + 44;
constexpr UINT WM_RML_SETTINGS_ACTION = WM_APP + 46;
constexpr UINT WM_ACCURACY_RESTART=WM_APP+47;
constexpr UINT WM_PLAY_RETRY=WM_APP+112,WM_PLAY_FOCUS_LOST=WM_APP+113;
constexpr UINT WM_SCREENSHOT_DONE=WM_APP+115;
constexpr UINT WM_PRACTICE_END=WM_APP+116;
constexpr UINT WM_TOP_MENU_COMMAND=WM_APP+130;
// A result left with key 5 / 7 held starts the chart again: the 5 / 7 pressed on this result screen, and the
// wait that gives the hold a meaning where leaving has no fade of its own.
constexpr UINT_PTR ID_RESULT_LEAVE=0xB58C;
constexpr UINT resultRetryHoldMs=500;
int gResultRetryKey{};
void leaveResult();      // leaves now, or after the hold wait
void finishResultExit(); // ControlHost.inl: to the song list, or into a retry
#ifdef BMS_ENABLE_SKIN_BINDINGS
void releaseBeatorajaResultGpu();
#endif
constexpr int ID_COLOR_BASE = 1100;
constexpr int ID_SEPARATOR_BASE = 1200;
constexpr int ID_SEPARATOR_OPACITY=1096;
int gSeparatorOpacity=100;
constexpr int ID_RESULT_NEXT = 1250;
constexpr int ID_SUMMARY_FPS = 1260;
constexpr int ID_SUMMARY_BGA = 1261;
constexpr int ID_SUMMARY_SPEED = 1262;
constexpr int ID_SUMMARY_JUDGEMENT = 1263;
constexpr int ID_SUMMARY_SCREEN_MODE = 1264;
constexpr int ID_SUMMARY_GAUGE = 1265;
constexpr int ID_TIMING_HINT=1052;
constexpr int ID_INTRO_ENABLE=1097;
constexpr int ID_PREVIEW_START=1099;
constexpr int ID_HI_SPEED_FIX=1290,ID_SELECT_FPS=1291,ID_LANE_OPTION=1295,ID_START_WAIT=1296,ID_LANE_OPTION_2P=1297,ID_AUTO_SCRATCH=1298;
constexpr int ID_AUTO_SCRATCH_2P=1300,ID_BGA_AUTO_ONLY=1301;
constexpr int ID_BPM_GUIDE=1302,ID_HIDDEN_NOTE=1303,ID_PROCESSED_NOTE=1304,ID_DP_OPTION=1305;
constexpr int ID_GAUGE_AUTO_SHIFT=1306,ID_GAUGE_SHIFT_BOTTOM=1307,ID_BGA_VIDEO_RESOLUTION=1308,ID_BGA_SHARPENING=1309;
constexpr int ID_BGA_VIDEO_FPS=1310,ID_SELECT_POWER_SAVING=1311,ID_SELECT_POWER_DELAY=1312,ID_SELECT_POWER_FPS=1313;
constexpr int ID_TOP_MENU_BAR=1314;
constexpr int ID_DISCORD_PRESENCE=1315, ID_READY_BPM_BEEP=1316, ID_RECORD_SCREENSHOT=1317, ID_CONTROLLER_POLL_RATE=1318;
constexpr int ID_GREEN_NUMBER=1320, ID_NORMALIZE_PLAY=1321, ID_NORMALIZE_PREVIEW=1322, ID_NO_MINE=1323, ID_LEGACY_NOTE=1324;
constexpr int ID_LANE_AUTO_JUDGE=1325, ID_LANE_JUDGE_RESET=1326;
constexpr int ID_AUTO_LANE=1330,ID_AUTO_LANE_2P=1339; // lane auto play: one on/off setting per key, 1P 1-9 then 2P 1-7
constexpr int autoLaneKeys1P=9,autoLaneKeys2P=7;
constexpr int ID_HIDE_AUTO_LANES=1346;
constexpr int ID_BGA_OUTPUT_MODE=1347, ID_BGA_MEDIA_PICK=1348, ID_BGA_MEDIA_CLEAR=1349, ID_BGA_MEDIA_NAME=1350;
constexpr int ID_BGA_KEY_COUNT_RETAIN=1351;
constexpr int ID_ADAPTIVE_MODE=1352, ID_ADAPTIVE_STRENGTH=1353, ID_ADAPTIVE_FACTOR=1354; // one on/off setting for each bms::adaptive::Factor
constexpr int ID_ADAPTIVE_ANALYZE=ID_ADAPTIVE_FACTOR+static_cast<int>(bms::adaptive::factorCount);
constexpr int ID_ACCURACY_LIMIT=1049,ID_SUMMARY_ACCURACY_LIMIT=1266;
constexpr int ID_RESOLUTION = 1048;
constexpr int JUDGE_OFFSET_MIN = -4096;
constexpr int JUDGE_OFFSET_MAX = 4096;
constexpr int HUD_TEXT_Y_MIN = -256;
constexpr int HUD_TEXT_Y_MAX = 256;
constexpr int PLAYFIELD_TOP = 0;

struct PaletteColor { const wchar_t* name; COLORREF color; };
struct DisplayResolution { int width{}; int height{}; };
constexpr std::array<PaletteColor, 10> gPalette{{
    {L"노랑", RGB(251, 191, 36)}, {L"하늘색", RGB(56, 189, 248)},
    {L"파랑", RGB(96, 165, 250)}, {L"초록", RGB(74, 222, 128)},
    {L"빨강", RGB(248, 113, 113)}, {L"분홍", RGB(244, 114, 182)},
    {L"보라", RGB(167, 139, 250)}, {L"흰색", RGB(241, 245, 249)},
    {L"주황", RGB(251, 146, 60)}, {L"민트", RGB(45, 212, 191)}
}};
constexpr std::array<UINT, 8> DEFAULT_KEYS{ VK_LSHIFT, 'Z', 'S', 'X', 'D', 'C', 'F', 'V' };

HWND gWindow{};
HWND gList{}, gFolder{}, gStatus{}, gInfo{};
HWND gHiddenSongs{};
HIMAGELIST gSongRowImages{};
bool gShowHiddenCharts{};
size_t gHiddenChartCount{};
bms::KeyModeFilter gKeyModeFilter{ bms::KeyModeFilter::Key7 };
int gDifficultyFilter{}; // bms::difficultyFilterMatches: 0 all, 1-5 BEGINNER..INSANE
bms::SongSort gSongSort{ bms::SongSort::Title }; // LR2 button 12; Title is the selection model's order
// LR2 select search word (string 30): rows whose charts' title, subtitle, artist, subartist or genre contain
// it, ignoring case. Kept while the game runs, not saved. gLr2SearchEditing: the player is typing it.
std::wstring gSongSearch;
bool gLr2SearchEditing{};
bms::ReplaySlot gSelectReplaySlot{ bms::ReplaySlot::Best }; // what key 7 watches
bms::TargetKind gTargetKind{ bms::TargetKind::MyBest };
// 1P lane option for the next play, and the one the current play was arranged with.
bms::LaneOption gLaneOption{ bms::LaneOption::Off }, gPlayLaneOption{ bms::LaneOption::Off };
// The 2P side's option (10K/14K charts only), set apart like the 1P one.
bms::LaneOption gLaneOption2P{ bms::LaneOption::Off }, gPlayLaneOption2P{ bms::LaneOption::Off };
// The DP option: the setting, and what the play uses (as requested until the chart is parsed, then what applied).
bms::DpOption gDpOption{ bms::DpOption::Off }, gPlayDpOption{ bms::DpOption::Off };
// The library entry a DP option replaced for the play, put back by restoreDpChart.
std::optional<bms::Chart> gDpLibraryChart;
int gDpLibraryIndex = -1;
bms::course::Run gCourse;                 // the course being played; Idle outside one (CourseHost.inl)
bms::course::LibraryIndex gCourseLibrary; // library charts by hash, rebuilt with the table levels
int gDefaultTargetRate{ bms::initialDefaultTargetRate };
bool gHasPartialLoadCharts{};
std::wstring gPartialLoadSummary;
std::array<int, 2> gBrowseSelections{ -1, -1 };
HWND gHelp{}, gBind{};
// The loaded practice play is waiting on its setup rows (PracticeSetup.inl); no song is running.
bool gPracticeStandby{};
uint64_t gPracticePanelRevision{}; // bumped when the setup rows or their graph change
HFONT gPracticeHudFont{}, gPlayNoteFont{}; // gPlayNoteFont: a small line at the edge of the play screen
PracticeMode gPractice;
// Autoplay (Ctrl+Enter, or the LR2 select button 16): every note is pressed for the player and nothing is
// recorded. Set when a play starts and kept through restarts and onto its result screen.
bool gAutoplay{};
// Auto scratch (LR2 buttons 44 / 45, the 1P and 2P assist): the game plays that side's scratch lane, the player the
// keys. gAutoScratch / gAutoScratch2P are the settings; gPlayAutoScratch1P / 2P are what the play that started (and
// its result) used.
// Lane auto play does the same for single keys: gAutoLanes / gAutoLanes2P are the settings (bit 0 = key 1),
// gPlayAutoLanes the note lanes this play gives to the game. gPlayAutoScratch is set when the game plays any lane,
// scratch or key; such a play is not a record.
int gAutoLanes{}, gAutoLanes2P{};
std::uint32_t gPlayAutoLanes{};
bool gHideAutoLanes{}; // the notes of the lanes the game plays are not drawn (not under full autoplay)
bool gAutoScratch{}, gAutoScratch2P{}, gPlayAutoScratch{}, gPlayAutoScratch1P{}, gPlayAutoScratch2P{};
// Display options (beatoraja bpmguide, showhiddennote, markprocessednote). BPM guide draws the coming BPM changes and
// STOPs; on a chart whose BPM changes it is an assist (gPlayBpmGuideAssist), so that play is not a record.
bool gBpmGuide{}, gShowHiddenNotes{}, gMarkProcessedNotes{}, gPlayBpmGuide{}, gPlayBpmGuideAssist{};
bms::AutoPlayCursor gAutoPlayCursor;
// The replay being watched (F6 / F7, or the LR2 select button 19), or null in every other play. Like
// autoplay it is set when a play starts and kept through restarts and onto its result screen.
std::shared_ptr<const bms::ReplayData> gReplay;
bms::ReplayCursor gReplayCursor;
struct ReplayLight {bool down{};double until{};wchar_t direction{};};
std::array<ReplayLight,bms::maxLanes> gReplayLights{};
bms::ReplayRecorder gReplayRecorder;
bms::ReplayStore gReplayStore;
bms::ReplaySlots gResultReplayKept{},gResultReplaySaved{}; // the result's chart: slots it has, and those this play was saved to
std::size_t gResultRankingOffset{}; // first ranking row the result shows, and whether the player moved it
bool gResultRankingScrolled{};
bms::ScreenshotWriter gScreenshot; // F6
// While a recorded step runs, the playhead and judge time it was recorded with stand in for the clock.
std::optional<bms::ReplayEvent> gReplayClock;
std::uint64_t gPlayLaneSeed{}, gPlayLayout{};
// Why a replay could not be played; shown in place of the usual status line on the way back to song select.
std::wstring gReplayNotice;
bool replaying() { return gReplay != nullptr; }
// Ghost battle: the saved replay this play is arranged like and faces (null in every other play), what it did,
// and whether that is being worked out right now (nothing is heard, saved or shown meanwhile).
std::shared_ptr<const bms::ReplayData> gGhost;
std::optional<int> gIrBattleEx;
bool gIrBattleRequested{};
bms::GhostTimeline gGhostTimeline;
bool gGhostPass{};
std::shared_ptr<const bms::ReplayData> loadGhostReplay(const bms::Chart& chart,std::wstring& notice);
bool buildGhostTimeline(const bms::Chart& chart);
int gPracticeCursor{}, gPracticeNotesChartIndex = -1; // cursor: a PracticeMode::Row
// The chart as it was before the practice section was applied to gCharts[gPracticeNotesChartIndex].
std::optional<bms::Chart> gPracticeOriginalChart;
// The practice panel's graph data (per chart second: note kinds, judgements, FAST/SLOW).
std::vector<std::array<int,4>> gPracticeNotes;
std::vector<std::array<int,5>> gPracticeJudges;
std::vector<std::array<int,8>> gPracticeTimings;
using PracticeCounts = std::array<std::array<int,3>,6>; // per grade and the empty POOR: total, FAST, SLOW
PracticeCounts gPracticeCounts{}; // the last practice run's
HWND gResultNext{};
std::wstring gPracticePresetSection;
HWND gSettingsWindow{}, gSettingsStatus{}, gSettingsKeys{};
HWND gSettingsPreviewOverlay{};
HWND gFpsChoice{}, gSpeedChoice{}, gJudgementChoice{}, gNoteHeightChoice{}, gGrooveGaugeChoice{};
HWND gTimingHintChoice{};
HWND gAccuracyLimitChoice{},gSummaryAccuracyLimit{};
HWND gSummaryFps{}, gSummaryBga{}, gSummarySpeed{}, gSummaryJudgement{}, gSummaryScreenMode{}, gSummaryGauge{};
HWND gSoundBufferChoice{}, gAudioOutputModeChoice{};
HWND gBrowseBackgroundChoice{}, gBackgroundBlurSlider{}, gBackgroundBlurValue{};
HWND gBackgroundOpacitySlider{}, gBackgroundOpacityValue{}, gSongPreviewChoice{}, gPreviewVolumeSlider{}, gPreviewVolumeValue{};
HWND gEqualizerChoice{}, gEffectorChoice{}, gPitchChoice{};
PitchSettings gPitch, gPlayPitch; // as set, and as the current play was loaded with
HWND gCpuLimitSlider{}, gCpuLimitValue{}, gMemoryLimitSlider{}, gMemoryLimitValue{}, gGpuLimitSlider{}, gGpuLimitValue{}, gResourceUsageChoice{}, gCpuPerformanceChoice{};
HWND gComboTextYSlider{}, gComboTextYValue{}, gJudgementTextYSlider{}, gJudgementTextYValue{};
int gBrowseBackgroundMode{2}, gBackgroundBlur = 20, gBackgroundOpacity = 10, gPreviewVolume = 50, gSelectBgmVolume = 100;
int gCpuLimitPercent = 100, gMemoryLimitPercent = 100, gGpuLimitPercent = 100;
bool gSongPreviewEnabled{true};
bool gShowResourceUsage{};
bool gCpuPerformanceMode{};
int gDefaultThreadPriority = THREAD_PRIORITY_NORMAL;
std::wstring gCustomBackgroundName, gBrowseMediaKey, gBrowseAudioKey, gBrowseAudioError;
std::wstring gBrowseReplayLookup;
std::wstring gMemoryLimitError;
BrowseBackdrop gBrowseBackdrop;
#include "SelectionAudio.h"
SongPreview gSongPreview;
SelectionAudio gSelectionAudio;
std::chrono::steady_clock::time_point gBrowseSelectedAt{};
std::chrono::steady_clock::time_point gBrowseTextStartedAt = std::chrono::steady_clock::now();
std::wstring gBrowseTextKey;
bool gBrowseTextOverflow{};
struct BrowseDifficultyCarousel {
    std::wstring groupKey;
    double from{};
    double target{};
    std::chrono::steady_clock::time_point started{};
    bool animating{};

    double position(std::chrono::steady_clock::time_point now) const {
        if (!animating) return target;
        constexpr double durationSeconds = 0.160;
        const double t = std::clamp(std::chrono::duration<double>(now - started).count() / durationSeconds, 0.0, 1.0);
        const double eased = 1.0 - std::pow(1.0 - t, 3.0);
        return from + (target - from) * eased;
    }

    bool active(std::chrono::steady_clock::time_point now) {
        if (!animating) return false;
        if (now - started >= std::chrono::milliseconds(160)) {
            from = target;
            animating = false;
            return false;
        }
        return true;
    }
};
BrowseDifficultyCarousel gBrowseDifficultyCarousel;
bool gStartupSplash{};
int gStartupProgress{};
std::unique_ptr<Gdiplus::Bitmap> gStartupSplashImage;
constexpr std::array<int, 7> SOUND_BUFFER_OPTIONS{0, 32, 64, 128, 256, 512, 1024};
int gSoundBufferFrames = 256, gAudioOutputMode{}; // 0 shared, 1 exclusive, 2 ASIO
std::wstring gAsioDriver,gOutputEndpoint;
struct OutputChoice {int mode; std::wstring id,label;};
std::vector<OutputChoice> gOutputChoices;
void refreshOutputChoices(){
    gOutputChoices={{0,L"",L"WASAPI 공유 · Windows 기본"},{1,L"",L"WASAPI 독점 · Windows 기본"}};
    for(const auto& driver:AudioEngine::asioDrivers())
        gOutputChoices.push_back({2,driver,L"ASIO: "+driver});
    for(const auto& device:AudioEngine::endpoints()){
        gOutputChoices.push_back({0,device.id,L"공유 · "+device.name});
        gOutputChoices.push_back({1,device.id,L"독점 · "+device.name});
    }
}
const std::vector<OutputChoice>& outputChoices(){
    if(gOutputChoices.empty())refreshOutputChoices();
    return gOutputChoices;
}
bool gReopenOutput{},gRecoverShared{};
double gRecoveryPosition{};
void applyAudioOutputMode();
int audioOutputChoice();
HWND gJudgePosition{}, gJudgeValue{};
HWND gLaneTransparencySlider{}, gLaneTransparencyValue{};
HWND gBgaDarknessChoice{};
HWND gLaneCoverSlider{}, gLaneCoverValue{};
HWND gScreenModeChoice{};
HWND gResolutionChoice{};
std::wstring gMonitorDevice;
int gMonitorWidth{}, gMonitorHeight{};
int gResolutionWidth{}, gResolutionHeight{};
bool gResolutionConfigured{};
std::vector<DisplayResolution> gResolutionOptions;
HWND gGearChoice{}, gCompositionChoice{}, gDirectCompositionChoice{};
HWND gLr2AspectChoice{};
HWND gLr2UpscaleChoice{};
HWND gSubpixelChoice{}, gAntialiasChoice{}, gLowLatencyChoice{};
bool gNoteSubpixel = true, gNoteAntialias = true;
bool gReflexRequested = false;
bool gLatencyInputPump = false;
// Settings pages: 0 gameplay, 1 display, 2 audio, 3 song library, 4 quick settings, 5 skin, 6 input, 7 IR, then these.
// The older native settings keep their own seven pages; nativeSettingsCategory maps the rest onto them.
constexpr int customRandomSettingsCategory = 8; // a page of its own only in the native settings
constexpr int generalSettingsCategory = 9, graphicsSettingsCategory = 10, advancedSettingsCategory = 11, settingsCategoryCount = 12;
constexpr int nativeSettingsCategory(int category) {
    return category == 7 ? 4 : category == graphicsSettingsCategory ? 1 :
        category == generalSettingsCategory || category == advancedSettingsCategory ? 3 : category;
}
std::array<HWND, customRandomSettingsCategory + 1> gCategoryButtons{};
std::array<HWND, 4> gVolumeSliders{}, gVolumeValues{};
std::unordered_map<HWND, int> gSettingsControlCategory;
std::unordered_map<HWND, RECT> gSettingsControlRects;
HWND gSettingsBody{};
int gSettingsCategory{}, gCreatingSettingsCategory{};
std::array<int, 4> gVolumes{100, 100, 100, 100};
int gGearPosition = 1;
bool gSkinMirrorUi = false;
bool gCompositionEnabled{};
bool gDirectCompositionEnabled = true;
bool gLr2Stretch{};
using soluthm::skin::lr2::UpscaleFilter;
UpscaleFilter gLr2UpscaleFilter{};
constexpr std::array<const wchar_t*,4> lr2UpscaleLabels{
    L"기존 방식", L"Bicubic (쌍입방)", L"Nearest neighbor (최근접)", L"하이브리드 (SD · 실험적)"};
CompositionPresenter gCompositionPresenter;
#ifdef BMS_ENABLE_SKIN_BINDINGS
std::filesystem::path gLr2PlayFile;
std::filesystem::path gLr2Play5File; // 5KEY charts; gLr2PlayFile is for 7KEY.
std::filesystem::path gLr2Play14File,gLr2Play10File,gLr2Play9File;
std::filesystem::path gLr2Play24File; // a beatoraja 24KEY play skin (type 16); LR2 has none
std::filesystem::path gLr2Play4File,gLr2Play6File,gLr2Play8File; // BMZ's 4KEYS, 6KEYS and 8KEYS (types 22-24)
std::filesystem::path gLr2Play7BattleFile,gLr2Play5BattleFile; // DP option BATTLE; without one the 14/10KEY skin plays it.
std::filesystem::path gLr2DecideFile;
std::filesystem::path gLr2ResultFile;
std::filesystem::path gLr2CourseResultFile;
// A Beatoraja skin (.json/.luaskin) may sit in an LR2 slot (7KEY play, result) so the skin select screen can apply it.
// The LR2 runtime skips such a slot; SkinApplicationHost.inl applies it through the Beatoraja converter instead.
bool beatorajaSkinFile(const std::filesystem::path& file) {
    const auto ext=file.extension().wstring();
    return _wcsicmp(ext.c_str(),L".json")==0||_wcsicmp(ext.c_str(),L".luaskin")==0;
}
bool lr2SlotActive(const std::filesystem::path& file) {return !file.empty()&&!beatorajaSkinFile(file);}
// Key mode whose play slot decides the Beatoraja play skin: the last chart started, 7KEY before any.
bms::ChartMode gBeatorajaPlayMode=bms::ChartMode::SevenKey;
bool gBeatorajaPlayBattle{}; // That chart was started with BATTLE.
// Beatoraja play type of a chart (0 7KEY, 1 5KEY, 2 14KEY, 3 10KEY, 4 9KEY, 16 24KEY, BMZ 22 4KEY, 23 6KEY, 24 8KEY), -1 for others.
int beatorajaKeyMode(bms::ChartMode mode) {
    switch(mode){
    case bms::ChartMode::SevenKey:return 0;
    case bms::ChartMode::FiveKey:return 1;
    case bms::ChartMode::FourteenKey:return 2;
    case bms::ChartMode::TenKey:return 3;
    case bms::ChartMode::PopnNine:return 4;
    case bms::ChartMode::Keyboard24:return 16;
    case bms::ChartMode::FourKey:return 22;
    case bms::ChartMode::SixKey:return 23;
    case bms::ChartMode::EightKey:return 24;
    default:return -1;
    }
}
// Beatoraja per-key timer slot of an engine lane: side*10 + key (0 scratch, 1..9 keys), or 1..26 in 24KEY;
// beatorajaKeyTimer turns it into a timer id. -1 when the lane has no slot.
int beatorajaTimerSlot(int lane) {
    if(gBeatorajaPlayMode==bms::ChartMode::Keyboard24)return lane>=0&&lane<26?lane+1:-1;
    if(lane<0||lane>=16)return -1;
    if(gBeatorajaPlayMode==bms::ChartMode::PopnNine)return lane<9?lane+1:-1;
    if(const int keys=bms::smallModeKeys(gBeatorajaPlayMode))return lane<keys?lane+1:-1;
    return lane<8?lane:10+(lane-8);
}
// The timer of a slot, by the 1P base id (bomb 50, hold 70, key on 100, key off 120, HCN 250/270). The 24KEY keys
// from the tenth on have a range of their own (1010-1026 bomb, then 1210, 1410, 1610, 1810, 2010).
int beatorajaKeyTimer(int base,int slot) {
    if(gBeatorajaPlayMode!=bms::ChartMode::Keyboard24||slot<10)return base+slot;
    return slot+(base==50?1000:base==70?1200:base==100?1400:base==120?1600:base==250?1800:2000);
}
std::filesystem::path gLr2SkinSelectFile;
std::filesystem::path gLr2KeyConfigFile;
std::filesystem::path gLr2SoundSetFile;
std::filesystem::path gLr2SelectFile;
std::unique_ptr<soluthm::skin::lr2::PreviewScene> gLr2SelectScene;
std::unique_ptr<soluthm::skin::lr2::PreviewScene> gLr2DecideScene;
std::unique_ptr<soluthm::skin::lr2::PreviewScene> gLr2ResultScene;
std::chrono::steady_clock::time_point gLr2ResultStart;
std::chrono::steady_clock::time_point gLr2ResultExitStart;
constexpr UINT_PTR ID_LR2_RESULT_ANIMATION=0xB58A;
// LR2 select #FADEOUT: a chosen song waits while timer 2 fades the select screen out.
constexpr UINT_PTR ID_LR2_SELECT_FADE=0xB58B;
std::chrono::steady_clock::time_point gLr2SelectFadeAt;
int gLr2SelectFadeIndex=-1;
bool gLr2SelectFadePractice{},gLr2SelectFadeAutoplay{},gLr2SelectFadeFinishing{};
std::shared_ptr<const bms::ReplayData> gLr2SelectFadeReplay;
extern bool gLr2SelectActive;
void loadLr2Result();
bool lr2DecideShowing();
std::array<std::wstring,soluthm::skin::lr2::screenTypeCount> gLr2RuntimeErrors; // by screen type
// The LR2 picture that fills the gap while the GPU output is rebuilt between LR2 screens.
soluthm::Lr2FrameHold gLr2FrameHold;
struct Lr2SceneLoad {
    std::unique_ptr<soluthm::skin::lr2::PreviewScene> scene;
    std::vector<soluthm::skin::lr2::Diagnostic> diagnostics;
    std::wstring_view failure;
};
Lr2SceneLoad inspectLr2Scene(const std::filesystem::path& path,const soluthm::skin::lr2::Options& options,
    const soluthm::skin::lr2::ScreenData* data=nullptr,unsigned width=0,unsigned height=0) {
    using namespace soluthm::skin::lr2;
    try {
        auto result=parse(path,options);
        if(!result)return {{},std::move(result.diagnostics),L"스킨 파싱 실패"};
        if(width&&height) {
            result.document->header.width=width;
            result.document->header.height=height;
        }
        auto scene=std::make_unique<PreviewScene>();
        scene->setStretch(gLr2Stretch);
        if(!scene->load(*result.document,result.diagnostics,playLaneCount(static_cast<int>(options.screen))>0,data))
            return {{},std::move(result.diagnostics),L"화면 구성 실패"};
        return {std::move(scene),std::move(result.diagnostics),{}};
    } catch(const std::exception&) {
        return {{},{},L"스킨 로드 예외"};
    }
}
void reportLr2Failure(soluthm::skin::lr2::ScreenType screen,const std::filesystem::path& path,
                      std::wstring_view stage,const std::vector<soluthm::skin::lr2::Diagnostic>& diagnostics={}) {
    auto message=path.wstring()+L" · "+std::wstring(stage);
    for(const auto& diagnostic:diagnostics) {
        if(!diagnostic.error&&!diagnostic.message.starts_with("INCLUDE skipped"))continue;
        message+=L" · "+diagnostic.source.wstring()+L":"+std::to_wstring(diagnostic.line)+L" "+
            std::filesystem::path(std::u8string(diagnostic.message.begin(),diagnostic.message.end())).wstring();
        break;
    }
    auto& previous=gLr2RuntimeErrors[static_cast<std::size_t>(screen)];
    if(previous==message)return;
    previous=message;
    OutputDebugStringW((message+L"\n").c_str());
}
void logSkinWarning(const std::wstring& text); // SkinApplicationHost.inl
// Pictures a skin lost while loading, and why a screen did not load, go to skin-render.log: a missing sheet
// otherwise only shows as an empty screen.
void logLr2LoadProblems(const std::vector<soluthm::skin::lr2::Diagnostic>& diagnostics) {
    for(const auto& diagnostic:diagnostics) {
        if(!diagnostic.error&&!diagnostic.message.starts_with("IMAGE "))continue;
        logSkinWarning(L"lr2: "+(diagnostic.source.empty()?std::wstring{}:diagnostic.source.wstring()+L":"+
            std::to_wstring(diagnostic.line)+L" ")+
            std::filesystem::path(std::u8string(diagnostic.message.begin(),diagnostic.message.end())).wstring());
    }
}
soluthm::skin::lr2::SkinChoices lr2SkinChoices(const std::filesystem::path& skin);
bool gLr2CommandLine{};      // LR2 skins came from the command line: this run only, not saved.
bool gLr2SelectAttempted{};  // Cleared when the select skin or its options change.
bool gLr2SkinsScanned{};
bool gLr2SelectGpuFailed{};
unsigned gLr2PlayWidth{},gLr2PlayHeight{};
std::unique_ptr<soluthm::skin::lr2::PreviewScene> gLr2PlayScene;
struct Lr2PlayState {
    // Indexed by Soluthm lane.
    std::array<double,bms::maxLanes> keyOn{},keyOff{},bomb{};
    std::array<int,5> counts{};
    std::vector<double> measurePositions;
    std::vector<float> visibleMeasures;
    // What the chart fixes for the whole play; a restart begins its frame from this again.
    soluthm::skin::lr2::PlayFrame frame,chartFrame;
    // The play skin's #FLIPRESULT, for the result screen that follows.
    bool flipResult{};
    double judgeAt=-1, start{}, gaugeUpAt=-1, gaugeFullAt=-1, previousGauge=-1, fullComboAt=-1;
    // The 2P side of a double play skin; judgeSide is the side of the lane being judged.
    double judgeAt2P=-1;
    int judge2P=-1,judgeSide{},type{};
    std::array<double,2> sideFullComboAt{-1,-1}; // Battle skins: each side's own full combo.
    // FAST/SLOW of each side's latest judgement (0 neither, 1 early, 2 late) and how often each happened.
    std::array<int,2> fastSlow{};
    int fastCount{},slowCount{};
    double minBpm{},maxBpm{};
    // The gauge and EX score at even intervals over the song, for the result screen's charts.
    std::array<float,256> gaugeHistory{},scoreHistory{};
    std::size_t gaugeSamples{};
    // Set once the play is over and the skin's own ending (fail shutters or fade) is running.
    std::chrono::steady_clock::time_point endingAt{};
    int endingMilliseconds{};
    bool endingFailed{};
    // Pause QUIT: the ending's clock starts on the first frame drawn after the menu closes, so a slow
    // first frame cannot use up the fail animation.
    bool endingClockPending{};
    int judge=-1,noteCount{};
    bool hasLongNotes{},scoreGraph=true,bgaExtended{};
    // The best EX score before this play, which is also the target score (LR2's MY BEST target).
    std::optional<int> bestExScore;
    // Turntable rotation in degrees for 1P and 2P, and the playhead it was last advanced at.
    std::array<float,2> turntableAngle{};
    double turntableAt=-1;
    // Before the song the scene is shown while the chart loads (LR2's LOADSTART/LOADEND/PLAYSTART).
    // leadInStart is when it first appeared, loadedAt the scene milliseconds at which loading ended.
    // sceneLead and readyLead carry timer 0 and READY (40) into the song: they are its scene and
    // READY milliseconds at the moment the song started.
    std::chrono::steady_clock::time_point leadInStart{};
    double loadedAt=-1, sceneLead{}, readyLead{};
    // Playhead seconds at which the last note (a long note's tail included) was judged, or -1.
    double allJudgedAt=-1;
    bool leadInFailed{};
    soluthm::skin::lr2::PlayLeadInTimes leadInTimes;
    double leadInAge() const {
        return leadInStart==std::chrono::steady_clock::time_point{}?-1.:
            std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-leadInStart).count();
    }
    void resetLeadIn() {leadInStart={};loadedAt=-1;sceneLead=readyLead=0;leadInFailed=false;}
    void resetTimers(double time) {
        keyOn.fill(-1);keyOff.fill(-1);bomb.fill(-1);counts.fill(0);
        judge=judge2P=-1;judgeSide=0;fastSlow={};fastCount=slowCount=0;judgeAt=judgeAt2P=gaugeUpAt=gaugeFullAt=previousGauge=fullComboAt=-1;start=time;
        sideFullComboAt={-1,-1};
        gaugeSamples=0;endingAt={};endingMilliseconds=0;endingFailed=endingClockPending=false;
        // A restart begins at the song itself: timers 0, 40 and 41 start together again.
        sceneLead=readyLead=0;
        allJudgedAt=-1;
        frame=chartFrame;visibleMeasures.clear();
    }
    Lr2PlayState() {resetTimers(0);}
} gLr2Play;
bool lr2PlayEnding();
bool gLr2GpuFailed{};
#endif
SystemResources gSystemResources;
bool gSongInfoVisible{};std::wstring gSongInfoText;
#ifdef BMS_ENABLE_SKIN_BINDINGS
soluthm::skin::SkinDataProvider gSongInformationData;
#endif
bool gGpuFrame{}, gGpuNotePass{}, gGpuUnavailable{};
// SOLUTHM_GPU_NOTES=1 (A/B runs): the built-in gear's notes are GPU sprites, and the part of the gear
// column above the key beams is uploaded only when what is painted there changes.
bool gGpuNotes{}, gNearestNotes{};
std::array<int, 3> gGearBandCuts{}; // rows that split the gear column into kept bands; all zero for none
std::array<int64_t, 3> gGearStaticKey{};
std::optional<CompositionPresenter::RegionStamp> gGearBandStamp; // what every band shares, when split this frame
GpuSubmitLimiter gGpuSubmitLimiter;
HMONITOR gGpuLimitMonitor{}; // the monitor whose rate gGpuLimitMonitorHz holds
int gGpuLimitMonitorHz{};
std::thread gLoadWorker;
std::atomic_bool gLoadCancelled{};
bool gLoading{};
struct LoadResult {
    std::vector<bms::Chart> charts; bms::Chart chart; std::wstring error;
    std::vector<std::filesystem::path> libraryFolders;
    std::vector<std::filesystem::path> skippedFiles;
    std::vector<std::wstring> importWarnings;
    std::filesystem::path folder;
    size_t copiedFiles{}, unchangedFiles{};
    double scanSeconds{};
    int index = -1; bool playback{},cachedIndex{};
};
LoadResult gLoadResult;
int gScreenMode{}, gAppliedScreenMode{}, gSettingsScroll{};
constexpr int SETTINGS_CONTENT_HEIGHT = 1570;
WINDOWPLACEMENT gWindowedPlacement{sizeof(WINDOWPLACEMENT)};
std::wstring gFullscreenDevice;
int gBgaBrightness = 50;
bms::BgaOutputMode gBgaOutputMode = bms::BgaOutputMode::ChartBga;
BgaKeyCounter gBgaKeyCounter;
bool gBgaKeyCountRetain{};
std::filesystem::path gUniversalBgaFile;
bool gUniversalBgaAvailable{};
int gBgaVideoScalePercent = 100;
int gBgaSharpening{};
int gBgaVideoFps{};
bool gBgaAutoOnly{}; // LR2 button 72's AUTOPLAY ONLY: a play shows the BGA only when it is an autoplay
int bgaShownBrightness() { return gBgaAutoOnly && !gAutoplay ? 0 : gBgaBrightness; }
bms::PlayBgaOutput playBgaOutput(bool practice) { return bms::resolvePlayBgaOutput(gBgaOutputMode, practice, gUniversalBgaAvailable); }
bms::PlayBgaOutput playBgaOutput() { return playBgaOutput(gPractice.enabled); }
void refreshUniversalBgaAvailability() {
    std::error_code error;
    gUniversalBgaAvailable = UniversalBgaOutput::supports(gUniversalBgaFile) && std::filesystem::is_regular_file(gUniversalBgaFile, error);
}
std::array<HWND, 8> gColorChoices{};
std::array<HWND, 7> gSeparatorButtons{};
std::array<bool, 7> gLaneSeparators{ true, false, false, false, false, false, false };
KeyBeams gKeyBeams;
ScratchDisc gScratchDisc;
TurntableImage gFastHintImage,gSlowHintImage;
// gTimingHintScratch / gTimingHintKeys: BMZ FAST / SLOW SEPARATION
// BMZ BPM CHANGE PREVIEW: follows the playhead over the chart's tempo events; the change the timer was started for.
bms::BpmChangeCursor gBmzBpmPreview;std::size_t gBmzBpmPreviewShown=SIZE_MAX;
int gTimingHint=0,gTimingHintScratch=0,gTimingHintKeys=0;double gTimingHintX=0,gTimingHintY=0,gTimingHintScale=1;
HFONT gGaugeModeFont{};
int gTargetFps = 240;
int gJudgeLineOffset{};
int gComboTextYOffset{}, gJudgementTextYOffset=0;
int gLaneTransparency = 34;
int gBgaDarkness = 50;
int gLaneCoverPercent{};
int gLaneHiddenPercent{}; // LR2 HIDDEN: covers the lanes from the judge line upward (0 off)
int gAuthoredCoverPercent{};
PlayFeedback gFeedback;
TextPopAnimation gComboPop, gJudgementPop;
TextRasterCache gTextRaster, gHudTextRaster, gHudMaskRaster;
EmbeddedHudFont gEmbeddedHudFont;
TextRasterCache gResourceTextRaster;
GrooveGauge gGrooveGauge;
bool gGaugeCompatibilityTest = false;
bool gResultGaugeCleared = true, gManualAvailable = false;
bool gResultGaugeFailed{};
// Set when the player picks QUIT in the pause menu: the play then ends as a failure.
bool gPlayAbandoned{};
// The controls (ControlHost.inl).
bms::input::LogicalInput gControls;
// The window lost focus while a play was loading or counting down: the song waits for it to come back.
bool gStartAwaitsFocus{};
std::int64_t gStartNotBefore{}; // controlNow() time before which a prepared song does not start
// What "retry with the same arrangement" carries into the next load.
struct PlayRetry { std::uint64_t controlSeed{}, optionSeed{}, laneSeed{}; int laneOption{}, laneOption2P{}, dpOption{};
    std::shared_ptr<const bms::adaptive::Plan> adaptive; };
std::optional<PlayRetry> gPendingRetry, gRetry;
// ADAPTIVE RANDOM (AdaptiveHost.inl): the settings, the lanes of the play on screen (null for a play without the
// option), and its replay, held until the player keeps it from the result screen.
bms::adaptive::Settings gAdaptiveSettings;
std::shared_ptr<const bms::adaptive::Plan> gAdaptivePlan;
std::optional<bms::ReplayData> gAdaptiveReplay;
std::int64_t controlNow();
bool playStartAllowed();
void releaseControls();
void savePlayAdjustments();
void stopPlay();
int takeRetryRequest(bool eligible);
void retryPlay(bool sameArrangement);
std::array<int, 8> gLaneColors{ 4, 7, 2, 7, 2, 7, 2, 7 };
constexpr std::array<int, 2> noteColors(int lane) {
    return lane == 0 ? std::array{3, 4} : std::array{7, 2};
}
FramePacer gFramePacer;
bool gOutputWakeReady{};
HFONT gFont{}, gSmallFont{}, gHudBoldFont{}, gListFont{}, gListSelectedFont{}, gListLevelFont{}, gListSelectedLevelFont{};
HFONT gBrowseTitleFont{}, gBrowseLevelFont{}, gBrowseMetadataFont{}, gBrowseRankFont{};
HFONT gBrowseSongTitleFont{}, gBrowseSongInfoFont{};
HFONT gComboFont{}, gJudgementFont{};
// Scaled copies of gFont/gSmallFont for gameplay drawing; the originals stay fixed for native controls.
HFONT gPlayFont{}, gPlaySmallFont{};
HFONT gResultRankFont{}, gResultScoreFont{};
HFONT gResultTitleFont{}, gResultDetailsFont{}, gResultNextFont{};
HBRUSH gControlBrush{};
HDC gBackBufferDc{};
HBITMAP gBackBufferBitmap{};
HGDIOBJ gBackBufferOriginalBitmap{};
void* gBackBufferPixels{};
int gBackBufferWidth{}, gBackBufferHeight{};
HDC gSettingsPreviewDc{};
HBITMAP gSettingsPreviewBitmap{};
HGDIOBJ gSettingsPreviewOriginalBitmap{};
void* gSettingsPreviewPixels{};
int gSettingsPreviewWidth{}, gSettingsPreviewHeight{};
bool gSettingsPreviewShowing{};
HDC gResultBackdropDc{};
HBITMAP gResultBackdropBitmap{};
HGDIOBJ gResultBackdropOriginalBitmap{};
void* gResultBackdropPixels{};
int gResultBackdropWidth{}, gResultBackdropHeight{};
bool gResultBackdropValid{};
HDC gBgaBackplateDc{};
HBITMAP gBgaBackplateBitmap{};
HGDIOBJ gBgaBackplateOriginalBitmap{};
void* gBgaBackplatePixels{};
std::shared_ptr<const uint32_t> gDirectBgaFrame, gDirectBgaOverlay;
std::shared_ptr<const BgaSourceImage> gDirectBgaSource; // GPU-scaled still (SOLUTHM_BGA_GPU_SCALE)
nv12::View gDirectBgaVideo; // NV12 video backdrop (SOLUTHM_VIDEO_NV12)
nv12::View nv12ViewOf(const std::shared_ptr<const AsyncVideoBga::Frame>& frame) {
    nv12::View view;
    if (!frame || !frame->plane) return view;
    view.width = frame->sourceWidth; view.height = frame->sourceHeight; view.matrix = frame->nv12Matrix;
    view.fullRange = frame->nv12FullRange; view.plane = frame->plane; view.fallbackOwner = frame;
    view.complete = [](const void* owner) { return static_cast<const AsyncVideoBga::Frame*>(owner)->cpuPixels(); };
    return view;
}
int gBgaBackplateWidth{}, gBgaBackplateHeight{};
bool gBgaBackplateDirty{ true };
bool gBgaBackplateMissState{};
int gBgaBackplateFieldX{}, gBgaBackplateLaneWidth{}, gBgaBackplateTop{}, gBgaBackplateJudgeY{};
int gBgaBackplateScratchWidth{};
int gBgaBackplateDarkness = -1, gBgaBackplateTransparency = -1;
int gBgaBackplateBrightness = -1;
std::unordered_map<COLORREF, HBRUSH> gBrushCache;
AsyncBgaRaster gBgaRaster;
UniversalBgaOutput gUniversalBga;
bms::WebcamBgaOutput gWebcamBga;
AsyncVideoBga gVideoBga;
BgaVideoLayers gBgaVideos;
double gPoorBgaStart=-1;
BgaSwitchState gBgaSwitch;
bms::ForcedOptions gChartOptions;
uint64_t gBgaBackplateVideoGeneration{};
std::array<std::wstring, 4> gBgaActiveImages;
std::array<std::wstring, 4> gBgaBackplateImages;
size_t gBgaEventIndex{};
double gBgaVideoStartSeconds{};
double gMissBgaUntil{};
ULONG_PTR gGdiPlusToken{};
std::vector<bms::Chart> gCharts;
bms::ui::SongSelectionModel gSongSelection;
bms::ui::RmlSongListRenderer gRmlSongList;
bms::ui::RmlSettingsHost gRmlSettingsHost;
bms::ui::RmlSettingsHost gRmlSettingsPage;
bool gRmlSettingsPageEnabled = bms::ui::RmlSettingsHost::available();
bool gRmlSettingsPageActive{}, gRmlSettingsPageFailed{}, gNativeSettingsFallback{};
std::filesystem::path gRmlSettingsAssetRoot;
using Lr2ChartSummary = bms::ChartSummary;
// UI-thread cache keyed by the current library's chart indices.
std::unordered_map<size_t, Lr2ChartSummary> gLr2ChartSummaries;
int gLnChoice{}, gLampFilter = -1;
std::filesystem::path gOriginalRecords;
std::filesystem::path gSettingsFile;
bms::ui::CustomRandomFilters gCustomRandom;
constexpr wchar_t customRandomName[] = L"Custom Random";
std::wstring gCustomRandomTitle = customRandomName;
int gGreenTarget{};
double gEffectiveSpeed=1;
bool gNoMine{},gLegacy{},gNormalizePlay{},gNormalizePreview{};
// beatoraja / BMZ ASSIST and EXTRA MODE options ([PlayTools], ExtraModes.h): EXPAND JUDGE, JUDGE AREA, EX NOTE
// depth (0-3) and EX LONG NOTE (bms::ExtraLongNote). gPlayExtraAssist: this play uses one that is not a record.
bool gExpandJudge{},gJudgeArea{},gPlayExtraAssist{};
bool gPlayArtworkStale=true; // the play skin's stage file / BACKBMP need reading for this play
int gExtraNoteDepth{},gExtraLongNote{};
std::wstring gTrainer,gArrangement,gOnlineTarget;
bms::SongQuery gQuery;
// Saved library filters ([Filters] name=query): ROOT folder rows below FAVORITE and IGNORE. gFilterFolder is
// the one open (-1 none); its query is parsed once on entry, not per list rebuild.
constexpr int filterFolderBase = -6000100, filterFolderLimit = 64;
std::vector<std::pair<std::wstring,std::wstring>> gFilterFolders;
int gFilterFolder = -1;
bms::SongQuery gFilterQuery;
bool isFilterFolderId(int id) { return id<=filterFolderBase && id>filterFolderBase-filterFolderLimit; }
std::filesystem::path gDirectSong;
bool gDirectAuto{};
std::vector<std::filesystem::path> gContinuous;
std::wstring toolSetting(const wchar_t* key,const wchar_t* section=L"PlayTools"){
    wchar_t value[256]{};
    GetPrivateProfileStringW(section,key,L"",value,256,gSettingsFile.c_str());
    return value;
}
std::wstring ruleSuffix() {
    std::wstring s=gLnChoice ? L"-v2-lr2-ln"+std::to_wstring(gLnChoice) : L"";
    if(gNoMine)s+=L"-nomine";
    if(gLegacy)s+=L"-legacy";
    if(!gTrainer.empty())s+=L"-trainer-"+gTrainer;
    return s;
}
int gScoreSource{};
PlayRecordStore gImported;
PlayRecordStore gPlayRecordStore;
// Aliases kept so host code and the tests that include Main.cpp see the same names.
std::unordered_map<std::wstring, PlayRecord>& gPlayRecords = gPlayRecordStore.records;
std::filesystem::path& gPlayRecordsFile = gPlayRecordStore.file;
std::vector<std::wstring> gChartRecordKeys;
std::filesystem::path gCurrentFolder;

constexpr UINT_PTR ID_PAUSE_PRESENT_RETRY = 0xB502;
constexpr UINT_PTR ID_BENCHMARK_NEXT = 0xB50F;
constexpr auto songListRepeatInitialDelay = std::chrono::milliseconds(300);
constexpr auto songListRepeatInterval = std::chrono::milliseconds(50);
// A held key's slide lasts this much longer than the wait for the next repeat, so that repeat retargets a
// list that is still moving (OpenLR2 takes its next step 20 ms early) instead of one that stopped for it.
constexpr auto songListRepeatLead = std::chrono::milliseconds(20);
constexpr auto songListPointerSlide = std::chrono::milliseconds(120);
constexpr int songListFallbackRowHeight = 58;
struct SongListScroll {
    using Clock = std::chrono::steady_clock;
    double position{}, target{}, startPosition{};
    Clock::time_point started{}, ends{};
    bool animating{};

    void snap(double value) {
        position = target = startPosition = value;
        animating = false;
    }
    double positionAt(Clock::time_point now) const {
        if (!animating) return position;
        const double elapsed = std::chrono::duration<double>(now - started).count();
        const double duration = std::chrono::duration<double>(ends - started).count();
        return std::lerp(startPosition, target, std::clamp(elapsed / duration, 0.0, 1.0));
    }
    void advance(Clock::time_point now) {
        if (!animating) return;
        if (now >= ends) snap(target);
        else position = positionAt(now);
    }
    void retarget(double next, Clock::time_point now, std::chrono::milliseconds duration) {
        if (duration.count() <= 0) { snap(next); return; }
        if (next == target) return;
        advance(now);
        if (position == next) { snap(next); return; }
        startPosition = position;
        target = next;
        started = now;
        ends = now + duration;
        animating = true;
    }
    void rebaseCycles(int rowCount) {
        if (rowCount <= 0 || !std::isfinite(position) || !std::isfinite(target)) return;
        const double cycleOffset = std::floor(position / static_cast<double>(rowCount)) * rowCount;
        if (cycleOffset == 0.0) return;
        position -= cycleOffset;
        target -= cycleOffset;
        startPosition -= cycleOffset;
    }
};
SongListScroll gSongListScroll;
UINT gSongListHeldKey{};
std::chrono::steady_clock::time_point gSongListNextRepeat{};
int gSongListWheelRemainder{};
constexpr std::int64_t songListInvalidRenderWindow = std::numeric_limits<std::int64_t>::min();
std::int64_t gSongListRenderWindowStart{songListInvalidRenderWindow};
int gSongListRenderWindowSize{};
void clearSongListHeldKey();
AudioEngine gAudio;
// A key sound of the play; the ghost's steps make none.
void playKeySound(const std::wstring& sampleId) { if (!gGhostPass) gAudio.trigger(sampleId); }
bool gPlaying = false;
bool gPaused{};
bool gShowingResult = false;
ResultFade gResultFade;
std::optional<bms::ir::Score> gIrResult;
bool gIrResultSubmitted{};
bool gRestartForProfile{}; // Settings > Player switched profiles: start again once closed
void irAutoSubmitResult(bool cleared, bool improved); // InternetRankingHost.inl
std::wstring gIrSessionToken;
// InternetRankingHost.inl: the ranking skins show for the chart on screen (never null).
std::shared_ptr<const soluthm::skin::IrRankingView> irSkinView();
bool irSigningIn();
void irSkinInvalidate();
bool openInternetRanking();
// beatoraja's ranking request timers: begun (172), answered (173) and failed (174). On a result they mean
// that the score was sent, so reading the ranking alone starts none of them.
template<class Skin> void irSkinTimers(Skin& skin) {
    using soluthm::skin::IrStatus;
    const auto status=gShowingResult?IrStatus::None:irSkinView()->status;
    const bool sent=gShowingResult&&gIrResultSubmitted;
    skin.setBeatorajaTimer(172,sent||status==IrStatus::Loading);
    skin.setBeatorajaTimer(173,sent||status==IrStatus::Loaded);
    skin.setBeatorajaTimer(174,status==IrStatus::Failed);
}
constexpr UINT_PTR ID_RESULT_FADE = 0xB503;
std::vector<uint32_t> gResultFadePixels;
int gResultFadeWidth{}, gResultFadeHeight{};

void resetResultFade() {
    gResultFade.reset();
    std::vector<uint32_t>().swap(gResultFadePixels);
    if (gWindow) KillTimer(gWindow, ID_RESULT_FADE);
}

// Fail ending (LR2 / beatoraja): an empty gauge or QUIT stops the song, freezes the picture at the
// last heard time and plays playstop; the result's clear/fail sound waits until playstop has finished.
constexpr UINT_PTR ID_RESULT_SOUND = 0xB511;
constexpr UINT_PTR ID_RECORD_SCREENSHOT_TIMER = 0xB512;
constexpr UINT_PTR ID_PROFILER_AUTOMATIC = 0xB513;
std::uint64_t gRecordScreenshotGeneration{};
bool gFailureEndingStarted{};
double gFailureEndingPlayhead{};
double gPlayStopSeconds{};
std::chrono::steady_clock::time_point gPlayStopStartedAt{};
bms::SystemSound gPendingResultSound{bms::SystemSound::Count};
void resetFailureEnding() {
    gFailureEndingStarted = false;
    gPlayStopSeconds = 0;
    gPendingResultSound = bms::SystemSound::Count;
    if (gWindow) KillTimer(gWindow, ID_RESULT_SOUND);
}

void syncNativeResultNext() {
    if(!IsWindow(gResultNext))return;
    bool visible=gShowingResult&&!gResultFade.active();
#ifdef BMS_ENABLE_SKIN_BINDINGS
    visible=visible&&!gLr2ResultScene;
#endif
    // A beatoraja result skin draws its own buttons.
    visible=visible&&!beatorajaResultSkinActive();
    if(visible)SetWindowPos(gResultNext,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);
    else ShowWindow(gResultNext,SW_HIDE);
}

void drawResultFade(HDC dc,ResultFade::Clock::time_point now=ResultFade::Clock::now()) {
    if (!gResultFade.active()) return;
    // The usual outgoing frame: the captured picture, dimmed straight into the back buffer.
    if (gResultFade.outgoing(now) && dc == gBackBufferDc && gBackBufferPixels && !gResultFadePixels.empty() &&
        gResultFadeWidth == gBackBufferWidth && gResultFadeHeight == gBackBufferHeight) {
        GdiFlush();
        const uint32_t left = 255u - gResultFade.alpha(now), scale = left + (left >> 7); // 0-256
        std::transform(gResultFadePixels.begin(), gResultFadePixels.end(), static_cast<uint32_t*>(gBackBufferPixels), [scale](uint32_t pixel) {
            return ((((pixel & 0xff00ffu) * scale + 0x800080u) >> 8) & 0xff00ffu) | ((((pixel & 0xff00u) * scale + 0x8000u) >> 8) & 0xff00u) | 0xff000000u;
        });
        return;
    }
    RECT client{}; GetClientRect(gWindow, &client);
    if (gResultFade.outgoing(now)) {
        if (!gResultFadePixels.empty()) {
            BITMAPINFO info{}; info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = gResultFadeWidth; info.bmiHeader.biHeight = -gResultFadeHeight;
            info.bmiHeader.biPlanes = 1; info.bmiHeader.biBitCount = 32; info.bmiHeader.biCompression = BI_RGB;
            StretchDIBits(dc, 0, 0, client.right, client.bottom, 0, 0, gResultFadeWidth, gResultFadeHeight,
                gResultFadePixels.data(), &info, DIB_RGB_COLORS, SRCCOPY);
        } else FillRect(dc, &client, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    }
    Gdiplus::Graphics graphics(dc);
    Gdiplus::SolidBrush overlay(Gdiplus::Color(gResultFade.alpha(now), 0, 0, 0));
    graphics.FillRectangle(&overlay, 0, 0, client.right, client.bottom);
}

ResultScore gResultScore;
// A battle skin's two panels, and the side (0 = lanes 0-7) of the lane being judged.
BattleTally gBattleTally;
int gJudgedSide{};
int gJudgedLane{};
bms::PlayAnalysis* gPlayAnalysis{}; // set only while a history replay is worked out (PlayAnalysisHost.inl)
bool gCapturingBindings = false;
bool gCaptureAwaitRelease = false;
bool gTimerResolutionRequested = false;
int gActiveChartIndex = -1;
double gPlayhead = 0;
// Practice, benchmark, gauge diagnostics and autoplay share one rule for what is not a record.
bms::PlayRecordExclusions playRecordExclusions() {
    return {gPractice.enabled, gNoInputBenchmark, gGaugeCompatibilityTest, gAutoplay, replaying(), gCourse.active(), gPlayAutoScratch || gPlayBpmGuideAssist || gPlayExtraAssist || bms::dpOptionBattle(gPlayDpOption) || gGhost != nullptr || gIrBattleEx.has_value(), gPlayPitch.speed() != 1.0, gAdaptivePlan != nullptr};
}
bool playSavesRecord() { return bms::playSavesRecord(playRecordExclusions()); }
// True when the game, not the player, presses this lane: every lane under autoplay, the scratch lanes under auto scratch
// and the checked keys under lane auto play.
bool autoPlayedLane(int lane) {
    if (gAutoplay) return true;
    if (!gPlayAutoScratch || lane < 0 || gActiveChartIndex < 0 || gActiveChartIndex >= static_cast<int>(gCharts.size())) return false;
    const auto& chart = gCharts[static_cast<size_t>(gActiveChartIndex)];
    if (lane < bms::maxLanes && (gPlayAutoLanes >> lane & 1)) return true;
    return bms::isScratchLane(chart, lane) && (lane == bms::laneOptionScratch(chart, 1) ? gPlayAutoScratch2P : gPlayAutoScratch1P);
}
// Sets which lanes this play gives to the game: at the start by the listed chart, then by the arranged one (BATTLE
// adds the 2P keys, and a library row may hold metadata only).
void setPlayAutoLanes(const bms::Chart& chart) {
    const bool allowed = !gAutoplay && !gReplay && !gNoInputBenchmark && !gCourse.running();
    gPlayAutoLanes = allowed ? bms::autoPlayKeyLanes(chart, gAutoLanes, gAutoLanes2P) : 0;
    gPlayAutoScratch = gPlayAutoScratch1P || gPlayAutoScratch2P || gPlayAutoLanes != 0;
}
// The autoplay schedule for the chart being played, from where the play starts (or only the lanes the game plays).
void resetAutoPlay() {
    if (!(gAutoplay || gPlayAutoScratch) || gActiveChartIndex < 0 || gActiveChartIndex >= static_cast<int>(gCharts.size())) { gAutoPlayCursor.clear(); return; }
    const auto& chart = gCharts[static_cast<size_t>(gActiveChartIndex)];
    auto events = bms::buildAutoPlayEvents(chart);
    if (!gAutoplay) std::erase_if(events, [&](const bms::AutoPlayEvent& event) { return !autoPlayedLane(event.lane); });
    gAutoPlayCursor.reset(std::move(events), gPractice.enabled ? gPractice.startSeconds : 0);
}
// Replays are kept in a folder beside the play records.
bms::ReplayStore& replayStore() {
    gReplayStore.setDirectory(gPlayRecordsFile.empty() ? std::filesystem::path{} : gPlayRecordsFile.parent_path() / (L"replays" + ruleSuffix()));
    return gReplayStore;
}
void resetLaneJudge();
// A play or restart begins: record it if it will be saved, or rewind the replay being watched.
void resetReplaySession() {
    gManualAvailable=false;
    gAdaptiveReplay.reset();
    gReplayRecorder.reset(playSavesRecord() || bms::playKeepsAdaptiveReplay(playRecordExclusions()));
    gReplayLights={};
    gReplayCursor.reset(gReplay);
    gReplayClock.reset();
    resetLaneJudge(); // after the recorder: the offsets go into the replay first
}
bms::PlaybackLoadState gPlaybackLoad;
PlaybackLoadJob gPlaybackJob;
#include "SongIntroOverlay.h"
SongIntroOverlay gSongIntro;int gIntroEnabled=1;
#include "PlayPreview.h"
PlayPreview gPlayPreview;
int gPreviewStartMode{};
bool gReadyBpmBeep = false, gRecordScreenshot = true;
int gStartWaitEnabled=1; // 3 second wait between "ready" and the song (LR2 play skins use their own timeline)
std::chrono::steady_clock::time_point gPlaybackLoadStarted{};
std::chrono::steady_clock::time_point gTitleFadeOutStarted{};
constexpr auto titleFadeDuration = std::chrono::milliseconds(250);
double gNoteSpeed = 1.0;
bms::HiSpeedFix gHiSpeedFix{bms::HiSpeedFix::Off};
SelectFrameClock gSelectFrameClock;
SelectFrameClock::Clock::time_point gLastSelectActivity{};
bool gSelectPowerSaving{};
soluthm::TopMenuBarMode gTopMenuBarMode{soluthm::TopMenuBarMode::AutoHide};
bool gDiscordPresenceEnabled{};
bool gTopMenuBarRevealed{}; // an auto-hidden bar the pointer has called up
int gSelectPowerDelay = SelectFrameClock::defaultPowerSavingDelay;
int gSelectPowerFps = SelectFrameClock::defaultPowerSavingFps;
// Hi-speed of the play: the practice override or the setting, times the HI-SPEED FIX scale of the chart.
double playHiSpeedScale(const bms::Chart& chart) {
    static const bms::Chart* cached{};static std::size_t cachedNotes{};static bms::HiSpeedFix cachedFix{};static double scale=1;
    if(cached!=&chart||cachedNotes!=chart.notes.size()||cachedFix!=gHiSpeedFix){
        cached=&chart;cachedNotes=chart.notes.size();cachedFix=gHiSpeedFix;scale=bms::hiSpeedFixScale(chart,gHiSpeedFix);
    }
    return scale;
}
// FLOATING's scroll rate for the play on screen; it restarts with another chart or HI-SPEED FIX.
bms::FloatingScrollRate gFloatingRate;
const bms::Chart* gFloatingRateChart{};
bms::HiSpeedFix gFloatingRateFix{};
double playScrollPosition(const bms::Chart& chart,double seconds){return bms::fixedScrollPosition(chart,seconds,gHiSpeedFix);}
double playScrollPixelsPerSecond(const bms::Chart& chart, int height) {
    // Scale the FHD rate by window height so the transit time also matches on 4:3 and 5:4 displays.
    const double hiSpeed = gChartOptions.hiSpeed > 0 ? gChartOptions.hiSpeed : gNoteSpeed;
    const double speed = gHiSpeedFix == bms::HiSpeedFix::Constant ? 1.0 : bms::speedAt(chart, gPlayhead);
    return 270.0 * bms::ui::scrollScale(height) * hiSpeed * playHiSpeedScale(chart) * speed;
}
// Test: the note height is fixed to the NoteGroup sheet cell height (36px); it is no longer a setting.
constexpr int kFixedNoteHeight = 36;
int gNoteHeight = kFixedNoteHeight;
JudgementProfile gJudgementProfile = JudgementProfile::Normal;
GrooveGaugeMode gGrooveGaugeMode = GrooveGaugeMode::Normal;
int gGaugeAutoShift = 0, gGaugeShiftBottom = 0; // gaugeAutoShiftName order; ASSIST EASY, EASY, NORMAL
int gTimingHintCondition=0;
int gTimingThresholdMs{};
std::array<int,4> gReplayRules{};
struct SpeedTransition {
    double from{}, target{};
    std::chrono::steady_clock::time_point start{};
    double sample(double requested) {
        const auto now=std::chrono::steady_clock::now();
        const double t=std::clamp(std::chrono::duration<double>(now-start).count()/0.14,0.0,1.0);
        const double value=std::lerp(from,target,t*t*(3-2*t));
        if(target!=requested){
            from=target>0?value:requested;
            target=requested;
            start=now;
            return from;
        }
        return value;
    }
} gSpeedTransition;
AccuracyLimit gAccuracyLimit=AccuracyLimit::None;
bool gAccuracyRestartPending=false;
// A practice run has ended and the return to its setup is queued (WM_PRACTICE_END).
bool gPracticeEndPending=false;
std::uint64_t gPlaybackGeneration=0;
void clearAccuracyRestart(){gAccuracyRestartPending=false;gPracticeEndPending=false;++gPlaybackGeneration;}
// Whether the limit can restart the current play at all; skins read it as play.accuracyLimitActive.
bool accuracyLimitArmed(){return gAccuracyLimit!=AccuracyLimit::None&&!gNoInputBenchmark&&!replaying()&&!gCourse.running();}
void requestAccuracyRestart(TimingJudgement grade){
    if(!gPlaying||gPaused||gLoading||gAccuracyRestartPending||!accuracyLimitArmed()||!belowAccuracyLimit(gAccuracyLimit,grade))return;
    gAccuracyRestartPending=true;
    if(!PostMessageW(gWindow,WM_ACCURACY_RESTART,static_cast<WPARAM>(gPlaybackGeneration),0))gAccuracyRestartPending=false;
}
// The gauge and judgement profile of the play: the recorded ones while a replay is watched.
GrooveGaugeMode playGaugeMode() {
    if (gPractice.enabled) return grooveModeFor(gPractice.gaugeKind()); // the practice setup's gauge
    const auto mode = gReplay ? static_cast<GrooveGaugeMode>(std::clamp(gReplay->gaugeMode, 0, grooveGaugeModeCount - 1)) : gGrooveGaugeMode;
    // A class course has no EASY gauge.
    return gCourse.running() && gCourse.constraints().grade && (mode == GrooveGaugeMode::Easy || mode == GrooveGaugeMode::AssistEasy) ? GrooveGaugeMode::Normal : mode;
}
// The gauge auto shift of the play: the recorded one while a replay is watched. A course carries one gauge from
// stage to stage, so it does not shift, and neither does the no-input benchmark.
soluthm::independent_gauge::Mode playGaugeAutoShift() {
    const int mode = gCourse.running() || gNoInputBenchmark ? 0 : gReplay ? gReplay->gaugeAutoShift : gGaugeAutoShift;
    return static_cast<soluthm::independent_gauge::Mode>(std::clamp(mode, 0, gaugeAutoShiftCount - 1));
}
soluthm::independent_gauge::Kind playGaugeShiftBottom() {
    const int bottom = gReplay ? gReplay->gaugeShiftBottom : gGaugeShiftBottom;
    return static_cast<soluthm::independent_gauge::Kind>(std::clamp(bottom, 0, gaugeShiftBottomCount - 1));
}
// The gauge a play or its result stands on, for the lamp and the screen. playGaugeMode() stays the chosen one.
GrooveGaugeMode shownGaugeMode() {
    return (gPlaying || gShowingResult) && gGrooveGauge.autoShiftActive() ? gGrooveGauge.currentMode() : playGaugeMode();
}
JudgementProfile playJudgementProfile() {
    return gReplay ? static_cast<JudgementProfile>(std::clamp(gReplay->judgementProfile, 0, 3)) : gJudgementProfile;
}
bool playUsesLr2Judgement() { return !gReplay || gReplay->lr2Judgement; }
const wchar_t* activeGaugeModeText() {
    if(gPractice.enabled)return PracticeMode::gaugeTypeName(gPractice.gaugeType);
    if(gGaugeCompatibilityTest && ((gPlaying||gShowingResult)?gGrooveGauge.compatibilityActive():gGrooveGauge.hasCompatibilityOverride()))
        return soluthm::gauge_trial::trialKindName(gGrooveGauge.compatibilityKind());
    return grooveGaugeModeName(shownGaugeMode());
}
std::array<UINT, 8> gLaneKeys = DEFAULT_KEYS;
std::array<UINT, bms::maxLanes> gPendingLaneKeys{};
bms::KeyProfiles gKeyProfiles;int gBindingMode=1;
int gCaptureLane{};
size_t gMissScanIndex{};
std::vector<unsigned char> gHit;
std::vector<size_t> gLingeringLongNotes;
// Long notes released shortly before their tail (accepted as a clean release): their remaining body stays
// visible, inactive, until the tail reaches the judgement line.
std::vector<size_t> gReleasedLongNotes;
// Indices of the long notes of the active chart (ascending). The note scan starts near the playhead by head
// time, so a long note whose head has scrolled far past the line is drawn from this list while its body is visible.
struct LongNoteIndex {
    struct Entry { size_t index; double latestTail; };
    const bms::Note* data{};
    size_t size{};
    std::vector<Entry> entries;
};
LongNoteIndex gLongNoteIndex;
std::array<std::vector<size_t>, bms::maxLanes> gLaneNoteIndices;
std::vector<bool> gMineHit;
std::array<bool, bms::maxLanes> gPressed{};
std::array<bool,bms::maxLanes> gKeyboardPressed{};
std::array<bool,bms::maxLanes> gControllerPressed{};
bms::controller::Device gController;
bool gControllerConfiguring=false;
// START / SELECT, scratch and keys of the controller go to the control layer (ControlHost.inl).
void feedController(const bms::controller::State&);
bool controllerOwnerActive();
constexpr int ID_CONTROLLER_SETTINGS=1294;
constexpr int ID_SHOW_WELCOME=1319;
#include "WindowTheme.inl"
constexpr int ID_SETTINGS_SEARCH=1495;
std::map<int,int> gSettingsAtOpen;
void searchSettings();
constexpr UINT_PTR ID_CONTROLLER_POLL=0xB510, ID_CONTROLLER_RETURN=0xB51F;
int gControllerPollingRate = bms::controller::defaultPollingRate;
void restartControllerPolling();
std::array<LongNoteHold, bms::maxLanes> gHolds{};
std::wstring gJudgementText;
bool gJudgementRainbow = false;
int gSkinJudgementGrade=-1;
int gBeatorajaJudgementLane=0;
bool gBeatorajaEmptyPoor=false;
double gBeatorajaLastGauge=-1;
// Beatoraja play numbers the engine does not keep elsewhere: FAST/SLOW per grade (410-419, early first),
// the last judgement's offset in ms (525, early positive as in beatoraja), and the visible-lane time
// measured by the play renderer (312/313 and 1312-1327), cover share and lift (14/314, permille).
std::array<std::array<int,2>,5> gBeatorajaEarlyLate{};
// beatoraja judgegraph data, one bucket per chart second: judged grades (PG..POOR) and FAST/SLOW of GREAT..POOR.
std::vector<std::array<int,5>> gBeatorajaJudgeBuckets;
std::vector<std::array<int,8>> gBeatorajaTimingBuckets;
template<std::size_t N> void countBeatorajaBucket(std::vector<std::array<int,N>>& buckets,double seconds,std::size_t index){
    if(!(seconds>=0)||seconds>=36000||index>=N)return;
    const auto bucket=static_cast<std::size_t>(seconds);
    if(buckets.size()<=bucket)buckets.resize(bucket+1);
    ++buckets[bucket][index];
}
int gBeatorajaJudgeOffsetMs=0;
int gBeatorajaPerfectSide=0;                             // BMZ number 19170: the shown PGREAT was 1 FAST, 2 SLOW, 0 neither
std::array<int,37> gBeatorajaKeyJudge{};                 // beatoraja 500-519, then 1510-1526 (24KEY): each key's last judgement
std::array<std::array<int,10>,2> gBeatorajaLaneMap{};    // BMZ numbers 450-469: the lane option's arrangement, 1P and 2P
bms::TimingStats gTimingStats; // this play's timing errors, for the result line
double gBeatorajaDurationMs=0,gBeatorajaDurationWithoutCoverMs=0;
bms::IidxSpeedNumbers gBeatorajaSpeedNumbers;
double playbackTimingScale();
std::chrono::steady_clock::time_point gSkinJudgementAt{};
int gSkinJudgementMode=-1,gSkinComboMode=-1;
constexpr int ID_SKIN_JUDGEMENT_MODE=1050,ID_SKIN_COMBO_MODE=1051;
HWND gSkinJudgementChoice{},gSkinComboChoice{};
COLORREF gJudgementColor{ RGB(125, 211, 252) };
std::chrono::steady_clock::time_point gJudgementUntil{};
std::chrono::steady_clock::time_point gFpsEpoch{};
unsigned gFpsFrameCount{};
unsigned gMeasuredFps{};
FrameStatistics gFrameStatistics;
int gFrameStatisticsView=-1;
int gWindowWidth = 1240;
int gWindowHeight = 800;
// Window pixels per 1920x1080 design pixel (height based, limited by the width; ResolutionScale.h).
// Engine geometry, fonts and scroll speed are authored at FHD and multiplied by this.
double gUiScale = 1.0;
int ui(int designPixels) { return bms::ui::scaled(designPixels, gUiScale); }
// The game window is per-monitor DPI aware (true pixels; gUiScale does the scaling). Native popup
// dialogs keep their fixed pixel layouts, so they are created DPI unaware and Windows scales them.
struct DpiContextScope {
    DPI_AWARENESS_CONTEXT previous{};
    explicit DpiContextScope(DPI_AWARENESS_CONTEXT context) : previous(SetThreadDpiAwarenessContext(context)) {}
    ~DpiContextScope() { if (previous) SetThreadDpiAwarenessContext(previous); }
    DpiContextScope(const DpiContextScope&) = delete;
    DpiContextScope& operator=(const DpiContextScope&) = delete;
};

int judgementLineY(int height) {
    const int nominal = static_cast<int>(std::lround(height * 2.0 / 3.0));
    const int upper = ui(40);
    const int lower = std::max(upper, height - ui(112));
    return std::clamp(nominal + ui(gJudgeLineOffset), upper, lower);
}

double speedNumberScrollRate(const bms::Chart& chart, double pixelsPerSecond, double drawNow) {
    const double scrollRate = gHiSpeedFix == bms::HiSpeedFix::Constant ? 1.0 : bms::scrollRateAt(chart, drawNow);
    return pixelsPerSecond * scrollRate * playbackTimingScale();
}

bool keyGuideVisible(double playhead) {
    return playhead >= 0.0 && playhead < 2.0;
}

std::wstring number(double value, int precision = 1) {
    wchar_t buffer[64]{};
    swprintf_s(buffer, L"%.*f", precision, value);
    return buffer;
}

// A select skin covers the whole window and redraws on the select clock. Asking for another paint under
// it only presents a second frame off that clock, which can push the next one out of the output queue.
bool selectSkinOnScreen() {
#ifdef BMS_ENABLE_SKIN_BINDINGS
    return gLr2SelectActive && !gPlaying && !gShowingResult && !gLoading;
#else
    return false;
#endif
}

void setText(HWND control, const std::wstring& text) {
    if (!control) return;
    SetWindowTextW(control, text.c_str());
    if (gWindow && !selectSkinOnScreen() && (control == gFolder || control == gInfo || control == gStatus)) {
        RECT bounds{};
        if (GetWindowRect(control, &bounds)) {
            POINT origin{bounds.left, bounds.top};
            ScreenToClient(gWindow, &origin);
            OffsetRect(&bounds, origin.x - bounds.left, origin.y - bounds.top);
            InvalidateRect(gWindow, &bounds, FALSE);
        }
    }
}

void setStatus(const std::wstring& text) {
    setText(gStatus, uiText(text));
    if (gStartupSplash && gWindow) InvalidateRect(gWindow, nullptr, FALSE);
}
void updateSelection();
void updateBrowseMedia();
void stopBrowseMedia(bool deferPreviewStop = false);
bool songListMoving();
bool selectSceneAnimating(), resultSceneAnimating(); // PlayerLoop.inl
std::filesystem::path executableFolder();
void openSettings();
void syncTopMenuBar();
void topMenuBarPointerMoved(int y);
int topMenuBarInset();
HWND gChartWindow{}; // the chart details or chart preview window, while one is open
HWND gSongMemoWindow{};    // the song memo panel (SongMemoHost.inl), made when first opened
bool gSongMemoOpen = false; // asked for: it is hidden outside the select screen
void toggleSongMemo();
void syncSongMemoWindow();
void runTopMenuCommand(int command);
bool handleTopMenuMessage(const MSG& message);
void restartSongInformationEntrance();
RECT playBgaViewport(bool* fixedSize = nullptr);
int bgaDarknessShown();
void layoutControls();
void saveDisplaySettings();
void beginSelectedChart(bool practice = false, bool autoplay = false, std::shared_ptr<const bms::ReplayData> replay = {},
    int chartIndex = -1, std::optional<PreviewPracticeRequest> previewPractice = {});
#ifdef BMS_ENABLE_SKIN_BINDINGS
int selectSkinFadeoutMilliseconds();
void rebuildBeatorajaFolderStats();
void startLr2DecideLoad(const bms::Chart&);
void releaseLr2SelectTextures();
void invalidateSkinSelectBars();
#endif
void startSelectedReplay(bms::ReplaySlot slot, bool latestIfMissing = false, int manual = 0);
void beginSongEntry(const bms::Chart&);
bool songEntryActive();
bool skipSongEntry();
void drawSongEntry(HDC);

void drawPreviewNotes(HDC);
bool previewKey(WPARAM);
void beginPlaybackLoadWorker(const std::filesystem::path&,int,int,std::optional<PreviewPracticeRequest>);
void openPracticeSetup();
void loadPracticeSetup(const bms::Chart&);
void enterPracticeStandby();
void endPracticeRun();
void startPracticeRun();
void savePracticeSettings();
void indexLaneNotes(const bms::Chart&);
void resetPlayState(const bms::Chart&);
void restartPlayback();
void drawPracticePanel(HDC,const RECT&,double,double);
void drawPracticeOverlay(HDC,const RECT&);
RECT practiceBesideLanes(int,int,int,int);
RECT practicePanelViewport();
#ifdef BMS_ENABLE_SKIN_BINDINGS
bool beatorajaPlayfieldActive();
#endif

double playbackTimingScale() {return (gPractice.enabled?gPractice.timeScale():1.0)*gChartOptions.rate*gPlayPitch.speed();}
// gPlayhead is the "heard" time: the device clock minus the user's audio-latency correction.
bms::TimingOffsets gTimingOffsets;
double heardPlayhead() {
    if (gReplayClock) return gReplayClock->playhead;
    if (gFailureEndingStarted) return gFailureEndingPlayhead; // the song has stopped; the picture holds still
    return bms::heardSeconds(gAudio.positionSeconds(),gTimingOffsets,playbackTimingScale());
}
// Judgement time = heard time minus the judge offset (manual or auto). Notes are drawn from gPlayhead, never from this.
double judgePlayhead() {return gReplayClock?gReplayClock->judge:bms::judgeSeconds(gPlayhead,gTimingOffsets,playbackTimingScale());}
bms::AutoJudgeAdjuster gAutoJudge;
int gAutoJudgeMode{bms::AutoJudgeAdjuster::Suggest};
bool gAutoJudgeUsedThisPlay{};
bool gAutoJudgePending{};
// Per-lane judge calibration. The player only turns it on or off; the offsets come from the lanes' own FAST/SLOW
// tendency (realtime, or a suggestion accepted after a song) and are kept per chart mode. gPlayLane* are what the
// play that started uses; in a replay they are the recorded ones.
static_assert(bms::judgeLaneCount == bms::maxLanes && bms::judgeModeCount == static_cast<size_t>(bms::lastChartMode) + 1);
bool gLaneJudgeEnabled{};
bms::LaneOffsetTable gLaneJudgeOffsets{};
bms::LaneJudgeAdjuster gLaneJudge;
bool gPlayLaneJudge{};
size_t gPlayLaneJudgeMode{};
bms::LaneOffsets gPlayLaneMs{};
double laneJudgeTime(double judgeT, int lane) {
    return judgeT - bms::offsetChartSeconds(gPlayLaneMs[static_cast<size_t>(lane)], playbackTimingScale());
}
double laneJudgePlayhead(int lane) { return laneJudgeTime(judgePlayhead(), lane); }
void setPlayLaneMs(int lane, int ms, double playhead) {
    gPlayLaneMs[static_cast<size_t>(lane)] = ms;
    gReplayRecorder.add({bms::ReplayAction::LaneOffset, lane, playhead, static_cast<double>(ms)});
}
void resetLaneJudge() {
    gPlayLaneMs = {};
    gLaneJudge.reset();
    gPlayLaneJudge = gLaneJudgeEnabled && !gAutoplay && !replaying() && !gNoInputBenchmark &&
        gActiveChartIndex >= 0 && gActiveChartIndex < static_cast<int>(gCharts.size());
    if (!gPlayLaneJudge) return;
    gPlayLaneJudgeMode = static_cast<size_t>(gCharts[static_cast<size_t>(gActiveChartIndex)].mode);
    constexpr double beforeStart = -10; // the heard time starts below zero with an audio latency set
    for (int lane = 0; lane < bms::maxLanes; ++lane)
        if (const int ms = gLaneJudgeOffsets[gPlayLaneJudgeMode][static_cast<size_t>(lane)]; ms && !autoPlayedLane(lane))
            setPlayLaneMs(lane, ms, beforeStart);
}
// Realtime calibration, once per frame before anything is judged.
void stepLaneJudge() {
    for (int lane = 0; lane < bms::maxLanes; ++lane) {
        const auto at = static_cast<size_t>(lane);
        const int next = gLaneJudge.step(at, gPlayLaneMs[at], gTimingOffsets.judgeMs);
        if (next == gPlayLaneMs[at]) continue;
        setPlayLaneMs(lane, next, gPlayhead);
        gLaneJudgeOffsets[gPlayLaneJudgeMode][at] = next;
        gAutoJudgeUsedThisPlay = true;
    }
}
// "SC", "1".. and "2P SC", "2P 1".. in double play.
std::wstring laneJudgeName(size_t mode, int lane) {
    const auto chartMode = static_cast<bms::ChartMode>(mode);
    if (!bms::hasScratch(chartMode)) return std::to_wstring(lane + 1);
    const bool second = lane >= 8;
    const int key = second ? lane - 8 : lane;
    return (second ? L"2P " : L"") + (key ? std::to_wstring(key) : std::wstring(L"SC"));
}
std::wstring signedMs(int ms) { return (ms > 0 ? L"+" : L"") + std::to_wstring(ms); }
// The learned offsets for the settings window, one line per key mode; empty when there are none.
std::wstring laneJudgeSummary() {
    constexpr std::array<const wchar_t*, bms::judgeModeCount> names{L"?", L"5KEY", L"7KEY", L"10KEY", L"14KEY", L"9KEY",
        L"?", L"24KEY", L"4KEY", L"6KEY", L"8KEY"};
    std::wstring out;
    for (size_t mode = 0; mode < names.size(); ++mode) {
        std::wstring line;
        for (int lane = 0; lane < bms::maxLanes; ++lane)
            if (const int ms = gLaneJudgeOffsets[mode][static_cast<size_t>(lane)])
                line += L"  [" + laneJudgeName(mode, lane) + L"] " + signedMs(ms);
        if (!line.empty()) out += (out.empty() ? L"" : L"\n") + std::wstring(names[mode]) + line + L" ms";
    }
    return out;
}

// What a practice run changes in a chart.
void copyPracticeFields(bms::Chart& to, const bms::Chart& from) {
    to.notes = from.notes;
    to.invisible = from.invisible;
    to.mines = from.mines;
    to.bgm = from.bgm;
    to.total = from.total;
    to.judgeScale = from.judgeScale;
    to.durationSeconds = from.durationSeconds;
}

// The chart as loaded: kept the first time, put back before each later change.
void showPracticeChart(int index) {
    auto& chart = gCharts[static_cast<size_t>(index)];
    if (gPracticeOriginalChart && gPracticeNotesChartIndex == index) copyPracticeFields(chart, *gPracticeOriginalChart);
    else {
        gPracticeNotesChartIndex = index;
        gPracticeOriginalChart = chart;
    }
    gLr2ChartSummaries.erase(index);
    for (int side = 0; side < 2; ++side) gBeatorajaLaneMap[static_cast<size_t>(side)] = bms::laneArrangement(chart, side, bms::LaneOption::Off, {});
}

// Applies the practice section to the chart about to be played, keeping what it changes for restorePracticeNotes.
void applyPracticeChart(int index) {
    showPracticeChart(index);
    gPractice.apply(gCharts[static_cast<size_t>(index)]);
}

void restorePracticeNotes() {
    if (gPracticeOriginalChart && gPracticeNotesChartIndex >= 0 && gPracticeNotesChartIndex < static_cast<int>(gCharts.size())) {
        auto& chart = gCharts[static_cast<size_t>(gPracticeNotesChartIndex)];
        auto& original = *gPracticeOriginalChart;
        chart.notes = std::move(original.notes);
        chart.invisible = std::move(original.invisible);
        chart.mines = std::move(original.mines);
        chart.bgm = std::move(original.bgm);
        chart.total = original.total;
        chart.judgeScale = original.judgeScale;
        chart.durationSeconds = original.durationSeconds;
        gLr2ChartSummaries.erase(gPracticeNotesChartIndex);
    }
    gPracticeOriginalChart.reset();
    gPracticeNotesChartIndex = -1;
    gPractice.enabled = false;
}

// A DP option rearranges (BATTLE: doubles) the entry being played; the library entry goes back on the way out.
// The checks keep a list that was rebuilt meanwhile as it is.
void restoreDpChart() {
    if (gDpLibraryChart && gDpLibraryIndex >= 0 && gDpLibraryIndex < static_cast<int>(gCharts.size())) {
        auto& chart = gCharts[static_cast<size_t>(gDpLibraryIndex)];
        if (chart.path == gDpLibraryChart->path) {
            gDpLibraryChart->partialLoad = chart.partialLoad;
            gDpLibraryChart->partialLoadReason = chart.partialLoadReason;
            chart = std::move(*gDpLibraryChart);
            gLr2ChartSummaries.erase(gDpLibraryIndex);
        }
    }
    gDpLibraryChart.reset();
    gDpLibraryIndex = -1;
}

void appendPartialLoadReason(bms::Chart& chart, const std::wstring& reason) {
    if (reason.empty() || chart.partialLoadReason.find(reason) != std::wstring::npos) return;
    if (!chart.partialLoadReason.empty()) chart.partialLoadReason += L" · ";
    chart.partialLoadReason += reason;
}

void rebuildPartialLoadSummary() {
    std::vector<std::wstring> reasons;
    gHasPartialLoadCharts = false;
    for (const auto& chart : gCharts) {
        if (!chart.playable || !chart.partialLoad) continue;
        gHasPartialLoadCharts = true;
        const auto reason = chart.partialLoadReason.empty() ? L"일부 곡 파일을 읽지 못했습니다." : chart.partialLoadReason;
        if (std::find(reasons.begin(), reasons.end(), reason) == reasons.end()) reasons.push_back(reason);
    }
    gPartialLoadSummary.clear();
    const size_t shown = std::min<size_t>(2, reasons.size());
    for (size_t i = 0; i < shown; ++i) {
        if (!gPartialLoadSummary.empty()) gPartialLoadSummary += L" / ";
        gPartialLoadSummary += reasons[i];
    }
    if (reasons.size() > shown) gPartialLoadSummary += L" / 외 " + std::to_wstring(reasons.size() - shown) + L"개 원인";
}

void syncRmlSettingsState(const std::wstring& status);
// Kept while exclusive output is chosen but unavailable, so clearing the settings status does not hide it.
std::wstring gAudioModeNotice;
void setBindingStatus(const std::wstring& text) {
    setText(gSettingsWindow ? gSettingsStatus : gStatus, uiText(text.empty() ? gAudioModeNotice : text));
    if (gRmlSettingsPageActive) syncRmlSettingsState(text);
}

std::wstring keyName(UINT key) {
    if (key == VK_LSHIFT) return L"L-SHIFT";
    if (key == VK_RSHIFT) return L"R-SHIFT";
    if (key == VK_LCONTROL) return L"L-CTRL";
    if (key == VK_RCONTROL) return L"R-CTRL";
    if (key == VK_LMENU) return L"L-ALT";
    if (key == VK_RMENU) return L"R-ALT";
    if (key == VK_SPACE) return L"SPACE";
    if (key >= 'A' && key <= 'Z') return std::wstring(1, static_cast<wchar_t>(key));
    if (key >= '0' && key <= '9') return std::wstring(1, static_cast<wchar_t>(key));
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) return L"NUM " + std::to_wstring(key - VK_NUMPAD0);
    if (key >= VK_F1 && key <= VK_F24) return L"F" + std::to_wstring(key - VK_F1 + 1);
    wchar_t name[80]{};
    UINT scan = MapVirtualKeyW(key, MAPVK_VK_TO_VSC_EX);
    LONG keyData = static_cast<LONG>(scan << 16);
    if ((scan & 0xff00) == 0xe000) keyData |= (1L << 24);
    if (GetKeyNameTextW(keyData, name, static_cast<int>(std::size(name))) > 0) return name;
    return L"VK " + std::to_wstring(key);
}

std::wstring keySummary() {
    std::wstring text = L"SCR " + keyName(gLaneKeys[0]);
    for (int lane = 1; lane < 8; ++lane) text += L"  " + keyName(gLaneKeys[static_cast<size_t>(lane)]);
    return text;
}

UINT normalizedKey(WPARAM key, LPARAM detail) {
    return bms::physicalKey(key, detail);
}

bool reservedBinding(UINT key) {
    return bms::KeyProfiles::reservedKey(key);
}

void loadKeyBindings() {
    if (gSettingsFile.empty()) return;
    constexpr std::array<const wchar_t*, 8> names{ L"Scratch", L"Key1", L"Key2", L"Key3", L"Key4", L"Key5", L"Key6", L"Key7" };
    bms::KeyProfiles::migrateControlScheme(gSettingsFile);
    std::array<UINT, 8> loaded{};
    bool valid = true; // an unusable old [KeyBindings] section must not skip the per-mode profiles
    for (size_t i = 0; i < loaded.size() && valid; ++i) {
        const UINT value = GetPrivateProfileIntW(L"KeyBindings", names[i], gLaneKeys[i], gSettingsFile.c_str());
        valid = value <= 0xff && !reservedBinding(value) && std::find(loaded.begin(), loaded.begin() + static_cast<ptrdiff_t>(i), value) == loaded.begin() + static_cast<ptrdiff_t>(i);
        loaded[i] = value;
    }
    if (valid) gLaneKeys = loaded;
    std::copy(gLaneKeys.begin(),gLaneKeys.end(),gKeyProfiles.keys[1].begin());gKeyProfiles.load(gSettingsFile);
    std::copy_n(gKeyProfiles.keys[1].begin(),8,gLaneKeys.begin());
}

void saveKeyBindings() {
    if (gSettingsFile.empty()) return;
    constexpr std::array<const wchar_t*, 8> names{ L"Scratch", L"Key1", L"Key2", L"Key3", L"Key4", L"Key5", L"Key6", L"Key7" };
    for (size_t i = 0; i < gLaneKeys.size(); ++i) {
        const std::wstring value = std::to_wstring(gLaneKeys[i]);
        WritePrivateProfileStringW(L"KeyBindings", names[i], value.c_str(), gSettingsFile.c_str());
    }
}

bool applyLaneKeys(const std::array<UINT, 8>& keys) {
    for (size_t i = 0; i < keys.size(); ++i)
        if (keys[i] > 255 || reservedBinding(keys[i]) || std::find(keys.begin(), keys.begin()+i, keys[i]) != keys.begin()+i) return false;
    gLaneKeys = keys; saveKeyBindings();std::copy(keys.begin(),keys.end(),gKeyProfiles.keys[1].begin());
    for(auto& second:gKeyProfiles.scratchB[1])if(std::find(keys.begin(),keys.end(),second)!=keys.end())second=0; // a lane took it
    gKeyProfiles.save(gSettingsFile,1);return true;
}

// Back to the default keys of one key mode, its second scratch keys included.
void resetLaneKeys(int mode) {
    const bms::KeyProfiles defaults;
    gKeyProfiles.scratchB[mode] = defaults.scratchB[mode];
    if (mode == 1) applyLaneKeys(DEFAULT_KEYS);
    else { gKeyProfiles.keys[mode] = defaults.keys[mode]; gKeyProfiles.save(gSettingsFile, mode); }
}

void loadCustomRandomSettings() {
    constexpr auto section = L"CustomRandom";
    const auto read = [&](const wchar_t* key, int defaultValue) {
        return static_cast<int>(GetPrivateProfileIntW(section, key, defaultValue, gSettingsFile.c_str()));
    };
    gCustomRandom = {};
    auto& filters = gCustomRandom;
    filters.level = {read(L"LevelEnabled", 0) != 0, std::clamp(read(L"LevelMin", 0), 0, filters.maxLevel),
        std::clamp(read(L"LevelMax", 12), 0, filters.maxLevel)};
    filters.duration = {read(L"DurationEnabled", 0) != 0, std::clamp(read(L"DurationMin", 0), 0, filters.maxSeconds),
        std::clamp(read(L"DurationMax", 180), 0, filters.maxSeconds)};
    if (filters.level.minimum > filters.level.maximum) std::swap(filters.level.minimum, filters.level.maximum);
    if (filters.duration.minimum > filters.duration.maximum) std::swap(filters.duration.minimum, filters.duration.maximum);
    wchar_t artist[filters.maxArtistLength + 2]{};
    GetPrivateProfileStringW(section, L"Artist", L"", artist, static_cast<DWORD>(std::size(artist)), gSettingsFile.c_str());
    if (artist[0] == L':') filters.artist = artist + 1;
    filters.artistEnabled = read(L"ArtistEnabled", 0) != 0 && !filters.artist.empty();
    filters.favoriteEnabled = read(L"FavoriteEnabled", 0) != 0;
    filters.favorite = read(L"Favorite", 1) != 0;
    gCustomRandomTitle = filters.title();
    if (gCustomRandomTitle.empty()) gCustomRandomTitle = customRandomName;
}

void loadDisplaySettings() {
    if (gSettingsFile.empty()) return;
    loadCustomRandomSettings();
    const auto startup=soluthm::readStartupSettings(gSettingsFile);
    gBrowseBackgroundMode = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Browse", L"Background", 2, gSettingsFile.c_str())), 0, 3);
    gKeyModeFilter = bms::keyModeFilterFromInt(static_cast<int>(GetPrivateProfileIntW(L"Browse", L"KeyMode", 0, gSettingsFile.c_str())));
    gDifficultyFilter = bms::difficultyFilterFromInt(static_cast<int>(GetPrivateProfileIntW(L"Browse", L"Difficulty", 0, gSettingsFile.c_str())));
    gSongSort = bms::songSortFromInt(static_cast<int>(GetPrivateProfileIntW(L"Browse", L"Sort", static_cast<int>(bms::SongSort::Title), gSettingsFile.c_str())));
    gTargetKind = bms::targetKindFromInt(static_cast<int>(GetPrivateProfileIntW(L"Browse", L"Target", 0, gSettingsFile.c_str())));
    gDefaultTargetRate = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Browse", L"TargetRate", bms::initialDefaultTargetRate, gSettingsFile.c_str())),
        bms::minDefaultTargetRate, bms::maxDefaultTargetRate);
    gBackgroundBlur = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Browse", L"Blur", 20, gSettingsFile.c_str())), 0, 100);
    gBackgroundOpacity = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Browse", L"Opacity", 10, gSettingsFile.c_str())), 0, 100);
    gSongPreviewEnabled = GetPrivateProfileIntW(L"Sound", L"SongPreview", 1, gSettingsFile.c_str()) != 0;
    gPreviewVolume = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Sound", L"PreviewVolume", 50, gSettingsFile.c_str())), 0, 100);
    gLightUi=GetPrivateProfileIntW(L"SettingsWindow",L"LightTheme",0,gSettingsFile.c_str())==1;
    gAudioOutputMode = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Sound", L"OutputMode", 0, gSettingsFile.c_str())), 0, 2);
    {
        wchar_t driver[256]{};
        GetPrivateProfileStringW(L"Sound", L"AsioDriver", L"", driver, 256, gSettingsFile.c_str());
        gAsioDriver = driver;
        wchar_t endpoint[1024]{};
        GetPrivateProfileStringW(L"Sound",L"Endpoint",L"",endpoint,1024,gSettingsFile.c_str());
        gOutputEndpoint=endpoint;
        AudioEngine::selectEndpoint(gOutputEndpoint);
    }
    applyAudioOutputMode();
    gCpuLimitPercent = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"System", L"CpuLimitPercent", 100, gSettingsFile.c_str())), 10, 100);
    gMemoryLimitPercent = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"System", L"MemoryLimitPercent", 100, gSettingsFile.c_str())), 10, 100);
    gGpuLimitPercent = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"System", L"GpuLimitPercent", 100, gSettingsFile.c_str())), 10, 100);
    gShowResourceUsage = GetPrivateProfileIntW(L"System", L"ShowUsage", 0, gSettingsFile.c_str()) != 0;
    gCpuPerformanceMode = GetPrivateProfileIntW(L"System", L"CpuPerformanceMode", 0, gSettingsFile.c_str()) != 0;
    gMemoryLimitError.clear();
    gSystemResources.setMemoryLimitPercent(gMemoryLimitPercent, gMemoryLimitError);
    std::array<wchar_t, 1024> backgroundName{};
    GetPrivateProfileStringW(L"Browse", L"CustomBackground", L"", backgroundName.data(), static_cast<DWORD>(backgroundName.size()), gSettingsFile.c_str());
    gCustomBackgroundName = std::filesystem::path(backgroundName.data()).filename().wstring();
    gGearPosition = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Display", L"GearPosition", 1, gSettingsFile.c_str())), 0, 2);
    gSkinMirrorUi = GetPrivateProfileIntW(L"Skin", L"MirrorGearUi", 0, gSettingsFile.c_str()) != 0;
    const UINT legacyComposition = GetPrivateProfileIntW(L"Display", L"DirectComposition", 1, gSettingsFile.c_str());
    gDirectCompositionEnabled = legacyComposition != 0;
    gLr2Stretch = GetPrivateProfileIntW(L"Display",L"Lr2Stretch",0,gSettingsFile.c_str()) == 1;
    gLr2UpscaleFilter = soluthm::skin::lr2::upscaleFilterFromSetting(
        GetPrivateProfileIntW(L"Display",L"Lr2UpscaleFilter",0,gSettingsFile.c_str()));
    gCompositionEnabled = GetPrivateProfileIntW(L"Display", L"GpuRendering", legacyComposition, gSettingsFile.c_str()) != 0;
    gNoteSubpixel = GetPrivateProfileIntW(L"Display", L"NoteSubpixel", 1, gSettingsFile.c_str()) != 0;
    gReflexRequested = GetPrivateProfileIntW(L"Display", L"NvidiaReflex", 0, gSettingsFile.c_str()) != 0;
    gNoteAntialias = GetPrivateProfileIntW(L"Display", L"NoteAntialias", 1, gSettingsFile.c_str()) != 0;
    constexpr std::array<const wchar_t*, 4> volumeKeys{L"MasterVolume", L"MusicVolume", L"KeyVolume", L"SfxVolume"};
    for (size_t i = 0; i < volumeKeys.size(); ++i)
        gVolumes[i] = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Sound", volumeKeys[i], 100, gSettingsFile.c_str())), 0, 100);
    gAudio.setVolumes(gVolumes[0], gVolumes[1], gVolumes[2], gVolumes[3]);
    EqualizerSettings equalizer;
    equalizer.enabled = GetPrivateProfileIntW(L"Sound", L"Equalizer", 0, gSettingsFile.c_str()) != 0;
    for (int band = 0; band < EqualizerSettings::bandCount; ++band) {
        const std::wstring key = L"EqualizerBand" + std::to_wstring(band);
        equalizer.gains[band] = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Sound", key.c_str(), 0, gSettingsFile.c_str())),
            -EqualizerSettings::maxGainDb, EqualizerSettings::maxGainDb);
    }
    AudioEngine::setEqualizer(equalizer);
    EffectSettings effector;
    effector.enabled = GetPrivateProfileIntW(L"Sound", L"Effector", 1, gSettingsFile.c_str()) != 0;
    for (int index = 0; index < EffectSettings::slotCount; ++index) {
        const std::wstring prefix = L"Fx" + std::to_wstring(index + 1);
        const auto read = [&](const wchar_t* name, int maximum) {
            return std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Sound", (prefix + name).c_str(), 0, gSettingsFile.c_str())), 0, maximum);
        };
        effector.slots[index] = {read(L"On", 1) != 0, read(L"Type", EffectSettings::typeCount - 1),
            read(L"Target", EffectSettings::targetCount - 1), read(L"P1", 100), read(L"P2", 100)};
    }
    AudioEngine::setEffector(effector);
    gPitch.on = GetPrivateProfileIntW(L"Sound", L"Pitch", 0, gSettingsFile.c_str()) != 0;
    gPitch.type = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Sound", L"PitchType", 0, gSettingsFile.c_str())), 0, PitchSettings::typeCount - 1);
    gPitch.semitones = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Sound", L"PitchSemitones", 0, gSettingsFile.c_str())),
        -PitchSettings::maxSemitones, PitchSettings::maxSemitones);
    // Older configs shared MusicVolume with the select-screen BGM; keep their loudness until the new key is saved.
    gSelectBgmVolume = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Sound", L"SelectBgmVolume", gVolumes[1], gSettingsFile.c_str())), 0, 100);
    gTimingOffsets.audioMs = bms::clampOffsetMs(static_cast<int>(GetPrivateProfileIntW(L"Sound", L"AudioLatencyMs", 0, gSettingsFile.c_str())));
    gTimingOffsets.displayMs = bms::clampOffsetMs(static_cast<int>(GetPrivateProfileIntW(L"Display", L"NoteDisplayOffsetMs", 0, gSettingsFile.c_str())));
    gTimingOffsets.judgeMs = bms::clampOffsetMs(static_cast<int>(GetPrivateProfileIntW(L"Gameplay", L"JudgeOffsetMs", 0, gSettingsFile.c_str())), bms::TimingOffsets::judgeLimitMs);
    gAutoJudgeMode = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Gameplay", L"AutoJudgeMode", bms::AutoJudgeAdjuster::Suggest, gSettingsFile.c_str())), 0, 2);
    gLaneJudgeEnabled = GetPrivateProfileIntW(L"Gameplay", L"LaneAutoJudge", 0, gSettingsFile.c_str()) != 0;
    std::array<wchar_t, 2048> laneOffsets{}; // 11 modes of 26 lanes at up to 5 characters fit
    GetPrivateProfileStringW(L"Gameplay", L"LaneJudgeOffsets", L"", laneOffsets.data(), static_cast<DWORD>(laneOffsets.size()), gSettingsFile.c_str());
    gLaneJudgeOffsets = bms::parseLaneOffsets(laneOffsets.data());
    const int fps = startup.fps;
    if (validFpsSetting(fps)) gTargetFps = fps;
    gJudgeLineOffset = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Display", L"JudgeLineOffset", 0, gSettingsFile.c_str())), JUDGE_OFFSET_MIN, JUDGE_OFFSET_MAX);
    gLaneTransparency = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Display", L"LaneTransparency", 34, gSettingsFile.c_str())), 0, 100);
    const int brightness = startup.brightness;
    gBgaBrightness = (brightness + 5) / 10 * 10; gBgaDarkness = 100 - gBgaBrightness;
    gBgaOutputMode = bms::normalizeBgaOutputMode(static_cast<int>(GetPrivateProfileIntW(L"Display", L"BgaOutputMode", 0, gSettingsFile.c_str())));
    gBgaKeyCountRetain = GetPrivateProfileIntW(L"Display", L"BgaKeyCountRetain", 0, gSettingsFile.c_str()) != 0;
    std::array<wchar_t, 32768> bgaMediaPath{};
    GetPrivateProfileStringW(L"Display", L"UniversalBgaFile", L"", bgaMediaPath.data(), static_cast<DWORD>(bgaMediaPath.size()), gSettingsFile.c_str());
    gUniversalBgaFile = bgaMediaPath.data();
    refreshUniversalBgaAvailability();
    gScreenMode = startup.mode;
    gLaneCoverPercent = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Display", L"LaneCover", 0, gSettingsFile.c_str())), 0, 100);
    gLaneHiddenPercent = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Display", L"LaneHidden", 0, gSettingsFile.c_str())), 0, 100);
    gSeparatorOpacity=std::clamp(int(GetPrivateProfileIntW(L"Display",L"SeparatorOpacity",100,gSettingsFile.c_str())),0,100);
    for (size_t i = 0; i < gLaneSeparators.size(); ++i) {
        const std::wstring key = L"Separator" + std::to_wstring(i);
        gLaneSeparators[i] = GetPrivateProfileIntW(L"Display", key.c_str(), i == 0 ? 1 : 0, gSettingsFile.c_str()) != 0;
    }
    // The persisted value is quarter-speed steps. Clamp old or edited config files
    // to the supported 0.50x–10.00x range.
    const UINT speed = GetPrivateProfileIntW(L"Display", L"SpeedSteps", 4, gSettingsFile.c_str());
    gNoteSpeed = std::clamp(static_cast<double>(speed) / 4.0, 0.5, 10.0);
    gHiSpeedFix = static_cast<bms::HiSpeedFix>(std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Display", L"HiSpeedFix", 0, gSettingsFile.c_str())), 0, bms::hiSpeedFixCount - 1));
    gSelectFrameClock.setFps(static_cast<int>(GetPrivateProfileIntW(L"Display", L"SelectFPS", SelectFrameClock::defaultFps, gSettingsFile.c_str())));
    gSelectPowerSaving = GetPrivateProfileIntW(L"Display", L"SelectPowerSaving", 0, gSettingsFile.c_str()) != 0;
    gDiscordPresenceEnabled = GetPrivateProfileIntW(L"Discord", L"RichPresence", 0, gSettingsFile.c_str()) != 0;
    gTopMenuBarMode = soluthm::topMenuBarModeFromInt(GetPrivateProfileIntW(L"Display", L"TopMenuBar", 0, gSettingsFile.c_str()));
    const auto readOption = [&](const wchar_t* key, const auto& options, int fallback) {
        const int value = static_cast<int>(GetPrivateProfileIntW(L"Display", key, fallback, gSettingsFile.c_str()));
        return std::find(options.begin(), options.end(), value) == options.end() ? fallback : value;
    };
    gSelectPowerDelay = readOption(L"SelectPowerDelay", SelectFrameClock::powerSavingDelays, SelectFrameClock::defaultPowerSavingDelay);
    gSelectPowerFps = readOption(L"SelectPowerFPS", SelectFrameClock::powerSavingRates, SelectFrameClock::defaultPowerSavingFps);
    gBgaVideoFps = bms::normalizeBgaVideoFps(static_cast<int>(GetPrivateProfileIntW(L"Display", L"BgaVideoFPS", 0, gSettingsFile.c_str())));
    gJudgementProfile = JudgementProfile::Normal;
    gGrooveGaugeMode = static_cast<GrooveGaugeMode>(std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Gameplay", L"GrooveGaugeMode", 0, gSettingsFile.c_str())), 0, grooveGaugeModeCount - 1));
    gLaneOption = bms::laneOptionFromInt(static_cast<int>(GetPrivateProfileIntW(L"Gameplay", L"LaneOption", 0, gSettingsFile.c_str())));
    gLaneOption2P = bms::laneOptionFromInt(static_cast<int>(GetPrivateProfileIntW(L"Gameplay", L"LaneOption2P", 0, gSettingsFile.c_str())));
    gDpOption = bms::dpOptionFromInt(static_cast<int>(GetPrivateProfileIntW(L"Gameplay", L"DpOption", 0, gSettingsFile.c_str())));
    gAdaptiveSettings.mode = bms::adaptive::modeFromInt(static_cast<int>(GetPrivateProfileIntW(L"Gameplay", L"AdaptiveMode", 0, gSettingsFile.c_str())));
    gAdaptiveSettings.strength = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Gameplay", L"AdaptiveStrength", 70, gSettingsFile.c_str())), 0, 100);
    gAdaptiveSettings.factors = static_cast<int>(GetPrivateProfileIntW(L"Gameplay", L"AdaptiveFactors", bms::adaptive::allFactors, gSettingsFile.c_str())) & bms::adaptive::allFactors;
    gGaugeAutoShift = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Gameplay", L"GaugeAutoShift", 0, gSettingsFile.c_str())), 0, gaugeAutoShiftCount - 1);
    gGaugeShiftBottom = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Gameplay", L"BottomShiftableGauge", 0, gSettingsFile.c_str())), 0, gaugeShiftBottomCount - 1);
    gIntroEnabled=GetPrivateProfileIntW(L"Gameplay",L"SongIntro",1,gSettingsFile.c_str())!=0;
    const int pollingRate = static_cast<int>(GetPrivateProfileIntW(L"Controller", L"PollingRateHz",
        bms::controller::defaultPollingRate, gSettingsFile.c_str()));
    gControllerPollingRate = bms::controller::validPollingRate(pollingRate) ? pollingRate : bms::controller::defaultPollingRate;
    gReadyBpmBeep = GetPrivateProfileIntW(L"Gameplay", L"ReadyBpmBeep", 0, gSettingsFile.c_str()) != 0;
    gRecordScreenshot = GetPrivateProfileIntW(L"Gameplay", L"RecordScreenshot", 1, gSettingsFile.c_str()) != 0;
    gStartWaitEnabled=GetPrivateProfileIntW(L"Gameplay",L"StartWait",1,gSettingsFile.c_str())!=0;
    gAutoScratch=GetPrivateProfileIntW(L"Gameplay",L"AutoScratch",0,gSettingsFile.c_str())!=0;
    // Before the sides were separate one value covered both, so a missing 2P value follows it.
    gAutoScratch2P=GetPrivateProfileIntW(L"Gameplay",L"AutoScratch2P",gAutoScratch?1:0,gSettingsFile.c_str())!=0;
    gAutoLanes=static_cast<int>(GetPrivateProfileIntW(L"Gameplay",L"AutoLanes",0,gSettingsFile.c_str()))&((1<<autoLaneKeys1P)-1);
    gAutoLanes2P=static_cast<int>(GetPrivateProfileIntW(L"Gameplay",L"AutoLanes2P",0,gSettingsFile.c_str()))&((1<<autoLaneKeys2P)-1);
    gHideAutoLanes=GetPrivateProfileIntW(L"Gameplay",L"HideAutoLanes",0,gSettingsFile.c_str())!=0;
    gBgaVideoScalePercent = bms::normalizeBgaVideoScalePercent(static_cast<int>(
        GetPrivateProfileIntW(L"Display", L"BgaVideoScalePercent", 100, gSettingsFile.c_str())));
    gBgaSharpening = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Display", L"BgaSharpening", 0, gSettingsFile.c_str())),
                               0, bms::bgaSharpeningMax);
    gBgaAutoOnly=GetPrivateProfileIntW(L"Display",L"BgaAutoplayOnly",0,gSettingsFile.c_str())!=0;
    gBpmGuide=GetPrivateProfileIntW(L"Gameplay",L"BpmGuide",0,gSettingsFile.c_str())!=0;
    gShowHiddenNotes=GetPrivateProfileIntW(L"Gameplay",L"ShowHiddenNote",0,gSettingsFile.c_str())!=0;
    gMarkProcessedNotes=GetPrivateProfileIntW(L"Gameplay",L"MarkProcessedNote",0,gSettingsFile.c_str())!=0;
    gPreviewStartMode=std::clamp(int(GetPrivateProfileIntW(L"Gameplay",L"PreviewStart",0,gSettingsFile.c_str())),0,2);
    const auto playSetting=[](const std::wstring& key,int limit){
        return std::clamp(int(GetPrivateProfileIntW(L"Gameplay",key.c_str(),0,gSettingsFile.c_str())),0,limit);
    };
    gTimingThresholdMs=playSetting(L"TimingThresholdMs",500);
    for(size_t i=0;i<gReplayRules.size();++i)gReplayRules[i]=playSetting(L"ReplayRule"+std::to_wstring(i+1),6);
    gTimingHintCondition=std::clamp(int(GetPrivateProfileIntW(L"Gameplay",L"TimingHintCondition",0,gSettingsFile.c_str())),0,3);
    gAccuracyLimit=static_cast<AccuracyLimit>(std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Gameplay",L"AccuracyLimit",0,gSettingsFile.c_str())),0,4));
    gSkinJudgementMode=std::clamp(int(GetPrivateProfileIntW(L"Skin",L"JudgementMode",1,gSettingsFile.c_str())),-1,1);
    gSkinComboMode=std::clamp(int(GetPrivateProfileIntW(L"Skin",L"ComboMode",1,gSettingsFile.c_str())),-1,1);
    gComboTextYOffset = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Gameplay", L"ComboTextYOffset", 0, gSettingsFile.c_str())), HUD_TEXT_Y_MIN, HUD_TEXT_Y_MAX);
    gJudgementTextYOffset = std::clamp(static_cast<int>(GetPrivateProfileIntW(L"Gameplay", L"JudgementTextYOffset", 0, gSettingsFile.c_str())), HUD_TEXT_Y_MIN, HUD_TEXT_Y_MAX);
    const int bufferFrames = startup.buffer;
    gSoundBufferFrames = std::find(SOUND_BUFFER_OPTIONS.begin(), SOUND_BUFFER_OPTIONS.end(), bufferFrames) != SOUND_BUFFER_OPTIONS.end() ? bufferFrames : 256;
    gAudio.setBufferFrames(static_cast<uint32_t>(gSoundBufferFrames));
    gNoteHeight = ui(kFixedNoteHeight);
    for (size_t lane = 0; lane < gLaneColors.size(); ++lane) {
        const std::wstring key = L"Lane" + std::to_wstring(lane);
        const UINT value = GetPrivateProfileIntW(L"NoteColors", key.c_str(), gLaneColors[lane%8], gSettingsFile.c_str());
        const auto allowed = noteColors(static_cast<int>(lane));
        if (value == static_cast<UINT>(allowed[0]) || value == static_cast<UINT>(allowed[1]))
            gLaneColors[lane] = static_cast<int>(value);
    }
    const int resolutionWidth = startup.width;
    const int resolutionHeight = startup.height;
    gResolutionConfigured = resolutionWidth > 0 && resolutionHeight > 0;
    gResolutionWidth = gResolutionConfigured ? resolutionWidth : 0;
    gResolutionHeight = gResolutionConfigured ? resolutionHeight : 0;
}

void saveDisplaySettings() {
    if (gSettingsFile.empty()) return;
    bms::ProfileUpdate profile(gSettingsFile); // writes changed values only
    profile.write(L"Browse", L"Background", std::to_wstring(gBrowseBackgroundMode).c_str());
    profile.write(L"Browse", L"KeyMode", std::to_wstring(static_cast<int>(gKeyModeFilter)).c_str());
    profile.write(L"Browse", L"Difficulty", std::to_wstring(gDifficultyFilter).c_str());
    profile.write(L"Browse", L"Sort", std::to_wstring(static_cast<int>(gSongSort)).c_str());
    profile.write(L"Browse", L"Target", std::to_wstring(static_cast<int>(gTargetKind)).c_str());
    profile.write(L"Browse", L"TargetRate", std::to_wstring(gDefaultTargetRate).c_str());
    profile.write(L"Browse", L"Blur", std::to_wstring(gBackgroundBlur).c_str());
    profile.write(L"Browse", L"Opacity", std::to_wstring(gBackgroundOpacity).c_str());
    profile.write(L"Browse", L"CustomBackground", gCustomBackgroundName.c_str());
    profile.write(L"Sound", L"SongPreview", gSongPreviewEnabled ? L"1" : L"0");
    profile.write(L"Sound", L"PreviewVolume", std::to_wstring(gPreviewVolume).c_str());
    profile.write(L"Sound", L"BufferFrames", std::to_wstring(gSoundBufferFrames).c_str());
    profile.write(L"Sound", L"OutputMode", std::to_wstring(gAudioOutputMode).c_str());
    profile.write(L"Sound", L"Endpoint",gOutputEndpoint.c_str());
    profile.write(L"Sound", L"AsioDriver", gAsioDriver.c_str());
    profile.write(L"System", L"CpuLimitPercent", std::to_wstring(gCpuLimitPercent).c_str());
    profile.write(L"System", L"MemoryLimitPercent", std::to_wstring(gMemoryLimitPercent).c_str());
    profile.write(L"System", L"GpuLimitPercent", std::to_wstring(gGpuLimitPercent).c_str());
    profile.write(L"System", L"ShowUsage", gShowResourceUsage ? L"1" : L"0");
    profile.write(L"System", L"CpuPerformanceMode", gCpuPerformanceMode ? L"1" : L"0");
    profile.write(L"Display", L"GearPosition", std::to_wstring(gGearPosition).c_str());
    profile.write(L"Display", L"DirectComposition", gDirectCompositionEnabled ? L"1" : L"0");
    profile.write(L"Display",L"Lr2Stretch",gLr2Stretch?L"1":L"0");
    profile.write(L"Display",L"Lr2UpscaleFilter",std::to_wstring(int(gLr2UpscaleFilter)).c_str());
    profile.write(L"Display", L"GpuRendering", gCompositionEnabled ? L"1" : L"0");
    constexpr std::array<const wchar_t*, 4> volumeKeys{L"MasterVolume", L"MusicVolume", L"KeyVolume", L"SfxVolume"};
    for (size_t i = 0; i < volumeKeys.size(); ++i)
        profile.write(L"Sound", volumeKeys[i], std::to_wstring(gVolumes[i]).c_str());
    profile.write(L"Sound", L"SelectBgmVolume", std::to_wstring(gSelectBgmVolume).c_str());
    const EqualizerSettings equalizer = AudioEngine::equalizer();
    profile.write(L"Sound", L"Equalizer", equalizer.enabled ? L"1" : L"0");
    for (int band = 0; band < EqualizerSettings::bandCount; ++band)
        profile.write(L"Sound", (L"EqualizerBand" + std::to_wstring(band)).c_str(), std::to_wstring(equalizer.gains[band]).c_str());
    profile.write(L"Sound", L"Pitch", gPitch.on ? L"1" : L"0");
    profile.write(L"Sound", L"PitchType", std::to_wstring(gPitch.type).c_str());
    profile.write(L"Sound", L"PitchSemitones", std::to_wstring(gPitch.semitones).c_str());
    const EffectSettings effector = AudioEngine::effector();
    profile.write(L"Sound", L"Effector", effector.enabled ? L"1" : L"0");
    for (int index = 0; index < EffectSettings::slotCount; ++index) {
        const std::wstring prefix = L"Fx" + std::to_wstring(index + 1);
        const auto& slot = effector.slots[index];
        profile.write(L"Sound", (prefix + L"On").c_str(), slot.on ? L"1" : L"0");
        profile.write(L"Sound", (prefix + L"Type").c_str(), std::to_wstring(slot.type).c_str());
        profile.write(L"Sound", (prefix + L"Target").c_str(), std::to_wstring(slot.target).c_str());
        profile.write(L"Sound", (prefix + L"P1").c_str(), std::to_wstring(slot.first).c_str());
        profile.write(L"Sound", (prefix + L"P2").c_str(), std::to_wstring(slot.second).c_str());
    }
    profile.write(L"Sound", L"AudioLatencyMs", std::to_wstring(gTimingOffsets.audioMs).c_str());
    profile.write(L"Display", L"NoteDisplayOffsetMs", std::to_wstring(gTimingOffsets.displayMs).c_str());
    profile.write(L"Gameplay", L"JudgeOffsetMs", std::to_wstring(gTimingOffsets.judgeMs).c_str());
    profile.write(L"Gameplay", L"AutoJudgeMode", std::to_wstring(gAutoJudgeMode).c_str());
    profile.write(L"Gameplay", L"LaneAutoJudge", gLaneJudgeEnabled ? L"1" : L"0");
    profile.write(L"Gameplay", L"LaneJudgeOffsets", bms::laneOffsetsText(gLaneJudgeOffsets).c_str());
    const std::wstring fps = std::to_wstring(gTargetFps);
    const std::wstring judgeOffset = std::to_wstring(gJudgeLineOffset);
    const std::wstring speed = std::to_wstring(static_cast<int>(std::lround(gNoteSpeed * 4)));
    const std::wstring judgementProfile = std::to_wstring(static_cast<int>(gJudgementProfile));
    const std::wstring grooveGaugeMode = std::to_wstring(static_cast<int>(gGrooveGaugeMode));
    const std::wstring comboTextYOffset = std::to_wstring(gComboTextYOffset);
    const std::wstring judgementTextYOffset = std::to_wstring(gJudgementTextYOffset);
    profile.write(L"Display", L"FPS", fps.c_str());
    profile.write(L"Display", L"NoteSubpixel", gNoteSubpixel ? L"1" : L"0");
    profile.write(L"Display", L"NvidiaReflex", gReflexRequested ? L"1" : L"0");
    profile.write(L"Display", L"NoteAntialias", gNoteAntialias ? L"1" : L"0");
    profile.write(L"Display", L"JudgeLineOffset", judgeOffset.c_str());
    profile.write(L"Display", L"SpeedSteps", speed.c_str());
    profile.write(L"Display", L"HiSpeedFix", std::to_wstring(static_cast<int>(gHiSpeedFix)).c_str());
    profile.write(L"Display", L"SelectFPS", std::to_wstring(gSelectFrameClock.setting()).c_str());
    profile.write(L"Display", L"SelectPowerSaving", gSelectPowerSaving ? L"1" : L"0");
    profile.write(L"Display", L"TopMenuBar", std::to_wstring(static_cast<int>(gTopMenuBarMode)).c_str());
    profile.write(L"Discord", L"RichPresence", gDiscordPresenceEnabled ? L"1" : L"0");
    profile.write(L"Display", L"SelectPowerDelay", std::to_wstring(gSelectPowerDelay).c_str());
    profile.write(L"Display", L"SelectPowerFPS", std::to_wstring(gSelectPowerFps).c_str());
    profile.write(L"Display", L"BgaVideoFPS", std::to_wstring(gBgaVideoFps).c_str());
    profile.write(L"Gameplay", L"JudgementProfile", judgementProfile.c_str());
    profile.write(L"Gameplay", L"GrooveGaugeMode", grooveGaugeMode.c_str());
    profile.write(L"Gameplay", L"LaneOption", std::to_wstring(static_cast<int>(gLaneOption)).c_str());
    profile.write(L"Gameplay", L"LaneOption2P", std::to_wstring(static_cast<int>(gLaneOption2P)).c_str());
    profile.write(L"Gameplay", L"DpOption", std::to_wstring(static_cast<int>(gDpOption)).c_str());
    profile.write(L"Gameplay", L"AdaptiveMode", std::to_wstring(static_cast<int>(gAdaptiveSettings.mode)).c_str());
    profile.write(L"Gameplay", L"AdaptiveStrength", std::to_wstring(gAdaptiveSettings.strength).c_str());
    profile.write(L"Gameplay", L"AdaptiveFactors", std::to_wstring(gAdaptiveSettings.factors).c_str());
    profile.write(L"Gameplay", L"GaugeAutoShift", std::to_wstring(gGaugeAutoShift).c_str());
    profile.write(L"Gameplay", L"BottomShiftableGauge", std::to_wstring(gGaugeShiftBottom).c_str());
    profile.write(L"Display",L"SeparatorOpacity",std::to_wstring(gSeparatorOpacity).c_str());
    profile.write(L"Gameplay",L"SongIntro",std::to_wstring(gIntroEnabled).c_str());
    profile.write(L"Gameplay",L"SongIntroMs",nullptr); // legacy key removed
    profile.write(L"Controller", L"PollingRateHz", std::to_wstring(gControllerPollingRate).c_str());
    profile.write(L"Gameplay", L"ReadyBpmBeep", gReadyBpmBeep ? L"1" : L"0");
    profile.write(L"Gameplay", L"RecordScreenshot", gRecordScreenshot ? L"1" : L"0");
    profile.write(L"Gameplay",L"StartWait",std::to_wstring(gStartWaitEnabled).c_str());
    profile.write(L"Gameplay",L"AutoScratch",std::to_wstring(gAutoScratch).c_str());
    profile.write(L"Gameplay",L"AutoScratch2P",std::to_wstring(gAutoScratch2P).c_str());
    profile.write(L"Gameplay",L"AutoLanes",std::to_wstring(gAutoLanes).c_str());
    profile.write(L"Gameplay",L"AutoLanes2P",std::to_wstring(gAutoLanes2P).c_str());
    profile.write(L"Gameplay",L"HideAutoLanes",std::to_wstring(gHideAutoLanes).c_str());
    profile.write(L"Display", L"BgaVideoScalePercent", std::to_wstring(gBgaVideoScalePercent).c_str());
    profile.write(L"Display", L"BgaOutputMode", std::to_wstring(static_cast<int>(gBgaOutputMode)).c_str());
    profile.write(L"Display", L"BgaKeyCountRetain", gBgaKeyCountRetain ? L"1" : L"0");
    profile.write(L"Display", L"UniversalBgaFile", gUniversalBgaFile.c_str());
    profile.write(L"Display", L"BgaSharpening", std::to_wstring(gBgaSharpening).c_str());
    profile.write(L"Display",L"BgaAutoplayOnly",std::to_wstring(gBgaAutoOnly).c_str());
    profile.write(L"Gameplay",L"BpmGuide",std::to_wstring(gBpmGuide).c_str());
    profile.write(L"Gameplay",L"ShowHiddenNote",std::to_wstring(gShowHiddenNotes).c_str());
    profile.write(L"Gameplay",L"MarkProcessedNote",std::to_wstring(gMarkProcessedNotes).c_str());
    profile.write(L"Gameplay",L"PreviewStart",std::to_wstring(gPreviewStartMode).c_str());
    profile.write(L"Gameplay",L"TimingThresholdMs",std::to_wstring(gTimingThresholdMs).c_str());
    for(size_t i=0;i<gReplayRules.size();++i)
        profile.write(L"Gameplay",(L"ReplayRule"+std::to_wstring(i+1)).c_str(),std::to_wstring(gReplayRules[i]).c_str());
    profile.write(L"Gameplay",L"TimingHintCondition",std::to_wstring(gTimingHintCondition).c_str());
    profile.write(L"Gameplay",L"AccuracyLimit",std::to_wstring(static_cast<int>(gAccuracyLimit)).c_str());
    profile.write(L"Skin",L"JudgementMode",std::to_wstring(gSkinJudgementMode).c_str());
    profile.write(L"Skin",L"ComboMode",std::to_wstring(gSkinComboMode).c_str());
    profile.write(L"Gameplay", L"ComboTextYOffset", comboTextYOffset.c_str());
    profile.write(L"Gameplay", L"JudgementTextYOffset", judgementTextYOffset.c_str());
    const std::wstring transparency = std::to_wstring(gLaneTransparency);
    profile.write(L"Display", L"LaneTransparency", transparency.c_str());
    const std::wstring darkness = std::to_wstring(gBgaDarkness);
    profile.write(L"Display", L"BGADarkness", darkness.c_str());
    const std::wstring brightness = std::to_wstring(gBgaBrightness), screenMode = std::to_wstring(gScreenMode);
    profile.write(L"Display", L"Brightness", brightness.c_str());
    profile.write(L"Display", L"ScreenMode", screenMode.c_str());
    const std::wstring resolutionWidth = gResolutionConfigured ? std::to_wstring(gResolutionWidth) : L"0";
    const std::wstring resolutionHeight = gResolutionConfigured ? std::to_wstring(gResolutionHeight) : L"0";
    profile.write(L"Display", L"ResolutionWidth", resolutionWidth.c_str());
    profile.write(L"Display", L"ResolutionHeight", resolutionHeight.c_str());
    const std::wstring cover = std::to_wstring(gLaneCoverPercent);
    profile.write(L"Display", L"LaneCover", cover.c_str());
    profile.write(L"Display", L"LaneHidden", std::to_wstring(gLaneHiddenPercent).c_str());
    for (size_t i = 0; i < gLaneSeparators.size(); ++i) {
        const std::wstring key = L"Separator" + std::to_wstring(i);
        profile.write(L"Display", key.c_str(), gLaneSeparators[i] ? L"1" : L"0");
    }
    for (size_t lane = 0; lane < gLaneColors.size(); ++lane) {
        const std::wstring key = L"Lane" + std::to_wstring(lane);
        const std::wstring value = std::to_wstring(gLaneColors[lane%8]);
        profile.write(L"NoteColors", key.c_str(), value.c_str());
    }
}

bool applyCpuPerformanceMode() {
    const int priority = gCpuPerformanceMode ? THREAD_PRIORITY_ABOVE_NORMAL : gDefaultThreadPriority;
    return SetThreadPriority(GetCurrentThread(), priority) != FALSE;
}

void updateBindingCaptureStatus() {
    constexpr std::array<const wchar_t*, 8> laneNames{ L"스크래치", L"1번 건반", L"2번 건반", L"3번 건반", L"4번 건반", L"5번 건반", L"6번 건반", L"7번 건반" };
    setBindingStatus(L"키 배치 설정: " + bms::keyProfileSlotName(gBindingMode,bms::keyProfileCaptureSlot(gBindingMode,gCaptureLane)) + L" (" + std::to_wstring(gCaptureLane+1) + L"/" + std::to_wstring(bms::KeyProfiles::counts[gBindingMode]) + L") 키를 누르세요 (Esc 취소)");
}

void beginKeyBindingCapture() {
    gPendingLaneKeys.fill(0);
    gCaptureLane = 0;
    gCaptureAwaitRelease = false;
    gCapturingBindings = true;
    updateBindingCaptureStatus();
    SetFocus(gSettingsWindow ? gSettingsWindow : gWindow);
}

void cancelKeyBindingCapture() {
    gCapturingBindings = false;
    gCaptureAwaitRelease = false;
    setBindingStatus(L"키 배치 변경을 취소했습니다. 기존 배치를 유지합니다.");
}

void acceptBindingKey(UINT key) {
    if (reservedBinding(key)) {
        setBindingStatus(L"Enter, Esc, 방향키, F1~F12, 숫자, Q, W, Alt, Windows 키는 지정할 수 없습니다. 다른 키를 누르세요.");
        return;
    }
    for (int captured = 0; captured < gCaptureLane; ++captured) {
        if (gPendingLaneKeys[static_cast<size_t>(bms::keyProfileCaptureSlot(gBindingMode, captured))] == key) {
            setBindingStatus(L"이미 다른 레인에 지정한 키입니다. 각 레인은 서로 다른 키를 사용해야 합니다.");
            return;
        }
    }
    gPendingLaneKeys[static_cast<size_t>(bms::keyProfileCaptureSlot(gBindingMode, gCaptureLane))] = key;
    gCaptureAwaitRelease = true;
    ++gCaptureLane;
    if (gCaptureLane < bms::KeyProfiles::counts[gBindingMode]) {
        updateBindingCaptureStatus();
        return;
    }
    if(gBindingMode==1){std::array<UINT,8> seven;std::copy_n(gPendingLaneKeys.begin(),8,seven.begin());if(!applyLaneKeys(seven)){cancelKeyBindingCapture();return;}}
    gKeyProfiles.keys[gBindingMode]=gPendingLaneKeys;
    for(auto& second:gKeyProfiles.scratchB[gBindingMode]){
        const auto lanesEnd=gPendingLaneKeys.begin()+bms::KeyProfiles::counts[gBindingMode];
        if(std::find(gPendingLaneKeys.begin(),lanesEnd,second)!=lanesEnd)second=0; // a lane took it
    }
    gKeyProfiles.save(gSettingsFile,gBindingMode);
    gCapturingBindings = false;
    gCaptureAwaitRelease = false;
    setBindingStatus(L"키 배치를 저장했습니다.");
    setText(gSettingsKeys, keySummary());
    updateSelection();
}

// Run before RmlUi/IsDialogMessage so physical binding keys never become UI navigation.
bool handleSettingsCaptureMessage(UINT message, WPARAM key, LPARAM data) {
    if (!gSettingsWindow || !gCapturingBindings) return false;
    if (message == WM_KEYDOWN) {
        if (key == VK_ESCAPE) cancelKeyBindingCapture();
        else if (!gCaptureAwaitRelease && (data & (1LL << 30)) == 0) acceptBindingKey(normalizedKey(key,data));
        return true;
    }
    if (message == WM_KEYUP) { gCaptureAwaitRelease=false; return true; }
    if (message == WM_SYSKEYDOWN) { setBindingStatus(L"Alt 키와 Alt 조합은 레인에 지정할 수 없습니다."); return true; }
    return message==WM_SYSKEYUP || message==WM_CHAR || message==WM_DEADCHAR;
}

// An empty POOR shows POOR but keeps the combo, as LR2 and beatoraja's 7-key rule do.
// Every start of the song's output goes through here: the menu sounds switch exclusive mode off, and a
// refused exclusive open is reported instead of playing shared in silence.
void applyAudioOutputMode() {
    gAudio.setWasapiExclusiveEnabled(gAudioOutputMode == 1);
    gAudio.setAsioDriver(gAudioOutputMode == 2 ? gAsioDriver : std::wstring{});
}
int audioOutputChoice() {
    const auto& choices=outputChoices();
    for(size_t i=0;i<choices.size();++i)
        if(choices[i].mode==gAudioOutputMode&&choices[i].id==(gAudioOutputMode==2?gAsioDriver:gOutputEndpoint))return int(i);
    return 0;
}
bool startPlayAudio(double seconds, std::wstring& error) {
    applyAudioOutputMode();
    if(gRecoverShared){
        gAudio.setAsioDriver({});
        gAudio.setWasapiExclusiveEnabled(false);
    }
    if (!gAudio.startAt(seconds, error, playbackTimingScale())) return false;
    gReopenOutput=false;
    if (gAudio.fellBackFromWasapiExclusive()) {
        gAudioModeNotice = gAudioOutputMode == 2 ? L"ASIO를 열지 못해 WASAPI 공유 모드로 재생했습니다. " + gAudio.asioError() :
            std::wstring(L"WASAPI 독점 모드를 열지 못해 공유 모드로 재생했습니다.");
        soluthm::crash::log(gAudioModeNotice);
    } else if(gAudio.endpointFallback()&&!gAudio.usingAsio())gAudioModeNotice=L"선택한 장치가 없어 Windows 기본 출력으로 전환했습니다.";
    else if(gRecoverShared)gAudioModeNotice=L"ASIO 오류로 이번 플레이는 WASAPI 공유 모드를 사용합니다.";
    else gAudioModeNotice.clear();
    return true;
}
#ifdef BMS_ENABLE_SKIN_BINDINGS
// A key's last judgement as beatoraja numbers it: 1 PGREAT, then early / late pairs from GREAT 2/3 to the empty
// POOR 10/11 (grade 5). A press that judged nothing (grade -1) goes back to 0.
// Its place in gBeatorajaKeyJudge: the slot, except that 24KEY's keys from the tenth on follow 500-519.
int beatorajaKeyJudgeIndex(int lane) {
    const int slot=beatorajaTimerSlot(lane);
    return gBeatorajaPlayMode==bms::ChartMode::Keyboard24&&slot>=10?slot+10:slot;
}
void setBeatorajaKeyJudge(int lane,int grade,bool early) {
    const int index=beatorajaKeyJudgeIndex(lane);
    if(gGhostPass||index<0||index>=static_cast<int>(gBeatorajaKeyJudge.size()))return;
    gBeatorajaKeyJudge[static_cast<std::size_t>(index)]=grade<0?0:grade==0?1:grade*2+(early?0:1);
}
#endif
void setJudgement(const std::wstring& text, COLORREF color, bool emptyPoor=false) {
    gTimingHint=0;
    if(!gGhostPass)gBeatorajaPerfectSide=0;
    gBeatorajaEmptyPoor=false;
    gSkinJudgementGrade=text==L"MINE"?5:-1;gSkinJudgementAt=std::chrono::steady_clock::now();
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gLr2PlayScene){
        (gLr2Play.judgeSide?gLr2Play.judge2P:gLr2Play.judge)=text==L"MINE"?0:-1;
        gLr2Play.fastSlow[gLr2Play.judgeSide?1:0]=0; // Only a key press says which way it was off.
        (gLr2Play.judgeSide?gLr2Play.judgeAt2P:gLr2Play.judgeAt)=gPlayhead;
    }
#endif
    const auto now = std::chrono::steady_clock::now();
    const bool alreadyVisible = !gJudgementText.empty() && now < gJudgementUntil;
    gJudgementText = text;
    gJudgementRainbow = false;
    gJudgementColor = color;
    if (alreadyVisible) gJudgementPop.reset();
    else gJudgementPop.start(now);
    gJudgementUntil = now + std::chrono::milliseconds(850);
#ifdef BMS_ENABLE_SKIN_BINDINGS
    emitSoluthmSkinEvent("judgement");
#endif
    const bool poor = text.find(L"POOR") != std::wstring::npos || text.find(L"MISS") != std::wstring::npos;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (poor && !emptyPoor) emitSoluthmSkinEvent("combo.break");
#endif
    const bool bad = text.find(L"BAD") != std::wstring::npos;
    if ((poor && !emptyPoor) || bad) {gFeedback.miss();gBattleTally.breakCombo(gJudgedSide);}
    // No-input benchmark: every note misses; keep the normal BGA layers (closer to real play).
    // beatoraja shows the miss layer while the combo is 0, so an empty POOR does only then.
    if (poor && (!emptyPoor || !gFeedback.combo()) && !gNoInputBenchmark) {gMissBgaUntil=gPlayhead+2.5;gPoorBgaStart=gPlayhead;}
}

void finishPlayback();
void captureBrowseBackdrop();
void startUiEffects() { gAudio.setWasapiExclusiveEnabled(false); std::wstring ignored; gAudio.startEffectsOnly(ignored); }

// System sounds (beatoraja names, see SystemSoundSet.h). User folders win over the skin "sounds" folder
// and Assets; a sound with no file stays silent. Reloading stops UI output because the render thread reads
// the effect bank without a lock, so it is refused during play / loading.
bms::SystemSoundFolders gSystemSoundFolders;
std::filesystem::path gSystemSoundAssets, gSystemSoundSkin;
#ifdef BMS_ENABLE_SKIN_BINDINGS
decltype(bms::SystemSoundFolders::set) currentLr2SoundSet(); // Lr2SkinSettings.inl
#endif
bool reloadSystemSounds(bool restartOutput) {
    if (gPlaying || gLoading) return false;
    if (restartOutput) gAudio.stop();
#ifdef BMS_ENABLE_SKIN_BINDINGS
    gSystemSoundFolders.set = currentLr2SoundSet();
#endif
    for (const auto& info : bms::systemSoundTable) {
        if (info.bgm) continue;
        gAudio.unloadEffect(info.effectId);
        const auto file = bms::resolveSystemSound(info.sound, gSystemSoundFolders, gSystemSoundSkin, gSystemSoundAssets);
        std::wstring error;
        if (!file.empty()) gAudio.loadEffect(info.effectId, file, error);
    }
    gSelectionAudio.initialize(gSystemSoundAssets, gSystemSoundSkin, gSystemSoundFolders);
    if (restartOutput) startUiEffects();
    return true;
}
bool triggerSystemSound(bms::SystemSound sound) { return gAudio.triggerEffect(bms::systemSoundInfo(sound).effectId); }
constexpr WPARAM RML_ACTION_PICK_SOUND_FOLDER = 0x7101, RML_ACTION_CLEAR_SOUND_FOLDER = 0x7102,
    RML_ACTION_PICK_BGM_FOLDER = 0x7103, RML_ACTION_CLEAR_BGM_FOLDER = 0x7104;
bool pickSystemSoundFolder(HWND owner, const std::filesystem::path& initial, const wchar_t* title, std::filesystem::path& selected) {
    Microsoft::WRL::ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) return false;
    DWORD flags{}; if (FAILED(dialog->GetOptions(&flags))) return false;
    if (FAILED(dialog->SetOptions(flags | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOCHANGEDIR))) return false;
    dialog->SetTitle(uiText(title).c_str());
    Microsoft::WRL::ComPtr<IShellItem> initialItem;
    if (!initial.empty() && SUCCEEDED(SHCreateItemFromParsingName(initial.c_str(), nullptr, IID_PPV_ARGS(&initialItem)))) dialog->SetFolder(initialItem.Get());
    if (dialog->Show(owner) != S_OK) return false;
    Microsoft::WRL::ComPtr<IShellItem> item; PWSTR value{};
    if (FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &value))) return false;
    selected = value; CoTaskMemFree(value);
    return true;
}
// Returns the status line for the settings page.
std::wstring applySystemSoundFolderAction(HWND owner, WPARAM action) {
    if (gPlaying || gLoading) return L"플레이 중에는 사운드 폴더를 바꿀 수 없습니다.";
    auto folders = gSystemSoundFolders;
    const bool bgm = action == RML_ACTION_PICK_BGM_FOLDER || action == RML_ACTION_CLEAR_BGM_FOLDER;
    auto& target = bgm ? folders.bgm : folders.sound;
    if (action == RML_ACTION_PICK_SOUND_FOLDER || action == RML_ACTION_PICK_BGM_FOLDER) {
        std::filesystem::path picked;
        if (!pickSystemSoundFolder(owner, target, bgm ? L"음악(BGM) 폴더 선택 — select / decide" : L"효과음 폴더 선택 — scratch, f-open, clear, fail …", picked)) return {};
        target = picked;
    } else target.clear();
    if (folders == gSystemSoundFolders) return {};
    gSystemSoundFolders = folders;
    bms::saveSystemSoundFolders(gSettingsFile, gSystemSoundFolders);
    reloadSystemSounds(true);
    if (target.empty()) return bgm ? L"기본 선곡 음악을 사용합니다." : L"기본 효과음을 사용합니다.";
    const auto set = bms::resolveSystemSoundSet(target, bgm);
    if (set.empty()) return bgm ? L"select / decide 파일이 없는 폴더입니다. 없는 소리는 기본 소리를 사용합니다."
                                : L"clear 파일이 없는 폴더입니다. 있는 파일만 사용하고 나머지는 기본 소리를 사용합니다.";
    return (bgm ? L"음악 폴더 적용: " : L"효과음 폴더 적용: ") + set.wstring();
}

// JUDGE AREA: the early side of a lane's windows, in milliseconds: PGREAT, GREAT, GOOD, BAD and the empty POOR
// reach. The same windows the press is judged with (LR2 rules, the official key windows or the RANK windows).
std::array<double,5> judgeAreaWindows(const bms::Chart& chart, int lane) {
    if (playUsesLr2Judgement()) {
        const auto w = bms::lr2JudgementWindows(chart, judgePlayhead());
        return {w.pGreatMs, w.greatMs, w.goodMs, w.badMs, bms::lr2EmptyPoorMs};
    }
    if (bms::usesOfficialLane(chart, lane)) {
        const auto& o = bms::officialJudgeWindow(chart.rank);
        const double bad = o.badFast;
        JudgementWindows w{double(o.pgreat), double(o.great), double(o.good), bad};
        if (chart.expandJudge) w = bms::expandJudgementWindows(w, bad);
        return {w.pGreatMs * chart.judgeScale, w.greatMs * chart.judgeScale, w.goodMs * chart.judgeScale, bad * chart.judgeScale,
            bms::emptyPoorEarlyMilliseconds};
    }
    const auto w = bms::chartJudgementWindows(chart, gPlayhead, playJudgementProfile());
    return {w.pGreatMs, w.greatMs, w.goodMs, w.badMs, std::max(w.badMs, bms::emptyPoorEarlyMilliseconds)};
}

JudgementWindows currentJudgementWindows() {
    if(gActiveChartIndex<0 || gActiveChartIndex>=static_cast<int>(gCharts.size())) return judgementWindows(playJudgementProfile());
    if (playUsesLr2Judgement()) return bms::lr2JudgementWindows(gCharts[gActiveChartIndex], judgePlayhead());
    return bms::chartJudgementWindows(gCharts[gActiveChartIndex],gPlayhead,playJudgementProfile());
}
#ifdef BMS_ENABLE_SKIN_BINDINGS
// Recent presses for the beatoraja timing / hit-error visualizers; replaced (not edited) so snapshots stay valid.
std::shared_ptr<const soluthm::skin::BeatorajaRecentJudges> gBeatorajaRecentJudges;
// Judge windows in ms as late/early pairs PG, GR, GD, BD, PR. Early is positive, as in beatoraja.
std::array<int,10> beatorajaJudgeArea() {
    const auto w=currentJudgementWindows();
    const auto ms=[](double v){return static_cast<int>(std::lround(v));};
    const int earlyPoor = playUsesLr2Judgement() ? ms(bms::lr2EmptyPoorMs) : ms(w.badMs*2);
    const int latePoor = playUsesLr2Judgement() ? 0 : ms(w.badMs);
    return {-ms(w.pGreatMs),ms(w.pGreatMs),-ms(w.greatMs),ms(w.greatMs),-ms(w.goodMs),ms(w.goodMs),
        -ms(w.badMs),ms(w.badMs),-latePoor,earlyPoor};
}
void pushBeatorajaRecentJudge(int offsetMs) {
    static std::uint64_t revision=0;
    auto next=gBeatorajaRecentJudges?std::make_shared<soluthm::skin::BeatorajaRecentJudges>(*gBeatorajaRecentJudges):
        std::make_shared<soluthm::skin::BeatorajaRecentJudges>();
    next->index=(next->index+1)%static_cast<int>(next->offsets.size());
    next->offsets[static_cast<std::size_t>(next->index)]=offsetMs;
    next->area=beatorajaJudgeArea();
    next->revision=++revision;
    gBeatorajaRecentJudges=std::move(next);
}
#endif
std::array<bool,8> primaryPressed() { std::array<bool,8> keys{};std::copy_n(gPressed.begin(),8,keys.begin());return keys; }
void resetMines() {
    gMineHit.clear();
    if(gActiveChartIndex>=0 && gActiveChartIndex<static_cast<int>(gCharts.size()))
        gMineHit.resize(gCharts[gActiveChartIndex].mines.size());
}
void showTimingJudgement(TimingJudgement judgement, int scoreUnits = 2) {
    BMS_PERF_SCOPE(judgeLogicMs);BMS_PERF_COUNT(judgements);BMS_PERF_EVENT(3,static_cast<int>(judgement),gPlayhead);
    if (gShowingResult||gAccuracyRestartPending) return;
    auto gaugeJudgement=judgement;
    if((judgement==TimingJudgement::Good && (gChartOptions.crazy.contains(L"good2bad") || gChartOptions.crazy.contains(L"great2bad"))) ||
       (judgement==TimingJudgement::Great && gChartOptions.crazy.contains(L"great2bad")))gaugeJudgement=TimingJudgement::Bad;
    if(scoreUnits>0) {gGrooveGauge.apply(gaugeJudgement);gResultScore.apply(judgement,scoreUnits);
        if(gPlayAnalysis)gPlayAnalysis->judge(gJudgedLane,static_cast<int>(judgement),scoreUnits);
        gBattleTally.judge(gJudgedSide,judgement,scoreUnits);
        countBeatorajaBucket(gBeatorajaJudgeBuckets,gPlayhead,static_cast<std::size_t>(judgement));}
    switch (judgement) {
    case TimingJudgement::PGreat: setJudgement(L"GREAT", RGB(255, 214, 20)); gJudgementRainbow = true; break;
    case TimingJudgement::Great: setJudgement(L"GREAT", RGB(74, 222, 128)); break;
    case TimingJudgement::Good: setJudgement(L"GOOD", RGB(56, 189, 248)); break;
    case TimingJudgement::Bad: setJudgement(L"BAD", RGB(251, 146, 60)); break;
    case TimingJudgement::Poor: setJudgement(L"POOR", RGB(248, 113, 113)); break;
    }
    gSkinJudgementGrade=static_cast<int>(judgement);
#ifdef BMS_ENABLE_SKIN_BINDINGS
    // A press sets its own side right after this; a note left to pass is late.
    setBeatorajaKeyJudge(gBeatorajaJudgementLane,static_cast<int>(judgement),false);
    setBeatorajaSkinTimer(gBeatorajaJudgementLane==0&&bms::hasScratch(gBeatorajaPlayMode)?243:240,true,true);
    if(judgement<=TimingJudgement::Good)setBeatorajaSkinTimer(446,true,true);
#endif
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gLr2PlayScene||lr2SlotActive(gLr2ResultFile)) {
        // 5 PGREAT down to 1 POOR; 0 is the empty POOR's own picture (showEmptyPoor).
        (gLr2Play.judgeSide?gLr2Play.judge2P:gLr2Play.judge)=5-static_cast<int>(judgement);
        if(scoreUnits>0)gLr2Play.counts[static_cast<std::size_t>(judgement)]+=scoreUnits;
    }
#endif
    requestAccuracyRestart(judgement);
    if (gPlaying && !gAccuracyRestartPending && !gNoInputBenchmark && gGrooveGauge.depleted()) finishPlayback();
}

// The tail of a CN / HCN whose head was missed can no longer be played: it counts as a POOR of its own, without
// another judgement on screen. The gauge has its own rule (applyMissedChargeTail).
void scoreMissedChargeTail(const bms::Note& note) {
    if (gShowingResult || !note.longNote() || note.mode == bms::LongNoteMode::LN) return;
    gResultScore.missTail();
    if(gPlayAnalysis)gPlayAnalysis->judge(gJudgedLane,static_cast<int>(TimingJudgement::Poor),2);
    gBattleTally.judge(gJudgedSide,TimingJudgement::Poor,2);
    countBeatorajaBucket(gBeatorajaJudgeBuckets,gPlayhead,static_cast<std::size_t>(TimingJudgement::Poor));
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gLr2PlayScene||lr2SlotActive(gLr2ResultFile))gLr2Play.counts[static_cast<std::size_t>(TimingJudgement::Poor)]+=2;
#endif
}

// A replay saved before empty POOR existed plays back without it.
bool playUsesEmptyPoor() { return !gReplay || gReplay->emptyPoor; }

// A press that hit no note, near one (LR2's empty POOR, beatoraja's MS): it costs gauge and counts in BP,
// but judges no note, keeps the combo and the EX score, and does not trigger the accuracy restart.
void showEmptyPoor(double signedOffset) {
    if (gShowingResult||gAccuracyRestartPending) return;
    const bool early=signedOffset<0;
    gGrooveGauge.applyEmptyPoor();
    gResultScore.addEmptyPoor(early);
    if(gPlayAnalysis)gPlayAnalysis->emptyPoor();
    gBattleTally.emptyPoor(gJudgedSide,early);
    setJudgement(L"POOR", RGB(248, 113, 113), true);
    gSkinJudgementGrade=static_cast<int>(TimingJudgement::Poor);gBeatorajaEmptyPoor=true;
    gTimingHint=gTimingHintCondition==3 ? 0 : early ? -1 : 1;
    gBeatorajaJudgeOffsetMs=static_cast<int>(std::lround(-signedOffset*1000/playbackTimingScale()));
#ifdef BMS_ENABLE_SKIN_BINDINGS
    setBeatorajaSkinTimer(gBeatorajaJudgementLane==0&&bms::hasScratch(gBeatorajaPlayMode)?243:240,true,true);
    if(gLr2PlayScene||lr2SlotActive(gLr2ResultFile)) {
        (gLr2Play.judgeSide?gLr2Play.judge2P:gLr2Play.judge)=0;
        gLr2Play.fastSlow[gLr2Play.judgeSide?1:0]=gTimingHint==0?0:early?1:2;
        ++(early?gLr2Play.fastCount:gLr2Play.slowCount);
    }
#endif
    if (gPlaying && !gNoInputBenchmark && gGrooveGauge.depleted()) finishPlayback();
}

void showHoldJudgement(HoldResult result, int scoreUnits=1) {
    switch (result) {
    case HoldResult::PGreat: showTimingJudgement(TimingJudgement::PGreat, scoreUnits); break;
    case HoldResult::Poor: showTimingJudgement(TimingJudgement::Poor, scoreUnits); break;
    case HoldResult::Bad: showTimingJudgement(TimingJudgement::Bad, scoreUnits); break;
    case HoldResult::None: break;
    }
}

// BMZ FAST / SLOW SEPARATION: the judgement's FAST/SLOW also goes to the scratch or key side
// (options 19030/19040 and timer 19010 for scratch, 19031/19041 and 19011 for keys).
void setSeparatedTimingHint(int lane) {
    if(gActiveChartIndex<0||gActiveChartIndex>=static_cast<int>(gCharts.size()))return;
    const bool scratch=bms::isScratchLane(gCharts[static_cast<std::size_t>(gActiveChartIndex)],lane);
    (scratch?gTimingHintScratch:gTimingHintKeys)=gTimingHint;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    setBeatorajaSkinTimer(scratch?19010:19011,true,true);
#endif
}

void lr2JudgeLane(std::size_t lane) {
    const bool keyboard=gActiveChartIndex>=0&&gActiveChartIndex<static_cast<int>(gCharts.size())&&
        gCharts[static_cast<std::size_t>(gActiveChartIndex)].mode==bms::ChartMode::Keyboard24;
    gJudgedSide=lane>=8&&!keyboard?1:0;
    gJudgedLane=static_cast<int>(lane);
#ifdef BMS_ENABLE_SKIN_BINDINGS
    gBeatorajaJudgementLane=static_cast<int>(lane);
    gLr2Play.judgeSide=keyboard?0:soluthm::skin::lr2::lr2Side(gLr2Play.type,static_cast<int>(lane));
#endif
}
void addPlayCombo(unsigned count) {gFeedback.addCombo(count);gBattleTally.addCombo(gJudgedSide,count);}
void resolveHold(size_t lane,HoldResult result) {
    if(result==HoldResult::None || gActiveChartIndex<0)return;
    lr2JudgeLane(lane);
    const auto& notes=gCharts[gActiveChartIndex].notes;const auto index=gHolds[lane].noteIndex();
    if(index>=notes.size())return;const auto& note=notes[index];
    if(gPlayAnalysis)gPlayAnalysis->aim(index);
    const double judgeT=laneJudgePlayhead(static_cast<int>(lane));
    [[maybe_unused]] const bool beforeTail=judgeT<note.timeSeconds+note.lengthSeconds;
    if(result!=HoldResult::PGreat && note.longNote())gLingeringLongNotes.push_back(index);
    else if(result==HoldResult::PGreat && note.longNote() && judgeT<note.timeSeconds+note.lengthSeconds)gReleasedLongNotes.push_back(index);
    if(result==HoldResult::PGreat && !note.endSampleId.empty())playKeySound(note.endSampleId);
    if(note.mode==bms::LongNoteMode::LN) {
        const bool lr2 = playUsesLr2Judgement();
        const auto grade = result == HoldResult::PGreat ? gHolds[lane].headJudgement()
            : lr2 ? TimingJudgement::Bad : TimingJudgement::Poor;
        if (lr2 && grade <= TimingJudgement::Good) addPlayCombo(1);
        showTimingJudgement(grade, 2);
    }
    else if((note.mode==bms::LongNoteMode::CN || gHolds[lane].bss()) && result==HoldResult::PGreat) {
        // HoldResult marks an accepted release; its exact grade must still use
        // the authored rank and the player's real release offset.
        // Autoplay releases on the tail itself.
        const auto grade=autoPlayedLane(static_cast<int>(lane))?TimingJudgement::PGreat:
            bms::judgeOffset((judgeT-note.timeSeconds-note.lengthSeconds)/playbackTimingScale(),currentJudgementWindows());
        if(grade<=TimingJudgement::Good)addPlayCombo(1);
        showTimingJudgement(grade,2);
    } else {if(result==HoldResult::PGreat)addPlayCombo(1);showHoldJudgement(result,2);}
#ifdef BMS_ENABLE_SKIN_BINDINGS
    // Let go too soon: the late side showTimingJudgement noted becomes the early one.
    if(const int slot=beatorajaKeyJudgeIndex(static_cast<int>(lane));result!=HoldResult::PGreat&&beforeTail&&!gGhostPass&&slot>=0)
        if(auto& judged=gBeatorajaKeyJudge[static_cast<std::size_t>(slot)];judged>1)judged&=~1;
#endif
}
void showHoldCombo(unsigned ticks) {
    if (!ticks) return;
    addPlayCombo(ticks);
    // Body ticks keep the combined HUD alive; scoring and gauge changes belong
    // only to the existing head/release judgements.
    setJudgement(L"GREAT", RGB(255, 214, 20));
    gJudgementRainbow = true;gSkinJudgementGrade=0;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gLr2PlayScene)(gLr2Play.judgeSide?gLr2Play.judge2P:gLr2Play.judge)=5;
#endif
}

int bgaLayerIndex(bms::BgaLayer layer) {
    switch (layer) {
    case bms::BgaLayer::Base: return 0;
    case bms::BgaLayer::Poor: return 1;
    case bms::BgaLayer::Layer: return 2;
    case bms::BgaLayer::Layer2: return 3;
    }
    return 0;
}

void updateBgaState(const bms::Chart& chart, double timeSeconds) {
    while (gBgaEventIndex < chart.bga.size() && chart.bga[gBgaEventIndex].timeSeconds <= timeSeconds) {
        const auto& event = chart.bga[gBgaEventIndex++];
        auto& active = gBgaActiveImages[static_cast<size_t>(bgaLayerIndex(event.layer))];
        if (active != event.imageId) {
            active = event.imageId;
        }
    }
}

std::filesystem::path executableFolder() {
    std::wstring buffer(32768, L'\0');
    DWORD size = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    buffer.resize(size);
    return std::filesystem::path(buffer).parent_path();
}

void initializeSettingsPath() {
    std::wstring overridePath(32768, L'\0');
    const DWORD overrideLength = GetEnvironmentVariableW(L"BMS_PLAYER_CONFIG_PATH", overridePath.data(), static_cast<DWORD>(overridePath.size()));
    if (overrideLength > 0 && overrideLength < overridePath.size()) {
        overridePath.resize(overrideLength);
        std::filesystem::path file(overridePath);
        if (file.is_absolute()) { gSettingsFile = file; return; }
    }
#ifdef BMS_FRAME_DIAGNOSTICS
    gSettingsFile=executableFolder()/L"BmsPlayer-Test.ini";return;
#endif
#ifdef BMS_PERF_DIAGNOSTICS
    gSettingsFile = executableFolder() / L"BmsPlayer-profile.ini";
    return;
#endif
    // The player profile in use (Settings > Player); the default profile is the root file itself.
    try { gSettingsFile=soluthm::activeSettingsPath(); } catch(...) { gSettingsFile.clear(); }
}
// The file the settings gate and per-install data go by: the same for every player profile.
std::filesystem::path rootSettingsFile() {
    if (!soluthm::profilesEnabled()) return gSettingsFile;
    try { return soluthm::settingsPath(); } catch (...) { return gSettingsFile; }
}

void historyAttach();
void loadRivalProfile();
void loadPlayRecords() {
    if (gOriginalRecords.empty()) gOriginalRecords = gPlayRecordsFile;
    gLnChoice = std::clamp(int(GetPrivateProfileIntW(L"Gameplay",L"LnChoice",0,gSettingsFile.c_str())),0,5);
    gGreenTarget=std::clamp(_wtoi(toolSetting(L"Green").c_str()),0,2000);
    gTrainer=toolSetting(L"Trainer");
    if(!bms::validTrainer(gTrainer))gTrainer.clear();
    gNoMine=toolSetting(L"NoMine")==L"1";
    gLegacy=toolSetting(L"Legacy")==L"1";
    gExpandJudge=toolSetting(L"ExpandJudge")==L"1";
    gJudgeArea=toolSetting(L"JudgeArea")==L"1";
    gExtraNoteDepth=std::clamp(_wtoi(toolSetting(L"ExtraNote").c_str()),0,bms::extraNoteMaxDepth);
    gExtraLongNote=std::clamp(_wtoi(toolSetting(L"ExtraLongNote").c_str()),0,bms::extraLongNoteCount-1);
    gNormalizePlay=toolSetting(L"Normalize")==L"1";
    gNormalizePreview=toolSetting(L"Preview")==L"1";
    gOnlineTarget=toolSetting(L"Target");
    {
        const auto open=gFilterFolder>=0&&gFilterFolder<int(gFilterFolders.size())?gFilterFolders[size_t(gFilterFolder)].first:L"";
        gFilterFolders.clear();gFilterFolder=-1;
        std::vector<wchar_t> keys(32768);
        GetPrivateProfileStringW(L"Filters",nullptr,L"",keys.data(),DWORD(keys.size()),gSettingsFile.c_str());
        for(auto p=keys.data();*p&&gFilterFolders.size()<size_t(filterFolderLimit);p+=wcslen(p)+1){
            auto query=toolSetting(p,L"Filters");
            if(query.empty())continue;
            if(p==open){gFilterFolder=int(gFilterFolders.size());gFilterQuery=bms::SongQuery(bms::toLower(query));}
            gFilterFolders.emplace_back(p,std::move(query));
        }
    }
    gSongPreview.setNormalization(gNormalizePreview?gSettingsFile.parent_path():std::filesystem::path{});
    if(!gPlayRecordStore.readable())gPlayRecordStore.flush(); // last chance for plays kept in memory before the file changes
    gPlayRecordsFile = gOriginalRecords;
    if(!gLnChoice && !gOriginalRecords.empty()){
        // Preserve untagged original records before legacy path adoption or a v2 write.
        std::error_code ec;
        if(std::filesystem::exists(gOriginalRecords,ec)){
            auto backup=gOriginalRecords;
            backup+=L".pre-v2.bak";
            std::filesystem::copy_file(gOriginalRecords,backup,std::filesystem::copy_options::skip_existing,ec);
            if(ec){gPlayRecordsFile.clear();setStatus(L"기록 백업 실패 · 저장 비활성화");}
        }
    }
    if(!ruleSuffix().empty()&&!gOriginalRecords.empty()) gPlayRecordsFile.replace_filename(gOriginalRecords.stem().wstring()+ruleSuffix()+L".ini");
    gPlayRecordStore.load();
    if(!gPlayRecordStore.readable())
        setStatus(L"플레이 기록 파일을 읽지 못했습니다. 기존 기록은 그대로 두고, 파일을 읽을 수 있게 되면 새 기록과 합쳐 저장합니다.");
    loadRivalProfile();
    historyAttach();
}

RecordChartId chartRecordId(const bms::Chart& chart) { return recordChartId(chart.path, chart.md5, chart.sha256); }

// Charts with a file hash use it as their record key. A record an older build stored under the
// chart's path moves to that key here, the first time the chart is listed, and the file is written once.
void rebuildChartRecordKeys() {
    gLr2ChartSummaries.clear();
    gChartRecordKeys.resize(gCharts.size());
    bool adopted = false;
    for (size_t i = 0; i < gCharts.size(); ++i) {
        const auto id = chartRecordId(gCharts[i]);
        gChartRecordKeys[i] = id.key;
        if (!id.legacyKey().empty() && gPlayRecords.contains(id.legacyKey())) adopted = gPlayRecordStore.adoptLegacyRecord(id) || adopted;
    }
    if (adopted) gPlayRecordStore.flush();
}

// The conditions the play just finished ran under, for the record.
RecordPlayOptions currentPlayOptions(const bms::Chart& chart) {
    RecordPlayOptions options;
    options.mode = static_cast<int>(chart.mode);
    options.gauge = activeGaugeModeText();
    options.lane = bms::laneOptionName(gPlayLaneOption);
    // Only a chart that has a 2P side plays under the 2P option.
    if (!bms::laneOptionKeys(chart, 1).empty()) options.lane2P = bms::laneOptionName(gPlayLaneOption2P);
    for (const int branch : chart.randomSelections) options.random += (options.random.empty() ? L"" : L",") + std::to_wstring(branch);
    return options;
}

// Seconds of song the play just finished lasted, at the speed it was played (pauses not counted).
int currentPlaySeconds() {
    const double scale = playbackTimingScale();
    if (!std::isfinite(gPlayhead) || gPlayhead <= 0 || !(scale > 0)) return 0;
    return static_cast<int>(std::min(gPlayhead / scale, 24.0 * 3600));
}

// The clear lamp a clear on this gauge earns, before a full combo or perfect lifts it. HAZARD has no lamp of its own.
RecordClearLamp gaugeClearLamp(GrooveGaugeMode mode) {
    switch (mode) {
    case GrooveGaugeMode::AssistEasy: return RecordClearLamp::AssistEasy;
    case GrooveGaugeMode::Easy: return RecordClearLamp::Easy;
    case GrooveGaugeMode::ExHard: case GrooveGaugeMode::Hazard: return RecordClearLamp::ExHard;
    default: return hardClearGauge(mode) ? RecordClearLamp::Hard : RecordClearLamp::Normal;
    }
}

#ifdef BMS_ENABLE_SKIN_BINDINGS
// LR2 skins: the lamp a clear on the gauge saves (options 63-65: 2 easy, 3 normal, 4 hard).
int lr2SaveLamp(GrooveGaugeMode mode) {
    switch (gaugeClearLamp(mode)) {
    case RecordClearLamp::AssistEasy: case RecordClearLamp::Easy: return 2;
    case RecordClearLamp::Hard: case RecordClearLamp::ExHard: return 4;
    default: return 3;
    }
}
// The course stage the play or result screen shows (options 280-283 and 289). The run stays active on the
// last stage's result, where it is no longer running.
int lr2StageOption() {
    return soluthm::skin::lr2::stageOption(gCourse.active(), gCourse.stage(), gCourse.finalStage());
}
// The course kind options (290-293) of the decide, play and result screens.
int lr2CourseKind() {
    return soluthm::skin::lr2::courseKindOption(gCourse.active(), gCourse.constraints().grade, survivalGauge(playGaugeMode()));
}
#endif

// Clear lamp of the play just finished: failed, the gauge's clear, full combo or perfect.
RecordClearInfo currentClearInfo(bool cleared) {
    RecordClearInfo info{RecordClearLamp::Failed, L"7KEYS", activeGaugeModeText()};
    if (!cleared) return info;
    const auto counts = gResultScore.judgementCounts();
    // The lamp follows the combo, so an empty POOR (in BP, but not a combo break) does not remove it.
    if (gResultScore.noteMissCount() == 0 && gResultScore.noteCount() > 0)
        info.lamp = counts[1] == 0 && counts[2] == 0 ? RecordClearLamp::Perfect : RecordClearLamp::FullCombo;
    else
        info.lamp = gaugeClearLamp(shownGaugeMode());
    return info;
}

const PlayRecord* playRecordForChart(size_t chartIndex) {
    if (chartIndex >= gChartRecordKeys.size()) return nullptr;
    // While BATTLE has doubled the entry, the chart's best score and lamp are not what is being played.
    if (chartIndex < gCharts.size() && bms::dpOptionBattle(bms::dpOptionFromInt(gCharts[chartIndex].dpOption))) return nullptr;
    return (gScoreSource?gImported:gPlayRecordStore).findPlayed(gChartRecordKeys[chartIndex]);
}

bool savePlayRecord(const bms::Chart& chart, bool cleared, unsigned maxCombo, int accuracyScore, const std::wstring& spec=L"LEGACY", int rank=-1) {
    if (!playSavesRecord()) return false; // practice, diagnostic and autoplay plays are not records
    const bool updated = gPlayRecordStore.saveChart(chartRecordId(chart), cleared, maxCombo, accuracyScore, spec, rank, currentClearInfo(cleared),
            gResultScore.exScore(), gResultScore.judgementCounts(), gResultScore.missCount(), gResultScore.noteCount(),
            currentPlayOptions(chart), currentPlaySeconds());
    if (updated && gList) InvalidateRect(gList, nullptr, FALSE);
    if (updated && !gPlayRecordStore.lastWriteSucceeded())
        setStatus(gPlayRecordStore.readable() ? L"플레이 기록을 저장하지 못했습니다." :
            L"플레이 기록 파일을 읽지 못해 저장을 미뤘습니다. 다음 저장 때 다시 시도합니다.");
    return updated && gPlayRecordStore.lastWriteSucceeded();
}
// Tests and tools that only know a path record it under the path key.
void savePlayRecord(const std::filesystem::path& chartPath, bool cleared, unsigned maxCombo, int accuracyScore, const std::wstring& spec=L"LEGACY", int rank=-1) {
    bms::Chart chart; chart.path = chartPath;
    savePlayRecord(chart, cleared, maxCombo, accuracyScore, spec, rank);
}

// The replay of the play that just ended. Takes the recorded steps, so it answers once.
std::optional<bms::ReplayData> replayOfPlay(const bms::Chart& chart, bool cleared) {
    if (!gReplayRecorder.active()) return std::nullopt;
    bms::ReplayData data;
    data.chartKey = chartRecordId(chart).key;
    data.layout = gPlayLayout;
    data.controlSeed = chart.controlSeed;
    data.optionSeed = chart.optionSeed;
    data.sRandomCorrection=1;
    data.laneSeed = gPlayLaneSeed;
    data.trainer=_wtoi(gArrangement.c_str());
    // 1 NO MINE, 2 LEGACY, 4 EXPAND JUDGE, 8.. EX NOTE depth (2 bits), 32.. EX LONG NOTE (3 bits)
    data.assists=int(gNoMine)+2*int(gLegacy)+4*int(gExpandJudge)+8*gExtraNoteDepth+32*gExtraLongNote;
    data.laneOption = static_cast<int>(gPlayLaneOption);
    data.laneOption2P = static_cast<int>(gPlayLaneOption2P);
    data.dpOption = static_cast<int>(gPlayDpOption);
    data.gaugeMode = static_cast<int>(playGaugeMode());
    data.gaugeAutoShift = static_cast<int>(gGrooveGauge.autoShift());
    data.gaugeShiftBottom = static_cast<int>(gGrooveGauge.autoShiftBottom());
    data.judgementProfile = static_cast<int>(playJudgementProfile());
    data.exScore = gResultScore.exScore();
    data.maxCombo = static_cast<int>(gFeedback.maxCombo());
    data.cleared = cleared;
    data.missCount = gResultScore.missCount();
    data.judgements = gResultScore.judgementCounts();
    data.savedAt = static_cast<long long>(std::time(nullptr));
    data.emptyPoor = true;
    data.lr2Judgement = playUsesLr2Judgement();
    if (gAdaptivePlan) data.adaptive = bms::AdaptiveLanes{bms::adaptive::algorithmVersion, static_cast<int>(gAdaptivePlan->settings.mode),
        gAdaptivePlan->settings.strength, gAdaptivePlan->result.lanes};
    data.events = gReplayRecorder.events();
    gReplayRecorder.reset(false);
    return data;
}
// Keeps the play that just ended as the chart's latest replay, and in each other slot it now leads.
std::optional<bms::ReplayData> saveReplayOfPlay(const bms::Chart& chart, bool cleared) {
    auto data = playSavesRecord() ? replayOfPlay(chart, cleared) : std::nullopt;
    if (!data) return std::nullopt;
    gManualAvailable=replayStore().saveFinished(*data,&gResultReplaySaved);
    if (!gManualAvailable) OutputDebugStringW(L"Soluthm: could not save the replay\n");
    return data;
}

int selectedGroupIndex() {
    return gSongSelection.selectedGroupIndex();
}

bool selectSongGroupFromListRow(int row) {
    if (!gList || row < 0) return false;
    LVITEMW item{};
    item.mask = LVIF_PARAM;
    item.iItem = row;
    if(!ListView_GetItem(gList,&item))return false;
    if(item.lParam<0){gSongSelection.clearSelection();return true;}
    return gSongSelection.selectGroup(static_cast<int>(item.lParam));
}

int selectedIndex() {
    return gSongSelection.selectedChartIndex();
}

bool isCustomRandomListRow(int row) {
    LVITEMW item{};
    item.mask = LVIF_PARAM;
    item.iItem = row;
    return row >= 0 && ListView_GetItem(gList, &item) && item.lParam == bms::ui::customRandomSelectRowId;
}

std::wstring customRandomListLabel() {
    return gCustomRandomTitle == customRandomName ? gCustomRandomTitle :
        std::wstring(customRandomName) + L" · " + gCustomRandomTitle;
}

void saveLibraryNavigation(){const int i=selectedIndex();gSongFolders.save(i>=0&&i<int(gCharts.size())?gCharts[size_t(i)].path:std::filesystem::path{});}
int restoreLibraryChart(const std::filesystem::path& selected){
    const auto& groups=gSongSelection.groups();for(size_t i=0;i<groups.size();++i)for(size_t v=0;v<groups[i].chartIndices.size();++v)if(gCharts[groups[i].chartIndices[v]].path==selected){gSongSelection.selectGroup(int(i));gSongSelection.cycleSelectedVariant(int(v)-int(groups[i].selectedVariant));return int(i);}return -1;
}
void insertSongRow(size_t index);
void refreshSongRow(size_t index);
bool cycleSelectedVariant(int delta);

// Every chart is a list row of its own, so what the charts of one song share is kept here: the charts of
// each song (same folder and song, SP and DP together) and the one its preview plays from.
struct SongSiblings { std::vector<size_t> charts; size_t preview{}; };
std::vector<SongSiblings> gSongSiblings;
std::vector<size_t> gChartSong; // chart index -> gSongSiblings index
const SongSiblings* songSiblings(int chart) {
    if(chart<0||chart>=static_cast<int>(gChartSong.size())||gChartSong[static_cast<size_t>(chart)]>=gSongSiblings.size())return nullptr;
    return &gSongSiblings[gChartSong[static_cast<size_t>(chart)]];
}
int selectedPreviewIndex() {
    const int index=selectedIndex();
    const auto* song=songSiblings(index);
    return song?static_cast<int>(song->preview):index;
}

void stopBrowseMedia(bool deferPreviewStop) {
    gSongPreview.reset(deferPreviewStop);
    gBrowseBackdrop.reset();
    gBrowseMediaKey.clear();
    gBrowseAudioKey.clear();
    gBrowseAudioError.clear();
}

void updateBrowseMedia() {
    if (gPlaying || gShowingResult || gLoading) { if (!gBrowseMediaKey.empty()) stopBrowseMedia(); return; }
    const int index = selectedPreviewIndex();
    const auto* chart = index >= 0 && index < static_cast<int>(gCharts.size()) ? &gCharts[static_cast<size_t>(index)] : nullptr;
    const std::wstring key = (chart ? chart->path.wstring() : L"") + L"|" + std::to_wstring(gBrowseBackgroundMode) +
        L"|" + (gSongPreviewEnabled ? L"1" : L"0");
    if (key != gBrowseMediaKey) {
        if (!gBrowseAudioError.empty()) setStatus(L"");
        stopBrowseMedia(true); gBrowseMediaKey = key;
        gBrowseSelectedAt = std::chrono::steady_clock::now();
    }
}

void tickBrowseMedia() {
    const bool moving = songListMoving();
    gSongPreview.pauseWarmup(moving);
    if (!gSettingsWindow && !moving && gSongIndexWorker.hasPending())
        PostMessageW(gWindow, WM_LIBRARY_INDEX, 0, 0);
    if (gReplayStore.pollDisplaySlots()) updateSelection();
    if (!moving && !gBrowseReplayLookup.empty() && !gReplayStore.hasPendingDisplaySlots()) {
        replayStore().requestDisplaySlots(gBrowseReplayLookup);
        gBrowseReplayLookup.clear();
    }
    updateBrowseMedia();
    // Debounce rapid navigation; do not decode all the songs passed by the cursor.
    const int index = selectedPreviewIndex();
    if (gSongPreviewEnabled && gBrowseAudioKey.empty() && index >= 0 && index < static_cast<int>(gCharts.size()) &&
        std::chrono::steady_clock::now() - gBrowseSelectedAt >= std::chrono::milliseconds(500)) {
        gSongPreview.select(gCharts[static_cast<size_t>(index)]); gBrowseAudioKey = gBrowseMediaKey;
    }
    gSongPreview.tick(gVolumes[0], gPreviewVolume, gSoundBufferFrames, SongPreview::fadeDurationMs);
    if(!gStartupSplash)gSelectionAudio.tickMusic(gVolumes[0],gSelectBgmVolume,gSongPreview.playing(),gSoundBufferFrames);
    const auto error = gSongPreview.lastError();
    if (!error.empty() && error != gBrowseAudioError) {
        gBrowseAudioError = error; setStatus(uiFormat(L"미리보기: {0}", uiText(error)));
    }
}

// Set while the song list and the hidden-files button wait for the LR2 select scene to cover them.
bool gLr2SelectControlsHeld{};
// True when the LR2 select scene will draw the coming select screen: Soluthm's controls must not
// show before it does.
bool holdSelectControlsForLr2() {
#ifdef BMS_ENABLE_SKIN_BINDINGS
    gLr2SelectControlsHeld = !gLr2SelectFile.empty() && gCompositionEnabled && !gLr2SelectGpuFailed &&
        !(gLr2SelectAttempted && !gLr2SelectScene && !beatorajaSkinFile(gLr2SelectFile)) && !gSongInfoVisible;
#endif
    return gLr2SelectControlsHeld;
}

void refreshHiddenChartCount() {
    gHiddenChartCount = static_cast<size_t>(std::count_if(gCharts.begin(), gCharts.end(),
        [](const auto& chart) { return !chart.playable; }));
}

void updateHiddenSongsVisibility() {
    if (!gHiddenSongs) return;
    const bool hasHidden = gHiddenChartCount != 0;
    // A select skin that is drawing covers the whole screen; this native button would sit on top of it and take the clicks
    // meant for the skin's own buttons.
    bool underSkin = false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    underSkin = gLr2SelectActive;
#endif
    ShowWindow(gHiddenSongs, hasHidden && !gStartupSplash && !gPlaying && !gShowingResult && !gLr2SelectControlsHeld && !underSkin ? SW_SHOWNA : SW_HIDE);
    EnableWindow(gHiddenSongs, hasHidden && !gLoading);
}

void finishStartupSplash() {
    if (!gStartupSplash) return;
    gStartupSplash = false;
    gStartupSplashImage.reset();
    if (!holdSelectControlsForLr2()) ShowWindow(gList, SW_SHOWNA);
    updateHiddenSongsVisibility();
    InvalidateRect(gWindow, nullptr, FALSE);
    SetFocus(gLr2SelectControlsHeld ? gWindow : gList);
}

void updateSelection() {
    const int scrollIndex = selectedIndex();
    const auto scrollKey = scrollIndex >= 0 && scrollIndex < static_cast<int>(gCharts.size()) ?
        gCharts[static_cast<size_t>(scrollIndex)].path.wstring() : std::wstring{};
    if (scrollKey != gBrowseTextKey) {
        gBrowseTextKey = scrollKey;
        gBrowseTextStartedAt = std::chrono::steady_clock::now();
    }
    {
        const auto now = std::chrono::steady_clock::now();
        const int groupIndex = selectedGroupIndex();
        const auto& groups = gSongSelection.groups();
        if (groupIndex >= 0 && groupIndex < static_cast<int>(groups.size())) {
            const auto& group = groups[static_cast<size_t>(groupIndex)];
            std::wstring key = group.directory;
            key.push_back(L'\0'); key += group.title;
            key.push_back(L'\0'); key += std::to_wstring(static_cast<int>(group.mode));
            const double nextTarget = static_cast<double>(std::min(group.selectedVariant,
                group.chartIndices.empty() ? size_t{} : group.chartIndices.size() - 1));
            if (key != gBrowseDifficultyCarousel.groupKey) {
                gBrowseDifficultyCarousel.groupKey = std::move(key);
                gBrowseDifficultyCarousel.from = gBrowseDifficultyCarousel.target = nextTarget;
                gBrowseDifficultyCarousel.animating = false;
            } else if (nextTarget != gBrowseDifficultyCarousel.target) {
                // Retarget from the visible interpolated position so rapid input stays continuous.
                gBrowseDifficultyCarousel.from = gBrowseDifficultyCarousel.position(now);
                gBrowseDifficultyCarousel.target = nextTarget;
                gBrowseDifficultyCarousel.started = now;
                gBrowseDifficultyCarousel.animating = group.chartIndices.size() > 1;
            }
        } else {
            gBrowseDifficultyCarousel.groupKey.clear();
            gBrowseDifficultyCarousel.from = gBrowseDifficultyCarousel.target = 0.0;
            gBrowseDifficultyCarousel.animating = false;
        }
    }
    updateBrowseMedia();
    const int index = selectedIndex();
    if (index < 0 || index >= static_cast<int>(gCharts.size())) {
        gBrowseReplayLookup.clear();
        setText(gInfo, uiText(!gLoading && !gCharts.empty() && !gShowHiddenCharts && gHiddenChartCount == gCharts.size() ?
            L"실행 가능한 채보가 없습니다. 숨겨진 파일 보기에서 차단 이유를 확인하세요." :
            L"곡을 선택한 뒤 → 키나 Enter로 플레이하세요. ← 는 폴더를 닫습니다."));
        if (!selectSkinOnScreen()) InvalidateRect(gWindow, nullptr, FALSE);
        return;
    }
    auto& store = replayStore();
    gBrowseReplayLookup = chartRecordId(gCharts[static_cast<size_t>(index)]).key;
    setText(gInfo, uiText(store.hasCachedReplay(gBrowseReplayLookup) ?
        L"리플레이 보기: 7번 건반 · 최고 기록/최근 플레이 전환: 6번 건반" : L""));
    InvalidateRect(gList, nullptr, FALSE);
    if (!selectSkinOnScreen()) InvalidateRect(gWindow, nullptr, FALSE);
}

void showSelectedChartErrors() {
    const int index = selectedIndex();
    if (index < 0 || index >= static_cast<int>(gCharts.size())) return;
    const auto& chart = gCharts[static_cast<size_t>(index)];
    std::wstring details;
    auto append = [&](const std::wstring& text) {
        if (text.empty()) return;
        if (!details.empty()) details += L"\r\n\r\n";
        details += text;
    };
    append(chart.comment);
    append(uiText(chart.blockReason));
    append(uiParts(chart.partialLoadReason, L" · "));
    if (!chart.missingSampleFiles.empty()) {
        std::wstring missing = uiFormat(L"누락된 음원 파일 ({0}개)", chart.missingSampleFiles.size());
        for (const auto& path : chart.missingSampleFiles) missing += L"\r\n" + path.wstring();
        append(missing);
    }
    if (details.empty()) details = uiText(L"확인된 오류가 없습니다.");
    const auto title = uiFormat(L"곡 오류 정보 — {0}", chart.title);
    releaseControls(); // the box takes the keyboard
    MessageBoxW(gWindow, details.c_str(), title.c_str(), MB_OK | (chart.playable ? MB_ICONINFORMATION : MB_ICONWARNING));
}

#include "FavoriteHost.inl"
constexpr int goalFolderBase = -6000300;
bool isGoalFolderId(int id) { return id <= goalFolderBase && id > goalFolderBase - bms::goal_folders::Count; }
int gGoalFolder = -1, gGoalFolderReturnId{};
std::vector<bms::goal_folders::Mask> gChartGoalFolders;
bms::goal_folders::Mask gAvailableGoalFolders{};
void rebuildSongRows(int preferred);
#include "HistoryHost.inl"
void setSongRowText(size_t index, int rowIndex) {
    const auto& groups = gSongSelection.groups();
    if (index >= groups.size()) return;
    const auto& group = groups[index];
    if (group.chartIndices.empty()) return;
    const size_t variant = std::min(group.selectedVariant, group.chartIndices.size() - 1);
    const auto& chart = gCharts[group.chartIndices[variant]];
    std::wstring title = isFavoriteChart(chart) ? L"* " + chart.title : chart.title; // "*" marks a favorite
    if (!chart.subtitle.empty()) title += L"  " + chart.subtitle;
    std::wstring level = chart.playLevel.empty() ? L"-" : chart.playLevel;
    ListView_SetItemText(gList, rowIndex, 0, level.data());
    ListView_SetItemText(gList, rowIndex, 1, title.data());
}

void insertSongRow(size_t index) {
    LVITEMW row{};
    row.mask = LVIF_TEXT | LVIF_PARAM;
    row.iItem = ListView_GetItemCount(gList);
    row.pszText = const_cast<LPWSTR>(L"");
    row.lParam = static_cast<LPARAM>(index);
    const int inserted = ListView_InsertItem(gList, &row);
    if (inserted >= 0) setSongRowText(index, inserted);
}

void refreshSongRow(size_t index) {
    LVFINDINFOW find{}; find.flags = LVFI_PARAM; find.lParam = static_cast<LPARAM>(index);
    const int row = ListView_FindItem(gList, -1, &find);
    if (index < gSongSelection.groups().size() && row >= 0) {
        setSongRowText(index, row);
#ifdef BMS_ENABLE_SKIN_BINDINGS
        invalidateSkinSelectBars();
#endif
    }
}

bms::ui::SongEntryKind navigationKind(int id);
#include "DifficultyTableHost.inl"
#ifdef BMS_ENABLE_SKIN_BINDINGS
// beatoraja texts 1001 table name, 1002 level with its symbol, 1003 both; empty for a chart in no table.
void captureBeatorajaTableTexts(soluthm::skin::SkinDataProvider& provider,const bms::Chart* chart) {
    static const ChartTableText none;
    const auto& table=chart?chartTableText(*chart):none;
    provider.setBeatorajaHostText(1001,table.name);
    provider.setBeatorajaHostText(1002,table.level);
    provider.setBeatorajaHostText(1003,table.name.empty()?table.level:table.name+L" "+table.level);
}
// Options 1008, 178/179 and 1177. A chart known only from the library's cache has neither its #RANDOM nor its
// STOPs; music select reads them with the graphs (captureBeatorajaSelectAnalysis).
void fillBeatorajaChartOptions(soluthm::skin::BeatorajaPlayState& state,const bms::Chart& chart) {
    const auto& table=chartTableText(chart);
    state.tableSong=!table.name.empty()||!table.level.empty();
    state.songRandom=!chart.randomSelections.empty();
    state.bpmStop=!chart.stops.empty();
}
#endif
#include "CourseHost.inl"
// The song list's filters: key mode (Tab, LR2 button 11), difficulty (LR2 button 10) and, inside a
// difficulty table level, the charts that level lists.
// The 8 key's view: only the charts that lie in one folder, over whatever list was open.
int lr2ClearLamp(const PlayRecord* record) {
    if(!record||(!record->played&&!record->cleared))return 0;
    if(record->bestKnownClear) {
        constexpr std::array<int,9> lamps{1,2,2,3,4,4,5,5,5}; // Indexed by RecordClearLamp.
        const int lamp=lamps[std::min<std::size_t>(static_cast<std::size_t>(record->bestKnownClear->lamp),lamps.size()-1)];
        return record->cleared&&lamp<2?3:lamp; // a known failure never hides an older, unclassified clear
    }
    return record->cleared?3:1;
}
std::wstring gSameFolder, gSameFolderTitle; // gSameFolder: its chartFolderKey, empty outside the view
std::filesystem::path gSameFolderReturn;    // the chart to put the cursor back on
std::wstring chartFolderKey(const bms::Chart& chart) { return bms::toLower(chart.path.parent_path().lexically_normal().generic_wstring()); }
// The library summary a chart's filters and bars read (cached per chart); also without skin bindings.
const Lr2ChartSummary& lr2ChartSummary(size_t chartIndex) {
    const auto found = gLr2ChartSummaries.find(chartIndex);
    if (found != gLr2ChartSummaries.end()) return found->second;

    return gLr2ChartSummaries.emplace(chartIndex, bms::assistedSummary(bms::selectionSummary(gCharts[chartIndex],gLnChoice),gLegacy)).first->second;
}
void rebuildGoalFolders() {
    using namespace bms::goal_folders;
    gChartGoalFolders.assign(gCharts.size(), 0);
    gAvailableGoalFolders = 0;
    if (gShowHiddenCharts) return;
    const bool currentHistory = gHistorySets.rule == ruleSuffix();
    for (size_t i = 0; i < gCharts.size(); ++i) {
        const auto& chart = gCharts[i];
        if (!chart.playable || isIgnoredChart(chart)) continue;
        const auto summary = bms::assistedSummary(bms::selectionSummary(chart, gLnChoice), gLegacy);
        const auto hasNearGaugeAttempt = [&](int slot) {
            if (!currentHistory || gScoreSource || i >= gChartRecordKeys.size()) return false;
            const auto& charts = gHistorySets.nearGauge[slot];
            const auto found = charts.find(gChartRecordKeys[i]);
            return found != charts.end() && found->second == summary.judgementNotes;
        };
        const auto mask = matches(summary, playRecordForChart(i), hasNearGaugeAttempt(0), hasNearGaugeAttempt(1));
        gChartGoalFolders[i] = mask;
        gAvailableGoalFolders |= mask;
    }
}
bool chartMatchesKeyMode(size_t chartIndex) {
    for(const auto* query:{&gQuery,gFilterFolder>=0?&gFilterQuery:nullptr}){
        if(!query||!query->active()||chartIndex>=gCharts.size())continue;
        const auto* r=playRecordForChart(chartIndex);
        if(!query->matches(gCharts[chartIndex],lr2ChartSummary(chartIndex),lr2ClearLamp(r),r&&r->played))return false;
    }
    if(!chartInHistoryFolder(chartIndex))return false;
    if(gGoalFolder>=0&&gSameFolder.empty()&&(chartIndex>=gChartGoalFolders.size()||
        !(gChartGoalFolders[chartIndex]&bms::goal_folders::bit(static_cast<bms::goal_folders::Folder>(gGoalFolder)))))return false;
    return chartIndex < gCharts.size() && bms::keyModeFilterMatches(gKeyModeFilter, gCharts[chartIndex].mode) &&
        (gLampFilter<0 || lr2ClearLamp(playRecordForChart(chartIndex))==gLampFilter) && bms::difficultyFilterMatches(gDifficultyFilter, gCharts[chartIndex].difficulty) &&
        (!gSameFolder.empty() ? !isIgnoredChart(gCharts[chartIndex]) : chartInTableLevel(gCharts[chartIndex]) && chartInFavorites(gCharts[chartIndex]));
}
bool groupMatchesSearch(const bms::ui::SongGroup& group) {
    if (gSongSearch.empty()||gQuery.active()) return true;
    const auto word = bms::toLower(gSongSearch);
    for (const size_t c : group.chartIndices) {
        if (c >= gCharts.size()) continue;
        const auto& chart = gCharts[c];
        for (const auto* text : {&chart.title, &chart.subtitle, &chart.artist, &chart.subartist, &chart.genre})
            if (bms::toLower(*text).find(word) != std::wstring::npos) return true;
    }
    return false;
}
bool groupMatchesKeyMode(const bms::ui::SongGroup& group) {
    for (const size_t c : group.chartIndices) if (chartMatchesKeyMode(c)) return true;
    return false;
}
// Moves the group's displayed variant onto a chart that matches the key mode filter.
void normalizeGroupVariantForKeyMode(size_t index) {
    const auto& groups = gSongSelection.groups();
    if (index >= groups.size() || !groupMatchesKeyMode(groups[index])) return;
    const auto current = [&] { const auto& g = gSongSelection.groups()[index]; return g.chartIndices[std::min(g.selectedVariant, g.chartIndices.size() - 1)]; };
    if (chartMatchesKeyMode(current())) return;
    if (!gSongSelection.selectGroup(static_cast<int>(index))) return;
    for (size_t i = 0, n = groups[index].chartIndices.size(); i < n && !chartMatchesKeyMode(current()); ++i)
        if (!gSongSelection.cycleSelectedVariant(1)) break;
}
#ifdef BMS_ENABLE_SKIN_BINDINGS
void cycleLnChoice(bool forward);
int lr2RecordNotes(const PlayRecord* record, size_t chartIndex);
#endif
// What the group's row is sorted by under gSongSort, from the chart the row shows.
bms::SongSortKey songSortKey(size_t groupIndex) {
    bms::SongSortKey key;
    key.order = groupIndex;
    const auto& group = gSongSelection.groups()[groupIndex];
    const size_t chartIndex = group.chartIndices[std::min(group.selectedVariant, group.chartIndices.size() - 1)];
    const auto& chart = gCharts[chartIndex];
    switch (gSongSort) {
    case bms::SongSort::Artist: key.directory=bms::toLower(chart.artist);break;
    case bms::SongSort::Bpm: if(std::isfinite(chart.initialBpm)&&chart.initialBpm>0)key.numeric=chart.initialBpm;break;
    case bms::SongSort::Length: if(std::isfinite(chart.durationSeconds)&&chart.durationSeconds>0)key.numeric=chart.durationSeconds;break;
    case bms::SongSort::Miss: if(auto* r=playRecordForChart(chartIndex))key.numeric=r->minMissCount.value_or(-1);break;
    case bms::SongSort::Directory: key.directory = bms::toLower(chart.path.parent_path().lexically_normal().generic_wstring()); break;
    case bms::SongSort::Level:
        if (const auto level = bms::numericPlayLevel(chart)) key.level = static_cast<int>(std::clamp(double(*level), 0., 9999.));
        break;
#ifdef BMS_ENABLE_SKIN_BINDINGS // builds without the LR2 host (some tests) keep the title order here
    case bms::SongSort::Clear: key.lamp = lr2ClearLamp(playRecordForChart(chartIndex)); break;
    case bms::SongSort::Score:
        // The best EX score's share of its maximum; records from before EX scores use the accuracy score.
        if (const auto* record = playRecordForChart(chartIndex); record && record->played) {
            const int notes = lr2RecordNotes(record, chartIndex);
            if (record->bestExScore && notes > 0) key.score = std::min(1.0, *record->bestExScore / (2.0 * notes));
            else key.score = std::clamp(record->bestAccuracyScore / 1'000'000.0, 0.0, 1.0);
        }
        break;
#endif
    default: break;
    }
    return key;
}
// The virtual SETTINGS folder (SettingsFolderHost.inl).
int gSettingsFolder=-1, gSettingsCursor=-1; // -1 outside, 0 the categories, 1.. one category; row to select next
std::vector<std::pair<int,std::wstring>> settingFolderEntries();
std::wstring settingFolderLocationText();
bool navigateSettingFolder(int id,bool back);
bool changeSelectedSetting(int delta);
void refreshSettingFolderRows();

void rebuildSongRows(int preferred = -1) {
#ifdef BMS_ENABLE_SKIN_BINDINGS
    invalidateSkinSelectBars();
#endif
    // A rebuild inside a settings category (library update, filter key) stays on the same row.
    if(gSettingsFolder>=0&&gSettingsCursor<0)gSettingsCursor=ListView_GetNextItem(gList,-1,LVNI_SELECTED);
    clearSongListHeldKey();
    gSongListScroll.snap(0.0);
    gSongListRenderWindowStart = songListInvalidRenderWindow;
    gSongListRenderWindowSize = 0;
    int preferredFolder = std::exchange(gGoalFolderReturnId, 0);
    if (!preferredFolder && gGoalFolder < 0 && gSongFolders.isRoot()) {
        LVITEMW selected{};
        selected.mask = LVIF_PARAM;
        selected.iItem = ListView_GetNextItem(gList, -1, LVNI_SELECTED);
        if (selected.iItem >= 0 && ListView_GetItem(gList, &selected) && isGoalFolderId(static_cast<int>(selected.lParam)))
            preferredFolder = static_cast<int>(selected.lParam);
    }
    SendMessageW(gList, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(gList);
    if(gLibrarySources.configured())gSongFolders.configure(gLibrarySources.navigationRoots(),gLibrarySources.originalFolders);else gSongFolders.root(gCurrentFolder);gSongFolders.build(gCharts);
    if(gLibrarySources.configured())setText(gFolder,uiFormat(L"곡 폴더: {0}",gLibrarySources.roots.empty()?uiText(L"(없음)"):gSongFolders.isRoot()?std::wstring(L"ROOT"):gSongFolders.location().wstring()));
    rebuildTableLevels();
    const bool inTable=gTableView>=0, inCourses=gCourseFolder>=0;
    const bool inVirtualFolder=gFavoriteFolder||gIgnoreFolder||gFilterFolder>=0||gHistoryFolder>=0||gGoalFolder>=0;
    if (gGoalFolder>=0 || (gSongFolders.isRoot() && !inVirtualFolder && !inTable && !inCourses && gSettingsFolder<0))
        rebuildGoalFolders();
    if(inTable)setText(gFolder,tableLocationText());
    if(inCourses)setText(gFolder,courseFolderLocationText());
    if(gFavoriteFolder)setText(gFolder,uiText(L"즐겨찾기 (F8로 곡을 넣고 뺍니다)"));
    if(gIgnoreFolder)setText(gFolder,uiText(L"IGNORE (LR2 스킨의 즐겨찾기 버튼으로 뺍니다)"));
    if(gHistoryFolder>=0)setText(gFolder,historyFolderLocation());
    if(gGoalFolder>=0)setText(gFolder,bms::goal_folders::names[gGoalFolder]);
    if(gFilterFolder>=0&&gFilterFolder<int(gFilterFolders.size()))
        setText(gFolder,uiFormat(L"필터: {0}  ({1})",gFilterFolders[size_t(gFilterFolder)].first,gFilterFolders[size_t(gFilterFolder)].second));
    const auto folderRow=[&](int id,const std::wstring& title){LVITEMW item{};item.mask=LVIF_TEXT|LVIF_PARAM;item.iItem=ListView_GetItemCount(gList);item.pszText=const_cast<wchar_t*>(bms::ui::entryTypeLabel(navigationKind(id)));item.lParam=id;const int row=ListView_InsertItem(gList,&item);ListView_SetItemText(gList,row,1,const_cast<wchar_t*>(title.c_str()));};
    const bool sameFolder=!gSameFolder.empty();
    if(sameFolder)setText(gFolder,uiFormat(L"같은 폴더: {0}",gSameFolderTitle));
    if(gSettingsFolder>=0)setText(gFolder,settingFolderLocationText());
    if(gSettingsFolder>=0) {
        for(const auto& [id,title]:settingFolderEntries())folderRow(id,title);
    } else if(sameFolder) {
        folderRow(-1,L"UP"); // then the folder's charts
    } else if(inCourses) {
        folderRow(-1,L"UP");
        for(const auto& entry:courseFolderEntries(gCourseFolder))folderRow(courseRowId(entry.table,entry.index),courseRowLabel(*entry.course,tableDisplayName(gTables[static_cast<size_t>(entry.table)])));
    } else if(inVirtualFolder) {
        folderRow(-1,L"UP"); // then the matching songs, listed like any song group
    } else if(inTable) {
        folderRow(-1,L"UP");
        if(gTableLevel<0) {
            const auto& loaded=gTables[static_cast<size_t>(gTableView)];
            for(size_t i=0;i<loaded.levels.size();++i)folderRow(levelRowBase-int(i),tableLevelLabel(loaded,loaded.levels[i]));
            for(size_t i=0;i<loaded.table.courses.size()&&i<size_t(courseCodeStride);++i)folderRow(courseRowId(gTableView,int(i)),courseRowLabel(loaded.table.courses[i]));
        }
    } else {
        if(gLibrarySources.configured()?!gLibrarySources.roots.empty():!gCurrentFolder.empty()){if(!gSongFolders.isRoot())folderRow(-1,L"UP");else folderRow(-2,L"ALL SONGS");}
        // Difficulty tables sit beside ALL SONGS at the root (not yet downloaded tables are not listed).
        if(gSongFolders.isRoot())for(size_t i=0;i<gTables.size();++i)if(!gTables[i].table.name.empty())folderRow(tableRowBase-int(i),tableDisplayName(gTables[i]));
        // The course folders sit beside them: every course of the tables, and the class (dan) courses.
        if(gSongFolders.isRoot()){folderRow(courseFolderBase,courseFolderLabel(0));folderRow(courseFolderBase-1,courseFolderLabel(1));folderRow(favoriteFolderId,favoriteFolderLabel());
            if(const size_t ignored=ignoredChartCount())folderRow(ignoreFolderId,L"IGNORE  ("+std::to_wstring(ignored)+L")");
            folderRow(historyTodayFolderId,historyFolderLabel(0));folderRow(historyRecentFolderId,historyFolderLabel(1));
            if(!gRivalProfile.empty())folderRow(historyTodayFolderId-2,L"RIVAL AHEAD  ("+gRivalProfile+L")");
            for(size_t i=0;i<gFilterFolders.size();++i)folderRow(filterFolderBase-int(i),gFilterFolders[i].first);}
        for(size_t i=0;i<gSongFolders.folders.size();++i)folderRow(-3-int(i),gSongFolders.folders[i].filename().wstring());
        // After the folders, so the saved row cursor of the entries above does not shift.
        if(gSongFolders.isRoot())folderRow(bms::ui::settingsRowId,L"SETTINGS");
        if(gSongFolders.isRoot())for(int i=0;i<bms::goal_folders::Count;++i)
            if(gAvailableGoalFolders&bms::goal_folders::bit(static_cast<bms::goal_folders::Folder>(i)))
                folderRow(goalFolderBase-i,bms::goal_folders::names[i]);
    }
    int selectedRow = -1;
    refreshHiddenChartCount();
    const auto& groups = gSongSelection.groups();
    std::vector<size_t> shown;
    for (size_t i = 0; i < groups.size(); ++i) {
        const auto& group = groups[i];
        // A table level lists charts from the whole library; a table's level list has no charts.
        if (!sameFolder && ((inTable && gTableLevel < 0) || inCourses || gSettingsFolder >= 0)) break;
        if (group.chartIndices.empty()) continue;
        const auto& first = gCharts[group.chartIndices.front()];
        if (sameFolder ? chartFolderKey(first) != gSameFolder : (!inTable && !inVirtualFolder && !gSongFolders.accepts(first.path))) continue;
        if (first.playable == gShowHiddenCharts) continue;
        if (!groupMatchesKeyMode(group) || !groupMatchesSearch(group)) continue;
        normalizeGroupVariantForKeyMode(i);
        shown.push_back(i);
    }
    // LR2 sorts other than TITLE reorder the rows only; the selection model keeps its title order.
    if (gSongSort != bms::SongSort::Title) {
        std::vector<bms::SongSortKey> keys;
        keys.reserve(shown.size());
        for (const size_t i : shown) keys.push_back(songSortKey(i));
        std::stable_sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) { return bms::songSortLess(gSongSort, a, b); });
        for (size_t k = 0; k < keys.size(); ++k) shown[k] = keys[k].order;
    } else {
        // One song's charts that share a title (their difficulty is in the subtitle or nowhere) stand easiest first.
        const auto sameRun = [&](size_t a, size_t b) {
            const size_t left = groups[a].chartIndices.front(), right = groups[b].chartIndices.front();
            return songSiblings(static_cast<int>(left)) == songSiblings(static_cast<int>(right)) && groups[a].mode == groups[b].mode &&
                bms::toLower(groups[a].title) == bms::toLower(groups[b].title);
        };
        for (size_t begin = 0, end = 0; begin < shown.size(); begin = end) {
            for (end = begin + 1; end < shown.size() && sameRun(shown[begin], shown[end]); ++end) {}
            std::stable_sort(shown.begin() + begin, shown.begin() + end, [&](size_t a, size_t b) {
                return bms::comparePlayLevelAscending(gCharts[groups[a].chartIndices.front()], gCharts[groups[b].chartIndices.front()]) < 0;
            });
        }
    }
    // Every song folder (not the ROOT list, a table, the same-folder view or the hidden files) offers a
    // RANDOM row ahead of its songs; it picks one of the songs listed below and plays it.
    if (!shown.empty() && !sameFolder && !inTable && !inCourses && !inVirtualFolder && gSettingsFolder < 0 && !gShowHiddenCharts &&
        !gSongFolders.isRoot() && (gLibrarySources.configured() ? !gLibrarySources.roots.empty() : !gCurrentFolder.empty())) {
        folderRow(bms::ui::randomSelectRowId, L"RANDOM");
        folderRow(bms::ui::customRandomSelectRowId, customRandomListLabel());
    }
    for (const size_t i : shown) {
        if (static_cast<int>(i) == preferred) selectedRow = ListView_GetItemCount(gList);
        insertSongRow(i);
    }
    if (preferredFolder && gGoalFolder < 0 && gSongFolders.isRoot() && !inVirtualFolder && !inTable && !inCourses && gSettingsFolder < 0) {
        LVFINDINFOW find{};
        find.flags = LVFI_PARAM;
        find.lParam = preferredFolder;
        selectedRow = ListView_FindItem(gList, -1, &find);
        if (selectedRow < 0) selectedRow = 0; // the goal disappeared after its last chart was completed
    }
    if (selectedRow < 0 && ListView_GetItemCount(gList) > 0) selectedRow = std::clamp(gSongFolders.cursor(),0,ListView_GetItemCount(gList)-1);
    if (gSettingsCursor >= 0) selectedRow = std::min(gSettingsCursor, ListView_GetItemCount(gList) - 1);
    gSettingsCursor = -1;
    if (selectedRow >= 0) {
        ListView_SetItemState(gList, selectedRow, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(gList, selectedRow, FALSE);
        if (!selectSongGroupFromListRow(selectedRow)) gSongSelection.clearSelection();
    } else {
        gSongSelection.clearSelection();
    }
    gSongListScroll.snap(static_cast<double>(std::max(0, selectedRow)));
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gLr2SelectActive&&beatorajaSkinFile(gLr2SelectFile))rebuildBeatorajaFolderStats();
#endif
    SendMessageW(gList, WM_SETREDRAW, TRUE, 0);
    setText(gHiddenSongs, gShowHiddenCharts ? uiText(L"곡 목록으로 돌아가기") : uiFormat(L"숨겨진 파일 보기 ({0})", gHiddenChartCount));
    updateHiddenSongsVisibility();
    updateSelection();
    SetFocus(gList);
    InvalidateRect(gList, nullptr, TRUE);
    InvalidateRect(gWindow, nullptr, FALSE);
}

// Pick a row from the current list. The RANDOM row also starts it through the normal playback path.
bool startRandomSelectedSong(bool playImmediately = true, bool custom = false) {
    std::vector<int> songRows;
    const int count=ListView_GetItemCount(gList);
    const auto& groups=gSongSelection.groups();
    const auto artistQuery = custom && gCustomRandom.artistEnabled ? bms::toLower(gCustomRandom.artist) : std::wstring{};
    for(int row=0;row<count;++row){
        LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=row;
        if(!ListView_GetItem(gList,&item)||item.lParam<0||size_t(item.lParam)>=groups.size())continue;
        const auto& group = groups[size_t(item.lParam)];
        if (group.chartIndices.empty()) continue;
        if (custom) {
            const auto& chart = gCharts[group.chartIndices[group.selectedVariant]];
            if (!chart.playable || !bms::gameplayModeAllowed(chart) ||
                !gCustomRandom.matches(chart, gCustomRandom.favoriteEnabled && isFavoriteChart(chart), artistQuery)) continue;
        }
        songRows.push_back(row);
    }
    if(songRows.empty()){
        const auto message = custom ? L"커스텀 랜덤 조건에 맞는 채보가 없습니다." : L"이 폴더에는 무작위로 고를 수 있는 곡이 없습니다.";
        if (custom && selectSkinOnScreen()) uiMessageBox(gWindow, message, customRandomName, MB_OK | MB_ICONINFORMATION);
        else setStatus(message);
        return true;
    }
    static std::mt19937 generator{std::random_device{}()};
    const int pick=songRows[std::uniform_int_distribution<size_t>(0,songRows.size()-1)(generator)];
    gSongFolders.remember(pick);
    ListView_SetItemState(gList,pick,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    ListView_EnsureVisible(gList,pick,FALSE);
    selectSongGroupFromListRow(pick);
    gSongListScroll.snap(static_cast<double>(pick));
    updateSelection();
    if (playImmediately) beginSelectedChart();
    return true;
}

bool navigateSongFolder(bool back=false) {
    if(gPlaying||gShowingResult)return false;
    const int row=ListView_GetNextItem(gList,-1,LVNI_SELECTED);
    LVITEMW item{};item.mask=LVIF_PARAM;item.iItem=row;
    if(gLoading)return false;
    // The settings folder first: its row IDs are below the level and table rows' too.
    if(back&&navigateSettingFolder(-1,true))return true;
    if(!back&&row>=0&&ListView_GetItem(gList,&item)&&(item.lParam<=bms::ui::settingsRowId||(gSettingsFolder>=0&&item.lParam==-1)))
        return navigateSettingFolder(int(item.lParam),false);
    // Leaving the same-folder view returns to the list it was opened over, on the chart it was opened from.
    if(!gSameFolder.empty()&&(back||(row>=0&&ListView_GetItem(gList,&item)&&item.lParam==-1))) {
        gSameFolder.clear();
        rebuildSongRows(restoreLibraryChart(gSameFolderReturn));
        triggerSystemSound(bms::SystemSound::FolderClose);
        return true;
    }
    if(!back&&(row<0||!ListView_GetItem(gList,&item)||item.lParam>=0))return false;
    if(!back&&bms::ui::isRandomSelectRow(static_cast<int>(item.lParam)))
        return startRandomSelectedSong(true, item.lParam == bms::ui::customRandomSelectRowId);
    gSongFolders.remember(std::max(0,row));
    const int id=back?-1:int(item.lParam);
    // Course rows and folders first: their IDs are below the level and table rows' too.
    if(!back&&id>courseFolderBase&&id<=courseRowBase){startCourseByCode(courseRowBase-id);return true;}
    // The FAVORITE folder's ID is below the course folders' (the test for those is id<=courseFolderBase), so it goes first.
    if((gFavoriteFolder||gIgnoreFolder||gFilterFolder>=0||gHistoryFolder>=0)&&id==-1){gFavoriteFolder=gIgnoreFolder=false;gFilterFolder=gHistoryFolder=-1;}
    else if(gGoalFolder>=0&&id==-1){gGoalFolderReturnId=goalFolderBase-gGoalFolder;gGoalFolder=-1;}
    else if(!back&&isGoalFolderId(id)){gGoalFolder=goalFolderBase-id;gCourseFolder=gTableView=gTableLevel=-1;}
    else if(!back&&isHistoryFolderId(id)){gHistoryFolder=historyTodayFolderId-id;gCourseFolder=gTableView=gTableLevel=-1;}
    else if(!back&&isFilterFolderId(id)&&size_t(filterFolderBase-id)<gFilterFolders.size()){
        gFilterFolder=filterFolderBase-id;gFilterQuery=bms::SongQuery(bms::toLower(gFilterFolders[size_t(gFilterFolder)].second));
        gCourseFolder=gTableView=gTableLevel=-1;
        if(!gFilterQuery.error.empty())setStatus(gFilterQuery.error);
    }
    else if(!back&&id==favoriteFolderId){gFavoriteFolder=true;gCourseFolder=gTableView=gTableLevel=-1;}
    else if(!back&&id==ignoreFolderId){gIgnoreFolder=true;gCourseFolder=gTableView=gTableLevel=-1;}
    else if(gCourseFolder>=0&&id==-1)gCourseFolder=-1;
    else if(!back&&id<=courseFolderBase){gCourseFolder=courseFolderBase-id;gTableView=gTableLevel=-1;}
    else if(gTableView>=0&&id==-1){if(gTableLevel>=0)gTableLevel=-1;else gTableView=-1;} // out of a level, then out of the table
    else if(id<=levelRowBase){gTableLevel=levelRowBase-id;}
    else if(id<=tableRowBase){gTableView=tableRowBase-id;gTableLevel=-1;}
    else if(back){if(!gSongFolders.back())return false;}
    else gSongFolders.enter(id);
    rebuildSongRows();saveLibraryNavigation();
    triggerSystemSound(back||item.lParam==-1?bms::SystemSound::FolderClose:bms::SystemSound::FolderOpen);
    return true;
}

// The 8 key. As in beatoraja it works on a song row only, and does nothing inside the view.
void openSameFolder() {
    const int index=selectedIndex();
    if(gLoading||gSettingsFolder>=0||!gSameFolder.empty()||index<0||index>=static_cast<int>(gCharts.size()))return;
    const auto& chart=gCharts[static_cast<size_t>(index)];
    gSameFolderReturn=chart.path;
    gSameFolderTitle=chart.title+(chart.subtitle.empty()?L"":L" "+chart.subtitle);
    gSameFolder=chartFolderKey(chart);
    rebuildSongRows(selectedGroupIndex());
    triggerSystemSound(bms::SystemSound::FolderOpen);
}

int monitorRefreshHz() {
    int refreshHz = 60;
    if (gWindow) {
        const HMONITOR monitor = MonitorFromWindow(gWindow, MONITOR_DEFAULTTONEAREST);
        MONITORINFOEXW info{}; info.cbSize = sizeof(info);
        DEVMODEW mode{}; mode.dmSize = sizeof(mode);
        if (monitor && GetMonitorInfoW(monitor, &info) &&
            EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1)
            refreshHz = static_cast<int>(mode.dmDisplayFrequency);
    }
    return refreshHz;
}
// The select clock set to the monitor rate looks it up again once a second (the window may have moved).
std::chrono::steady_clock::time_point gSelectMonitorCheck{};
void followSelectMonitor() {
    if(gSelectFrameClock.setting()!=SelectFrameClock::monitorFps)return;
    const auto now=std::chrono::steady_clock::now();
    if(now<gSelectMonitorCheck)return;
    gSelectMonitorCheck=now+std::chrono::seconds(1);
    gSelectFrameClock.followMonitor(monitorRefreshHz());
}
// Frame clock of the screens between select and play (song entry, loading lead-in, result). They used
// to repaint every 16 ms, which looked choppy on high refresh monitors; now they follow the monitor.
SelectFrameClock gTransitionFrameClock;
bool gTransitionClockActive{};
// True when this call painted a frame.
bool tickTransitionFrame() {
    if(!gTransitionClockActive) {gTransitionFrameClock.setRate(monitorRefreshHz());gTransitionClockActive=true;}
    const auto now=SelectFrameClock::Clock::now();
    if(!gTransitionFrameClock.due(now))return false;
    frameprof::loopWait.end();
    gTransitionFrameClock.advance(now);
    InvalidateRect(gWindow,nullptr,FALSE);UpdateWindow(gWindow);
    return true;
}
DWORD transitionWaitMilliseconds() {return gTransitionFrameClock.waitMilliseconds(SelectFrameClock::Clock::now());}

// True while the list slide, a held UP/DOWN or the difficulty carousel needs a tick on each select frame.
// The select loop does the ticking: WM_TIMER came too late and too coarsely for a 50 ms repeat.
bool songListMoving() {
    return gSongListHeldKey || gSongListScroll.animating || gBrowseDifficultyCarousel.active(std::chrono::steady_clock::now());
}

void clearSongListHeldKey() {
    gSongListHeldKey = 0;
    gSongListNextRepeat = {};
}

int songListRowHeight() {
    if (gList && ListView_GetItemCount(gList) > 0) {
        RECT row{};
        if (ListView_GetItemRect(gList, 0, &row, LVIR_BOUNDS) && row.bottom > row.top)
            return row.bottom - row.top;
    }
    return songListFallbackRowHeight;
}

int wrapSongListRow(std::int64_t virtualRow, int rowCount) {
    if (rowCount <= 0) return -1;
    const auto count = static_cast<std::int64_t>(rowCount);
    const auto remainder = virtualRow % count;
    return static_cast<int>(remainder < 0 ? remainder + count : remainder);
}

struct SongListVisualHit {
    int row{-1};
    std::int64_t virtualRow{};
    explicit operator bool() const noexcept { return row >= 0; }
};

SongListVisualHit songListHitTestAtVisualY(int y) {
    if (!gList) return {};
    RECT viewport{};
    if (!GetClientRect(gList, &viewport) || y < viewport.top || y >= viewport.bottom) return {};
    const int count = ListView_GetItemCount(gList);
    const int rowHeight = songListRowHeight();
    if (count <= 0 || rowHeight <= 0) return {};
    const double centerY = static_cast<double>(viewport.top + viewport.bottom) * 0.5;
    const double index = gSongListScroll.position + (static_cast<double>(y) - centerY) / rowHeight;
    const auto virtualRow = static_cast<std::int64_t>(std::llround(index));
    return {wrapSongListRow(virtualRow, count), virtualRow};
}

bool smoothSongListActive() {
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (gLr2SelectActive) return true;
#endif
    return gRmlSongList.enabled();
}

bool selectSongListRow(int row, std::int64_t virtualRow, bool playClick = true,
    std::chrono::milliseconds duration = songListPointerSlide) {
    if (!gList || row < 0 || row >= ListView_GetItemCount(gList)) return false;
    const bool changed = (ListView_GetItemState(gList, row, LVIS_SELECTED) & LVIS_SELECTED) == 0;
    if (changed) {
        // LVS_SINGLESEL clears the previous row when the new one is selected.
        ListView_SetItemState(gList, row, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    }
    if (playClick) gAudio.triggerEffect(L"click");
    else if(changed)gAudio.triggerEffect(L"songlistscroll");
    if (smoothSongListActive()) {
        gSongListScroll.retarget(static_cast<double>(virtualRow), std::chrono::steady_clock::now(), duration);
    } else {
        gSongListScroll.snap(row);
        ListView_EnsureVisible(gList, row, FALSE);
    }
    return true;
}

std::chrono::milliseconds songListWheelDuration(double remainingRows) {
    // Several wheel messages can arrive before a frame. Spread a burst over
    // more frames without leaving the list sliding long after input stops.
    const double extraRows = std::clamp(std::abs(remainingRows) - 1.0, 0.0, 8.0);
    return songListPointerSlide + std::chrono::milliseconds(std::lround(extraRows * 15.0));
}

bool navigateSongList(int direction, int steps, std::chrono::milliseconds duration, bool wheel = false) {
    if (!gList || steps <= 0) return false;
    const int count = ListView_GetItemCount(gList);
    if (count <= 0) return false;
    const int current = ListView_GetNextItem(gList, -1, LVNI_SELECTED);
    if (count == 1 && current >= 0) return false;
    auto base = static_cast<std::int64_t>(std::llround(gSongListScroll.target));
    if (current < 0) base = direction > 0 ? -1 : 0;
    else if (!smoothSongListActive() || wrapSongListRow(base, count) != current) {
        base = current;
        gSongListScroll.snap(static_cast<double>(current));
    }
    const auto virtualRow = base + static_cast<std::int64_t>(direction) * steps;
    const int next = wrapSongListRow(virtualRow, count);
    if (wheel) duration = songListWheelDuration(static_cast<double>(virtualRow) -
        gSongListScroll.positionAt(SongListScroll::Clock::now()));
    return selectSongListRow(next, virtualRow, false, duration);
}

void scrollSongListWheel(int wheelDelta) {
    gSongListWheelRemainder += wheelDelta;
    const int notches = gSongListWheelRemainder / WHEEL_DELTA;
    gSongListWheelRemainder %= WHEEL_DELTA;
    if (notches) navigateSongList(notches > 0 ? -1 : 1, std::abs(notches), songListPointerSlide, true);
}

// Moves one row now and keeps moving while held (the arrows and the scratch).
void holdSongListMove(int direction) {
    const auto now = std::chrono::steady_clock::now();
    clearSongListHeldKey();
    if (navigateSongList(direction, 1, songListRepeatInitialDelay + songListRepeatLead)) {
        gSongListHeldKey = direction > 0 ? VK_DOWN : VK_UP;
        gSongListNextRepeat = now + songListRepeatInitialDelay;
    }
}

void tickSongListAnimations() {
    if (!gWindow || !gList) return;
    if (gPlaying || gShowingResult || gLoading) {
        clearSongListHeldKey();
        gSongListScroll.animating = false;
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    const bool carouselActive = gBrowseDifficultyCarousel.active(now);
    const double previousPosition = gSongListScroll.position;
    gSongListScroll.advance(now);
    bool selectionChanged = false;
    if (gSongListHeldKey && now >= gSongListNextRepeat) {
        const auto late = std::chrono::duration_cast<std::chrono::milliseconds>(now - gSongListNextRepeat);
        const int dueSteps = std::clamp(1 + static_cast<int>(late.count() / songListRepeatInterval.count()), 1, 16);
        const auto nextRepeat = std::max(gSongListNextRepeat + songListRepeatInterval * dueSteps,
            now + std::chrono::milliseconds(1));
        selectionChanged = navigateSongList(gSongListHeldKey == VK_DOWN ? 1 : -1, dueSteps,
            std::chrono::ceil<std::chrono::milliseconds>(nextRepeat - now) + songListRepeatLead);
        if (selectionChanged) gSongListNextRepeat = nextRepeat;
        else clearSongListHeldKey();
    }
    const bool positionChanged = std::abs(gSongListScroll.position - previousPosition) >= 0.0001;
    gSongListScroll.rebaseCycles(ListView_GetItemCount(gList));
#ifdef BMS_ENABLE_SKIN_BINDINGS
    // The LR2 scene covers the list, and the select loop draws that scene on this same frame.
    if (gLr2SelectActive) return;
#endif
    if (positionChanged || selectionChanged) {
        InvalidateRect(gList, nullptr, FALSE);
        UpdateWindow(gList);
    }
    if (carouselActive) { InvalidateRect(gWindow, nullptr, FALSE); UpdateWindow(gWindow); }
}

bool cycleSelectedVariant(int delta) {
    const int groupIndex = selectedGroupIndex();
    if (groupIndex < 0) return false;
    {
        // Skip variants that the key mode filter hides.
        const auto currentChart = [&] { const auto& g = gSongSelection.groups()[static_cast<size_t>(groupIndex)]; return g.chartIndices[std::min(g.selectedVariant, g.chartIndices.size() - 1)]; };
        const size_t startChart = currentChart();
        bool moved = false;
        for (size_t i = 0, n = gSongSelection.groups()[static_cast<size_t>(groupIndex)].chartIndices.size(); i < n; ++i) {
            if (!gSongSelection.cycleSelectedVariant(delta)) break;
            if (chartMatchesKeyMode(currentChart())) { moved = currentChart() != startChart; break; }
        }
        if (!moved) return false;
    }
    gAudio.triggerEffect(L"levelchange");
    refreshSongRow(static_cast<size_t>(groupIndex));
    updateSelection();
    InvalidateRect(gList, nullptr, FALSE);
    return true;
}

void insertLoadingRow() {
    LVITEMW row{};
    row.mask = LVIF_TEXT | LVIF_PARAM;
    row.iItem = 0;
    row.pszText = const_cast<LPWSTR>(L"Loading...");
    row.lParam = static_cast<LPARAM>(-1);
    ListView_InsertItem(gList, &row);
}

void toggleSongSort() {
    gSongSelection.toggleSort();
    const int preferred = gSongSelection.selectedGroupIndex();
    gBrowseSelections.fill(-1);
    gBrowseSelections[gShowHiddenCharts ? 1 : 0] = preferred;
    rebuildSongRows(preferred);
    setStatus(gSongSelection.sortDescending() ? L"곡 정렬: Z-A" : L"곡 정렬: A-Z");
}

void cycleKeyModeFilter(bool forward = true) {
    if (gPlaying || gShowingResult || gLoading) return;
    const int previous = gSongSelection.selectedGroupIndex();
    // The modes the cycle stops at, starting after the current one.
    std::vector<bms::KeyModeFilter> order;
    for (auto next = bms::nextKeyModeFilter(gKeyModeFilter); next != gKeyModeFilter; next = bms::nextKeyModeFilter(next))
        if (!bms::keyModeFilterOptional(next) || std::any_of(gCharts.begin(), gCharts.end(),
            [&](const bms::Chart& chart) { return bms::keyModeFilterMatches(next, chart.mode); })) order.push_back(next);
    const auto next = forward ? order.front() : order.back();
    gKeyModeFilter = next;
    gBrowseSelections.fill(-1);
    gBrowseSelections[gShowHiddenCharts ? 1 : 0] = previous;
    rebuildSongRows(previous);
    saveDisplaySettings();
    setStatus(uiFormat(L"키 모드: {0}", bms::keyModeFilterLabel(gKeyModeFilter)));
}

void cycleDifficultyFilter(bool forward = true) {
    if (gPlaying || gShowingResult || gLoading) return;
    const int previous = gSongSelection.selectedGroupIndex();
    gDifficultyFilter = bms::nextDifficultyFilter(gDifficultyFilter, forward);
    gBrowseSelections.fill(-1);
    gBrowseSelections[gShowHiddenCharts ? 1 : 0] = previous;
    rebuildSongRows(previous);
    saveDisplaySettings();
    setStatus(uiFormat(L"난이도: {0}", bms::difficultyFilterLabel(gDifficultyFilter)));
}

// LR2 select button 12: DIRECTORY -> LEVEL -> TITLE -> CLEAR -> SCORE (backwards with a right click).
void cycleSongSort(bool forward = true) {
    if (gPlaying || gShowingResult || gLoading) return;
    const int previous = gSongSelection.selectedGroupIndex();
    gSongSort = bms::nextSongSort(gSongSort, forward);
    gBrowseSelections.fill(-1);
    gBrowseSelections[gShowHiddenCharts ? 1 : 0] = previous;
    rebuildSongRows(previous);
    saveDisplaySettings();
    setStatus(uiFormat(L"정렬: {0}", bms::songSortLabel(gSongSort)));
}

// EX score the play races against (LR2 play numbers 151 / 108, bar graphs 14 / 15).
std::optional<int> onlineTarget(int notes);
// Said once when a play starts: whether the IR target is in use or the local target stands in for it
// (offline, not signed in, no answer yet, another rule or rate).
void announceOnlineTarget() {
    if(gIrBattleEx){setStatus(L"IR G-BATTLE "+gOnlineTarget+L" EX "+std::to_wstring(*gIrBattleEx));return;}
    if(gGhost){setStatus(uiFormat(L"G-BATTLE: 고스트 EX {0}과 대전합니다.",gGhost->exScore));return;}
    if(gOnlineTarget.empty()||gReplay||gAutoplay||gActiveChartIndex<0||gActiveChartIndex>=int(gCharts.size()))return;
    const int notes=int(bms::judgementNoteCount(gCharts[size_t(gActiveChartIndex)]));
    if(rivalProfileId(gOnlineTarget)){
        const bool rival=!gCourse.active()&&rivalProfileTarget(notes);
        setStatus(rival?uiFormat(L"라이벌 프로필 타깃 {0}",gRivalProfile):uiFormat(L"라이벌 프로필({0}) 기록이 없어 로컬 타깃을 사용합니다",gOnlineTarget.substr(8)));
        return;
    }
    const bool used=ruleSuffix().empty()&&!gCourse.active()&&playJudgementProfile()==JudgementProfile::Normal&&onlineTarget(notes);
    setStatus(uiFormat(used?L"IR 타깃 {0}":L"IR 타깃({0})을 받지 못해 로컬 타깃을 사용합니다",gOnlineTarget));
}
// BMZ ref 1978: EX score minus the next DJ grade border over all notes (borders ceil(k*M/9), k=2..8, then M).
int bmzNextBorderDiff(int ex, int notes) {
    const long long maxEx=2LL*std::max(notes,0);
    for(int k=2;k<=9;++k){
        const long long border=(maxEx*k+8)/9;
        if(ex<border)return static_cast<int>(ex-border);
    }
    return 0;
}
#ifdef BMS_ENABLE_SKIN_BINDINGS
// beatoraja numbers kept on the result screen: FAST/SLOW by grade (410-419), miss sums (420-427), the gauge (107)
// and the timing mean / deviation of the play (374-377).
void captureBeatorajaJudgeTotals(soluthm::skin::SkinDataProvider& provider) {
    using soluthm::skin::BindingId;
    const auto set=[&](BindingId id,double value){provider.set(id,static_cast<std::int64_t>(std::clamp(std::floor(value+1e-9),-1e9,1e9)));};
    const auto counts=gResultScore.judgementCounts();
    int early=0,late=0;
    for(std::size_t grade=0;grade<gBeatorajaEarlyLate.size();++grade){
        set(static_cast<BindingId>(static_cast<int>(BindingId::PlayEarlyPerfect)+static_cast<int>(grade)*2),gBeatorajaEarlyLate[grade][0]);
        set(static_cast<BindingId>(static_cast<int>(BindingId::PlayLatePerfect)+static_cast<int>(grade)*2),gBeatorajaEarlyLate[grade][1]);
        early+=gBeatorajaEarlyLate[grade][0];late+=gBeatorajaEarlyLate[grade][1];
    }
    const int emptyPoors=gResultScore.emptyPoorCount();
    set(BindingId::PlayMiss,emptyPoors);
    set(BindingId::PlayEarlyMiss,gResultScore.emptyPoors(true));set(BindingId::PlayLateMiss,gResultScore.emptyPoors(false));
    set(BindingId::PlayTotalEarly,early+gResultScore.emptyPoors(true));set(BindingId::PlayTotalLate,late+gResultScore.emptyPoors(false));
    set(BindingId::PlayComboBreak,counts[3]+counts[4]);set(BindingId::PlayPoorMiss,counts[4]+emptyPoors);set(BindingId::PlayBadPoorMiss,counts[3]+counts[4]+emptyPoors);
    set(BindingId::PlayBeatorajaGauge,gGrooveGauge.value());
    const auto split=[&](BindingId whole,BindingId decimals,double value){
        set(whole,std::trunc(value));
        // The hundredths keep the sign: skins add both parts to tell FAST from SLOW.
        const double hundredths=std::floor(std::abs(value-std::trunc(value))*100+1e-6);
        set(decimals,value<0?-hundredths:hundredths);
    };
    // Early is positive in beatoraja, late in TimingStats.
    split(BindingId::PlayTimingMean,BindingId::PlayTimingMeanDecimal,gTimingStats.count?-gTimingStats.mean():0.);
    split(BindingId::PlayTimingDeviation,BindingId::PlayTimingDeviationDecimal,gTimingStats.count?gTimingStats.deviation():0.);
}
#endif
int currentTargetExScore(std::optional<int> bestExScore, int notes) {
    if(gIrBattleEx)return *gIrBattleEx;
    if(gGhost)return gGhost->exScore; // a ghost battle's target is the ghost
    if(!gCourse.active()&&rivalProfileId(gOnlineTarget))
        if(auto ex=rivalProfileTarget(notes))return *ex;
    if(!gOnlineTarget.empty()&&ruleSuffix().empty()&&!gCourse.active()&&playJudgementProfile()==JudgementProfile::Normal)
        if(auto ex=onlineTarget(notes))return *ex;
    return bms::targetExScore(gTargetKind, bestExScore, notes, gDefaultTargetRate);
}

void buildSongGroups() {
    gSongSelection.setIndividualCharts(true); // every difficulty is a row of its own, as in beatoraja
    gSongSelection.rebuild(gCharts);
    const auto titles=bms::canonicalSongTitles(gCharts);
    std::unordered_map<std::wstring,size_t> songs;
    gSongSiblings.clear();
    gChartSong.assign(gCharts.size(),0);
    for(size_t i=0;i<gCharts.size();++i) {
        const auto [entry,added]=songs.try_emplace(bms::songGroupIdentity(gCharts[i],titles[i],true),gSongSiblings.size());
        if(added)gSongSiblings.emplace_back();
        gSongSiblings[entry->second].charts.push_back(i);
        gChartSong[i]=entry->second;
    }
    for(auto& song:gSongSiblings) {
        std::stable_sort(song.charts.begin(),song.charts.end(),[](size_t a,size_t b){
            if(gCharts[a].playable!=gCharts[b].playable)return gCharts[a].playable;
            return bms::comparePlayLevelAscending(gCharts[a],gCharts[b])<0;
        });
        song.preview=bms::sharePreviewTiming(gCharts,song.charts);
    }
}

bms::ui::SongEntryKind navigationKind(int id) {
    if(id<=-3&&size_t(-id-3)<gSongFolders.folders.size()&&gSongFolders.isLibraryFolder(gSongFolders.folders[size_t(-id-3)]))return bms::ui::SongEntryKind::LibraryRoot;
    return bms::ui::navigationEntryKind(id);
}
void startLibraryValidation(const std::filesystem::path& target={}) {
    gLibraryIndexStatus=L"라이브러리 확인 중...";setStatus(gLibraryIndexStatus);
    std::vector<bms::Chart> previous;
    if(!target.empty()){previous.reserve(gCharts.size());for(const auto& chart:gCharts)previous.push_back(bms::SongMetadataCache::metadata(chart));}
    gSongIndexWorker.start(gLibrarySources,[window=gWindow]{PostMessageW(window,WM_LIBRARY_INDEX,0,0);},
        [window=gWindow,last=std::chrono::steady_clock::time_point{}](size_t done,size_t total)mutable{
            const auto now=std::chrono::steady_clock::now();if(done!=total&&done!=0&&now-last<std::chrono::milliseconds(100))return;last=now;
            PostMessageW(window,WM_LIBRARY_PROGRESS,total?WPARAM(done*100/total):100,0);
        },target,std::move(previous),target.empty()?std::vector<std::filesystem::path>{}:gSongFolders.knownFolders);
}
void applyLibraryView() {
    const int index=selectedIndex();const auto selected=index>=0&&index<int(gCharts.size())?gCharts[size_t(index)].path:std::filesystem::path{};
    gLibrarySources.save();buildSongGroups();
    gSongFolders.configure(gLibrarySources.navigationRoots(),gLibrarySources.originalFolders);
    // A flattened directory need not be a destination in smart mode. Return to
    // the selected chart's new display parent when changing topology.
    gSongFolders.build(gCharts);
    if(gGoalFolder<0&&!selected.empty())gSongFolders.restore(gSongFolders.displayParent(selected),gCharts);
    rebuildSongRows(restoreLibraryChart(selected));saveLibraryNavigation();
}
bool registerLibraryPaths(const std::vector<std::filesystem::path>& paths) {
    std::vector<std::filesystem::path> added;
    for(auto path:paths){std::error_code ec;
        if(!std::filesystem::is_directory(path,ec)){
            const auto ext=bms::toLower(path.extension().wstring());
            if(!std::filesystem::is_regular_file(path,ec)||(ext!=L".bms"&&ext!=L".bme"&&ext!=L".bml"&&ext!=L".pms"&&ext!=L".bmson"&&ext!=L".mbm")){setStatus(L"지원하는 BMS 폴더 또는 채보 파일이 아닙니다.");continue;}
            path=path.parent_path(); // Register shared media in place, never copy.
        }
        if(gLibrarySources.add(path))added.push_back(gLibrarySources.roots.back());
    }
    if(!added.empty()){gLibrarySources.save();gSongFolders.configure(gLibrarySources.navigationRoots(),gLibrarySources.originalFolders);startLibraryValidation(added.size()==1?added.front():std::filesystem::path{});}
    else setStatus(L"이미 등록된 경로이거나 지원하지 않는 항목입니다.");
    return !added.empty();
}

void scanFolders(const std::vector<std::filesystem::path>& sources) {
    if (gLoading) return;
    for(const auto& source:sources)gLibrarySources.add(source);
    gLibrarySources.save();
    gSongPreview.clearCache();
    gSongPreview.pauseWarmup(true);
    saveLibraryNavigation();gSongIndexWorker.cancel();
    if (gLoadWorker.joinable()) gLoadWorker.join();
    gAudio.stop();
    finishPresentDiagnostics();
    gPlaying = false;
    const auto libraryRoot = gLibrarySources.roots.empty()?std::filesystem::path{}:gLibrarySources.roots.front();
    gCurrentFolder = libraryRoot;
    gHasPartialLoadCharts = false;
    gPartialLoadSummary.clear();
    setText(gFolder, uiFormat(L"곡 폴더: {0}", libraryRoot.empty()?uiText(L"(없음)"):libraryRoot.wstring()));
    if (!gSettingsFile.empty()) WritePrivateProfileStringW(L"Library", L"LastFolder", libraryRoot.c_str(), gSettingsFile.c_str());
    gSongSelection.clear();
    ListView_DeleteAllItems(gList);
    gCharts.clear();
    gHiddenChartCount = 0;
    gChartRecordKeys.clear();
    gLr2ChartSummaries.clear();
    updateHiddenSongsVisibility();
    gShowHiddenCharts = false;
    gBrowseSelections.fill(-1);
    EnableWindow(gHiddenSongs, FALSE);
    insertLoadingRow();
    setStatus(L"곡 라이브러리를 불러오고 있습니다...");
    UpdateWindow(gWindow);

    gLoading = true; gLoadCancelled = false;
    gLoadResult = {};
    const bool force=gForceLibraryRescan;gForceLibraryRescan=false;
    const auto librarySources=gLibrarySources;
    gLoadWorker = std::thread([librarySources, libraryRoot,force] {
    auto& charts = gLoadResult.charts;
    try {
    const auto progress = [](WPARAM stage) {
        return [stage, last = std::chrono::steady_clock::time_point{}](size_t completed, size_t total) mutable {
            const auto now = std::chrono::steady_clock::now();
            if (completed == 0 || completed == total || now - last >= std::chrono::milliseconds(100)) {
                PostMessageW(gWindow, WM_LOAD_PROGRESS, stage, total ? static_cast<LPARAM>(completed * 100 / total) : 100);
                last = now;
            }
        };
    };
    gLoadResult.folder = libraryRoot;
    const auto start = std::chrono::steady_clock::now();
    if(!force)charts=bms::snapshotSongLibraries(librarySources,&gLoadCancelled);
    gLoadResult.cachedIndex=!charts.empty();
    if(charts.empty()){
        auto update=bms::scanSongLibraries(librarySources,&gLoadCancelled,progress(2));
        charts=std::move(update.charts);
        gLoadResult.libraryFolders=std::move(update.folders);
        gLoadResult.importWarnings=std::move(update.warnings);
    }
    const auto pathIsWithin = [](const std::filesystem::path& parent, const std::filesystem::path& child) {
        const auto normalizedParent = std::filesystem::absolute(parent).lexically_normal();
        const auto normalizedChild = std::filesystem::absolute(child).lexically_normal();
        auto parentPart = normalizedParent.begin();
        auto childPart = normalizedChild.begin();
        for (; parentPart != normalizedParent.end(); ++parentPart, ++childPart)
            if (childPart == normalizedChild.end() || _wcsicmp(parentPart->c_str(), childPart->c_str()) != 0) return false;
        return true;
    };
    for (auto& chart : charts) {
        if (!chart.playable) continue;
        for (const auto& skipped : gLoadResult.skippedFiles) {
            if (!pathIsWithin(chart.path.parent_path(), skipped)) continue;
            chart.partialLoad = true;
            appendPartialLoadReason(chart, L"복사하지 못한 파일: " + skipped.filename().wstring());
        }
        if (chart.partialLoad && chart.partialLoadReason.empty())
            chart.partialLoadReason = L"일부 채보 데이터를 읽지 못했습니다.";
    }
    std::stable_sort(charts.begin(), charts.end(), [&](const bms::Chart& a, const bms::Chart& b) {
        const int levelOrder = bms::comparePlayLevelAscending(a, b);
        if (levelOrder != 0) return levelOrder < 0;

        // Keep equal-level and unranked charts deterministic without inventing levels.
        const int groupA = bms::ui::songNameGroup(a.title), groupB = bms::ui::songNameGroup(b.title);
        if (groupA != groupB) return groupA < groupB;
        const int titleOrder = bms::ui::compareTitleText(a.title, b.title, groupA);
        if (titleOrder != 0) return titleOrder < 0;
        return bms::ui::compareTitleText(a.path.wstring(), b.path.wstring(), 2) < 0;
    });
    gLoadResult.scanSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    } catch (const bms::LibraryError& error) { gLoadResult.error = error.message; }
    catch (const std::filesystem::filesystem_error& error) { gLoadResult.error = L"곡 파일을 복사하거나 읽지 못했습니다: " + error.path1().wstring(); }
    catch (...) { gLoadResult.error = L"곡 폴더를 읽지 못했습니다. 폴더 경로를 확인하세요."; }
    PostMessageW(gWindow, WM_LOAD_FINISHED, 0, 0);
    });
}

void stopWebcamCapture() {
    if (!gWebcamBga.active()) return;
    gWebcamBga.stop();
    gDirectBgaSource.reset();
    gCompositionPresenter.releaseSourceBackdrop();
    gBgaBackplateDirty = true;
}

void releaseBgaBackplate() {
    if (gBgaBackplateDc && gBgaBackplateOriginalBitmap) SelectObject(gBgaBackplateDc, gBgaBackplateOriginalBitmap);
    if (gBgaBackplateBitmap) DeleteObject(gBgaBackplateBitmap);
    if (gBgaBackplateDc) DeleteDC(gBgaBackplateDc);
    gBgaBackplateDc = nullptr; gBgaBackplateBitmap = nullptr; gBgaBackplateOriginalBitmap = nullptr;
    gDirectBgaFrame.reset(); gDirectBgaOverlay.reset(); gDirectBgaSource.reset(); gDirectBgaVideo = {};
    gBgaBackplatePixels = nullptr; gBgaBackplateWidth = gBgaBackplateHeight = 0;
    gBgaBackplateDirty = true;
}

void focusBrowseInput(bool activateWindow = false) {
    if (!gWindow || !IsWindow(gWindow) || gPlaying || gShowingResult ||
        (gLoading && gLoadResult.playback) || gSettingsWindow) return;
    if (activateWindow) {
        SetForegroundWindow(gWindow);
        SetActiveWindow(gWindow);
    }
    HWND target = gList && IsWindowVisible(gList) && IsWindowEnabled(gList) ? gList : gWindow;
    SetFocus(target);
}

void showBrowseView() {
    if (gLoading) { if(gLoadResult.playback)gPlaybackLoad.cancel();gLoadCancelled = true; setStatus(L"불러오기를 취소하고 있습니다..."); return; }
    const bool leavingResult = gShowingResult;
    const bool courseNext = courseLeaving(leavingResult); // the next stage of a course follows this result
    if (gPractice.enabled && gPlaying) savePracticeSettings();
    gPracticeStandby = false;
    gIrBattleEx.reset();
    gIrBattleRequested=false;
    gGhost.reset();
    gGhostTimeline.clear();
    gAdaptivePlan.reset();
    gAdaptiveReplay.reset();
    gResultRetryKey = 0;
    if (gWindow) KillTimer(gWindow, ID_RESULT_LEAVE);
    gShowingResult = false;
    gCourseResultShown = false;
    gSongIntro.reset();
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(leavingResult)releaseBeatorajaResultGpu();
    gBeatorajaResultSkinDue=false;
    gLr2ResultScene.reset();
    gLr2ResultExitStart={};
    KillTimer(gWindow,ID_LR2_RESULT_ANIMATION);
#endif
    // Ask about the auto-adjust suggestion only after the player has seen the result and left it.
    if (gAutoJudgePending) { gAutoJudgePending = false; PostMessageW(gWindow, WM_AUTO_JUDGE_SUGGEST, 0, 0); }
    finishPresentDiagnostics();
    gPlaying = false;
    soluthm::crash::setContext(L"select screen");
    gPaused = false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    // Quitting from the pause menu must not leave the skin animations frozen on the select screen.
    setSoluthmSkinAnimationPaused(false);
#endif
    gGpuFrame = false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    gLr2PlayScene.reset();
#endif
    gCompositionPresenter.reset();
    gFeedback.reset();
    gGrooveGauge.reset();
    gPlayAbandoned = false;
    gStartAwaitsFocus = false;
    savePlayAdjustments();
    resetFailureEnding();
    gKeyBeams.reset();
    if(gActiveChartIndex>=0 && gActiveChartIndex<static_cast<int>(gCharts.size())) {
        const auto layout=bms::chartLayout(gCharts[gActiveChartIndex],0,68,104);
        gKeyBeams.configure(layout);gFeedback.configure(layout);
    }
    gScratchDisc.reset();
    if(gPlaybackLoad.phase()==bms::PlaybackLoadPhase::Playing)gPlaybackLoad.reset();
    else if(gPlaybackLoad.preparing())gPlaybackLoad.cancel();
    gTitleFadeOutStarted = {};
    resetResultFade();
    clearSongListHeldKey();
    gSongListScroll.snap(static_cast<double>(std::max(0, ListView_GetNextItem(gList, -1, LVNI_SELECTED))));
    gSongListRenderWindowStart = songListInvalidRenderWindow;
    gSongListRenderWindowSize = 0;
    restorePracticeNotes();
    restoreDpChart();
    gCapturingBindings = false;
    gCaptureAwaitRelease = false;
    gAudio.releaseSong();
    gBgaRaster.reset();
    gUniversalBga.reset();
    stopWebcamCapture();
    gBgaKeyCounter.transition(gBgaKeyCountRetain);
    gTextRaster.clear(); gHudTextRaster.clear(); gHudMaskRaster.clear();
    releaseBgaBackplate();
    startUiEffects();
    if (leavingResult) triggerSystemSound(bms::SystemSound::ResultClose);
    gPressed.fill(false);gKeyboardPressed.fill(false);gControllerPressed.fill(false);gController.mapper.reset();clearAccuracyRestart();
    gHolds.fill(LongNoteHold{});
    gLingeringLongNotes.clear();gReleasedLongNotes.clear();
    resetMines();
    gBgaEventIndex = 0;
    gBgaActiveImages.fill(L"");gBgaActiveImages[1]=L"00";
    gVideoBga.reset();
    gBgaVideos.reset();gBgaSwitch.reset();
    gMissBgaUntil = 0;
    if (!holdSelectControlsForLr2()) ShowWindow(gList, SW_SHOW);
    // These STATIC controls only retain their text. drawBrowseScreen paints
    // the labels directly so child controls cannot erase the animated page.
    ShowWindow(gFolder, SW_HIDE);
    ShowWindow(gStatus, SW_HIDE);
    ShowWindow(gInfo, SW_HIDE);
    refreshHiddenChartCount();
    updateHiddenSongsVisibility();
    ShowWindow(gResultNext, SW_HIDE);
    gReplay.reset();
    gReplayCursor.clear();
    gReplayRecorder.reset(false);
    gReplayClock.reset();
    setStatus(gReplayNotice.empty() ? std::wstring(L"재생을 중단했습니다. 곡을 골라 다시 시작할 수 있습니다.") : gReplayNotice);
    if (!gCourseStatus.empty()) { setStatus(gCourseStatus); gCourseStatus.clear(); }
    if (!gAudioModeNotice.empty()) setStatus(gAudioModeNotice);
    // Between stages nothing refreshes the song list: the stages are library indices (checked again as the next one starts).
    if (courseNext) { PostMessageW(gWindow, WM_COURSE_NEXT, 0, 0); return; }
    if (leavingResult && gGoalFolder >= 0) rebuildSongRows(selectedGroupIndex());
    if (gList && ListView_GetItemCount(gList) > 0)
        ListView_RedrawItems(gList, 0, ListView_GetItemCount(gList) - 1);
    updateSelection();
    focusBrowseInput();
    if(gLibrarySources.configured())startLibraryValidation();
    RedrawWindow(gWindow, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

// Enter and a row's own activation. Nothing starts while START / SELECT choose options.
void startSelectedChartFromEnter() {
    if (!gControls.modifierHeld()) beginSelectedChart();
}

void startSelectedReplay(bms::ReplaySlot slot, bool latestIfMissing, int manual) {
    if (gSettingsWindow || gLoading || gPlaying || gShowingResult) return;
    const int index = selectedIndex();
    if (index < 0 || index >= static_cast<int>(gCharts.size())) return;
    const auto key = chartRecordId(gCharts[static_cast<size_t>(index)]).key;
    auto data = replayStore().load(key, slot, manual);
    if (!data && latestIfMissing) data = replayStore().load(key, bms::ReplaySlot::Last);
    if (!data) { setStatus(L"이 채보에는 볼 수 있는 리플레이가 없습니다."); return; }
    beginSelectedChart(false, false, std::make_shared<const bms::ReplayData>(std::move(*data)));
}

void beginSelectedChart(bool practice, bool autoplay, std::shared_ptr<const bms::ReplayData> replay, int chartIndex,
    std::optional<PreviewPracticeRequest> previewPractice) {
    const bool direct = chartIndex >= 0; // a course stage or chart preview supplies its own selection
    if(direct||selectedIndex()>=0)gSongIndexWorker.cancel();
    if(!direct&&navigateSongFolder())return;
    gScoreSource=0;
    if (gSettingsWindow || gLoading) return;
    restoreDpChart();
    const int index = direct ? chartIndex : selectedIndex();
    if (index < 0 || index >= static_cast<int>(gCharts.size())) return;
    if(!bms::gameplayModeAllowed(gCharts[index])){setStatus(bms::gameplayModeBlockReason(gCharts[index]));return;}
    clearSongListHeldKey();
    gSongListScroll.animating = false;
    const auto path = gCharts[static_cast<size_t>(index)].path;
    std::error_code sourceError;
    if(!std::filesystem::is_regular_file(path,sourceError)){setStatus(L"채보가 이동되었거나 라이브러리가 연결되지 않았습니다. F2로 새로고침하세요.");return;}
    if (!gCharts[static_cast<size_t>(index)].playable) { setStatus(gCharts[static_cast<size_t>(index)].blockReason); return; }
    bool decided=false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    // An LR2 select skin with #FADEOUT fades out (timer 2) first; the song starts when the fade ends.
    if(gLr2SelectFadeAt!=std::chrono::steady_clock::time_point{}) {
        if(!gLr2SelectFadeFinishing)return; // Already fading toward a song.
        gLr2SelectFadeAt={};
        decided=true;
    // With an LR2 decide screen next, the screen changes at once with the decide sound: waiting for the
    // select fade put the entry screen about half a second behind its sound.
    } else if(const int fade=selectSkinFadeoutMilliseconds();!direct&&fade>0&&!gNoInputBenchmark&&
              !(gIntroEnabled&&!gLr2DecideFile.empty())&&
              SetTimer(gWindow,ID_LR2_SELECT_FADE,static_cast<UINT>(fade),nullptr)) {
        gLr2SelectFadeAt=std::chrono::steady_clock::now();
        gLr2SelectFadeIndex=index;
        gLr2SelectFadePractice=practice;
        gLr2SelectFadeAutoplay=autoplay;
        gLr2SelectFadeReplay=std::move(replay);
        gSelectionAudio.decide(gVolumes[0],gVolumes[3],gSoundBufferFrames);
        InvalidateRect(gWindow,nullptr,FALSE);
        return;
    }
#endif
    if (gNoInputBenchmark && !gBenchmarkAutoStarting) { gBenchmarkPlays = 0; gBenchmarkChart = path; }
    if (practice) gPractice = PracticeMode{}; // the rows are read from the chart once it is parsed
    gPractice.enabled = practice;
    gPracticeStandby = false;
    // Practice has its own start and speed; the no-input benchmark keeps its own note handling.
    gAutoplay = autoplay && !practice && !gNoInputBenchmark;
    gReplay = !gAutoplay && !practice && !gNoInputBenchmark ? std::move(replay) : nullptr;
    gRetry = std::exchange(gPendingRetry, std::nullopt);
    // Auto scratch needs a scratch lane, and neither a course nor a replay (which plays back recorded keys) may use it.
    const bool assistAllowed = !gAutoplay && !gReplay && !gNoInputBenchmark && !gCourse.running();
    gPlayAutoScratch1P = assistAllowed && gAutoScratch && bms::laneOptionScratch(gCharts[static_cast<size_t>(index)], 0) >= 0;
    // The DP option: a replay or a same-arrangement retry keeps its own, practice has its own FLIP, a class course
    // plays its charts as written and no course takes a BATTLE.
    gPlayDpOption = gReplay ? bms::dpOptionFromInt(gReplay->dpOption) : practice || gNoInputBenchmark ? bms::DpOption::Off :
        gRetry ? bms::dpOptionFromInt(gRetry->dpOption) : gDpOption;
    if (gCourse.running() && (bms::dpOptionBattle(gPlayDpOption) || gCourse.constraints().grade)) gPlayDpOption = bms::DpOption::Off;
    gPlayAutoScratch2P = assistAllowed && gAutoScratch2P && (bms::laneOptionScratch(gCharts[static_cast<size_t>(index)], 1) >= 0 ||
        bms::dpOptionBattle(bms::effectiveDpOption(gPlayDpOption, gCharts[static_cast<size_t>(index)].mode)));
    setPlayAutoLanes(gCharts[static_cast<size_t>(index)]);
    // G-BATTLE leaves the chart as it is: the best replay of it is arranged again and shown beside the player.
    gIrBattleEx.reset();
    gIrBattleRequested=false;
    gGhost.reset();
    gGhostTimeline.clear();
    std::wstring ghostNotice;
    if (gPlayDpOption == bms::DpOption::Ghost) {
        if (!gReplay && !practice && !gAutoplay && !gNoInputBenchmark && !gCourse.running())
        {
            gIrBattleRequested=gOnlineTarget==L"best"||gOnlineTarget.starts_with(L"@");
            if(!gIrBattleRequested)gGhost = loadGhostReplay(gCharts[static_cast<size_t>(index)], ghostNotice);
        }
        gPlayDpOption = bms::DpOption::Off;
    }
    // A replay, a ghost and a course run as recorded or authored, at the original pitch.
    gPlayPitch = gReplay || gGhost || gIrBattleRequested || gCourse.running() || gNoInputBenchmark ? PitchSettings{} : gPitch;
    gReplayNotice.clear();
    if(!decided)gSelectionAudio.decide(gVolumes[0],gVolumes[3],gSoundBufferFrames);
#ifdef BMS_ENABLE_SKIN_BINDINGS
    const bool lr2Entry=gIntroEnabled&&!gLr2DecideFile.empty();
    if(lr2Entry)startLr2DecideLoad(gCharts[static_cast<size_t>(index)]);
#endif
    captureBrowseBackdrop();
    gGpuUnavailable = false;
    stopBrowseMedia();
    gSongPreview.pauseWarmup(true);
    gSongPreview.clearCache();
    gBrowseBackdrop.reset();
    if (gLoadWorker.joinable()) gLoadWorker.join();
    gVideoBga.reset();
    gUniversalBga.reset();
    stopWebcamCapture();
    refreshUniversalBgaAvailability();
    gBgaVideos.reset();gBgaSwitch.reset();
    gLoadResult = {}; gLoadResult.playback = true; gLoadResult.index = index;
    gLoading = true; gLoadCancelled = false;
    gPlaybackLoad.begin();
#ifdef BMS_ENABLE_SKIN_BINDINGS
    emitSoluthmSkinEvent("play.reset");
#endif
    gPlaybackLoadStarted = std::chrono::steady_clock::now();
    gTitleFadeOutStarted = {};
    bool entryStarted=false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(lr2Entry) {
        // The select screen is not drawn again: free its textures while the decide skin is read. Its last frame
        // stays on the output until the decide screen replaces it.
        releaseLr2SelectTextures();
        beginSongEntry(gCharts[index]);
        entryStarted=true;
    }
#endif
    for (HWND control : {gList, gFolder, gStatus, gInfo, gHiddenSongs})
        if (control) ShowWindow(control, SW_HIDE);
    setStatus(!ghostNotice.empty() ? ghostNotice : L"음원을 미리 디코딩하고 있습니다. 파일 수에 따라 잠시 걸릴 수 있습니다.");
    UpdateWindow(gWindow);
    const int videoWidth = gWindowWidth, videoHeight = gWindowHeight;
    beginPlaybackLoadWorker(path,videoWidth,videoHeight,std::move(previewPractice));
    if(!entryStarted)beginSongEntry(gCharts[index]);
    InvalidateRect(gWindow,nullptr,FALSE);UpdateWindow(gWindow);
}

#include "AdaptiveHost.inl"
#include "PlaybackLoadWorker.inl"

#ifdef BMS_ENABLE_SKIN_BINDINGS
// A ghost battle keeps its SP chart and shows the ghost on the battle screen's 2P side.
bool lr2BattleChart(const bms::Chart& chart) {return gGhost||bms::dpOptionBattle(bms::dpOptionFromInt(chart.dpOption));}
// The LR2 play screen for a chart's play mode, or nothing (other modes have none). A BATTLE play has its
// own screen only while a skin is assigned to it.
std::optional<soluthm::skin::lr2::ScreenType> lr2PlayScreen(bms::ChartMode mode,bool battle) {
    using soluthm::skin::lr2::ScreenType;
    if(battle) {
        if((mode==bms::ChartMode::FourteenKey||mode==bms::ChartMode::SevenKey)&&lr2SlotActive(gLr2Play7BattleFile))return ScreenType::Play7Battle;
        if((mode==bms::ChartMode::TenKey||mode==bms::ChartMode::FiveKey)&&lr2SlotActive(gLr2Play5BattleFile))return ScreenType::Play5Battle;
    }
    switch(mode) {
        case bms::ChartMode::SevenKey: return ScreenType::Play7Key;
        case bms::ChartMode::FiveKey: return ScreenType::Play5Key;
        case bms::ChartMode::FourteenKey: return ScreenType::Play14Key;
        case bms::ChartMode::TenKey: return ScreenType::Play10Key;
        case bms::ChartMode::PopnNine: return ScreenType::Play9Key;
        case bms::ChartMode::Keyboard24: return ScreenType::Play24Key;
        case bms::ChartMode::FourKey: return ScreenType::Play4Key;
        case bms::ChartMode::SixKey: return ScreenType::Play6Key;
        case bms::ChartMode::EightKey: return ScreenType::Play8Key;
        default: return std::nullopt;
    }
}
std::filesystem::path& lr2PlayFile(soluthm::skin::lr2::ScreenType screen) {
    using soluthm::skin::lr2::ScreenType;
    switch(screen) {
        case ScreenType::Play5Key: return gLr2Play5File;
        case ScreenType::Play14Key: return gLr2Play14File;
        case ScreenType::Play10Key: return gLr2Play10File;
        case ScreenType::Play9Key: return gLr2Play9File;
        case ScreenType::Play24Key: return gLr2Play24File;
        case ScreenType::Play4Key: return gLr2Play4File;
        case ScreenType::Play6Key: return gLr2Play6File;
        case ScreenType::Play8Key: return gLr2Play8File;
        case ScreenType::Play7Battle: return gLr2Play7BattleFile;
        case ScreenType::Play5Battle: return gLr2Play5BattleFile;
        default: return gLr2PlayFile;
    }
}
// Defined in Lr2SelectHost.inl: the chart's fixed play-screen state, and its texts and pictures.
void fillLr2PlayChartState(soluthm::skin::lr2::PlayFrame& frame,const bms::Chart& chart);
soluthm::skin::lr2::ScreenData lr2PlayScreenData(const bms::Chart& chart);
void syncBeatorajaSkinSlots(bool retryFailed); // SkinApplicationHost.inl
void loadLr2PlaySkin(const bms::Chart& chart) {
    using namespace soluthm::skin::lr2;
    // A Beatoraja skin in this key mode's play slot replaces the play skin before loading starts.
    const bool battle=lr2BattleChart(chart);
    if(beatorajaKeyMode(chart.mode)>=0){gBeatorajaPlayMode=chart.mode;gBeatorajaPlayBattle=battle;syncBeatorajaSkinSlots(false);} // also on the first song: startup may restore the main skin before the LR2 slots are read
    gLr2PlayScene.reset();
    gLr2Play=Lr2PlayState{};
    gLr2GpuFailed=false;
    const auto screen=lr2PlayScreen(chart.mode,battle);
    if(!screen||beatorajaOnlyScreen(*screen))return; // 24KEY, 4KEY, 6KEY and 8KEY
    const auto& skinFile=lr2PlayFile(*screen);
    if(!lr2SlotActive(skinFile))return;
    if(!gCompositionEnabled) {
        reportLr2Failure(*screen,skinFile,L"GPU 렌더링을 사용할 수 없습니다");
        return;
    }
    try {
        Options options;
        options.screen=*screen;
        PlayFrame initial;
        initial.keys=playKeys(static_cast<int>(*screen));
        initial.battle=isBattleScreen(static_cast<int>(*screen));
        initial.bgaEnabled=playBgaOutput(false).visible(bgaShownBrightness());
        initial.hardGauge=survivalGauge(playGaugeMode());
        initial.replay=replaying();
        initial.hasBga=playBgaOutput(false).hasContent(!chart.bga.empty()||!chart.fallbackVideo.empty());
        initial.hasLongNotes=std::any_of(chart.notes.begin(),chart.notes.end(),[](const auto& note){return note.longNote();});
        initial.difficulty=chart.difficulty;
        initial.scoreGraph=GetPrivateProfileIntW(L"LR2Skin",L"ScoreGraph",1,gSettingsFile.c_str())!=0;
        initial.bgaExtended=GetPrivateProfileIntW(L"LR2Skin",L"BgaExtend",0,gSettingsFile.c_str())!=0;
        initial.autoplay=gAutoplay; // #IF 32/33 are read while the skin loads.
        fillLr2PlayChartState(initial,chart);
        initial.minBpm=initial.maxBpm=chart.initialBpm;
        for(const auto& event:chart.tempos) {
            initial.minBpm=std::min(initial.minBpm,event.bpm);
            initial.maxBpm=std::max(initial.maxBpm,event.bpm);
        }
        options.condition=[&](int id)->std::optional<bool> {
            if(const auto enabled=initial.option(std::abs(id)))return *enabled==(id>0);
            return std::nullopt;
        };
        options.choices=lr2SkinChoices(skinFile);
        const auto screenData=lr2PlayScreenData(chart);
        auto result=inspectLr2Scene(skinFile,options,&screenData,gLr2PlayWidth,gLr2PlayHeight);
        logLr2LoadProblems(result.diagnostics);
        if(result.scene) {
            gLr2Play.start=gPractice.enabled?gPractice.playFromSeconds():0;
            gLr2Play.type=static_cast<int>(*screen);
            gLr2Play.noteCount=static_cast<int>(bms::judgementNoteCount(chart));
            gLr2Play.hasLongNotes=initial.hasLongNotes;
            gLr2Play.minBpm=initial.minBpm;gLr2Play.maxBpm=initial.maxBpm;
            gLr2Play.scoreGraph=initial.scoreGraph;
            gLr2Play.bgaExtended=initial.bgaExtended;
            gLr2Play.bestExScore=initial.bestExScore;
            gLr2Play.flipResult=result.scene->flipsResult();
            auto& positions=gLr2Play.measurePositions;
            positions.reserve(chart.measureTimes.size());
            for(double seconds:chart.measureTimes)positions.push_back(playScrollPosition(chart,seconds));
            std::sort(positions.begin(),positions.end());
            gLr2Play.resetLeadIn();
            gLr2Play.leadInTimes={result.scene->loadStartMilliseconds(),result.scene->loadEndMilliseconds(),
                result.scene->playStartMilliseconds()};
            // The lead-in draws with the chart's static state until the song's frames take over.
            if(result.scene->disablesBga())initial.bgaEnabled=false;
            initial.remaining=chart.durationSeconds;
            gLr2Play.chartFrame=gLr2Play.frame=initial;
            gLr2PlayScene=std::move(result.scene);
            gLr2RuntimeErrors[static_cast<std::size_t>(options.screen)].clear();
        } else {
            reportLr2Failure(options.screen,skinFile,result.failure,result.diagnostics);
        }
        for(const auto& diagnostic:result.diagnostics) {
            const auto message=diagnostic.source.wstring()+L":"+std::to_wstring(diagnostic.line)+
                L" "+std::filesystem::path(std::u8string(diagnostic.message.begin(),diagnostic.message.end())).wstring()+L"\n";
            OutputDebugStringW(message.c_str());
        }
    } catch(const std::exception&) {
        gLr2PlayScene.reset();
        reportLr2Failure(*screen,skinFile,L"스킨 로드 예외");
    }
}
#endif
SIZE playRasterSize(int width, int height, RECT viewport, bool fixedSize) {
    if (fixedSize && !gPractice.enabled && gChartOptions.bgaMode == 0) {
        const int w = viewport.right - viewport.left, h = viewport.bottom - viewport.top;
        if (w > 0 && h > 0 && w <= width && h <= height) return {w, h};
    }
    return {width, height};
}

RECT playBgaCanvas(int width,int height,const soluthm::skin::lr2::FrameScale* upscale=nullptr) noexcept {
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gLr2PlayScene&&!gLr2GpuFailed&&gLr2PlayScene->hasBga()) {
        if(upscale)if(const int size=gLr2PlayScene->outputBgaCanvasSize(*upscale);size>0)return {0,0,size,size};
        const int size=std::min(width,height);
        return {0,0,size,size};
    }
#else
    (void)upscale;
#endif
    return {0,0,width,height};
}
RECT playBgaCanvas() {
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gCompositionEnabled&&gLr2PlayScene&&!gLr2GpuFailed) {
        const auto scale=gLr2PlayScene->upscale(gLr2UpscaleFilter,gWindowWidth,gWindowHeight);
        if(scale)return playBgaCanvas(scale->width,scale->height,&*scale);
        return playBgaCanvas(gWindowWidth,gWindowHeight);
    }
#endif
    bool fixedSize = false;
    const auto viewport = playBgaViewport(&fixedSize);
    const auto size = playRasterSize(gWindowWidth, gWindowHeight, viewport, fixedSize);
    return {0,0,size.cx,size.cy};
}

void syncWebcamCapture() {
    if (gBgaOutputMode != bms::BgaOutputMode::Webcam) { stopWebcamCapture(); return; }
    bms::WebcamPlayState state;
    state.playing = gPlaying && !gGhostPass && !gNoInputBenchmark;
    state.paused = gPaused; state.loading = gLoading; state.practice = gPractice.enabled;
    state.autoplay = gAutoplay; state.replay = replaying(); state.ending = gFailureEndingStarted || gPlayAbandoned;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    state.ending = state.ending || lr2PlayEnding();
    if (gLr2PlayScene && !gLr2GpuFailed) state.hasBgaArea = gLr2PlayScene->hasBga() && !gLr2PlayScene->disablesBga();
#endif
    if (state.playing && !state.paused && !state.loading && !gSettingsWindow) {
        const HWND foreground = GetForegroundWindow();
        state.foreground = gWindow && IsWindowVisible(gWindow) && !IsIconic(gWindow) &&
            (foreground == gWindow || IsChild(gWindow, foreground));
    }
    const bool wanted = bms::webcamCaptureAllowed(gBgaOutputMode,state);
    if (wanted && !gWebcamBga.active()) {
        const auto canvas = playBgaCanvas();
        gWebcamBga.start(canvas.right, canvas.bottom);
        gBgaBackplateDirty = true;
    } else if (!wanted && gWebcamBga.active()) {
        stopWebcamCapture();
        InvalidateRect(gWindow, nullptr, FALSE);
    }
}

bool playBgaImagesVisible() {
    const auto output = playBgaOutput();
    return output.usesChartBga() && output.visible(bgaShownBrightness());
}
bool playBgaVideoVisible() {
    if(!playBgaImagesVisible())return false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gCompositionEnabled&&!gGpuUnavailable&&gLr2PlayScene&&!gLr2GpuFailed&&
       (gLr2PlayScene->disablesBga()||!gLr2PlayScene->hasBga()))return false;
#endif
    return true;
}
void startDeferredPlayBgaVideo(const bms::Chart& chart,int width,int height) {
    if(!gPlaybackJob.consumed||!gPlaybackJob.videoDeferred||!playBgaImagesVisible())return;
    gPlaybackJob.videoDeferred=false;
    try{
        if(gBgaVideos.declared())gBgaVideos.start(width,height,gPlayhead,gPoorBgaStart);
        else if(!chart.fallbackVideo.empty())gVideoBga.open(chart.fallbackVideo,width,height,true,chart.videoFps,
            std::max(0.0,gPlayhead-gBgaVideoStartSeconds),gPlaybackJob.bgaVideoScalePercent,gPlaybackJob.bgaSharpening,gPlaybackJob.bgaVideoFps);
    }catch(const std::exception&){OutputDebugStringW(L"Soluthm: deferred BGA video could not start.\n");}
}
bool deferredBgaRaster{};
void startPlayBgaRaster(const bms::Chart& chart, bool asynchronous) {
    if (playBgaOutput().isUniversalBga()) {
        const auto canvas = playBgaCanvas();
        gUniversalBga.begin(gUniversalBgaFile, canvas.right, canvas.bottom, std::max(0.0, gPlayhead),
            gBgaVideoScalePercent, gBgaSharpening, gBgaVideoFps);
    } else gUniversalBga.reset();
    deferredBgaRaster = !playBgaImagesVisible();
    if (deferredBgaRaster) { gBgaRaster.reset(); return; }
    const auto canvas = playBgaCanvas();
    if (asynchronous) gBgaRaster.begin(chart, canvas.right, canvas.bottom, gPlayhead);
    else gBgaRaster.start(chart, canvas.right, canvas.bottom, gPlayhead);
}
#include "PlaybackLoading.inl"
#include "PlaybackLoadRuntime.inl"

#include "PlaybackTransitions.inl"

#include "GameplayInput.inl"

#include "PlaybackFrame.inl"
#include "GhostBattleHost.inl"

void drawText(HDC dc, const std::wstring& text, int x, int y, COLORREF color, HFONT font = nullptr) {
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gPlaying&&!gPaused&&skinOwnsHud())return ;
#endif
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ old = font ? SelectObject(dc, font) : nullptr;
    TextOutW(dc, x, y, text.c_str(), static_cast<int>(text.size()));
    if (old) SelectObject(dc, old);
}

void drawShadowedCenteredText(HDC dc, const std::wstring& text, RECT rect, HFONT font, COLORREF color, bool addBlackShadow = true) {
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ oldFont = font ? SelectObject(dc, font) : nullptr;
    const COLORREF outlineColor = RGB(GetRValue(color) / 3, GetGValue(color) / 3, GetBValue(color) / 3);
    constexpr std::array<POINT, 24> outlineOffsets{{
        {-2, 0}, {2, 0}, {0, -2}, {0, 2}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1},
        {-4, 0}, {4, 0}, {0, -4}, {0, 4}, {-3, -3}, {3, -3}, {-3, 3}, {3, 3},
        {-6, 0}, {6, 0}, {0, -6}, {0, 6}, {-5, -5}, {5, -5}, {-5, 5}, {5, 5}
    }};
    for (const POINT offset : outlineOffsets) {
        RECT outline = rect;
        OffsetRect(&outline, offset.x, offset.y);
        SetTextColor(dc, outlineColor);
        DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &outline, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    if (addBlackShadow) {
        RECT shadow = rect;
        OffsetRect(&shadow, 3, 4);
        SetTextColor(dc, RGB(0, 0, 0));
        DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &shadow, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    SetTextColor(dc, color);
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (oldFont) SelectObject(dc, oldFont);
}

void drawTextBody(HDC dc, const std::wstring& text, RECT rect, HFONT font, COLORREF color) {
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gPlaying&&!gPaused&&skinOwnsHud())return ;
#endif
    const auto old = font ? SelectObject(dc, font) : nullptr;
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, color);
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (old) SelectObject(dc, old);
}

void drawLeftTextBody(HDC dc, const std::wstring& text, RECT rect, HFONT font, COLORREF color) {
    const auto old = font ? SelectObject(dc, font) : nullptr;
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, color);
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    if (old) SelectObject(dc, old);
}

void drawResourceUsageLine(HDC dc, const std::wstring& text, RECT bounds, HFONT font, COLORREF color) {
    const auto oldFont = font ? SelectObject(dc, font) : nullptr;
    SetBkMode(dc, TRANSPARENT);
    constexpr std::array<POINT, 4> outline{{{-1, 0}, {1, 0}, {0, -1}, {0, 1}}};
    SetTextColor(dc, RGB(0, 0, 0));
    for (const POINT offset : outline) {
        RECT shifted = bounds;
        OffsetRect(&shifted, offset.x, offset.y);
        DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &shifted,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    SetTextColor(dc, color);
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &bounds,
        DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (oldFont) SelectObject(dc, oldFont);
}

std::wstring memoryUsageLabel(const SystemResourceSnapshot& values) {
    constexpr uint64_t megabyte = 1024ull * 1024ull;
    constexpr uint64_t gigabyte = 1024ull * megabyte;
    const bool useGigabytes = values.workingSetBytes >= gigabyte;
    const double amount = static_cast<double>(values.workingSetBytes) /
        static_cast<double>(useGigabytes ? gigabyte : megabyte);
    const auto unit = useGigabytes ? L"GB" : L"MB";
    return L"Memory = " + number(amount, useGigabytes ? 1 : 0) + unit + L" (" +
        std::to_wstring(static_cast<int>(std::lround(values.memoryPercent))) + L"%)";
}

void recordResourceFrame(double now) {
    bool enabled=gShowResourceUsage;
#ifdef BMS_FRAME_DIAGNOSTICS
    enabled=true;
#endif
    if(!enabled){gFrameStatistics.reset();gFrameStatisticsView=-1;return;}
    if(gPaused||gLoading||gStartupSplash){gFrameStatistics.suspend();return;}
    const int view=gPlaying?1:gShowingResult?2:0;
    if(view!=gFrameStatisticsView){gFrameStatistics.reset();gFrameStatisticsView=view;}
    const bool alarm=gFrameStatistics.record(now);
#ifdef BMS_FRAME_DIAGNOSTICS
    if(alarm&&gPlaying)gAudio.triggerEffect(L"fps-drop");
#else
    (void)alarm;
#endif
}
constexpr size_t resourceLineCount=7;
std::array<std::wstring,resourceLineCount> resourceUsageLines(const SystemResourceSnapshot& values) {
    const auto fps=[](const wchar_t* label,double value){return std::wstring(label)+(value>0?std::to_wstring(std::lround(value)):L"--");};
    return {
        L"CPU = "+std::to_wstring(values.cpuPercent)+L"%",
        memoryUsageLabel(values),
        gCompositionEnabled?L"GPU = "+(values.gpuAvailable?std::to_wstring(values.gpuPercent)+L"%":L"--%"):L"",
        fps(L"FPS NOW = ",gFrameStatistics.current()),
        fps(L"FPS AVG = ",gFrameStatistics.average()),
        fps(L"FPS 1% LOW = ",gFrameStatistics.lowOnePercent()),
        // Play skins hide the lower-left HUD copy of these two: drawn frames and, on GPU frames, accepted Present calls.
        gPlaying?fps(L"FPS  ",gMeasuredFps)+(gGpuFrame?fps(L" / OUTPUT  ",gCompositionPresenter.presentationFps()):std::wstring{}):std::wstring{}
    };
}

void drawPlayMessage(HDC dc,const std::wstring& line,int y,COLORREF color);
void drawAdaptiveResultNotice(HDC dc);
void drawIrBattle(HDC dc) {
    if(!gIrBattleEx||(!gPlaying&&!gShowingResult)||!gBackBufferPixels)return;
    const int notes=std::max(1,gResultScore.noteCount());
    int judged=0;
    for(auto count:gResultScore.judgementCounts())judged+=int(count);
    const int rival=gShowingResult?*gIrBattleEx:int(int64_t(*gIrBattleEx)*std::min(notes,judged)/notes);
    const int diff=gResultScore.exScore()-rival;
    const auto label=gShowingResult?(diff>0?L"WIN":diff<0?L"LOSE":L"DRAW"):L"PACE";
    const auto line=L"IR  "+gOnlineTarget.substr(0,24)+L"   "+label+L"  "+(diff>=0?L"+":L"")+
        std::to_wstring(diff)+L"   EX "+std::to_wstring(gResultScore.exScore())+L" / "+std::to_wstring(rival);
    drawPlayMessage(dc,line,36,diff>=0?RGB(124,255,215):RGB(255,175,135));
}

void drawPlayMessage(HDC dc,const std::wstring& line,int top,COLORREF color){
    if(!gBackBufferPixels||gBackBufferWidth<32)return;
    const RECT bounds{12,top,gBackBufferWidth-12,top+26};
    const TextRasterCache::GpuDraw gpu=gGpuFrame?TextRasterCache::GpuDraw(
        [](const uint32_t* p,int w,int h,int x,int y,int dw,int dh,uint64_t id){
            return gCompositionPresenter.sprite(p,w,h,x,y,dw,dh,id|(uint64_t{1}<<61));
        }):TextRasterCache::GpuDraw{};
    if(!gGpuFrame)GdiFlush();
    if(!gResourceTextRaster.draw(gGpuFrame?nullptr:static_cast<uint32_t*>(gBackBufferPixels),
        gBackBufferWidth,gBackBufferHeight,line,bounds,gSmallFont,color,1.0,drawResourceUsageLine,false,gpu))
        drawResourceUsageLine(dc,line,bounds,gSmallFont,color);
}

void drawPlaybackProgress(HDC dc){
    const auto& job=gPlaybackJob;
    if(!gLoading||!gLoadResult.playback||!job.active)return;
    constexpr const wchar_t* labels[]={L"채보 분석 · 노트 배치",L"BGA 영상 열기",L"키음과 배경음 디코딩",
        L"음량 · 피치 · 재생 속도 준비",L"영상 첫 프레임 대기",L"스킨 · BGA 이미지와 GPU 준비",L"준비 완료 · 시작 대기"};
    const int step=job.consumed?(gPlaybackLoad.canStart()?6:5):job.mediaStage.load();
    const auto line=gLoadCancelled?uiText(L"로딩 취소 중"):
        L"["+std::to_wstring(step+1)+L"/7]  "+uiText(labels[step])+L"   ·   "+
        std::to_wstring(int(PlaybackLoadJob::elapsed(job.selected)/1000))+uiText(L"초");
    drawPlayMessage(dc,line,std::max(0,gBackBufferHeight-56),RGB(184,232,255));
}

void drawResourceUsageOverlay(HDC dc) {
    drawIrBattle(dc);
    drawAdaptiveResultNotice(dc);
    if(gPlaying&&gPaused&&gReopenOutput)
        drawPlayMessage(dc,uiText(gRecoverShared?L"ASIO 오류 · 아무 키로 공유 모드 재개":L"출력 장치 변경 · 연결 후 아무 키로 재개"),
            72,RGB(255,211,134));
    if(gPlaying&&gReplay){
        std::wstring line=L"REPLAY   ";
        for(size_t i=0;i<gReplayLights.size();++i){
            const auto& key=gReplayLights[i];
            if(!key.down&&(key.until==0||gPlayhead>key.until))continue;
            line+=key.down?L"  [":L"  (";
            line+=std::to_wstring(i);
            if(key.direction)line+=key.direction;
            line+=key.down?L"]":L")";
        }
        drawPlayMessage(dc,line,36,RGB(121,240,255));
    }
    drawPlaybackProgress(dc);
    if (!gShowResourceUsage || !gBackBufferPixels || gBackBufferWidth <= 0 || gBackBufferHeight <= 0) return;
    BMS_PERF_SCOPE(overlayMs);
    SystemResourceSnapshot values = gSystemResources.sample();
    if (gCompositionEnabled && !values.gpuAvailable) {
        const int rendererUsage = gCompositionPresenter.gpuUtilizationPercent();
        if (rendererUsage >= 0) {
            values.gpuPercent = rendererUsage;
            values.gpuAvailable = true;
        }
    }
    const auto lines=resourceUsageLines(values);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ oldFont = gSmallFont ? SelectObject(dc, gSmallFont) : nullptr;
    const HFONT font = static_cast<HFONT>(GetCurrentObject(dc, OBJ_FONT));
    static HFONT measuredFont{};
    static std::array<std::wstring, resourceLineCount> measuredLines;
    static std::array<int, resourceLineCount> measuredWidths{};
    const bool fontChanged = measuredFont != font;
    measuredFont = font;
    constexpr int lineHeight = 22;
    const int right = gBackBufferWidth - 18;
    const TextRasterCache::GpuDraw gpuResource=gGpuFrame?TextRasterCache::GpuDraw(
        [](const uint32_t* pixels,int w,int h,int x,int y,int dw,int dh,uint64_t id){
            return gCompositionPresenter.sprite(pixels,w,h,x,y,dw,dh,id|(uint64_t{1}<<61));
        }):TextRasterCache::GpuDraw{};
    GdiFlush(); // Finish the game HUD before compositing cached transparent text.
    int row = gPlaying && gPractice.enabled ? 3 : 0;
    for (size_t i = 0; i < lines.size(); ++i) {
        const auto& line = lines[i];
        if (line.empty()) continue;
        if (fontChanged || measuredLines[i] != line) {
            SIZE extent{};
            GetTextExtentPoint32W(dc, line.c_str(), static_cast<int>(line.size()), &extent);
            measuredWidths[i] = extent.cx;
            measuredLines[i] = line;
        }
        const int top = 14 + row++ * lineHeight;
        const RECT bounds{right - measuredWidths[i], top, right, top + lineHeight};
        bool drawn = false;
        try {
            drawn = gResourceTextRaster.draw(gGpuFrame?nullptr:static_cast<uint32_t*>(gBackBufferPixels),
                gBackBufferWidth, gBackBufferHeight, line, bounds, font, RGB(248, 250, 252), 1.0,
                drawResourceUsageLine, false, gpuResource);
        } catch (...) { gResourceTextRaster.clear(); }
        if (!drawn) {
            if (gGpuFrame) gCompositionPresenter.invalidateRegionStamps();
            drawResourceUsageLine(dc, line, bounds, font, RGB(248, 250, 252));
            GdiFlush();
        }
    }
    if (oldFont) SelectObject(dc, oldFont);
}

bool queueGpuText(const uint32_t* pixels, int width, int height, int left, int top, int drawWidth, int drawHeight, uint64_t id) {
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gPlaying&&!gPaused&&skinOwnsHud()&&!(id&(uint64_t{1}<<60)))return true;
#endif
    if (frameprof::off(frameprof::Feature::Text)) return true;
    return gCompositionPresenter.sprite(pixels, width, height, left, top, drawWidth, drawHeight, id);
}
// Text a skin does not draw itself (BPM guide labels and its badge): queued even while a skin owns the HUD. Bit 58
// keeps these ids apart from the HUD cache's, which are tagged with bit 60 alone.
bool queueGpuTextOverSkin(const uint32_t* pixels, int width, int height, int left, int top, int drawWidth, int drawHeight, uint64_t id) {
    return queueGpuText(pixels, width, height, left, top, drawWidth, drawHeight, id | (uint64_t{1} << 60) | (uint64_t{1} << 58));
}

void drawRightTextBody(HDC dc, const std::wstring& text, RECT rect, HFONT font, COLORREF color) {
    const auto old = font ? SelectObject(dc, font) : nullptr;
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, color);
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &rect, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    if (old) SelectObject(dc, old);
}

// Always-visible marker for plays that are not records, and benchmarks (independent of the FPS/resource line
// and skins; an LR2 skin shows autoplay through its own option 33 instead).
void drawBenchmarkBadge(HDC dc) {
    const bool changedSpeed = gPlayPitch.speed() != 1.0;
    if (!gPlaying || (!gNoInputBenchmark && !gAutoplay && !replaying() && !gPlayAutoScratch && !gPlayBpmGuideAssist && !gPlayExtraAssist && !changedSpeed && !gAdaptivePlan &&
        !bms::dpOptionBattle(gPlayDpOption))) return;
    std::wstring text = uiText(gNoInputBenchmark ? L"BENCH  ·  NO INPUT" : replaying() ? L"REPLAY  ·  기록되지 않음" : (gGhost||gIrBattleEx) ? L"G-BATTLE  ·  기록되지 않음" : gAutoplay ? L"AUTO PLAY  ·  기록되지 않음" : gPlayDpOption == bms::DpOption::Battle ? L"BATTLE  ·  기록되지 않음" : gPlayDpOption == bms::DpOption::LAssist ? L"BATTLE L-ASSIST  ·  기록되지 않음" : gPlayAutoLanes ? L"LANE AUTO PLAY  ·  기록되지 않음" : gPlayAutoScratch ? L"AUTO SCRATCH  ·  기록되지 않음" : gPlayBpmGuideAssist ? L"BPM GUIDE  ·  기록되지 않음" : gPlayExtraAssist ? L"ASSIST  ·  기록되지 않음" : gAdaptivePlan ? L"ADAPTIVE RANDOM  ·  기록되지 않음" : L"PITCH  ·  기록되지 않음");
    if (gNoInputBenchmark && gBenchmarkRepeat > 0 && !gBenchmarkChart.empty())
        text += L"  ·  " + std::to_wstring(std::min(gBenchmarkPlays + 1, gBenchmarkRepeat)) + L"/" + std::to_wstring(gBenchmarkRepeat);
    // ADAPTIVE RANDOM is played for a whole session, not now and then: its line is small and keeps to the bottom right.
    const bool adaptive = text == uiText(L"ADAPTIVE RANDOM  ·  기록되지 않음");
    const auto font = adaptive && gPlayNoteFont ? gPlayNoteFont : gPracticeHudFont ? gPracticeHudFont : gSmallFont;
    RECT bounds{18, 14, 18 + 420, 40};
    if (adaptive) {
        static HFONT measuredFont{};
        static std::wstring measuredText;
        static SIZE extent{};
        if (measuredFont != font || measuredText != text) {
            const auto old = SelectObject(dc, font);
            GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &extent);
            SelectObject(dc, old);
            measuredFont = font; measuredText = text;
        }
        // The cached text is centred in its bounds and 16 pixels wider than the text.
        const int right = gWindowWidth - 8, bottom = gWindowHeight - 4;
        bounds = {right - extent.cx - 16, bottom - extent.cy, right, bottom};
    }
    const COLORREF color = adaptive ? RGB(176, 168, 120) : RGB(255, 214, 20);
    const auto body = adaptive ? drawRightTextBody : drawLeftTextBody;
    if (dc == gBackBufferDc && gBackBufferPixels) {
        GdiFlush();
        if (gTextRaster.draw(gGpuFrame ? nullptr : static_cast<uint32_t*>(gBackBufferPixels), gBackBufferWidth, gBackBufferHeight,
            text, bounds, font, color, 1.0, body, false,
            gGpuFrame ? TextRasterCache::GpuDraw(gPlayBpmGuideAssist || gAdaptivePlan ? queueGpuTextOverSkin : queueGpuText) : TextRasterCache::GpuDraw{}, true)) return;
    }
    if (gGpuFrame) gCompositionPresenter.invalidateRegionStamps();
    body(dc, text, bounds, font, color);
}

void drawPracticeHud(HDC dc,int width) {
    if (!gPractice.enabled) return;
    const std::array<std::wstring, 2> lines{uiText(L"배속: ") + number(gPractice.timeScale(), 2) + L"x",
        uiText(L"구간: ") + PracticeMode::timeText(gPractice.startSeconds) + L" ~ " + PracticeMode::timeText(gPractice.endSeconds)};
    const auto font = gPracticeHudFont ? gPracticeHudFont : gSmallFont;
    static HFONT measuredFont{};
    static std::array<std::wstring, 2> measuredLines;
    static std::array<int, 2> widths{};
    const bool changedFont = measuredFont != font;
    measuredFont = font;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (changedFont || measuredLines[i] != lines[i]) {
            const auto old = font ? SelectObject(dc, font) : nullptr;
            SIZE extent{}; GetTextExtentPoint32W(dc, lines[i].c_str(), static_cast<int>(lines[i].size()), &extent);
            widths[i] = extent.cx + 16; measuredLines[i] = lines[i];
            if (old) SelectObject(dc, old);
        }
        const RECT bounds{width - 18 - widths[i], 14 + static_cast<int>(i) * 24, width - 18, 38 + static_cast<int>(i) * 24};
        if (dc == gBackBufferDc && gBackBufferPixels) {
            GdiFlush();
            if (gTextRaster.draw(gGpuFrame ? nullptr : static_cast<uint32_t*>(gBackBufferPixels), gBackBufferWidth, gBackBufferHeight,
                lines[i], bounds, font, RGB(255, 255, 255), 1.0, drawRightTextBody, false,
                gGpuFrame ? TextRasterCache::GpuDraw(queueGpuText) : TextRasterCache::GpuDraw{})) continue;
        }
        drawRightTextBody(dc, lines[i], bounds, font, RGB(255, 255, 255));
    }
}

#include "PracticeSetup.inl"

// The limit is a share of the rate frames would otherwise reach the screen at:
// the monitor rate, or the FPS cap when that is lower.
bool shouldRenderGpuFrame() {
    if (gPaused || gGpuLimitPercent >= 100) return true;
    // Enumerating display modes is not a per-frame call: ask again only for another monitor.
    const HMONITOR monitor = MonitorFromWindow(gWindow, MONITOR_DEFAULTTONEAREST);
    if (monitor != gGpuLimitMonitor || !gGpuLimitMonitorHz) {
        gGpuLimitMonitor = monitor;
        gGpuLimitMonitorHz = monitorRefreshHz();
    }
    const int baseHz = gTargetFps > 0 ? std::min(gTargetFps, gGpuLimitMonitorHz) : gGpuLimitMonitorHz;
    return gGpuSubmitLimiter.due(GpuSubmitLimiter::Clock::now(), baseHz, gGpuLimitPercent);
}

// Per-play presentation diagnostics (%APPDATA%\BmsPlayer\presentation-diagnostics.csv).
presentdiag::Session gPresentDiag;
bool gProfileRendering{};
struct RenderingSamples {
    std::chrono::steady_clock::time_point next{};
    double gpuMsBase{}, utilizationTotal{};
    uint64_t gpuSamplesBase{}, utilizationSamples{};
    std::optional<uint64_t> localPeak, nonLocalPeak;
} gRenderingSamples;
// Per-frame CPU work for hitch attribution. Timestamps are set in WM_PAINT.
std::chrono::steady_clock::time_point gDiagPaintStart{}, gDiagPresentStart{}, gDiagLastPaintEntry{};
double gDiagLoopGapMs = 0;
uint64_t gDiagUploadBase = 0, gDiagTextBase = 0;
bool gDiagBgaRebuilt = false;
presentdiag::Config currentPresentConfig() {
    presentdiag::Config c;
    c.vsync = gTargetFps == vsyncFps; c.targetFps = gTargetFps < 0 ? 0 : gTargetFps;
    c.composition = gCompositionEnabled; c.directComposition = gDirectCompositionEnabled; c.hybrid = hybridRendererEnabled;
    c.bgaBrightness = bgaShownBrightness();
    c.width = gWindowWidth; c.height = gWindowHeight;
    {
        wchar_t label[128]{};
        const DWORD n = GetEnvironmentVariableW(L"SOLUTHM_DIAG_VARIANT", label, 128);
        std::string variant;
        if (n && n < 128) for (const wchar_t* p = label; *p; ++p) if (*p < 128 && *p != L'"' && *p != L',') variant += char(*p);
        c.variant = (variant.empty() ? std::string("default") : variant) +
            (gCompositionPresenter.skipUnchangedUploads() ? "+skip-hud-upload" : "") +
            (gCapVblankPacing ? "+cap-vblank" : "") + (gVsyncVblankPacing ? "+vsync-vblank" : "") +
            (gVsyncVblankPacing && gVsyncReadyWake ? "+ready-wake" : "") +
            (gVblankLead != std::chrono::microseconds(2000) ? "+lead" + std::to_string(gVblankLead.count() / 1000) + "us" : "") +
            (gAlignedStallClassifier ? "" : "+raw-stall") +
            (gCompositionPresenter.frameLatency() != 1 ? "+latency" + std::to_string(gCompositionPresenter.frameLatency()) : "") +
            (BgaRaster::gpuSourceEnabled ? "+bga-gpu-scale" : "") + (VideoBga::nv12Output ? "+video-nv12" : "") +
            (gGpuNotes ? "+gpu-notes" : "") +
            (gCompositionPresenter.directBackbuffer() ? "+direct-bb" : "") +
            (gNoInputBenchmark ? "+noinput" : "");
    }
    MONITORINFOEXW monitor{}; monitor.cbSize = sizeof(monitor);
    if (GetMonitorInfoW(MonitorFromWindow(gWindow, MONITOR_DEFAULTTONEAREST), &monitor)) {
        DEVMODEW mode{}; mode.dmSize = sizeof(mode);
        if (EnumDisplaySettingsW(monitor.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1)
            c.refreshHz = int(mode.dmDisplayFrequency);
        RECT window{};
        c.coversMonitor = GetWindowRect(gWindow, &window) && EqualRect(&window, &monitor.rcMonitor);
    }
    {   // Mirrors FramePacer: VSync, or a cap within 5% of an integer multiple of the refresh period.
        bool multiple = false;
        if (c.refreshHz > 0 && c.targetFps > 0 && c.targetFps * 20 <= c.refreshHz * 21) {
            const double ratio = double(c.refreshHz) / c.targetFps; const double step = std::max(1.0, std::round(ratio));
            multiple = std::abs(ratio - step) <= 0.05 * step;
        }
        c.vblankAligned = vblankPacingForMode() && c.refreshHz > 0 && (c.vsync || multiple);
        c.alignedStallClassifier = gAlignedStallClassifier;
    }
    return c;
}
// Experimental pacing switches, read once at startup (A/B runs via tools/Start-PresentVariant.ps1).
//   SOLUTHM_VBLANK_PACING=1      align frame starts to DWM vblanks (VSync, or cap <= refresh)
//   SOLUTHM_VBLANK_LEAD_US=2000  start that long before the target vblank
//   SOLUTHM_FRAME_LATENCY=2      output queue depth (default 1)
long long environmentInteger(const wchar_t* name, long long fallback) {
    wchar_t text[32]{};
    const DWORD n = GetEnvironmentVariableW(name, text, 32);
    if (!n || n >= 32) return fallback;
    wchar_t* end{}; const long long value = std::wcstoll(text, &end, 10);
    return end != text ? value : fallback;
}
bool vblankPacingForMode() { return gTargetFps == vsyncFps ? gVsyncVblankPacing : gCapVblankPacing; }
void applyPresentTuning() {
    const long long legacy = environmentInteger(L"SOLUTHM_VBLANK_PACING", -1);
    gCapVblankPacing = environmentInteger(L"SOLUTHM_CAP_VBLANK_PACING", legacy >= 0 ? legacy : 1) == 1;
    gVsyncVblankPacing = environmentInteger(L"SOLUTHM_VSYNC_VBLANK_PACING", legacy >= 0 ? legacy : 0) == 1;
    gVsyncReadyWake = environmentInteger(L"SOLUTHM_VSYNC_READY_WAKE", 1) == 1;
    gAlignedStallClassifier = environmentInteger(L"SOLUTHM_ALIGNED_STALL_CLASSIFIER", 1) == 1;
    gNoInputBenchmark = environmentInteger(L"SOLUTHM_NO_INPUT_BENCHMARK", 0) == 1;
    gProfileRendering = environmentInteger(L"SOLUTHM_PROFILE_RENDERING", 0) == 1;
    gGpuNotes = environmentInteger(L"SOLUTHM_GPU_NOTES", 0) == 1;
    gCompositionPresenter.setDirectBackbuffer(environmentInteger(L"SOLUTHM_DIRECT_BACKBUFFER", 0) == 1);
    BgaRaster::gpuSourceEnabled = environmentInteger(L"SOLUTHM_BGA_GPU_SCALE", 0) == 1;
    VideoBga::nv12Output = environmentInteger(L"SOLUTHM_VIDEO_NV12", 1) == 1; // default on (measured: fewer hitches, 3.1 MB vs 8.3 MB per 1080p frame)
    gBenchmarkRepeat = static_cast<int>(std::clamp<long long>(environmentInteger(L"SOLUTHM_BENCH_REPEAT", 2), 0, 100));
    gBenchmarkExit = environmentInteger(L"SOLUTHM_BENCH_EXIT", 1) == 1;
    gVblankLead = std::chrono::microseconds(std::clamp<long long>(environmentInteger(L"SOLUTHM_VBLANK_LEAD_US", 2000), 200, 8000));
    gCompositionPresenter.setFrameLatency(static_cast<unsigned>(std::clamp<long long>(environmentInteger(L"SOLUTHM_FRAME_LATENCY", 1), 1, 3)));
}
void updateVblankAlignment() {
    if (!vblankPacingForMode()) { gFramePacer.clearVblank(); return; }
    DWM_TIMING_INFO info{}; info.cbSize = sizeof(info);
    LARGE_INTEGER now{}, frequency{};
    if (FAILED(DwmGetCompositionTimingInfo(nullptr, &info)) || !info.qpcRefreshPeriod || !info.qpcVBlank ||
        !QueryPerformanceCounter(&now) || !QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0) {
        gFramePacer.clearVblank(); return;
    }
    const auto steadyNow = std::chrono::steady_clock::now();
    const auto toNs = [&](long long ticks) { return std::chrono::nanoseconds(static_cast<long long>(static_cast<double>(ticks) * 1e9 / static_cast<double>(frequency.QuadPart))); };
    const auto vblank = steadyNow - toNs(static_cast<long long>(now.QuadPart) - static_cast<long long>(info.qpcVBlank));
    gFramePacer.alignToVblank(vblank, toNs(static_cast<long long>(info.qpcRefreshPeriod)), gVblankLead);
}
uint64_t gDiagVideoOfferedBase = 0, gDiagVideoUploadsBase = 0, gDiagDirectBase = 0;
void beginPresentDiagnostics() {
    gDiagVideoOfferedBase = gCompositionPresenter.videoOffered(); gDiagVideoUploadsBase = gCompositionPresenter.videoUploads();
    gDiagDirectBase = gCompositionPresenter.directFrames();
    gBenchmarkSoundIndex = 0; // play start: no keysound has been triggered yet
    if (gActiveChartIndex >= 0 && gActiveChartIndex < int(gCharts.size())) {
        const auto& notes = gCharts[gActiveChartIndex].notes; // skip notes before the start (practice)
        while (gBenchmarkSoundIndex < notes.size() && notes[gBenchmarkSoundIndex].timeSeconds < gPlayhead - 0.05) ++gBenchmarkSoundIndex;
    }
    // SOLUTHM_SKIP_UNCHANGED_UPLOADS=1 opts into skipping unchanged HUD/overlay uploads (A/B runs).
    wchar_t skip[8]{};
    const DWORD skipLength = GetEnvironmentVariableW(L"SOLUTHM_SKIP_UNCHANGED_UPLOADS", skip, 8);
    gCompositionPresenter.setSkipUnchangedUploads(skipLength && skip[0] == L'1');
    gPresentDiag.begin(currentPresentConfig(), gCompositionPresenter.deferredFrames());
    gRenderingSamples = {};
    gRenderingSamples.gpuMsBase = gCompositionPresenter.gpuMilliseconds();
    gRenderingSamples.gpuSamplesBase = gCompositionPresenter.gpuSamples();
    gDiagLastPaintEntry = {}; gDiagLoopGapMs = 0; gDiagBgaRebuilt = false;
    gDiagUploadBase = gCompositionPresenter.uploadedBytes(); gDiagTextBase = gTextRasterCacheMisses;
}
void finishPresentDiagnostics() {
    if (!gPresentDiag.active()) return;
    auto summary = gPresentDiag.finish(gCompositionPresenter.deferredFrames());
    summary.videoNv12Offered = gCompositionPresenter.videoOffered() - gDiagVideoOfferedBase;
    summary.videoNv12Uploads = gCompositionPresenter.videoUploads() - gDiagVideoUploadsBase;
    summary.videoNv12Fail = gCompositionPresenter.videoFailStage();
    // The label says what was asked for; mark a play in which the switch never applied.
    if (gCompositionPresenter.directBackbuffer() && gCompositionPresenter.directFrames() == gDiagDirectBase)
        summary.config.variant += "-unused";
    if (gProfileRendering) {
        summary.gpuSamples = gCompositionPresenter.gpuSamples() - gRenderingSamples.gpuSamplesBase;
        if (summary.gpuSamples)
            summary.gpuMeanMs = (gCompositionPresenter.gpuMilliseconds() - gRenderingSamples.gpuMsBase) / summary.gpuSamples;
        summary.gpuUsageSamples = gRenderingSamples.utilizationSamples;
        if (summary.gpuUsageSamples)
            summary.gpuUsageMean = gRenderingSamples.utilizationTotal / summary.gpuUsageSamples;
        summary.localMemoryPeak = gRenderingSamples.localPeak;
        summary.nonLocalMemoryPeak = gRenderingSamples.nonLocalPeak;
    }
    std::string chart;
    if (gActiveChartIndex >= 0 && gActiveChartIndex < int(gCharts.size())) {
        const auto name = gCharts[gActiveChartIndex].path.filename().u8string(); chart.assign(name.begin(), name.end());
    }
    try { presentdiag::append(soluthm::settingsPath().parent_path() / L"presentation-diagnostics.csv", chart, summary); } catch (...) {}
}
void notePresentFallback() { gPresentDiag.fallback(gCompositionPresenter.lastFailureStage(), gCompositionPresenter.lastFailureResult()); }
void notePresentSubmitted(bool gpu) { if (gPaused) gPresentDiag.gap(); else if (gPlaying) gPresentDiag.submitted(gpu); }
void notePaintEntry() {
    const auto now = std::chrono::steady_clock::now();
    if (gPlaying && !gPaused && gDiagLastPaintEntry != std::chrono::steady_clock::time_point{})
        gDiagLoopGapMs = std::max(gDiagLoopGapMs, std::chrono::duration<double, std::milli>(now - gDiagLastPaintEntry).count());
    gDiagLastPaintEntry = gPlaying && !gPaused ? now : std::chrono::steady_clock::time_point{};
    gDiagPaintStart = now;
}
void notePresentWork() {
    const uint64_t upload = gCompositionPresenter.uploadedBytes(), text = gTextRasterCacheMisses;
    if (gPlaying && !gPaused) {
        const auto now = std::chrono::steady_clock::now();
        presentdiag::FrameWork work;
        work.paintMs = std::chrono::duration<double, std::milli>(gDiagPresentStart - gDiagPaintStart).count();
        work.presentMs = std::chrono::duration<double, std::milli>(now - gDiagPresentStart).count();
        work.loopGapMs = gDiagLoopGapMs;
        work.uploadBytes = upload >= gDiagUploadBase ? upload - gDiagUploadBase : 0;
        work.textMisses = text >= gDiagTextBase ? text - gDiagTextBase : 0;
        work.bgaRebuilt = gDiagBgaRebuilt;
        gPresentDiag.work(work);
        if (gProfileRendering && gPresentDiag.active() && now >= gRenderingSamples.next) {
            gRenderingSamples.next = now + std::chrono::seconds(1);
            const auto resources = gSystemResources.sample();
            if (resources.gpuAvailable) {
                gRenderingSamples.utilizationTotal += resources.gpuPercent;
                ++gRenderingSamples.utilizationSamples;
            }
            const auto updatePeak = [&](DXGI_MEMORY_SEGMENT_GROUP group, std::optional<uint64_t>& peak) {
                if (const auto usage = gCompositionPresenter.videoMemoryUsage(group))
                    peak = std::max(peak.value_or(0), *usage);
            };
            updatePeak(DXGI_MEMORY_SEGMENT_GROUP_LOCAL, gRenderingSamples.localPeak);
            updatePeak(DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, gRenderingSamples.nonLocalPeak);
        }
    }
    gDiagLoopGapMs = 0; gDiagUploadBase = upload; gDiagTextBase = text; gDiagBgaRebuilt = false;
}

HANDLE pendingGpuOutputHandle() {
    return gPlaying && gCompositionEnabled && !gGpuUnavailable ? gCompositionPresenter.presentationWaitHandle() : nullptr;
}

// Set while a select skin's last frame found the output queue full and was not drawn. The select loop
// paints it again once there is room, instead of holding the old picture until the next select frame.
HANDLE pendingSelectOutputHandle() {
    return selectSkinOnScreen() ? gCompositionPresenter.presentationWaitHandle() : nullptr;
}

DWORD waitForPlaybackWork(HANDLE timer, DWORD timeout) {
    BMS_PERF_SCOPE(waitMs);HUD_SCOPE(PacerWait);
    std::array<HANDLE, 3> handles{};
    DWORD count = 0;
    if (const HANDLE controller = controllerPollWaitHandle()) handles[count++] = controller;
    if (timer) handles[count++] = timer;
    const HANDLE output = pendingGpuOutputHandle();
    const DWORD outputIndex = count;
    if (output) handles[count++] = output;
    const DWORD result = MsgWaitForMultipleObjectsEx(count, handles.data(), timeout, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    if (output && result == WAIT_OBJECT_0 + outputIndex)
        gOutputWakeReady = gCompositionPresenter.acceptPresentationWake(output);
    return result;
}

void retryPendingGpuOutput() {
    if (!gPlaying || !gCompositionEnabled || gGpuUnavailable || !gBackBufferPixels) return;
    if (gCompositionPresenter.hasPendingFrame()) {
        const frameprof::FrameScope profiledFrame;
        // Submit the newest already-painted frame. Do not run input, judgement,
        // audio or the CPU render loop again, or bypass its FPS ceiling.
        const uint64_t submittedBefore = gCompositionPresenter.submittedFrames();
        if (!gCompositionPresenter.retryPendingFrame(gWindow, gBackBufferPixels, gBackBufferWidth, gBackBufferHeight)) {
            if(std::string_view(gCompositionPresenter.lastFailureStage())!="lr2-upscale-draw")gGpuUnavailable=true;
            notePresentFallback();
            InvalidateRect(gWindow, nullptr, FALSE); UpdateWindow(gWindow);
        } else {
            if (gCompositionPresenter.submittedFrames() != submittedBefore) notePresentSubmitted(true);
            if (!gCompositionPresenter.presentationDeferred()) KillTimer(gWindow, ID_PAUSE_PRESENT_RETRY);
        }
    } else if (gPaused || gTargetFps == vsyncFps || (gFramePacer.vblankAligned() && !gFramePacer.pollBeforeDeadline())) {
        // The last update skipped painting because the output was busy. A cap at the refresh rate would lose
        // every other frame if it waited for its next update. One that is about to run paints a newer state itself.
        InvalidateRect(gWindow, nullptr, FALSE); UpdateWindow(gWindow);
    }
}

// Load judgement glyphs and grow raster surfaces before the first note, not on it.
// One raster per call, so the loading screen can spread them over its frames; false when nothing was left.
// Rasters that are already there cost nothing, and none is needed where the skin draws the judgement.
bool prewarmPlayTextStep() {
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (skinOwnsJudgement()) return false;
#endif
    const HFONT font = gJudgementFont ? gJudgementFont : gFont;
    if (!font) return false;
    for (const wchar_t* word : {L"GREAT", L"GOOD", L"BAD", L"POOR", L"MINE"}) {
        const std::wstring text = std::wstring(word) + L" 0123456789";
        const bool rainbowWord = std::wstring_view(word) == L"GREAT"; // PGREAT uses the rainbow phase
        for (const int phase : {-1, 0}) {
            if (phase == 0 && !rainbowWord) continue;
            const COLORREF key = phase < 0 ? RGB(0,0,0) : RGB(0,0,1);
            if (gHudTextRaster.contains(text, font, key)) continue;
            return gHudTextRaster.prewarm(text, font, key,
                [phase](HDC dc, const std::wstring& body, RECT bounds, HFONT face, COLORREF) { drawHudTextBody(dc, body, bounds, face, RGB(0,0,0), phase); });
        }
        if (!gHudMaskRaster.contains(text, font, RGB(255,255,255)))
            return gHudMaskRaster.prewarm(text, font, RGB(255,255,255), drawHudGlyphMask);
    }
    return false;
}
void prewarmPlayText() {
    gPrewarmTextPending = false;
    while (prewarmPlayTextStep()) {}
}

void drawAnimatedCenteredText(HDC dc, const std::wstring& text, RECT rect, HFONT font, COLORREF color, double scale, bool rainbow = false) {
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gPlaying&&skinOwnsJudgement())return ;
#endif
    const int phase = rainbow ? 0 : -1;
    const COLORREF cacheColor = rainbow ? RGB(0,0,1) : RGB(0,0,0);
    auto render = [&](HDC target, const std::wstring& body, RECT bounds, HFONT face, COLORREF) {
        drawHudTextBody(target, body, bounds, face, RGB(0,0,0), phase);
    };
    const TextRasterCache::GpuDraw gpuHud = [](const uint32_t* pixels, int w, int h, int x, int y, int dw, int dh, uint64_t id) {
        return queueGpuText(pixels, w, h, x, y, dw, dh, id | (uint64_t{1} << 60));
    };
    if (dc == gBackBufferDc && gBackBufferPixels) {
        GdiFlush();
        try {
        if (gHudTextRaster.draw(gGpuFrame ? nullptr : static_cast<uint32_t*>(gBackBufferPixels),
            gBackBufferWidth, gBackBufferHeight, text, rect, font, cacheColor, scale,
            render, false, gGpuFrame ? gpuHud : TextRasterCache::GpuDraw{}, false, true)) {
            if(rainbow)return;
            const COLORREF fill=color;
            const TextRasterCache::GpuDraw mask=[&](const uint32_t* pixels,int w,int h,int x,int y,int dw,int dh,uint64_t id){
                if(gGpuFrame)return gCompositionPresenter.maskSprite(pixels,w,h,x,y,dw,dh,id|(uint64_t{1}<<59),fill);
                blendTextMask(pixels,w,h,static_cast<uint32_t*>(gBackBufferPixels),gBackBufferWidth,gBackBufferHeight,x,y,dw,dh,fill);return true;
            };
            if(gHudMaskRaster.draw(nullptr,gBackBufferWidth,gBackBufferHeight,text,rect,font,RGB(255,255,255),scale,drawHudGlyphMask,false,mask,false,true))return;
        }
        } catch (...) { gHudTextRaster.clear(); gHudMaskRaster.clear(); }
    }
    if (gGpuFrame) gCompositionPresenter.invalidateRegionStamps(); // CPU text may land in a kept band
    const int measured = SaveDC(dc);
    if (font) SelectObject(dc, font);
    SIZE extent{}; GetTextExtentPoint32W(dc, text.c_str(), static_cast<int>(text.size()), &extent);
    RestoreDC(dc, measured);
    scale = std::min(scale, std::max(1L, rect.right - rect.left) / static_cast<double>(std::max(1L, extent.cx) + 16));
    if (scale == 1.0) {
        drawHudTextBody(dc, text, rect, font, color, phase);
        return;
    }
    const int saved = SaveDC(dc);
    const float centerX = (rect.left + rect.right) / 2.0f;
    const float centerY = (rect.top + rect.bottom) / 2.0f;
    const float size = static_cast<float>(scale);
    XFORM transform{size, 0, 0, size, centerX * (1 - size), centerY * (1 - size)};
    SetGraphicsMode(dc, GM_ADVANCED);
    ModifyWorldTransform(dc, &transform, MWT_LEFTMULTIPLY);
    drawHudTextBody(dc, text, rect, font, color, phase);
    RestoreDC(dc, saved);
}

void fillRect(HDC dc, RECT rect, COLORREF color) {
    auto found = gBrushCache.find(color);
    if (found == gBrushCache.end()) found = gBrushCache.emplace(color, CreateSolidBrush(color)).first;
    if (found->second) FillRect(dc, &rect, found->second);
}

void frameRect(HDC dc, RECT rect, COLORREF color) {
    auto found = gBrushCache.find(color);
    if (found == gBrushCache.end()) found = gBrushCache.emplace(color, CreateSolidBrush(color)).first;
    if (found->second) FrameRect(dc, &rect, found->second);
}

#include "LaneSeparator.inl"
using soluthm::skin::NotePart;
soluthm::skin::NoteImages gNoteImages;

bool drawNoteImage(HDC dc, const soluthm::skin::NoteImages::Image* image,
    int left, double top, int right, double bottom, const RECT& clip, float opacity = 1.0f) {
    if (!image) return false;
    const bool directRaster = dc == gBackBufferDc && gBackBufferPixels;
    if (!directRaster || !gNoteSubpixel || !gNoteAntialias) {
        top = std::round(top);
        bottom = std::round(bottom);
    }
    if (left >= right || top >= bottom || left >= clip.right || right <= clip.left ||
        top >= clip.bottom || bottom <= clip.top) return true;
    if (gGpuNotePass) {
        // The built-in gear keeps the CPU raster's sharp scaling.
        auto source = image->gpuSource;
        if (gNearestNotes && !source) source = D2D1::RectF(0, 0, static_cast<float>(image->width), static_cast<float>(image->height));
        return gCompositionPresenter.bitmapSprite(image->gpuBitmap.Get(),
            D2D1::RectF(static_cast<float>(left), static_cast<float>(top), static_cast<float>(right), static_cast<float>(bottom)),
            opacity, &clip, source, !gNearestNotes);
    }
    if (directRaster) {
        image->drawRaster(static_cast<uint32_t*>(gBackBufferPixels), gBackBufferWidth, gBackBufferHeight,
            left, top, right, bottom, clip, opacity);
        return true;
    }
    constexpr double coordinateLimit = std::numeric_limits<int>::max();
    if (top < -coordinateLimit || bottom > coordinateLimit || bottom - top > coordinateLimit) return false;
    const BLENDFUNCTION blend{AC_SRC_OVER, 0, static_cast<BYTE>(std::lround(opacity * 255)), AC_SRC_ALPHA};
    return AlphaBlend(dc, left, static_cast<int>(top), right - left, static_cast<int>(bottom - top),
        image->dc, 0, 0, image->width, image->height, blend) != FALSE;
}

void fillGameRect(HDC dc, RECT rect, COLORREF color, const RECT& clip) {
    if (gGpuNotePass) {
        gCompositionPresenter.rectangle(static_cast<float>(std::max(rect.left, clip.left)), static_cast<float>(std::max(rect.top, clip.top)),
            static_cast<float>(std::min(rect.right, clip.right)), static_cast<float>(std::min(rect.bottom, clip.bottom)), color);
        return;
    }
    if (dc != gBackBufferDc || !gBackBufferPixels) {
        fillRect(dc, rect, color);
        return;
    }
    rect.left = std::max({ static_cast<int>(rect.left), static_cast<int>(clip.left), 0 });
    rect.top = std::max({ static_cast<int>(rect.top), static_cast<int>(clip.top), 0 });
    rect.right = std::min({ static_cast<int>(rect.right), static_cast<int>(clip.right), gBackBufferWidth });
    rect.bottom = std::min({ static_cast<int>(rect.bottom), static_cast<int>(clip.bottom), gBackBufferHeight });
    if (rect.left >= rect.right || rect.top >= rect.bottom) return;

    const uint32_t pixel = (static_cast<uint32_t>(GetRValue(color)) << 16) |
        (static_cast<uint32_t>(GetGValue(color)) << 8) | static_cast<uint32_t>(GetBValue(color));
    auto* pixels = static_cast<uint32_t*>(gBackBufferPixels);
    const size_t stride = static_cast<size_t>(gBackBufferWidth);
    const size_t count = static_cast<size_t>(rect.right - rect.left);
    for (int y = rect.top; y < rect.bottom; ++y)
        std::fill_n(pixels + static_cast<size_t>(y) * stride + static_cast<size_t>(rect.left), count, pixel);
}

// A see-through rectangle (JUDGE AREA). The GDI fallback, which has no alpha, draws nothing.
void fillGameRectBlend(HDC dc, RECT rect, COLORREF color, double opacity, const RECT& clip) {
    opacity = std::clamp(opacity, 0.0, 1.0);
    if (opacity <= 0) return;
    if (gGpuNotePass) {
        gCompositionPresenter.rectangle(static_cast<float>(std::max(rect.left, clip.left)), static_cast<float>(std::max(rect.top, clip.top)),
            static_cast<float>(std::min(rect.right, clip.right)), static_cast<float>(std::min(rect.bottom, clip.bottom)), color, static_cast<float>(opacity));
        return;
    }
    if (dc != gBackBufferDc || !gBackBufferPixels) return;
    rect.left = std::max({ static_cast<int>(rect.left), static_cast<int>(clip.left), 0 });
    rect.top = std::max({ static_cast<int>(rect.top), static_cast<int>(clip.top), 0 });
    rect.right = std::min({ static_cast<int>(rect.right), static_cast<int>(clip.right), gBackBufferWidth });
    rect.bottom = std::min({ static_cast<int>(rect.bottom), static_cast<int>(clip.bottom), gBackBufferHeight });
    if (rect.left >= rect.right || rect.top >= rect.bottom) return;
    const unsigned alpha = static_cast<unsigned>(std::lround(opacity * 255)), inverse = 255 - alpha;
    const unsigned red = GetRValue(color) * alpha, green = GetGValue(color) * alpha, blue = GetBValue(color) * alpha;
    auto* pixels = static_cast<uint32_t*>(gBackBufferPixels);
    for (int y = rect.top; y < rect.bottom; ++y) {
        auto* row = pixels + static_cast<size_t>(y) * gBackBufferWidth;
        for (int x = rect.left; x < rect.right; ++x) {
            const uint32_t before = row[x];
            row[x] = (((red + ((before >> 16) & 255) * inverse + 127) / 255) << 16) |
                (((green + ((before >> 8) & 255) * inverse + 127) / 255) << 8) | ((blue + (before & 255) * inverse + 127) / 255);
        }
    }
}

void fillGameRectSubpixel(HDC dc, int left, double top, int right, double bottom, COLORREF color, const RECT& clip) {
    if (!gNoteSubpixel || !gNoteAntialias) {
        top = std::round(top); bottom = std::round(bottom);
    }
    if (gGpuNotePass) {
        gCompositionPresenter.rectangle(static_cast<float>(std::max(left, static_cast<int>(clip.left))), static_cast<float>(std::max(top, static_cast<double>(clip.top))),
            static_cast<float>(std::min(right, static_cast<int>(clip.right))), static_cast<float>(std::min(bottom, static_cast<double>(clip.bottom))), color);
        return;
    }
    if (dc != gBackBufferDc || !gBackBufferPixels) {
        RECT rect{left, static_cast<LONG>(std::floor(top)), right, static_cast<LONG>(std::ceil(bottom))};
        fillRect(dc, rect, color); return;
    }
    left = std::max({left, static_cast<int>(clip.left), 0});
    right = std::min({right, static_cast<int>(clip.right), gBackBufferWidth});
    top = std::max({top, static_cast<double>(clip.top), 0.0});
    bottom = std::min({bottom, static_cast<double>(clip.bottom), static_cast<double>(gBackBufferHeight)});
    if (left >= right || top >= bottom) return;
    auto* pixels = static_cast<uint32_t*>(gBackBufferPixels);
    const unsigned red = GetRValue(color), green = GetGValue(color), blue = GetBValue(color);
    const uint32_t pixel = (red << 16) | (green << 8) | blue;
    for (int y = static_cast<int>(std::floor(top)); y < static_cast<int>(std::ceil(bottom)); ++y) {
        auto* output = pixels + static_cast<size_t>(y) * gBackBufferWidth + left;
        const double coverage = std::min(bottom, y + 1.0) - std::max(top, static_cast<double>(y));
        if (coverage >= 0.999999) { std::fill_n(output, right - left, pixel); continue; }
        const unsigned alpha = static_cast<unsigned>(std::lround(coverage * 255));
        const unsigned inverse = 255 - alpha;
        for (int x = 0; x < right - left; ++x) {
            const uint32_t before = output[x];
            const unsigned r = (red * alpha + ((before >> 16) & 255) * inverse + 127) / 255;
            const unsigned g = (green * alpha + ((before >> 8) & 255) * inverse + 127) / 255;
            const unsigned b = (blue * alpha + (before & 255) * inverse + 127) / 255;
            output[x] = (r << 16) | (g << 8) | b;
        }
    }
}

bool ensureBgaBackplate(HDC referenceDc, int width, int height) {
    if (width <= 0 || height <= 0) return false;
    if (!gBgaBackplateDc) gBgaBackplateDc = CreateCompatibleDC(referenceDc);
    if (!gBgaBackplateDc) return false;
    if (gBgaBackplateBitmap && width == gBgaBackplateWidth && height == gBgaBackplateHeight) return true;
    if (gBgaBackplateBitmap) {
        SelectObject(gBgaBackplateDc, gBgaBackplateOriginalBitmap);
        DeleteObject(gBgaBackplateBitmap);
        gBgaBackplateBitmap = nullptr;
        gDirectBgaFrame.reset(); gDirectBgaOverlay.reset(); gDirectBgaSource.reset(); gDirectBgaVideo = {};
        gBgaBackplatePixels = nullptr;
    }
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    gBgaBackplateBitmap = CreateDIBSection(referenceDc, &info, DIB_RGB_COLORS, &gBgaBackplatePixels, nullptr, 0);
    if (!gBgaBackplateBitmap) return false;
    gBgaBackplateOriginalBitmap = SelectObject(gBgaBackplateDc, gBgaBackplateBitmap);
    std::fill_n(static_cast<uint32_t*>(gBgaBackplatePixels), static_cast<size_t>(width) * height, 0xff0a0e15u);
    gBgaBackplateWidth = width;
    gBgaBackplateHeight = height;
    gBgaBackplateDirty = true;
    ++gPracticePanelRevision; // a new canvas has no practice panel yet
    return true;
}

void drawBgaBackplate(HDC dc, const bms::Chart& chart, const RECT& client,
    int fieldX, int laneWidth, int top, int judgeY, int scratchWidth = 0,
    std::uint64_t* lr2Revision = nullptr, int gearWidth = 0, bool viewerScratchRight = false) {
    FRAME_STAGE(Bga);
    const auto output = playBgaOutput();
    bool fixedSize = false;
    const RECT bgaViewport=playBgaViewport(&fixedSize);
    const bool customViewport=lr2Revision||bgaViewport.left!=0||bgaViewport.top!=0||bgaViewport.right!=client.right||bgaViewport.bottom!=client.bottom;
    if(gPlaybackLoad.preparing()){if(!lr2Revision)FillRect(dc,&client,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));return;}
    const auto layout=bms::chartLayout(chart,fieldX,laneWidth,scratchWidth>0?scratchWidth:laneWidth);
    const int outputWidth = client.right - client.left, outputHeight = client.bottom - client.top;
    const auto size = playRasterSize(outputWidth, outputHeight, bgaViewport, fixedSize && !lr2Revision);
    const int width = size.cx, height = size.cy;
    if (playBgaImagesVisible()) {
        startDeferredPlayBgaVideo(chart,width,height);
        if (deferredBgaRaster) {
            gBgaRaster.begin(chart, width, height, gPlayhead);
            deferredBgaRaster = false;
        }
        gBgaRaster.canvas(width, height);
        if (gBgaRaster.update(gPlayhead)) gBgaBackplateDirty = true;
    }
    const bool hybrid = !lr2Revision && hybridRendererEnabled && gGpuFrame && dc == gBackBufferDc && gBackBufferPixels;
    static bool previousHybrid = false;
    static bool previousLr2 = false;
    static auto previousContent = bms::BgaAreaContent::ChartBga;
    static uint64_t backgroundGeneration = 0, backdropRevision = 0;
    const bool contentChanged = previousContent != output.content;
    if (contentChanged) { previousContent = output.content; gBgaBackplateDirty = true; }
    if (previousHybrid != hybrid) { gBgaBackplateDirty = true; previousHybrid = hybrid; }
    if(previousLr2!=(lr2Revision!=nullptr)) {previousLr2=lr2Revision!=nullptr;gBgaBackplateDirty=true;}
    const double bgaTime = gPlayhead - gBgaVideoStartSeconds;
    const bool fallbackVideo=!chart.fallbackVideo.empty()&&!gBgaVideos.declared();
    if(bgaTime>=0 && fallbackVideo && playBgaImagesVisible()) {
        int videoWidth=width,videoHeight=height;
        if(gChartOptions.bgaMode>0)if(const auto current=gVideoBga.frame()) {
            const double scale=gChartOptions.bgaMode==2?.8:1;
            videoWidth=std::max(1,static_cast<int>(current->nativeWidth*scale));videoHeight=std::max(1,static_cast<int>(current->nativeHeight*scale));
        }
        gVideoBga.request(bgaTime,videoWidth,videoHeight);
    }
    const auto videoFrame = bgaTime >= 0 && fallbackVideo && playBgaImagesVisible()?gVideoBga.frame():nullptr;
    const unsigned activeVideoLayers=(chart.poorBgaMode==2||gPlayhead>=gMissBgaUntil)?0b1101u:0b1111u;
    const auto layerFrames=playBgaImagesVisible()?gBgaVideos.frames(activeVideoLayers,gPlayhead,width,height,false,gPoorBgaStart):BgaVideoLayers::Frames{};
    uint64_t layerGeneration=0;
    if(output.usesChartBga()) for(int layer=0;layer<4;++layer) {
        if(layerFrames[layer])layerGeneration=layerGeneration*131+layerFrames[layer]->generation+layer+1;
    }
    static uint64_t previousLayerGeneration=0;
    if(layerGeneration!=previousLayerGeneration){gBgaBackplateDirty=true;previousLayerGeneration=layerGeneration;}
    static std::array<uint64_t,4> previousColors{};
    std::array<bms::BgaColor,4> colors{};
    std::array<bool,4> authoredColor{};
    if(output.usesChartBga()) for(int layer=0;layer<4;++layer) {
        const auto& events=chart.bgaColors[layer];
        auto next=std::upper_bound(events.begin(),events.end(),gPlayhead,[](double t,const bms::ColorEvent&e){return t<e.timeSeconds;});
        if(next!=events.begin()){colors[layer]=std::prev(next)->color;authoredColor[layer]=true;}
        const auto& color=colors[layer];
        const uint64_t signature=(uint64_t(color.alpha)<<32)|(uint64_t(color.red)<<24)|(uint64_t(color.green)<<16)|(uint64_t(color.blue)<<8)|
            static_cast<unsigned>(std::clamp(bms::valueAt(chart.bgaOpacity[layer],gPlayhead,1),0.0,1.0)*255);
        if(previousColors[layer]!=signature){gBgaBackplateDirty=true;previousColors[layer]=signature;}
    }
    const auto switchFrame=output.usesChartBga()?gBgaSwitch.frame(chart,gPlayhead,gPressed):BgaSwitchState::Frame{};
    static std::wstring previousSwitch;
    if(previousSwitch!=switchFrame.id){gBgaBackplateDirty=true;previousSwitch=switchFrame.id;}

    if (!ensureBgaBackplate(dc, width, height)) {
        if(!lr2Revision)fillRect(dc, client, RGB(10, 14, 21));
        return;
    }

    if (output.isPracticePanel()) {
        // As in beatoraja, practice never shows the BGA: the setup takes its place, during runs too. Every renderer
        // already puts this canvas where the BGA goes.
        bool onTop = false; // a beatoraja skin covers this canvas; drawPracticeOverlay shows the setup instead
#ifdef BMS_ENABLE_SKIN_BINDINGS
        onTop = beatorajaPlayfieldActive();
#endif
        const std::array<long, 11> shape{width, height, fieldX, layout.totalWidth(), bgaViewport.left, bgaViewport.top,
            bgaViewport.right, bgaViewport.bottom, lr2Revision != nullptr, hybrid, onTop};
        static std::array<long, 11> previousShape{};
        static uint64_t paintedStamp = 0;
        // Not gBgaBackplateDirty: the chart's BGA events set it all through a run.
        const uint64_t stamp = onTop ? gPracticePanelRevision : practiceCanvasStamp();
        if (contentChanged || shape != previousShape || paintedStamp != stamp) {
            previousShape = shape;
            paintedStamp = stamp;
            gDirectBgaFrame.reset(); gDirectBgaOverlay.reset(); gDirectBgaSource.reset(); gDirectBgaVideo = {};
            GdiFlush();
            auto* pixels = static_cast<uint32_t*>(gBgaBackplatePixels);
            const size_t count = static_cast<size_t>(width) * height;
            std::fill_n(pixels, count, 0xff000000u);
            RECT area{0, 0, width, height};
            double shownX = 1, shownY = 1;
            if (lr2Revision) {
#ifdef BMS_ENABLE_SKIN_BINDINGS
                if (gLr2PlayScene) shownX = gLr2PlayScene->bgaAspect(); // the square canvas fills the skin's BGA box
#endif
            } else if (customViewport) {
                shownX = static_cast<double>(bgaViewport.right - bgaViewport.left) / width;
                shownY = static_cast<double>(bgaViewport.bottom - bgaViewport.top) / height;
            } else {
                area = practiceBesideLanes(width, height, fieldX, layout.totalWidth()); // a full-screen BGA
            }
            if (!onTop) drawPracticePanel(gBgaBackplateDc, area, shownX, shownY);
            GdiFlush();
            for (size_t i = 0; i < count; ++i) pixels[i] |= 0xff000000u; // GDI leaves alpha at 0
            gBgaBackplateDirty = false;
            ++backdropRevision;
            ++backgroundGeneration;
        }
    } else if (output.isUniversalBga() || output.isKeyViewer() || output.isWebcam()) {
        static std::array<bool, bms::maxLanes> previousKeys{};
        static BgaKeyCounter::Counts previousCounts{};
        const auto& keyCounts = gBgaKeyCounter.counts(chart.mode);
        static std::array<long, 9> previousShape{};
        const std::array<long, 9> shape{width, height, fieldX, layout.totalWidth(), static_cast<long>(chart.mode),
            bgaDarknessShown(), bgaShownBrightness(), gLaneTransparency, viewerScratchRight};
        const bool mediaChanged = output.isUniversalBga() && output.visible(bgaShownBrightness()) &&
            gUniversalBga.update(std::max(0.0, gPlayhead), width, height);
        const bool keysChanged = output.isKeyViewer() && (previousKeys != gPressed || previousCounts != keyCounts);
        const auto camera = output.isWebcam() ? gWebcamBga.snapshot(width,height) : bms::WebcamBgaOutput::Snapshot{};
        static auto previousCameraStatus = bms::WebcamBgaOutput::Status::Idle;
        static uint64_t previousCameraGeneration{};
        const auto cameraGeneration = camera.frame ? camera.frame->generation : uint64_t{};
        const bool cameraChanged = output.isWebcam() && (previousCameraStatus != camera.status || previousCameraGeneration != cameraGeneration);
        if (gBgaBackplateDirty || mediaChanged || keysChanged || cameraChanged || previousShape != shape) {
            previousShape = shape; previousKeys = gPressed; previousCounts = keyCounts;
            previousCameraStatus = camera.status; previousCameraGeneration = cameraGeneration;
            gDirectBgaFrame.reset(); gDirectBgaOverlay.reset(); gDirectBgaSource.reset(); gDirectBgaVideo = {};
            auto* pixels = static_cast<uint32_t*>(gBgaBackplatePixels);
            const size_t count = static_cast<size_t>(width) * height;
            const RECT canvas{0, 0, width, height};
            const bool mediaVisible = output.isUniversalBga() && output.visible(bgaShownBrightness());
            const auto video = mediaVisible ? gUniversalBga.videoFrame(width, height) : nullptr;
            if (hybrid && video) {
                gDirectBgaFrame = {video, video->pixels.data()}; gDirectBgaVideo = nv12ViewOf(video);
            } else if (hybrid && camera.frame) {
                gDirectBgaSource = camera.frame;
            } else {
                GdiFlush();
                std::fill_n(pixels, count, 0xff000000u);
                if (output.isKeyViewer()) {
                    const RECT area = customViewport ? canvas : practiceBesideLanes(width, height, fieldX, layout.totalWidth());
                    drawBgaKeyViewer(gBgaBackplateDc, area, layout, viewerScratchRight, gPressed, keyCounts, gSmallFont ? gSmallFont : gFont);
                    GdiFlush();
                    for (size_t i = 0; i < count; ++i) pixels[i] |= 0xff000000u;
                } else if (output.isWebcam()) {
                    if (camera.frame) BgaRaster::sampleRegions(*camera.frame,width,height,{{0,0,width,height}},pixels);
                    else {
                        const RECT area = customViewport ? canvas : practiceBesideLanes(width,height,fieldX,layout.totalWidth());
                        const auto label = uiText(camera.status==bms::WebcamBgaOutput::Status::Opening ? L"웹캠 연결 중..." :
                            camera.status==bms::WebcamBgaOutput::Status::Unavailable ? L"웹캠을 사용할 수 없습니다." : L"웹캠 꺼짐");
                        const int saved=SaveDC(gBgaBackplateDc);
                        if(saved){SelectObject(gBgaBackplateDc,gSmallFont?gSmallFont:gFont);SetBkMode(gBgaBackplateDc,TRANSPARENT);
                            SetTextColor(gBgaBackplateDc,RGB(195,211,230));drawBgaViewerText(gBgaBackplateDc,area,label);RestoreDC(gBgaBackplateDc,saved);}
                        GdiFlush();for(size_t i=0;i<count;++i)pixels[i]|=0xff000000u;
                    }
                } else if (mediaVisible) {
                    if (video) std::copy_n(video->cpuPixels(), count, pixels);
                    else gUniversalBga.drawImage(pixels);
                    if (!hybrid && bgaDarknessShown() > 0)
                        BgaRaster::tint(pixels, width, height, canvas, 0xff000000u, static_cast<unsigned>(bgaDarknessShown() * 255 / 100));
                }
                if (!hybrid && !customViewport)
                    BgaRaster::tint(pixels, width, height, {fieldX, 0, fieldX + layout.totalWidth(), height}, 0xff000000u,
                        static_cast<unsigned>((100 - gLaneTransparency) * 255 / 100));
            }
            gBgaBackplateDirty = false;
            ++backdropRevision; ++backgroundGeneration;
        }
    } else if (output.usesChartBga()) {
    const bool missActive = chart.poorBgaMode!=2 && gPlayhead < gMissBgaUntil;
    gBgaRaster.canvas(width, height);
    const bool opaqueMiss = chart.poorBgaMode==0 && bgaShownBrightness() > 0 && missActive && gGdiPlusToken && gBgaRaster.coversCanvas(chart, gBgaActiveImages[1]);
    auto visibleImages = gBgaActiveImages;
    if (bgaShownBrightness() == 0) visibleImages.fill(L"");
    else if (opaqueMiss) { visibleImages[0].clear(); visibleImages[2].clear(); visibleImages[3].clear(); }
    else if (!missActive) visibleImages[1].clear();
    const uint64_t videoGeneration = bgaShownBrightness() > 0 && !opaqueMiss && videoFrame ? videoFrame->generation : 0;
    if (visibleImages != gBgaBackplateImages || videoGeneration != gBgaBackplateVideoGeneration) gBgaBackplateDirty = true;
    if (missActive != gBgaBackplateMissState || fieldX != gBgaBackplateFieldX ||
        laneWidth != gBgaBackplateLaneWidth || layout.scratchWidth != gBgaBackplateScratchWidth || top != gBgaBackplateTop || judgeY != gBgaBackplateJudgeY ||
        bgaDarknessShown() != gBgaBackplateDarkness || gLaneTransparency != gBgaBackplateTransparency || bgaShownBrightness() != gBgaBackplateBrightness) {
        gBgaBackplateDirty = true;
    }
    bool imagesPrepared=true;
    if(bgaShownBrightness()>0) {
        for(int layer=0;layer<4;++layer)if(!visibleImages[layer].empty()&&!layerFrames[layer]) {
            const auto id=bms::assetId(chart,visibleImages[layer]);const auto file=chart.bitmaps.find(id);
            if(file!=chart.bitmaps.end()&&BgaVideoLayers::isVideo(file->second))continue;
            imagesPrepared=gBgaRaster.prepared(chart,visibleImages[layer],!chart.bmson&&(layer==2||layer==3),authoredColor[layer]?&colors[layer]:nullptr)&&imagesPrepared;
        }
        if(!switchFrame.id.empty())imagesPrepared=gBgaRaster.prepared(chart,switchFrame.id,true,&switchFrame.color)&&imagesPrepared;
    }
    // A cold overlay may delay rebuilding even while falling back to CPU painting.
    if (!hybrid && (gDirectBgaFrame || gDirectBgaSource)) {
        if (!imagesPrepared) {
            auto* pixels = static_cast<uint32_t*>(gBgaBackplatePixels);
            GdiFlush();
            if (gDirectBgaSource) {
                BgaRaster::sampleRegions(*gDirectBgaSource,width,height,{{0,0,width,height}},pixels);
            } else {
                const auto* complete = gDirectBgaVideo ? gDirectBgaVideo.complete(gDirectBgaVideo.fallbackOwner.get()) : gDirectBgaFrame.get();
                std::copy_n(complete, static_cast<size_t>(width) * height, pixels);
            }
            const RECT canvas{0,0,width,height};
            if (gDirectBgaOverlay) videoComposite::over(gDirectBgaOverlay.get(),pixels,width,canvas);
            BgaRaster::tint(pixels,width,height,canvas,0xff000000u,gBgaBackplateDarkness*255/100);
            const RECT lane{fieldX,0,fieldX+layout.totalWidth(),height};
            BgaRaster::tint(pixels,width,height,lane,0xff000000u,(100-gBgaBackplateTransparency)*255/100);
        }
        gDirectBgaFrame.reset(); gDirectBgaOverlay.reset(); gDirectBgaSource.reset(); gDirectBgaVideo = {};
    }
    // Retain the previous complete backdrop while a cold image is being prepared.
    if (gBgaBackplateDirty && imagesPrepared) {
        BMS_PERF_SCOPE(backplateBuildMs);
        BMS_PERF_SET(rebuiltBga, true); gDiagBgaRebuilt = true;
        const auto previousFrame = std::move(gDirectBgaFrame);
        gDirectBgaOverlay.reset(); gDirectBgaSource.reset(); gDirectBgaVideo = {};
        if (hybrid && gGdiPlusToken && bgaShownBrightness() > 0 && switchFrame.id.empty()) {
            // The topmost visible layer alone can supply the backdrop if it covers
            // every pixel opaquely. Leave transparency and partial layers to the compositor.
            bool foundLayer = false;
            for (int layer : {1, 3, 2, 0}) {
                if ((layer == 1 && !missActive) || (opaqueMiss && layer != 1)) continue;
                if (visibleImages[layer].empty() && !layerFrames[layer]) continue;
                foundLayer = true;
                const bool blackKey = !chart.bmson && (layer == 2 || layer == 3);
                if (!authoredColor[layer] && !chart.bitmapColors.contains(bms::assetId(chart,visibleImages[layer])) &&
                    bms::valueAt(chart.bgaOpacity[layer],gPlayhead,1) >= 1) {
                    const auto& frame = layerFrames[layer];
                    if (frame && (chart.bmson || layer == 0) && frame->width == width && frame->height == height)
                        { gDirectBgaFrame = {frame, frame->pixels.data()}; gDirectBgaVideo = nv12ViewOf(frame); }
                    if (!frame) {
                        if (BgaRaster::gpuSourceEnabled)
                            gDirectBgaSource = gBgaRaster.gpuSourceFrame(chart,visibleImages[layer],blackKey);
                        if (!gDirectBgaSource) gDirectBgaFrame = gBgaRaster.canvasFrame(chart,visibleImages[layer],blackKey,true);
                    }
                }
                break;
            }
            // Keep a fullscreen keyed still on a separate GPU surface over an opaque video.
            const auto& base = layerFrames[0];
            if (!gDirectBgaFrame && !gDirectBgaSource && base && base->width == width && base->height == height &&
                !missActive && !layerFrames[2] && !layerFrames[3] && visibleImages[3].empty() &&
                !visibleImages[2].empty() && !authoredColor[0] && !authoredColor[2] &&
                !chart.bitmapColors.contains(bms::assetId(chart,visibleImages[0])) &&
                !chart.bitmapColors.contains(bms::assetId(chart,visibleImages[2])) &&
                bms::valueAt(chart.bgaOpacity[0],gPlayhead,1)>=1 && bms::valueAt(chart.bgaOpacity[2],gPlayhead,1)>=1) {
                gDirectBgaOverlay=gBgaRaster.canvasFrame(chart,visibleImages[2],!chart.bmson,false);
                if (gDirectBgaOverlay) { gDirectBgaFrame={base,base->pixels.data()}; gDirectBgaVideo = nv12ViewOf(base); }
            }
            if (!foundLayer && !opaqueMiss && videoFrame && videoFrame->width == width && videoFrame->height == height)
                { gDirectBgaFrame = {videoFrame, videoFrame->pixels.data()}; gDirectBgaVideo = nv12ViewOf(videoFrame); }
        }
        if (!gDirectBgaFrame && !gDirectBgaSource) {
            const RECT cacheRect{ 0, 0, width, height };
            GdiFlush();
            std::fill_n(static_cast<uint32_t*>(gBgaBackplatePixels), static_cast<size_t>(width) * height,
                lr2Revision?0xff000000u:0xff0a0e15u);
            auto* pixels = static_cast<uint32_t*>(gBgaBackplatePixels);
            gBgaRaster.canvas(width, height);
            bool drewImage = false;
            if (gGdiPlusToken && bgaShownBrightness() > 0) {
                BMS_PERF_SCOPE(imageMs);
                if(!opaqueMiss && videoFrame) {
                    const auto& f=*videoFrame;const auto* rgb=f.cpuPixels();const int left=(width-f.width)/2;
                    for(int y=0;y<std::min(height,f.height);++y)for(int x=std::max(0,left);x<std::min(width,left+f.width);++x)
                        pixels[y*width+x]=rgb[y*f.width+x-left];
                    drewImage=true;
                }
                for(int layer:{0,2,3,1}) {
                    if((layer==1 && !missActive) || (opaqueMiss && layer!=1))continue;
                    const unsigned alpha=static_cast<unsigned>(std::clamp(bms::valueAt(chart.bgaOpacity[layer],gPlayhead,1),0.0,1.0)*255);
                    if(layerFrames[layer]) {
                        const auto& f=*layerFrames[layer];
                        const auto defined=chart.bitmapColors.find(bms::assetId(chart,visibleImages[layer]));
                        const bms::BgaColor blackKey{};
                        const auto* key=authoredColor[layer]?&colors[layer]:defined!=chart.bitmapColors.end()?&defined->second:
                            (!chart.bmson && layer!=0)?&blackKey:nullptr;
                        const unsigned effectiveAlpha=alpha*(authoredColor[layer]?colors[layer].alpha:255)/255*
                            (defined!=chart.bitmapColors.end()?defined->second.alpha:255)/255;
                        videoComposite::blend(f.cpuPixels(),f.width,f.height,pixels,width,height,(width-f.width)/2,effectiveAlpha,key);
                        drewImage=true;
                    } else drewImage|=gBgaRaster.draw(chart,visibleImages[layer],pixels,alpha,!chart.bmson && (layer==2 || layer==3),authoredColor[layer]?&colors[layer]:nullptr);
                }
                if(!switchFrame.id.empty())drewImage|=gBgaRaster.draw(chart,switchFrame.id,pixels,255,true,&switchFrame.color);
            }
            if (!hybrid && bgaShownBrightness() > 0 && (drewImage || bgaDarknessShown() > 0)) {
                BMS_PERF_SCOPE(shadeMs);
                if (bgaDarknessShown() > 0) BgaRaster::tint(pixels, width, height, cacheRect, 0xff000000u, static_cast<unsigned>(bgaDarknessShown() * 255 / 100));
            }
            if (!hybrid&&!customViewport) {
                BMS_PERF_SCOPE(tintMs);
                const RECT laneField{ fieldX, 0, fieldX + layout.totalWidth(), height };
                BgaRaster::tint(pixels, width, height, laneField, 0xff000000u, static_cast<unsigned>((100 - gLaneTransparency) * 255 / 100));
            }
        }
        gBgaBackplateFieldX = fieldX;
        gBgaBackplateLaneWidth = laneWidth;
        gBgaBackplateScratchWidth = layout.scratchWidth;
        gBgaBackplateDarkness = bgaDarknessShown();
        gBgaBackplateBrightness = bgaShownBrightness();
        gBgaBackplateVideoGeneration = videoGeneration;
        gBgaBackplateImages = visibleImages;
        gBgaBackplateTransparency = gLaneTransparency;
        gBgaBackplateTop = top;
        gBgaBackplateJudgeY = judgeY;
        gBgaBackplateMissState = missActive;
        gBgaBackplateDirty = false;
        ++backdropRevision;
        if (!gDirectBgaFrame || gDirectBgaFrame != previousFrame) ++backgroundGeneration;
    }
    }
    if(lr2Revision){*lr2Revision=backdropRevision;return;}
    // The setup rows are neither darkened nor shaded by the lanes.
    const int laneShade = output.isPracticePanel() ? 0 : 100 - gLaneTransparency;
    if (hybrid) {
        gCompositionPresenter.setBgaViewport(bgaViewport);
        const int cpuGearWidth = gearWidth > 0 ? gearWidth : layout.totalWidth();
        // Keep the fallback HUD pixels where the legacy gear or its icons can extend into a corner.
        // Four legacy icons, 52 units each with three 7-unit gaps, are centered on the gear.
        const int padding = std::max(0, (4 * bms::ui::scaled(52, gUiScale) +
            3 * bms::ui::scaled(7, gUiScale) - cpuGearWidth + 1) / 2);
        const bool leftHud = gShowResourceUsage || !chart.texts.empty() || fieldX < 420 + padding || gPaused;
        const bool rightHud = gShowResourceUsage || gPractice.enabled || gPaused ||
            fieldX + cpuGearWidth > outputWidth - 450 - padding;
        static std::vector<RECT> regions;
        hybridCpuRegions(regions,outputWidth,outputHeight,fieldX,cpuGearWidth,leftHud,rightHud);
        const bool banded = splitGearRegion(regions,fieldX,outputHeight,gGearBandCuts);
        if (gDirectBgaVideo || gDirectBgaSource) {
            static AsyncVideoBga::Regions needed;
            needed.clear();
            const bool partial = gDirectBgaSource || (gCompositionPresenter.videoActive() && !(customViewport && gDirectBgaOverlay));
            if (partial) {
                // Match the integer sampling below, including the last visible pixel.
                const int vw = bgaViewport.right - bgaViewport.left;
                const int vh = bgaViewport.bottom - bgaViewport.top;
                for (const auto& r : regions) {
                    if (!gDirectBgaOverlay && laneShade == 100 && r.left >= fieldX && r.right <= fieldX + cpuGearWidth) continue;
                    RECT visible{};
                    if (!IntersectRect(&visible, &r, &bgaViewport)) continue;
                    const auto sx = [&](LONG x) { return int((int64_t(x)-bgaViewport.left)*width/vw); };
                    const auto sy = [&](LONG y) { return int((int64_t(y)-bgaViewport.top)*height/vh); };
                    needed.push_back({sx(visible.left),sy(visible.top),sx(visible.right-1)+1,sy(visible.bottom-1)+1});
                }
            }
            if (gDirectBgaSource) {
                static uint64_t sampledRevision{};
                static AsyncVideoBga::Regions sampled;
                if (sampledRevision != backdropRevision || sampled != needed) {
                    GdiFlush();
                    BgaRaster::sampleRegions(*gDirectBgaSource,width,height,needed,static_cast<uint32_t*>(gBgaBackplatePixels));
                    sampled = needed;
                    sampledRevision = backdropRevision;
                }
            } else {
                const auto frame = std::static_pointer_cast<const AsyncVideoBga::Frame>(gDirectBgaVideo.fallbackOwner);
                gDirectBgaFrame = {frame, frame->cpuPixels(partial ? &needed : nullptr)};
            }
        }
        static uint64_t preparedRevision = 0;
        static std::array<int,7> preparedGeometry{};
        const std::array<int,7> geometry{width,height,fieldX,cpuGearWidth,leftHud,rightHud,customViewport};
        if (gDirectBgaOverlay && (preparedRevision != backdropRevision || geometry != preparedGeometry)) {
            preparedRevision = backdropRevision;
            preparedGeometry = geometry;
            // CPU-drawn HUD regions need the composited colors too. Prepare them
            // once per changed backdrop, then reuse them for subsequent HUD paints.
            GdiFlush();
            auto* prepared = static_cast<uint32_t*>(gBgaBackplatePixels);
            const RECT full{0,0,width,height};
            const std::span<const RECT> compositeRegions=customViewport?std::span(&full,1):std::span<const RECT>(regions);
            for (const RECT& rect : compositeRegions) {
                for (int y=rect.top;y<rect.bottom;++y) {
                    const size_t start=static_cast<size_t>(y)*width+rect.left;
                    std::copy_n(gDirectBgaFrame.get()+start, rect.right-rect.left, prepared+start);
                }
                videoComposite::over(gDirectBgaOverlay.get(),prepared,width,rect);
            }
        }
        const RECT lane{fieldX, 0, fieldX + cpuGearWidth, outputHeight};
        const int darkness = (output.usesChartBga() || output.isUniversalBga()) && output.visible(bgaShownBrightness()) ? bgaDarknessShown() : 0;
        const auto* gpuSource = gDirectBgaFrame ? gDirectBgaFrame.get() :
            static_cast<const uint32_t*>(gBgaBackplatePixels);
        const bool visibleBga = output.visible(bgaShownBrightness());
        gCompositionPresenter.hybridBackground(visibleBga && !frameprof::off(frameprof::Feature::Bga) ? gpuSource : nullptr, backgroundGeneration,
            darkness, lane, visibleBga ? laneShade : 0, regions, gDirectBgaFrame, gDirectBgaOverlay,
            gDirectBgaSource, gDirectBgaVideo, size);
        if (banded) {
            gGearBandStamp = CompositionPresenter::RegionStamp{static_cast<int64_t>(backdropRevision), darkness, laneShade,
                gGearStaticKey[0], gGearStaticKey[1], gGearStaticKey[2],
                bgaViewport.left, bgaViewport.top, bgaViewport.right, bgaViewport.bottom};
            gCompositionPresenter.setRegionStamp(0, *gGearBandStamp); // above the key beams: nothing else
        }
        BMS_PERF_SCOPE(bgaCopyMs);
        GdiFlush();
        auto* destination = static_cast<uint32_t*>(gBackBufferPixels);
        const auto* source = gDirectBgaOverlay ? static_cast<const uint32_t*>(gBgaBackplatePixels) : gpuSource;
        for (const auto& region : regions) {
            RECT overlap{};
            const bool intersects = IntersectRect(&overlap, &region, &lane) != FALSE;
            if (laneShade == 100 && intersects && EqualRect(&overlap, &region)) {
                for (int y = region.top; y < region.bottom; ++y)
                    std::fill_n(destination + static_cast<size_t>(y) * outputWidth + region.left, region.right - region.left, 0xff000000u);
                continue;
            }
            for (int y = region.top; y < region.bottom; ++y){
                if(!customViewport)std::copy_n(source+static_cast<size_t>(y)*width+region.left,region.right-region.left,destination+static_cast<size_t>(y)*width+region.left);
                else for(int x=region.left;x<region.right;++x){
                    const int sx=int((int64_t(x)-bgaViewport.left)*width/std::max(1L,bgaViewport.right-bgaViewport.left));
                    const int sy=int((int64_t(y)-bgaViewport.top)*height/std::max(1L,bgaViewport.bottom-bgaViewport.top));
                    destination[size_t(y)*outputWidth+x]=x>=bgaViewport.left&&x<bgaViewport.right&&y>=bgaViewport.top&&y<bgaViewport.bottom&&sx>=0&&sx<width&&sy>=0&&sy<height?source[size_t(sy)*width+sx]:0xff000000u;
                }
            }
            BgaRaster::tint(destination, outputWidth, outputHeight, region, 0xff000000u, static_cast<unsigned>(darkness * 255 / 100));
            if (intersects)
                BgaRaster::tint(destination, outputWidth, outputHeight, overlap, 0xff000000u, static_cast<unsigned>(laneShade * 255 / 100));
        }
        return;
    }
    { BMS_PERF_SCOPE(bgaCopyMs);
      if(customViewport){FillRect(dc,&client,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));SetStretchBltMode(dc,HALFTONE);StretchBlt(dc,bgaViewport.left,bgaViewport.top,bgaViewport.right-bgaViewport.left,bgaViewport.bottom-bgaViewport.top,gBgaBackplateDc,0,0,width,height,SRCCOPY);if(dc==gBackBufferDc&&gBackBufferPixels){GdiFlush();const RECT laneField{fieldX,0,fieldX+layout.totalWidth(),outputHeight};BgaRaster::tint(static_cast<uint32_t*>(gBackBufferPixels),outputWidth,outputHeight,laneField,0xff000000u,static_cast<unsigned>(laneShade*255/100));}}
      else BitBlt(dc,client.left,client.top,width,height,gBgaBackplateDc,0,0,SRCCOPY);
    }
}

struct BrowsePanelLayout {
    int width{}, genreY{}, titleY{}, titleHeight{}, composerY{}, bpmY{}, levelY{}, startY{}, startHeight{}, infoY{}, infoHeight{}, slotSize{}, slotTop{};
    explicit BrowsePanelLayout(int windowWidth, int windowHeight) {
        width = std::max(1, windowWidth - 24 - windowWidth / 3 - 44);
        constexpr int songInfoOffset = 24;
        genreY = 24 + songInfoOffset; titleY = 84 + songInfoOffset;
        titleHeight = std::clamp(windowHeight / 6, 144, 200);
        composerY = titleY + titleHeight + 12;
        bpmY = composerY + 60;
        levelY = bpmY + 64;
        // Two metadata lines (including Korean font fallback) need more than
        // the former single-row 60px area. Keep the shared clip/info layout below them.
        startY = levelY + 84; startHeight = 96;
        infoY = startY + startHeight;
        slotTop = std::max(windowHeight - 150, infoY + 16);
        infoHeight = std::clamp(slotTop - infoY - 8, 1, 48);
        slotSize = std::max(24, std::min({100, (width - 48) / 5, windowHeight / 8, windowHeight - 48 - slotTop}));
    }
    RECT slot(int index, int windowHeight) const {
        (void)windowHeight;
        const int left = 24 + index * (slotSize + 12);
        return {left, slotTop, left + slotSize, slotTop + slotSize};
    }
};

bool adjustBrowseShortcut(int x, int y, bool increase) {
    if (gPlaying || gShowingResult || gLoading || gSettingsWindow) return false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (gLr2SelectActive) return false; // The LR2 select scene owns the screen; no .semaskin shortcut slots.
#endif
    const BrowsePanelLayout panel(gWindowWidth, gWindowHeight);
    const POINT point{x, y};
#ifdef BMS_ENABLE_SKIN_BINDINGS
    const bool skinned=skinOwnsHud();
    const int skinSlot=skinned?selectSkinShortcutAt(x,y):-1;
#endif
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gSongInfoVisible){gSongInfoVisible=false;ShowWindow(gList,SW_SHOWNA);InvalidateRect(gWindow,nullptr,FALSE);return true;}
    if(skinSlot==3){openSettings();return true;}
    if(skinSlot==4){try{
        const int i=selectedIndex();if(i<0||i>=int(gCharts.size()))return true;
        auto chart=gCharts[i];if(chart.catalogOnly)chart=bms::BmsParser().parse(chart.path).chart;
        size_t normal=0,holds=0;for(const auto& n:chart.notes)(n.longNote()?holds:normal)++;
        using namespace soluthm::skin;gSongInformationData.beginFrame(ScreenKind::SongInformation);
        gSongInformationData.setWide(BindingId::SongTitle,chart.title);gSongInformationData.setWide(BindingId::SongArtist,chart.artist);gSongInformationData.setWide(BindingId::SongGenre,chart.genre);gSongInformationData.setWide(BindingId::ChartLevelText,chart.playLevel);
        gSongInformationData.set(BindingId::SongBpm,chart.initialBpm);gSongInformationData.set(BindingId::InfoNormalNotes,std::int64_t(normal));gSongInformationData.set(BindingId::InfoLongNotes,std::int64_t(holds));gSongInformationData.set(BindingId::InfoDuration,chart.durationSeconds);gSongInformationData.endFrame();
        gSongInfoText=chart.title+L"\n\n"+chart.artist+L"\n"+chart.genre+L"\nBPM  "+number(chart.initialBpm,1)+L"\n"+bms::BmsParser::modeLabel(chart.mode)+L"   LEVEL "+chart.playLevel+uiFormat(L"\n일반 노트  {0}   롱노트  {1}\n채보 길이  {2}초\n\nEsc 또는 클릭으로 닫기",normal,holds,number(chart.durationSeconds,1));
        restartSongInformationEntrance();gSongInfoVisible=true;ShowWindow(gList,SW_SHOWNA);InvalidateRect(gWindow,nullptr,FALSE);
        historyRequestChartText(size_t(i));return true;
    }catch(...){setStatus(L"곡 정보를 읽을 수 없습니다. 파일 경로와 채보를 확인하세요.");return true;}}
#endif
    for (int slot = 0; slot < 3; ++slot) {
        const RECT bounds = panel.slot(slot, gWindowHeight);
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if(skinned?skinSlot!=slot:!PtInRect(&bounds,point))continue;
#else
        if (!PtInRect(&bounds, point)) continue;
#endif
        const int step = increase ? 1 : -1;
        if (slot == 0) gNoteSpeed = std::clamp(gNoteSpeed + step * 0.25, 0.5, 10.0);
        else if (slot == 1) return false;
        else {
            constexpr std::array modes{GrooveGaugeMode::AssistEasy, GrooveGaugeMode::Easy, GrooveGaugeMode::Normal, GrooveGaugeMode::Hard,
                GrooveGaugeMode::ExHard, GrooveGaugeMode::Hazard, GrooveGaugeMode::Death, GrooveGaugeMode::GAttack, GrooveGaugeMode::PAttack}; // easiest to hardest
            const int current = static_cast<int>(std::find(modes.begin(), modes.end(), gGrooveGaugeMode) - modes.begin());
            gGrooveGaugeMode = modes[static_cast<size_t>(std::clamp(current + step, 0, static_cast<int>(modes.size()) - 1))];
        }
        saveDisplaySettings();
        gAudio.triggerEffect(L"click");
        SetFocus(gWindow);
        InvalidateRect(gWindow, nullptr, FALSE);
        return true;
    }
    return false;
}

std::wstring browseRecordSummary(const PlayRecord* record) {
    if(!record)return L"NO RECORD";
    return L"BEST  " + std::to_wstring(record->bestAccuracyScore) + L"   RANK  " +
        std::wstring(ResultScore::rankForScore(record->bestAccuracyScore)) +
        (record->cleared?L"   CLEAR":L"   FAILED") + L"\nMAX COMBO  " + std::to_wstring(record->maxCombo);
}
std::wstring groupedRecordScore(int score) {
    const auto digits=std::to_wstring(std::clamp(score,0,1'000'000));
    std::wstring result;result.reserve(digits.size()+digits.size()/3);
    for(size_t i=0;i<digits.size();++i){if(i&&(digits.size()-i)%3==0)result.push_back(L',');result.push_back(digits[i]);}
    return result;
}
void drawBrowsePlayRecord(HDC dc, const PlayRecord* record, const BrowsePanelLayout& panel) {
    const auto text=browseRecordSummary(record);
    RECT bounds{24,panel.startY,24+panel.width,panel.infoY};
    const int saved=SaveDC(dc);
    SelectObject(dc,gSmallFont?gSmallFont:gFont);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(226,232,240));
    DrawTextW(dc,text.c_str(),-1,&bounds,DT_LEFT|DT_WORDBREAK|DT_NOPREFIX);
    if(saved)RestoreDC(dc,saved);
}

void drawBrowseBackground(HDC dc, const RECT* sourceRegion = nullptr) {
    RECT client{}; GetClientRect(gWindow, &client);
    const RECT source = sourceRegion ? *sourceRegion : client;
    const RECT destination{0, 0, source.right - source.left, source.bottom - source.top};
    fillRect(dc, destination, RGB(64, 64, 64));
    const int selected = selectedIndex();
    const auto* selectedChart = selected >= 0 && selected < static_cast<int>(gCharts.size()) ? &gCharts[static_cast<size_t>(selected)] : nullptr;
    double backgroundTime = std::chrono::duration<double>(std::chrono::steady_clock::now() - gBrowseSelectedAt).count();
    if (selectedChart) {
        const double start = selectedChart->previewStartSeconds < selectedChart->durationSeconds ? selectedChart->previewStartSeconds : 0;
        const double length = std::max(1.0, std::min(selectedChart->previewDurationSeconds, selectedChart->durationSeconds - start));
        backgroundTime = start + std::fmod(std::max(0.0, backgroundTime), length);
    }
    backgroundTime = gSongPreview.chartTime(backgroundTime);
    const bool bgaPending=gBrowseBackgroundMode==1&&std::chrono::steady_clock::now()-gBrowseSelectedAt<std::chrono::milliseconds(500);
    const auto& background = gBrowseBackdrop.render(selectedChart, bgaPending?0:gBrowseBackgroundMode,
        gCustomBackgroundName.empty() ? std::filesystem::path{} : executableFolder() / L"Assets" / gCustomBackgroundName,
        gBackgroundBlur, gBackgroundOpacity, client.right, client.bottom, backgroundTime);
    if (!background.empty()) {
        if (!sourceRegion && dc == gBackBufferDc && gBackBufferPixels && gBackBufferWidth == client.right && gBackBufferHeight == client.bottom) {
            GdiFlush(); std::copy(background.begin(), background.end(), static_cast<uint32_t*>(gBackBufferPixels));
        } else if (gGdiPlusToken) {
            Gdiplus::Bitmap bitmap(client.right, client.bottom, client.right * 4, PixelFormat32bppARGB,
                reinterpret_cast<BYTE*>(const_cast<uint32_t*>(background.data())));
            Gdiplus::Graphics graphics(dc);
            graphics.DrawImage(&bitmap, Gdiplus::Rect(0, 0, destination.right, destination.bottom),
                source.left, source.top, destination.right, destination.bottom, Gdiplus::UnitPixel);
        }
    }
}

void drawStartupSplash(HDC dc) {
    const RECT client{0, 0, gWindowWidth, gWindowHeight};
    fillRect(dc, client, RGB(0, 0, 0));
    if (gStartupSplashImage&& gStartupSplashImage->GetLastStatus() == Gdiplus::Ok) {
        const double scale = std::min(static_cast<double>(gWindowWidth) / gStartupSplashImage->GetWidth(),
            static_cast<double>(gWindowHeight) / gStartupSplashImage->GetHeight());
        const int width = static_cast<int>(gStartupSplashImage->GetWidth() * scale);
        const int height = static_cast<int>(gStartupSplashImage->GetHeight() * scale);
        Gdiplus::Graphics graphics(dc);
        graphics.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        graphics.DrawImage(gStartupSplashImage.get(), (gWindowWidth - width) / 2, (gWindowHeight - height) / 2, width, height);
    } else {
        RECT title{24, gWindowHeight / 3, gWindowWidth - 24, gWindowHeight / 2};
        drawTextBody(dc, L"BMS PLAYER", title, gBrowseTitleFont ? gBrowseTitleFont : gFont, RGB(230, 245, 255));
    }
    const int barWidth = std::min(600, gWindowWidth - 96);
    const int left = (gWindowWidth - barWidth) / 2, top = gWindowHeight - 92;
    fillRect(dc, RECT{left, top, left + barWidth, top + 4}, RGB(38, 38, 38));
    fillRect(dc, RECT{left, top, left + barWidth * std::clamp(gStartupProgress, 0, 100) / 100, top + 4}, RGB(235, 235, 235));
}

COLORREF songDifficultyColor(const bms::Chart& chart);

void drawBrowseDifficultyCarousel(HDC dc, const BrowsePanelLayout& panel, const bms::ui::SongGroup* group,
    const bms::Chart& selectedChart) {
    const size_t count = group && !group->chartIndices.empty() ? group->chartIndices.size() : 1;
    const auto now = std::chrono::steady_clock::now();
    const double position = std::clamp(gBrowseDifficultyCarousel.position(now), 0.0,
        static_cast<double>(count > 0 ? count - 1 : 0));
    constexpr float baseFontSize = 32.0f;
    constexpr float itemGap = 24.0f;
    const float centerX = 24.0f + panel.width / 2.0f;
    const float centerY = (panel.levelY + panel.startY) / 2.0f;

    const int saved = SaveDC(dc);
    IntersectClipRect(dc, 24, panel.levelY, 24 + panel.width, panel.startY);
    Gdiplus::Graphics graphics(dc);
    graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    Gdiplus::StringFormat format;
    format.SetAlignment(Gdiplus::StringAlignmentCenter);
    format.SetLineAlignment(Gdiplus::StringAlignmentCenter);
    Gdiplus::StringFormat measureFormat;
    Gdiplus::FontFamily family(L"Segoe UI");

    struct CarouselItem {
        const bms::Chart* chart{};
        std::wstring level;
        float emphasis{}, fontSize{}, width{};
    };
    std::vector<CarouselItem> items(count);
    std::vector<float> centers(count);
    for (size_t index = 0; index < count; ++index) {
        const bms::Chart* chart = &selectedChart;
        if (group && !group->chartIndices.empty()) {
            const size_t chartIndex = group->chartIndices[index];
            if (chartIndex >= gCharts.size()) chart = &selectedChart;
            else chart = &gCharts[chartIndex];
        }
        auto& item = items[index];
        item.chart = chart;
        item.level = chart->playLevel.empty() ? L"--" : chart->playLevel;
        item.emphasis = static_cast<float>(std::clamp(1.0 - std::abs(static_cast<double>(index) - position), 0.0, 1.0));
        item.fontSize = baseFontSize * (1.0f + 0.5f * item.emphasis);
        Gdiplus::Font font(&family, item.fontSize, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::RectF measured{};
        graphics.MeasureString(item.level.c_str(), static_cast<INT>(item.level.size()), &font,
            Gdiplus::PointF(0.0f, 0.0f), &measureFormat, &measured);
        item.width = std::max(1.0f, measured.Width);
        if (index == 0) centers[index] = 0.0f;
        else centers[index] = centers[index - 1] + (items[index - 1].width + item.width) / 2.0f + itemGap;
    }

    const size_t leftIndex = static_cast<size_t>(std::floor(position));
    const size_t rightIndex = std::min(leftIndex + 1, count - 1);
    const float fraction = static_cast<float>(position - leftIndex);
    const float selectedCoordinate = centers[leftIndex] + (centers[rightIndex] - centers[leftIndex]) * fraction;
    for (size_t index = 0; index < count; ++index) {
        const auto& item = items[index];
        const float x = centerX + centers[index] - selectedCoordinate;
        if (x + item.width / 2.0f < 24.0f || x - item.width / 2.0f > 24.0f + panel.width) continue;
        const int alpha = static_cast<int>(std::lround(153.0 + 102.0 * item.emphasis));
        const COLORREF accent = songDifficultyColor(*item.chart);
        const auto blend = [emphasis = item.emphasis](int plain, int highlighted) {
            return static_cast<int>(std::lround(plain + (highlighted - plain) * emphasis));
        };
        const Gdiplus::Color color(static_cast<BYTE>(alpha), static_cast<BYTE>(blend(204, GetRValue(accent))),
            static_cast<BYTE>(blend(216, GetGValue(accent))), static_cast<BYTE>(blend(230, GetBValue(accent))));
        Gdiplus::SolidBrush brush(color);
        Gdiplus::Font font(&family, item.fontSize, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        const float textHeight = item.fontSize * 1.8f;
        const Gdiplus::RectF bounds(x - item.width / 2.0f - 3.0f, centerY - textHeight / 2.0f,
            item.width + 6.0f, textHeight);
        graphics.DrawString(item.level.c_str(), static_cast<INT>(item.level.size()), &font, bounds, &format, &brush);
    }
    if (saved) RestoreDC(dc, saved);
}

#ifdef BMS_ENABLE_SKIN_BINDINGS
#include "SkinApplicationHost.inl"
#endif
std::wstring displayPlayerName(); // PlayerSettings.inl: what skins show as the player (string 2)
std::wstring gDisplayPlayerName;
bool gDisplayPlayerNameStale = true; // set when the name or the saved IR account changes
#include "SongIntroHost.inl"
// retryKey: 5 or 7 when that key asked. It counts only if this press really leaves (on an LR2 result the
// first key may only show the score update).
void requestResultExit(bool clickSound=false,int retryKey=0) {
    if(!gShowingResult||gResultFade.active())return;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gLr2ResultScene) {
        const auto now=std::chrono::steady_clock::now();
        if(gLr2ResultExitStart!=std::chrono::steady_clock::time_point{}) { // already fading out
            if(retryKey)gResultRetryKey=retryKey;
            return;
        }
        if(gLr2ResultStart==std::chrono::steady_clock::time_point{})return;
        // The first key shows the score update (timer 152) early; once it has been up long enough a key leaves.
        using soluthm::skin::lr2::ResultKey;
        const double elapsed=std::chrono::duration<double,std::milli>(now-gLr2ResultStart).count();
        switch(soluthm::skin::lr2::resultKey(gLr2ResultScene->resultInput(),elapsed,gLr2ResultKeyAt)) {
            case ResultKey::ShowUpdate:
                if(clickSound)gAudio.triggerEffect(L"click");
                gLr2ResultKeyAt=elapsed;
                InvalidateRect(gWindow,nullptr,FALSE);
                break;
            case ResultKey::Leave:
                if(clickSound)gAudio.triggerEffect(L"click");
                if(retryKey)gResultRetryKey=retryKey;
                beginLr2ResultExit(now);
                break;
            case ResultKey::Ignored: break;
        }
        return;
    }
#endif
    if(clickSound)gAudio.triggerEffect(L"click");
    if(retryKey)gResultRetryKey=retryKey;
    leaveResult();
}
void leaveResult() {
    if(gResultRetryKey&&SetTimer(gWindow,ID_RESULT_LEAVE,resultRetryHoldMs,nullptr))return;
    finishResultExit();
}
#ifdef BMS_ENABLE_SKIN_BINDINGS
#include "Lr2SelectHost.inl"
#endif
#include "InternetRankingHost.inl"
#include "PlayBgaViewport.inl"

#include "ScreenRender.inl"

#include "GameplayRender.inl"

#include "PlayPreviewRender.inl"

void ensureSettingsPreviewBuffer(HDC referenceDc, int width, int height) {
    if (!gSettingsPreviewDc) gSettingsPreviewDc = CreateCompatibleDC(referenceDc);
    if (!gSettingsPreviewDc || width <= 0 || height <= 0) return;
    if (gSettingsPreviewBitmap && width == gSettingsPreviewWidth && height == gSettingsPreviewHeight) return;
    if (gSettingsPreviewBitmap) {
        SelectObject(gSettingsPreviewDc, gSettingsPreviewOriginalBitmap);
        DeleteObject(gSettingsPreviewBitmap);
        gSettingsPreviewBitmap = nullptr;
        gSettingsPreviewPixels = nullptr;
    }
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    gSettingsPreviewBitmap = CreateDIBSection(referenceDc, &info, DIB_RGB_COLORS, &gSettingsPreviewPixels, nullptr, 0);
    if (!gSettingsPreviewBitmap) return;
    gSettingsPreviewOriginalBitmap = SelectObject(gSettingsPreviewDc, gSettingsPreviewBitmap);
    gSettingsPreviewWidth = width;
    gSettingsPreviewHeight = height;
}

void drawSettingsGameplayPreview(HDC dc, uint32_t* pixels, int width, int height) {
    fillRect(dc, {0, 0, width, height}, RGB(0, 0, 0));

    const int laneWidth = LaneLayout::defaultKeyWidth;
    const int scratchWidth = LaneLayout::defaultScratchWidth;
    const LaneLayout gear{0, laneWidth, scratchWidth};
    const int gearWidth = gear.totalWidth();
    const int edgeInset = std::min(64, std::max(0, (width - gearWidth) / 2));
    const int available = std::max(0, width - gearWidth);
    const int fieldX = gGearPosition == 0 ? edgeInset :
        gGearPosition == 2 ? std::max(edgeInset, available - edgeInset) : available / 2;
    const LaneLayout layout{fieldX, laneWidth, scratchWidth};
    const int judgeY = judgementLineY(height);

    for (size_t i = 0; i < gLaneSeparators.size(); ++i) {
        if (!gLaneSeparators[i]) continue;
        const int x = layout.left(static_cast<int>(i + 1));
        drawLaneSeparator(dc,{x,0,x+1,height},judgeY);
    }
    if (gLaneCoverPercent > 0) {
        const int coverBottom = judgeY * gLaneCoverPercent / 100;
        fillRect(dc, {fieldX, 0, fieldX + gearWidth, coverBottom}, RGB(12, 12, 12));
    }
    fillRect(dc, {fieldX, judgeY, fieldX + gearWidth, judgeY + 3}, RGB(248, 250, 252));

    if (pixels) {
        GdiFlush();
        const std::array<bool, 8> idleKeys{};
        KeyDeck::draw(pixels, width, height,
            fieldX, laneWidth, judgeY, idleKeys, 0.0, scratchWidth);
        GdiFlush();
    } else {
        const int panelTop = judgeY + 4;
        RECT deck{fieldX, panelTop, fieldX + gearWidth, std::min(height, panelTop + 108)};
        fillRect(dc, deck, RGB(0, 0, 0));
        for (int lane = 1; lane < 8; ++lane) {
            const int inset = lane % 2 == 1 ? 4 : 7;
            RECT key{layout.left(lane) + inset, panelTop + 7,
                layout.right(lane) - inset, std::min(height, panelTop + 70)};
            fillRect(dc, key, lane % 2 == 1 ? RGB(238, 238, 238) : RGB(42, 42, 42));
            frameRect(dc, key, lane % 2 == 1 ? RGB(120, 120, 120) : RGB(8, 8, 8));
        }
        const int centerX = fieldX + scratchWidth / 2;
        const int centerY = panelTop + 42;
        HBRUSH rim = CreateSolidBrush(RGB(160, 169, 181));
        HBRUSH disc = CreateSolidBrush(RGB(23, 28, 37));
        HGDIOBJ oldBrush = SelectObject(dc, rim);
        Ellipse(dc, centerX - 44, centerY - 44, centerX + 44, centerY + 44);
        SelectObject(dc, disc);
        Ellipse(dc, centerX - 37, centerY - 37, centerX + 37, centerY + 37);
        SelectObject(dc, oldBrush);
        DeleteObject(rim); DeleteObject(disc);
    }

    RECT judgement{fieldX, PLAYFIELD_TOP + 120 + gJudgementTextYOffset,
        fieldX + gearWidth - 2, PLAYFIELD_TOP + 220 + gJudgementTextYOffset};
    drawAnimatedCenteredText(dc, L"GREAT 123", judgement, gJudgementFont ? gJudgementFont : gFont,
        RGB(255, 214, 20), 1.0, true);
}

void showSettingsPreviewOverlay() {
    if (!gWindow || !gSettingsWindow || !gSettingsPreviewOverlay) return;
    DpiContextScope gameDpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);   // overlay matches the game window in true pixels
    RECT client{};
    GetClientRect(gWindow, &client);
    POINT origin{};
    ClientToScreen(gWindow, &origin);
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    if (width <= 0 || height <= 0) return;
    SetWindowPos(gSettingsPreviewOverlay, HWND_TOPMOST, origin.x, origin.y, width, height,
        SWP_NOACTIVATE | SWP_SHOWWINDOW);
    gSettingsPreviewShowing = true;
    InvalidateRect(gSettingsPreviewOverlay, nullptr, FALSE);
    ShowWindow(gSettingsPreviewOverlay, SW_SHOWNOACTIVATE);
    UpdateWindow(gSettingsPreviewOverlay);
}

void hideSettingsPreviewOverlay() {
    if (!gSettingsPreviewShowing) return;
    gSettingsPreviewShowing = false;
    if (gSettingsPreviewOverlay) ShowWindow(gSettingsPreviewOverlay, SW_HIDE);
}

void releaseSettingsPreviewResources() {
    hideSettingsPreviewOverlay();
    if(gSettingsPreviewOverlay) DestroyWindow(gSettingsPreviewOverlay);
    gSettingsPreviewOverlay=nullptr;
    if(gSettingsPreviewDc && gSettingsPreviewOriginalBitmap) SelectObject(gSettingsPreviewDc,gSettingsPreviewOriginalBitmap);
    if(gSettingsPreviewBitmap) DeleteObject(gSettingsPreviewBitmap);
    if(gSettingsPreviewDc) DeleteDC(gSettingsPreviewDc);
    gSettingsPreviewDc=nullptr;gSettingsPreviewBitmap=nullptr;gSettingsPreviewOriginalBitmap=nullptr;
    gSettingsPreviewPixels=nullptr;gSettingsPreviewWidth=gSettingsPreviewHeight=0;
}

LRESULT CALLBACK settingsPreviewOverlayProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(window, &ps);
        RECT client{};
        GetClientRect(window, &client);
        const int width = client.right - client.left;
        const int height = client.bottom - client.top;
        ensureSettingsPreviewBuffer(dc, width, height);
        if (gSettingsPreviewDc && gSettingsPreviewBitmap && gSettingsPreviewPixels) {
            drawSettingsGameplayPreview(gSettingsPreviewDc, static_cast<uint32_t*>(gSettingsPreviewPixels), width, height);
            GdiFlush();
            BitBlt(dc, 0, 0, width, height, gSettingsPreviewDc, 0, 0, SRCCOPY);
        } else {
            drawSettingsGameplayPreview(dc, nullptr, width, height);
        }
        EndPaint(window, &ps);
        return 0;
    }
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

LRESULT CALLBACK settingsPreviewTrackbarSubclass(HWND control, UINT message, WPARAM wParam, LPARAM lParam,
    UINT_PTR id, DWORD_PTR ownerData) {
    if (message == WM_LBUTTONDOWN) {
        const LRESULT result = DefSubclassProc(control, message, wParam, lParam);
        if (GetCapture() == control) showSettingsPreviewOverlay();
        return result;
    }
    if (message == WM_MOUSEMOVE && (wParam & MK_LBUTTON) && gSettingsPreviewShowing) {
        const LRESULT result = DefSubclassProc(control, message, wParam, lParam);
        InvalidateRect(gSettingsPreviewOverlay, nullptr, FALSE);
        UpdateWindow(gSettingsPreviewOverlay);
        return result;
    }
    if (message == WM_LBUTTONUP) {
        const LRESULT result = DefSubclassProc(control, message, wParam, lParam);
        hideSettingsPreviewOverlay();
        return result;
    }
    if (message == WM_CAPTURECHANGED || message == WM_CANCELMODE) hideSettingsPreviewOverlay();
    if (message == WM_NCDESTROY) RemoveWindowSubclass(control, settingsPreviewTrackbarSubclass, id);
    (void)lParam;
    (void)ownerData;
    return DefSubclassProc(control, message, wParam, lParam);
}

// Drawing fonts are authored at FHD sizes and recreated when the window scale changes.
void createScaledFonts() {
    for (HFONT* font : {&gPracticeHudFont, &gPlayNoteFont, &gListSelectedFont, &gListLevelFont, &gListSelectedLevelFont, &gBrowseTitleFont, &gBrowseSongTitleFont,
        &gBrowseSongInfoFont, &gBrowseRankFont, &gBrowseLevelFont, &gBrowseMetadataFont, &gHudBoldFont, &gGaugeModeFont, &gComboFont, &gJudgementFont,
        &gResultRankFont, &gResultScoreFont, &gResultTitleFont, &gResultDetailsFont, &gPlayFont, &gPlaySmallFont, &gResultNextFont, &gListFont}) if (*font) { DeleteObject(*font); *font = nullptr; }
    gListFont = CreateFontW(-ui(25), 0, 0, 0, FW_MEDIUM, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    // Raster caches are keyed by HFONT handle, and GDI may reuse a deleted handle value.
    gTextRaster.clear(); gHudTextRaster.clear(); gHudMaskRaster.clear(); gResourceTextRaster.clear();
    gPlayFont = CreateFontW(-ui(20), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gResultNextFont = CreateFontW(-ui(22), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gPlaySmallFont = CreateFontW(-ui(15), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gPlayNoteFont = CreateFontW(-std::max(10, ui(12)), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gPracticeHudFont = CreateFontW(-ui(18), 0, 0, 0, FW_LIGHT, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gListSelectedFont = CreateFontW(-ui(28), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gListLevelFont = CreateFontW(-ui(25), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gListSelectedLevelFont = CreateFontW(-ui(28), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gBrowseTitleFont = CreateFontW(-ui(80), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gBrowseSongTitleFont = CreateFontW(-ui(120), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gBrowseSongInfoFont = CreateFontW(-ui(48), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gBrowseRankFont = CreateFontW(-ui(64), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    gBrowseLevelFont = CreateFontW(-ui(28), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gBrowseMetadataFont = CreateFontW(-ui(30), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gHudBoldFont = CreateFontW(-ui(16), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gGaugeModeFont = CreateFontW(-ui(13),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,L"Segoe UI");
    const bool hudFontLoaded = gEmbeddedHudFont.load();
    const auto hudFace = hudFontLoaded ? L"Michroma" : L"Segoe UI";
    gComboFont = CreateFontW(-ui(64), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, hudFace);
    gJudgementFont = CreateFontW(-ui(80), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, hudFace);
    gResultRankFont = CreateFontW(-ui(112), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gResultScoreFont = CreateFontW(-ui(52), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gResultTitleFont = CreateFontW(-ui(34), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    gResultDetailsFont = CreateFontW(-ui(20), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
}
double gFontScale = 0;
// Recomputes the design scale from the client size; recreates scaled resources when it changed.
void refreshUiScale() {
    gUiScale = bms::ui::viewport(gWindowWidth, gWindowHeight).scale;
    gTimingHintScale = gUiScale;
    gNoteHeight = ui(kFixedNoteHeight);
    if (gFontScale > 0 && std::abs(gFontScale - gUiScale) < 0.005) return;
    gFontScale = gUiScale;
    createScaledFonts();
    // Main-window controls (all children of the true-pixel game window) follow the scale.
    if (gResultNext) SendMessageW(gResultNext, WM_SETFONT, reinterpret_cast<WPARAM>(gResultNextFont), TRUE);
    if (gList) {
        SendMessageW(gList, WM_SETFONT, reinterpret_cast<WPARAM>(gListFont), TRUE);
        // ListView rows take the image height; the song list (and its RmlUi rows) scale with it.
        if (HIMAGELIST rows = ImageList_Create(1, ui(songListFallbackRowHeight), ILC_COLOR32, 1, 1)) {
            ListView_SetImageList(gList, rows, LVSIL_SMALL);
            if (gSongRowImages) ImageList_Destroy(gSongRowImages);
            gSongRowImages = rows;
        }
    }
}

void layoutControls() {
    if (!gList) return;
    RECT client{};
    if (GetClientRect(gWindow, &client) && client.right > 0 && client.bottom > 0) {
        gWindowWidth = client.right;
        gWindowHeight = client.bottom;
    }
    refreshUiScale();
    const int margin = 24;
    const int top = 104;
    const int totalWidth = gWindowWidth - 2 * margin;
    const int listWidth = gWindowWidth / 3;
    const int rightX = gWindowWidth - listWidth;
    const int leftWidth = rightX - margin - 20;
    const BrowsePanelLayout panel(gWindowWidth, gWindowHeight);
    MoveWindow(gFolder, rightX, gWindowHeight - 46, std::max(1, listWidth - margin), 22, TRUE);
    MoveWindow(gList, rightX, top, listWidth, gWindowHeight - top - 116, TRUE);
    MoveWindow(gInfo, margin, panel.infoY, leftWidth, panel.infoHeight, TRUE);
    MoveWindow(gHiddenSongs, rightX, gWindowHeight - 98, listWidth, 38, TRUE);
    if (gResultNext) MoveWindow(gResultNext, std::max(12, gWindowWidth - ui(196)), std::max(12, gWindowHeight - ui(82)), ui(164), ui(52), TRUE);
    MoveWindow(gStatus, margin, gWindowHeight - 46, totalWidth, 22, TRUE);
    // Reserve the list view's vertical scrollbar width. If the columns reach
    // past the client area, ListView can horizontally auto-scroll on selection,
    // which makes the custom-drawn row bars appear to wobble sideways.
    const int usable = std::max(1, listWidth - GetSystemMetrics(SM_CXVSCROLL) - 4);
    const int levelWidth = std::min(78, std::max(64, usable / 7));
    ListView_SetColumnWidth(gList, 0, levelWidth);
    ListView_SetColumnWidth(gList, 1, usable - levelWidth);
}

void ensureBackBuffer(HDC referenceDc, int width, int height) {
    if (!gBackBufferDc) gBackBufferDc = CreateCompatibleDC(referenceDc);
    if (!gBackBufferDc || width <= 0 || height <= 0) return;
    if (gBackBufferBitmap && width == gBackBufferWidth && height == gBackBufferHeight) return;
    if (gBackBufferBitmap) {
        SelectObject(gBackBufferDc, gBackBufferOriginalBitmap);
        DeleteObject(gBackBufferBitmap);
        gBackBufferBitmap = nullptr;
        gBackBufferPixels = nullptr;
    }
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height; // Top-down rows make the note rasterizer's coordinates match Win32.
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    gBackBufferBitmap = CreateDIBSection(referenceDc, &info, DIB_RGB_COLORS, &gBackBufferPixels, nullptr, 0);
    if (!gBackBufferBitmap) return;
    gBackBufferOriginalBitmap = SelectObject(gBackBufferDc, gBackBufferBitmap);
    gBackBufferWidth = width;
    gBackBufferHeight = height;
}

void restoreFullscreenDisplay() {
    if (!gFullscreenDevice.empty()) {
        ChangeDisplaySettingsExW(gFullscreenDevice.c_str(), nullptr, nullptr, 0, nullptr);
        gFullscreenDevice.clear();
    }
}

bool getMonitorDisplayInfo(HWND window, MONITORINFOEXW& monitor) {
    monitor = {};
    monitor.cbSize = sizeof(monitor);
    if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &monitor)) return false;
    if (gMonitorDevice != monitor.szDevice || gFullscreenDevice != monitor.szDevice || gMonitorWidth <= 0 || gMonitorHeight <= 0) {
        DEVMODEW current{};
        current.dmSize = sizeof(current);
        if (EnumDisplaySettingsW(monitor.szDevice, ENUM_CURRENT_SETTINGS, &current)) {
            gMonitorDevice = monitor.szDevice;
            gMonitorWidth = static_cast<int>(current.dmPelsWidth);
            gMonitorHeight = static_cast<int>(current.dmPelsHeight);
        }
    }
    if (gMonitorWidth <= 0 || gMonitorHeight <= 0) {
        gMonitorWidth = monitor.rcMonitor.right - monitor.rcMonitor.left;
        gMonitorHeight = monitor.rcMonitor.bottom - monitor.rcMonitor.top;
    }
    return true;
}

std::vector<DisplayResolution> availableResolutions(HWND window) {
    std::vector<DisplayResolution> result;
    MONITORINFOEXW monitor{};
    if (!getMonitorDisplayInfo(window, monitor)) return result;
    std::set<std::pair<int, int>> supported;
    DEVMODEW mode{};
    for (DWORD index = 0; index < 512; ++index) {
        mode = {};
        mode.dmSize = sizeof(mode);
        if (!EnumDisplaySettingsW(monitor.szDevice, index, &mode)) break;
        const int width = static_cast<int>(mode.dmPelsWidth), height = static_cast<int>(mode.dmPelsHeight);
        if (width > 0 && height > 0) supported.emplace(width, height);
    }
    const std::array<DisplayResolution, 13> presets{{
        {1024, 768}, {1280, 720}, {1280, 800}, {1280, 1024}, {1366, 768},
        {1440, 900}, {1600, 900}, {1680, 1050}, {1920, 1080}, {1920, 1200},
        {2560, 1440}, {3440, 1440}, {3840, 2160}
    }};
    for (const auto& preset : presets) {
        if (preset.width <= gMonitorWidth && preset.height <= gMonitorHeight && supported.contains({preset.width, preset.height}))
            result.push_back(preset);
    }
    const std::pair<int, int> native{gMonitorWidth, gMonitorHeight};
    if (std::find_if(result.begin(), result.end(), [&](const auto& item) { return item.width == native.first && item.height == native.second; }) == result.end())
        result.push_back({native.first, native.second});
    if (gResolutionConfigured && gResolutionWidth > 0 && gResolutionHeight > 0 &&
        gResolutionWidth <= gMonitorWidth && gResolutionHeight <= gMonitorHeight && supported.contains({gResolutionWidth, gResolutionHeight}) &&
        std::find_if(result.begin(), result.end(), [&](const auto& item) { return item.width == gResolutionWidth && item.height == gResolutionHeight; }) == result.end())
        result.push_back({gResolutionWidth, gResolutionHeight});
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) {
        const long long areaA = static_cast<long long>(a.width) * a.height;
        const long long areaB = static_cast<long long>(b.width) * b.height;
        return areaA == areaB ? a.width < b.width : areaA < areaB;
    });
    return result;
}

bool findDisplayMode(const wchar_t* device, int width, int height, DEVMODEW& selected) {
    bool found = false;
    for (DWORD index = 0; index < 512; ++index) {
        DEVMODEW candidate{};
        candidate.dmSize = sizeof(candidate);
        if (!EnumDisplaySettingsW(device, index, &candidate)) break;
        if (static_cast<int>(candidate.dmPelsWidth) != width || static_cast<int>(candidate.dmPelsHeight) != height) continue;
        if (!found || candidate.dmDisplayFrequency > selected.dmDisplayFrequency) {
            selected = candidate;
            found = true;
        }
    }
    return found;
}

void applyScreenMode(bool forceResolution = false) {
    if (!gWindow || (!forceResolution && gScreenMode == gAppliedScreenMode)) return;
    if (gAppliedScreenMode == 0) GetWindowPlacement(gWindow, &gWindowedPlacement);
    restoreFullscreenDisplay();
    MONITORINFOEXW monitor{}; monitor.cbSize = sizeof(monitor);
    if (!getMonitorDisplayInfo(gWindow, monitor)) return;
    if (gResolutionConfigured && (gResolutionWidth > gMonitorWidth || gResolutionHeight > gMonitorHeight)) {
        gResolutionConfigured = false;
        gResolutionWidth = gResolutionHeight = 0;
    }
    const int requestedWidth = gResolutionConfigured ? gResolutionWidth : gMonitorWidth;
    const int requestedHeight = gResolutionConfigured ? gResolutionHeight : gMonitorHeight;
    if (gScreenMode == 2) {
        DEVMODEW mode{}; mode.dmSize = sizeof(mode);
        const bool hasMode = gResolutionConfigured
            ? findDisplayMode(monitor.szDevice, requestedWidth, requestedHeight, mode)
            : EnumDisplaySettingsW(monitor.szDevice, ENUM_CURRENT_SETTINGS, &mode) != FALSE;
        if (hasMode &&
            ChangeDisplaySettingsExW(monitor.szDevice, &mode, nullptr, CDS_FULLSCREEN, nullptr) == DISP_CHANGE_SUCCESSFUL) gFullscreenDevice = monitor.szDevice;
        else { gScreenMode = 1; setStatus(L"전체화면 모드 전환을 지원하지 않아 보더리스로 표시합니다."); }
    }
    if (gScreenMode == 0) {
        const DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN | WS_VISIBLE;
        SetWindowLongPtrW(gWindow, GWL_STYLE, style);
        if (gResolutionConfigured) {
            ShowWindow(gWindow, SW_RESTORE);
            RECT bounds{0, 0, requestedWidth, requestedHeight};
            AdjustWindowRectEx(&bounds, style, FALSE, static_cast<DWORD>(GetWindowLongPtrW(gWindow, GWL_EXSTYLE)));
            const int width = bounds.right - bounds.left, height = bounds.bottom - bounds.top;
            int left = gWindowedPlacement.rcNormalPosition.left;
            int top = gWindowedPlacement.rcNormalPosition.top;
            const RECT work = monitor.rcWork;
            const int workLeft = static_cast<int>(work.left), workTop = static_cast<int>(work.top);
            const int workRight = static_cast<int>(work.right), workBottom = static_cast<int>(work.bottom);
            left = std::clamp(left, workLeft, std::max(workLeft, workRight - width));
            top = std::clamp(top, workTop, std::max(workTop, workBottom - height));
            SetWindowPos(gWindow, nullptr, left, top, width, height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
            GetWindowPlacement(gWindow, &gWindowedPlacement);
        } else {
            SetWindowPlacement(gWindow, &gWindowedPlacement);
            SetWindowPos(gWindow, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
    } else {
        SetWindowLongPtrW(gWindow, GWL_STYLE, WS_POPUP | WS_CLIPCHILDREN | WS_VISIBLE);
        // A display mode switch can change the monitor rectangle. Borderless
        // (including fullscreen fallback) must cover the desktop at its current size.
        MONITORINFOEXW current{};
        if (getMonitorDisplayInfo(gWindow, current)) monitor = current;
        const RECT bounds = monitor.rcMonitor;
        SetWindowPos(gWindow, HWND_TOP, bounds.left, bounds.top,
            bounds.right - bounds.left, bounds.bottom - bounds.top,
            SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
    gAppliedScreenMode = gScreenMode;
    gBgaBackplateDirty = true;
}

#include "WelcomeWindow.inl"
#include "SettingsWindow.inl"

COLORREF songDifficultyColor(const bms::Chart& chart) {
    wchar_t* end{};
    const wchar_t* levelStart = chart.playLevel.c_str();
    const double level = std::wcstod(levelStart, &end);
    while (end && std::iswspace(*end)) ++end;
    if (end == levelStart || !end || *end != L'\0' || !std::isfinite(level) || level <= 0.0 || level > 12.0)
        return RGB(167, 139, 250);

    if(chart.difficulty>=1 && chart.difficulty<=5) {
        constexpr COLORREF categories[]{RGB(74,222,128),RGB(96,165,250),RGB(251,146,60),RGB(248,113,113),RGB(167,139,250)};
        return categories[chart.difficulty-1];
    }
    const std::wstring name = bms::toLower(chart.title + L" " + chart.subtitle);
    if (name.find(L"another") != std::wstring::npos || name.find(L"어나더") != std::wstring::npos)
        return RGB(248, 113, 113);
    if (name.find(L"hyper") != std::wstring::npos || name.find(L"하이퍼") != std::wstring::npos)
        return RGB(251, 146, 60);
    if (name.find(L"easy") != std::wstring::npos || name.find(L"beginner") != std::wstring::npos ||
        name.find(L"light") != std::wstring::npos || name.find(L"이지") != std::wstring::npos ||
        name.find(L"basic") != std::wstring::npos || name.find(L"베이직") != std::wstring::npos)
        return RGB(74, 222, 128);
    if (name.find(L"normal") != std::wstring::npos || name.find(L"노말") != std::wstring::npos ||
        name.find(L"노멀") != std::wstring::npos)
        return RGB(96, 165, 250);

    // Some charts distinguish variants only with a final one-letter suffix.
    // Accept isolated suffixes and bracketed forms such as "Song H" / "Song [H]".
    auto trailingCode = [](std::wstring text) -> wchar_t {
        while (!text.empty() && std::iswspace(text.back())) text.pop_back();
        if (text.empty()) return L'\0';
        size_t codeIndex = text.size() - 1;
        const wchar_t last = text.back();
        if (last == L']' || last == L')' || last == L'}') {
            if (text.size() < 3) return L'\0';
            codeIndex = text.size() - 2;
            while (codeIndex > 0 && std::iswspace(text[codeIndex])) --codeIndex;
            const wchar_t open = last == L']' ? L'[' : last == L')' ? L'(' : L'{';
            if (codeIndex == 0 || text[codeIndex - 1] != open) return L'\0';
        } else if (text.size() > 1) {
            const wchar_t before = text[text.size() - 2];
            if (!std::iswspace(before) && before != L'_' && before != L'-' && before != L'/') return L'\0';
        }
        const wchar_t code = static_cast<wchar_t>(std::towupper(text[codeIndex]));
        return code == L'B' || code == L'E' || code == L'N' || code == L'H' || code == L'A' ? code : L'\0';
    };
    const wchar_t titleSuffix = trailingCode(chart.title);
    const std::wstring fileStem = chart.path.stem().wstring();
    wchar_t suffix = titleSuffix != L'\0' ? titleSuffix : trailingCode(chart.subtitle);
    if (suffix == L'\0') suffix = trailingCode(fileStem);
    if (suffix == L'\0') {
        // Support compact file names such as "rainbowH.bms" when #TITLE is "rainbow".
        auto compact = [](const std::wstring& value) {
            std::wstring result;
            for (wchar_t ch : bms::toLower(value)) {
                if (!std::iswspace(ch) && ch != L'_' && ch != L'-' && ch != L'[' && ch != L']' &&
                    ch != L'(' && ch != L')' && ch != L'{' && ch != L'}')
                    result.push_back(ch);
            }
            return result;
        };
        const std::wstring titleKey = compact(chart.title);
        const std::wstring fileKey = compact(fileStem);
        if (!titleKey.empty() && fileKey.size() == titleKey.size() + 1 &&
            fileKey.compare(0, titleKey.size(), titleKey) == 0) {
            const wchar_t code = static_cast<wchar_t>(std::towupper(fileKey.back()));
            if (code == L'B' || code == L'E' || code == L'N' || code == L'H' || code == L'A') suffix = code;
        }
    }
    if (suffix == L'B' || suffix == L'E') return RGB(74, 222, 128);
    if (suffix == L'H') return RGB(251, 146, 60);
    if (suffix == L'A') return RGB(248, 113, 113);
    if (suffix == L'N') return RGB(96, 165, 250);

    // If the chart name carries no difficulty label, infer a display category from #PLAYLEVEL.
    if (level <= 3.0) return RGB(74, 222, 128);
    if (level <= 6.0) return RGB(96, 165, 250);
    if (level <= 9.0) return RGB(251, 146, 60);
    return RGB(248, 113, 113);
}

// F8: adds the selected chart to the favorites, or removes it.
void toggleSelectedFavorite() {
    const int index = selectedIndex();
    if (index < 0 || index >= static_cast<int>(gCharts.size())) { setStatus(L"즐겨찾기에 넣을 곡을 먼저 고르세요."); return; }
    const auto& chart = gCharts[static_cast<size_t>(index)];
    if (!bms::FavoriteSet::hasHash(chart.md5, chart.sha256)) { setStatus(L"이 채보는 해시를 알 수 없어 즐겨찾기에 넣을 수 없습니다."); return; }
    if (!favoriteListsReady()) { setStatus(L"즐겨찾기 파일을 읽을 수 없어 바꾸지 않았습니다. 잠시 뒤 다시 시도하세요."); return; }
    auto& favorites = favoriteSet();
    const bool added = favorites.toggle(chart.md5, chart.sha256);
    bool saved = favorites.save(favoritesFile());
    if (added && isIgnoredChart(chart)) { ignoredSet().toggle(chart.md5, chart.sha256); saved = ignoredSet().save(ignoredFile()) && saved; }
    const std::wstring title = chart.title;
    rebuildSongRows(selectedGroupIndex()); // the "*" mark, the FAVORITE count, and a removed song leaves the FAVORITE folder
    setStatus(uiFormat(added ? L"즐겨찾기에 넣었습니다: {0}" : L"즐겨찾기에서 뺐습니다: {0}", title) + uiText(saved ? L"" : L"  (favorites.txt를 저장하지 못했습니다)"));
}

// LR2 button 90: none -> FAVORITE -> IGNORE (right click backwards), as beatoraja steps it. A step into or out of
// IGNORE leaves the list as it is, so the same row can be stepped again; the next rebuild applies it.
void cycleSelectedFavorite(bool forward) {
    const int index = selectedIndex();
    if (index < 0 || index >= static_cast<int>(gCharts.size())) { setStatus(L"즐겨찾기에 넣을 곡을 먼저 고르세요."); return; }
    const auto& chart = gCharts[static_cast<size_t>(index)];
    if (!bms::FavoriteSet::hasHash(chart.md5, chart.sha256)) { setStatus(L"이 채보는 해시를 알 수 없어 즐겨찾기에 넣을 수 없습니다."); return; }
    if (!favoriteListsReady()) { setStatus(L"즐겨찾기 파일을 읽을 수 없어 바꾸지 않았습니다. 잠시 뒤 다시 시도하세요."); return; }
    const bool favorite = isFavoriteChart(chart), ignored = isIgnoredChart(chart);
    const int current = ignored ? 2 : favorite ? 1 : 0, next = (current + (forward ? 1 : 2)) % 3;
    bool saved = true;
    if (favorite != (next == 1)) { favoriteSet().toggle(chart.md5, chart.sha256); saved = favoriteSet().save(favoritesFile()); }
    if (ignored != (next == 2)) { ignoredSet().toggle(chart.md5, chart.sha256); saved = ignoredSet().save(ignoredFile()) && saved; }
    const std::wstring title = chart.title;
    if (current != 2 && next != 2) rebuildSongRows(selectedGroupIndex());
#ifdef BMS_ENABLE_SKIN_BINDINGS
    else if(gLr2SelectActive&&beatorajaSkinFile(gLr2SelectFile)){
        rebuildBeatorajaFolderStats();
        invalidateSkinSelectBars();
    }
#endif
    setStatus(uiFormat(next == 1 ? L"즐겨찾기: {0}" : next == 2 ? L"IGNORE (목록을 다시 만들면 숨깁니다): {0}" : L"표시 해제: {0}", title) +
        uiText(saved ? L"" : L"  (목록 파일을 저장하지 못했습니다)"));
}

// beatoraja's select keys: Left closes the folder (at the root it changes the sort), Right opens a folder
// or plays the chart, 8 shows the charts of the chart's folder.
bool handleFolderKey(UINT message, WPARAM key, LPARAM flags) {
    if (key == VK_PROCESSKEY) key = MapVirtualKeyW((static_cast<UINT>(flags) >> 16) & 0xff, MAPVK_VSC_TO_VK);
    if (key != VK_LEFT && key != VK_RIGHT && key != '8') return false;
    if (gStartupSplash || gPlaying || gShowingResult || gSettingsWindow || gLoading || gSongInfoVisible) return false;
    if (GetKeyState(VK_MENU) & 0x8000) return false; // Ctrl and Shift are the scratch
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (gLr2SearchEditing) return false;
#endif
    if (message == WM_KEYUP) return key == '8';
    // As in beatoraja, these keys do nothing while START or SELECT is held.
    if (gControls.modifierHeld()) return true;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    // Nothing moves while the select scene still ignores input or is fading toward a song.
    if (lr2SelectInputLocked(WM_KEYDOWN) || gLr2SelectFadeAt != std::chrono::steady_clock::time_point{}) return true;
#endif
    // A setting value keeps Left / Right, repeating while held.
    if (key != '8' && changeSelectedSetting(key == VK_LEFT ? -1 : 1)) return true;
    if (flags & (1LL << 30)) return true; // a held key must not walk up the folders or start a song
    if (key == '8') openSameFolder();
    else if (key == VK_LEFT) { if (!navigateSongFolder(true)) cycleSongSort(true); }
    else { gAudio.triggerEffect(L"click"); beginSelectedChart(); }
    return true;
}

bool handleBrowseShortcut(UINT message, WPARAM key, LPARAM flags) {
    if (message != WM_KEYDOWN && message != WM_KEYUP) return false;
    if (handleFolderKey(message, key, flags)) return true;
    if (key != VK_F8 && key != VK_F9) return false;
    if (gStartupSplash || gPlaying || gShowingResult || gSettingsWindow) return false;
    if (GetKeyState(VK_MENU) & 0x8000) return false;
    if (message == WM_KEYDOWN && (flags & (1LL << 30)) == 0 && !gLoading) toggleSelectedFavorite();
    return true;
}

bool paintRmlSongList(HWND window, HDC dc) {
    RECT client{};
    if (!GetClientRect(window, &client)) return false;
    std::vector<bms::ui::SongListVisualRow> rows;
    const int count = ListView_GetItemCount(window);
    const int viewportHeight = static_cast<int>(std::max<LONG>(0, client.bottom - client.top));
    const int rowHeight = songListRowHeight();
    if (count > 0 && viewportHeight > 0 && rowHeight > 0) {
        const double visualPosition = gSongListScroll.position;
        const double halfViewportRows = static_cast<double>(viewportHeight) / (2.0 * rowHeight);
        const int overscanRows = 4;
        const int visibleRows = std::max(1, static_cast<int>(std::ceil(static_cast<double>(viewportHeight) / rowHeight)) + 1);
        const int windowSize = visibleRows + overscanRows * 2;
        const auto visibleFirst = static_cast<std::int64_t>(std::floor(visualPosition - halfViewportRows));
        const auto visibleLast = static_cast<std::int64_t>(std::ceil(visualPosition + halfViewportRows));
        const std::int64_t desiredStart = visibleFirst - overscanRows;
        const bool windowInvalid = gSongListRenderWindowStart == songListInvalidRenderWindow ||
            gSongListRenderWindowSize != windowSize;
        const bool nearWindowEdge = !windowInvalid &&
            (visibleFirst < gSongListRenderWindowStart + 2 ||
             visibleLast > gSongListRenderWindowStart + gSongListRenderWindowSize - 3);
        if (windowInvalid || nearWindowEdge) gSongListRenderWindowStart = desiredStart;
        gSongListRenderWindowSize = windowSize;
    } else {
        gSongListRenderWindowStart = 0;
        gSongListRenderWindowSize = 0;
    }
    const std::int64_t first = count > 0 ? gSongListRenderWindowStart : 0;
    const std::int64_t end = first + gSongListRenderWindowSize;
    const auto& groups = gSongSelection.groups();
    rows.reserve(static_cast<size_t>(std::max<std::int64_t>(0, end - first)));
    const double visualPosition = count > 0 ? gSongListScroll.position : 0.0;
    const float guideTop = static_cast<float>((viewportHeight - rowHeight) * 0.5);
    const float trackTop = guideTop + static_cast<float>((static_cast<double>(first) - visualPosition) * rowHeight);
    const int selectedRow = ListView_GetNextItem(window, -1, LVNI_SELECTED);
    const auto selectedVisualRow = static_cast<std::int64_t>(std::llround(gSongListScroll.target));
    for (std::int64_t virtualRow = first; virtualRow < end; ++virtualRow) {
        const int rowIndex = wrapSongListRow(virtualRow, count);
        LVITEMW item{}; item.mask = LVIF_PARAM; item.iItem = rowIndex;
        if (!ListView_GetItem(window, &item)) continue;
        bms::ui::SongListVisualRow row;
        row.index = static_cast<int>(virtualRow - first);
        row.top = static_cast<float>(virtualRow - first) * rowHeight;
        row.height = rowHeight;
        row.selected = rowIndex == selectedRow && virtualRow == selectedVisualRow;
        row.alternate = rowIndex % 2 != 0;
        const int groupIndex = static_cast<int>(item.lParam);
        if (groupIndex < 0 || groupIndex >= static_cast<int>(groups.size()) || groups[static_cast<size_t>(groupIndex)].chartIndices.empty()) {
            row.kind=gLoading?bms::ui::SongEntryKind::Song:navigationKind(groupIndex);
            wchar_t label[1024]{};ListView_GetItemText(window,rowIndex,1,label,1024);row.title = label[0]?std::wstring(label):uiText(L"불러오는 중..."); row.level = gLoading?L"…":row.kind==bms::ui::SongEntryKind::LibraryRoot?L"LIB":bms::ui::entryTypeLabel(row.kind); row.difficultyColor = RGB(173, 215, 238);
            if(row.kind==bms::ui::SongEntryKind::SettingItem){auto parts=bms::ui::splitSettingRow(row.title);row.title=std::move(parts.title);row.level=std::move(parts.value);}
        } else {
            const auto& group = groups[static_cast<size_t>(groupIndex)];
            const size_t variant = std::min(group.selectedVariant, group.chartIndices.size() - 1);
            const size_t chartIndex = group.chartIndices[variant];
            if (chartIndex >= gCharts.size()) continue;
            const auto& chart = gCharts[chartIndex];
            row.title = chart.title + (chart.subtitle.empty() ? L"" : L"  " + chart.subtitle);
            row.artist = chart.artist.empty() ? uiText(L"작곡가 미표기") : chart.artist;
            row.banner = chart.banner.generic_wstring();
            row.level = chart.playLevel.empty() ? L"-" : chart.playLevel;
            row.difficultyColor = songDifficultyColor(chart); row.blocked = !chart.playable || !bms::gameplayModeAllowed(chart);
            if (const auto* record = playRecordForChart(chartIndex)) row.lamp = record->cleared ? 1 : 2;
        }
        rows.push_back(std::move(row));
    }
    // Compose off-screen over the already-rendered parent frame. The ListView
    // suppresses WM_ERASEBKGND, so its background must come from the skin/page
    // underneath rather than a second opaque browse-background fill.
    HDC composedDc{};
    HPAINTBUFFER buffer = BeginBufferedPaint(dc, &client, BPBF_TOPDOWNDIB, nullptr, &composedDc);
    if (!buffer || !composedDc) {
        if (buffer) EndBufferedPaint(buffer, FALSE);
        return false;
    }
    POINT origin{}; MapWindowPoints(window, gWindow, &origin, 1);
    const RECT source{origin.x, origin.y, origin.x + client.right, origin.y + client.bottom};
    if (!gBackBufferDc || source.left < 0 || source.top < 0 ||
        source.right > gBackBufferWidth || source.bottom > gBackBufferHeight ||
        !BitBlt(composedDc, 0, 0, client.right, client.bottom,
            gBackBufferDc, source.left, source.top, SRCCOPY)) {
        EndBufferedPaint(buffer, FALSE);
        return false;
    }
    gRmlSongList.emptyText = uiText(L"표시할 곡이 없습니다.");
    const bool painted = gRmlSongList.paint(composedDc, client.right, client.bottom, rows,
        std::chrono::duration<double>(std::chrono::steady_clock::now() - gBrowseTextStartedAt).count(),
        trackTop, guideTop, rowHeight, static_cast<float>(gUiScale));
    const HRESULT presented = EndBufferedPaint(buffer, painted ? TRUE : FALSE);
    return painted && SUCCEEDED(presented);
}

LRESULT CALLBACK songListSubclass(HWND window, UINT message, WPARAM wParam, LPARAM lParam, UINT_PTR id, DWORD_PTR) {
    if(gSongInfoVisible&&(message==WM_KEYDOWN||message==WM_LBUTTONDOWN||message==WM_MOUSEWHEEL)){if(message==WM_KEYDOWN&&wParam==VK_ESCAPE){gSongInfoVisible=false;ShowWindow(gList,SW_SHOWNA);InvalidateRect(gWindow,nullptr,FALSE);}return 0;}

#ifdef BMS_ENABLE_SKIN_BINDINGS
    if (message == WM_PAINT && gLr2SelectActive && gCompositionPresenter.showing() &&
        !gSongInfoVisible && !gPlaying && !gShowingResult && !gLoading) {
        ValidateRect(window, nullptr);
        return 0;
    }
    if(lr2SelectInputLocked(message))return 0;
    if(message==WM_SETCURSOR&&lr2SelectSetCursor(lParam))return TRUE;
    if(lr2SelectInput(window,message,wParam,lParam))return 0;
#endif
    if (handleBrowseShortcut(message, wParam, lParam)) return 0;
    if (gRmlSongList.enabled() && message == WM_ERASEBKGND) return 1;
    if (gRmlSongList.enabled() && message == WM_PAINT) {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(window, &paint);
        if (!paintRmlSongList(window, dc)) DefSubclassProc(window, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
        EndPaint(window, &paint);
        return 0;
    }
    if (gRmlSongList.enabled() && (message == WM_PRINTCLIENT || (message == WM_PRINT && (lParam & PRF_CLIENT)))) {
        if (paintRmlSongList(window, reinterpret_cast<HDC>(wParam))) return 0;
    }
    if (gRmlSongList.enabled() && !gPlaying && !gShowingResult && !gLoading) {
        if (message == WM_LBUTTONDOWN) {
            SetFocus(window);
            const auto hit = songListHitTestAtVisualY(static_cast<short>(HIWORD(lParam)));
            if (hit) selectSongListRow(hit.row, hit.virtualRow);
            return 0;
        }
        if (message == WM_LBUTTONUP || message == WM_RBUTTONDOWN || message == WM_RBUTTONUP) return 0;
        if (message == WM_LBUTTONDBLCLK) {
            SetFocus(window);
            const auto hit = songListHitTestAtVisualY(static_cast<short>(HIWORD(lParam)));
            if (hit && selectSongListRow(hit.row, hit.virtualRow)) beginSelectedChart();
            return 0;
        }
        if (message == WM_RBUTTONDBLCLK) {
            const auto hit = songListHitTestAtVisualY(static_cast<short>(HIWORD(lParam)));
            if (hit && selectSongListRow(hit.row, hit.virtualRow)) openPracticeSetup();
            return 0;
        }
        if (message == WM_MOUSEWHEEL) {
            scrollSongListWheel(GET_WHEEL_DELTA_WPARAM(wParam));
            return 0;
        }
    }
    if (message == WM_KEYUP && (wParam == VK_UP || wParam == VK_DOWN)) {
        if (gSongListHeldKey == wParam) clearSongListHeldKey();
        return 0;
    }
    // Give the list the full client width without a scrollbar gutter.
    if (message == WM_KEYDOWN && !gLoading && (wParam == VK_UP || wParam == VK_DOWN)) {
        if ((lParam & (1LL << 30)) == 0) holdSongListMove(wParam == VK_DOWN ? 1 : -1);
        return 0;
    }
    if (message == WM_KILLFOCUS || message == WM_CANCELMODE || message == WM_CAPTURECHANGED) {
        clearSongListHeldKey();
    }
    if(message==WM_MOUSEWHEEL&&!gLoading&&!gPlaying&&!gShowingResult&&ListView_GetItemCount(window)>1&&GET_WHEEL_DELTA_WPARAM(wParam)!=0)
        gAudio.triggerEffect(L"songlistscroll");
    if (message == WM_NCCALCSIZE || message == WM_NCPAINT) return 0;
    if (message == WM_NCHITTEST) return HTCLIENT;
    if (message == WM_NCDESTROY) RemoveWindowSubclass(window, songListSubclass, id);
    return DefSubclassProc(window, message, wParam, lParam);
}

LRESULT handleCustomDraw(LPARAM lParam) {
    auto* draw = reinterpret_cast<NMLVCUSTOMDRAW*>(lParam);
    switch (draw->nmcd.dwDrawStage) {
    case CDDS_PREPAINT: return CDRF_NOTIFYITEMDRAW;
    case CDDS_ITEMPREPAINT: {
        const auto groupIndex = static_cast<int>(draw->nmcd.lItemlParam);
        const int row = static_cast<int>(draw->nmcd.dwItemSpec);
        const bool selected = (ListView_GetItemState(gList, row, LVIS_SELECTED) & LVIS_SELECTED) != 0;
        RECT bounds{}; ListView_GetItemRect(gList, row, &bounds, LVIR_BOUNDS);
        bounds.left = 0;
        bounds.right = gWindowWidth / 3;
        HDC dc = draw->nmcd.hdc;
        const int saved = SaveDC(dc);
        SetBkMode(dc, TRANSPARENT);
        // Keep native fallback geometry and flat colors aligned with RmlUi.
        fillRect(dc,bounds,RGB(32,32,32));
        bounds.left+=selected?4:20;bounds.right-=4;
        fillRect(dc,bounds,selected?RGB(220,226,232):RGB(188,194,201));
        SetTextColor(dc,RGB(35,42,51));
        const auto& groups = gSongSelection.groups();
        if (groupIndex < 0 || groupIndex >= static_cast<int>(groups.size())) {
            RECT loading = bounds;
            loading.left += 10;
            SelectObject(dc, gListFont); SetTextColor(dc, RGB(35, 42, 51));
            if(groupIndex==-1&&!gLoading){
                fillRect(dc,bounds,selected?RGB(82,121,149):RGB(69,103,128));
                SetTextColor(dc,RGB(242,246,250));
            }
            if(bms::ui::isRandomSelectRow(groupIndex)&&!gLoading) // same violet as .random-select
                fillRect(dc,bounds,selected?RGB(156,134,200):RGB(127,106,168));
            if(groupIndex==bms::ui::settingsRowId&&!gLoading) // same amber as .settings-entry
                fillRect(dc,bounds,selected?RGB(244,205,120):RGB(214,169,85));
            wchar_t text[1024]{};ListView_GetItemText(gList,row,1,text,1024);
            std::wstring label=text[0]?text:L"Loading...";
            if(!gLoading&&bms::ui::isRandomSelectRow(groupIndex))label=L"[RND] "+label;
            else if(!gLoading&&groupIndex<=-3&&groupIndex>bms::ui::settingsItemRowBase)label=L"[DIR] "+label;
            else if(!gLoading&&groupIndex==-1)label=L"[..] "+label;
            DrawTextW(dc,label.c_str(),-1,&loading,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
        } else {
            const auto& group = groups[static_cast<size_t>(groupIndex)];
            const size_t chartIndex = group.chartIndices[std::min(group.selectedVariant, group.chartIndices.size() - 1)];
            const auto& chart = gCharts[chartIndex];
            if (const auto* record = playRecordForChart(chartIndex)) {
                const COLORREF lampColor = record->cleared ? RGB(74, 222, 128) : RGB(248, 113, 113);
                fillRect(dc, {bounds.left + 2, bounds.top + 5, bounds.left + 7, bounds.bottom - 5}, lampColor);
            }
            std::wstring title = chart.title;
            if (!chart.subtitle.empty()) title += L"  " + chart.subtitle;
            const std::array<std::wstring, 2> labels{chart.playLevel.empty() ? L"-" : chart.playLevel, title};
            int x = bounds.left;
            for (int column = 0; column < 2; ++column) {
                const int width = ListView_GetColumnWidth(gList, column);
                constexpr int cellInset = 10;
                RECT cell{x + cellInset, bounds.top + 2, std::min<LONG>(x + width - cellInset, bounds.right - 12), bounds.bottom - 2};
                SelectObject(dc, column == 0 ? (selected ? gListSelectedLevelFont : gListLevelFont) :
                    (selected ? gListSelectedFont : gListFont));
                SetTextColor(dc, column == 0 ? songDifficultyColor(chart) :
                    !chart.playable ? RGB(128, 134, 145) : column == 1 ?
                    (selected ? RGB(21, 28, 36) : RGB(35, 42, 51)) : RGB(35, 42, 51));
                DrawTextW(dc, labels[static_cast<size_t>(column)].c_str(), -1, &cell,
                    DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX | (column == 0 ? DT_CENTER : DT_LEFT));
                x += width;
            }
        }
        RestoreDC(dc, saved);
        return CDRF_SKIPDEFAULT;
    }
    default: return CDRF_DODEFAULT;
    }
}

#include "SettingsFolderHost.inl"
#include "ControlHost.inl"
struct ChartTempoSummary {double mainBpm{},minBpm{},maxBpm{};};
ChartTempoSummary calculateChartTempoSummary(const bms::Chart& chart) {
    ChartTempoSummary out{chart.initialBpm,chart.initialBpm,chart.initialBpm};
    std::map<double,double> spans;double at=0,current=chart.initialBpm;
    for(const auto& tempo:chart.tempos){
        spans[current]+=std::max(0.,tempo.timeSeconds-at);at=tempo.timeSeconds;current=tempo.bpm;
        out.minBpm=std::min(out.minBpm,tempo.bpm);out.maxBpm=std::max(out.maxBpm,tempo.bpm);
    }
    spans[current]+=std::max(0.,chart.durationSeconds-at);
    double longest=-1;for(const auto& [value,seconds]:spans)if(seconds>longest){longest=seconds;out.mainBpm=value;}
    return out;
}
#include "ChartUiText.inl"
#include "UiText.inl"
#include "ChartInfoWindow.inl"
#include "ChartPreviewWindow.inl"
#include "DropImportHost.inl"
#include "PlayAnalysisHost.inl"
#include "FrameProfilerHost.inl"
#include "TopMenuBarHost.inl"
#include "SettingsSearch.inl"
#include "SongMemoHost.inl"
std::filesystem::path screenshotDestination(const SYSTEMTIME& now);
#include "BeatorajaResultHost.inl"
#include "PlayerWindow.inl"

} // namespace

#ifdef BMS_ENABLE_SKIN_BINDINGS
namespace { const DWORD gSkinDataOwnerThread=GetCurrentThreadId(); }
bool skinOwnsHud(){return gSkinApplication.active()&&!gSkinRetryPending;}
int selectSkinShortcutAt(int x,int y){return gSkinApplication.selectShortcutAt(x,y,gWindowWidth,gWindowHeight);}
bool skinNeedsJudgementText(){return gSkinApplication.needsJudgementText();}
bool skinCoversLegacySlots(int left,int top,int right,int bottom){return gSkinApplication.coversLegacySlots(left,top,right,bottom);}
// The skin shows the (live) key names itself when its gear has guide elements for this key mode.
// The skin has a native gear for this key mode, so it (not the engine deck) draws the buttons.
bool skinGearForMode(int gearMode){return gSkinApplication.active()&&gSkinApplication.supports(soluthm::skin::ScreenKind::Play)&&(gearMode==0||gSkinApplication.supportsGearMode(gearMode));}
bool skinDrawsKeyGuides(int gearMode){return gSkinApplication.hasKeyGuides()&&(gearMode==0||gSkinApplication.supportsGearMode(gearMode));}
void prepareSkinForPlayback(){
    const bool gpuNotes = (!hybridRendererEnabled || gGpuNotes) && !gNoteImages.empty();
    if((!gPlaying&&!gPlaybackLoad.preparing())||(!gPlaybackLoad.preparing()&&!gSkinApplication.hasImageHud()&&!gpuNotes)||!gCompositionEnabled||gGpuUnavailable)return;
    gCompositionPresenter.setDirectComposition(gDirectCompositionEnabled);gCompositionPresenter.setVsync(gTargetFps==vsyncFps);gCompositionPresenter.setAntialias(gNoteAntialias);
    const bool previous=gGpuFrame;
    if(gLr2PlayScene) {
        gCompositionPresenter.setModernDrawing(true);
        if(gCompositionPresenter.prepare(gWindow,gWindowWidth,gWindowHeight))
            gLr2PlayScene->prepare(static_cast<ID2D1DeviceContext*>(gCompositionPresenter.renderTarget()));
    }
    else {
        gCompositionPresenter.setModernDrawing(false,gSkinApplication.isBeatoraja());
        if(gCompositionPresenter.prepare(gWindow,gWindowWidth,gWindowHeight)){gGpuFrame=true;prepareAppliedSkinGpu();}
        else {gGpuUnavailable=true;notePresentFallback();}
    }
    gGpuFrame=previous;
}
bool drawPreparingSkin(HDC dc){
    if(!gSkinApplication.active()||!gSkinApplication.supports(soluthm::skin::ScreenKind::Play))return false;
    RECT bounds{0,0,gWindowWidth,gWindowHeight};FillRect(dc,&bounds,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    updateSkinJudgementAnchor();
    return captureSoluthmSkinData(gSkinData)&&gSkinApplication.drawDc(dc,gWindowWidth,gWindowHeight,gSkinData.snapshot());
}
bool preparingSkinAnimated(){return gSkinApplication.animating()||gSkinApplication.scrolling();}
bool skinOwnsJudgement(){return skinOwnsHud()&&gSkinApplication.ownsJudgement();}
// beatoraja result comparison: the chart's record before this play (captured before it is saved) and the
// gauge graph baked from the play's gauge history with the skin's colours.
struct BeatorajaResultBest {bool played{};int lamp{};std::optional<int> exScore,maxCombo,missCount;};
BeatorajaResultBest gBeatorajaResultBest;
struct BeatorajaResultArtwork {bool stageFile{},backBmp{};} gBeatorajaResultArtwork; // options 190/191 and 194/195
void fillBeatorajaArtwork(soluthm::skin::SkinApplication& skin,const bms::Chart* chart,soluthm::skin::ScreenKind screen);
soluthm::skin::BeatorajaGraphImage gBeatorajaResultGauge;
std::shared_ptr<const soluthm::skin::BeatorajaTimingDistribution> gBeatorajaResultTiming;
// The finished play's timing errors, turned to beatoraja's direction (early positive).
std::shared_ptr<const soluthm::skin::BeatorajaTimingDistribution> beatorajaResultTiming(std::uint64_t revision) {
    auto timing=std::make_shared<soluthm::skin::BeatorajaTimingDistribution>();
    static_assert(std::tuple_size_v<decltype(timing->counts)> ==std::tuple_size_v<decltype(gTimingStats.fine)>);
    std::reverse_copy(gTimingStats.fine.begin(),gTimingStats.fine.end(),timing->counts.begin());
    timing->area=beatorajaJudgeArea();
    timing->revision=revision;
    return timing;
}
soluthm::skin::BeatorajaGraphImage bakeBeatorajaGaugeGraph(std::span<const float> history,double border,int group,
        const std::vector<std::uint32_t>& colors,std::uint64_t revision) {
    constexpr unsigned width=512,height=200;
    auto pixels=std::make_shared<std::vector<std::uint32_t>>(std::size_t(width)*height,0u);
    if(history.empty()||colors.size()<24)return {std::move(pixels),width,height,revision};
    const auto color=[&](int index){return colors[static_cast<std::size_t>(group*4+index)];};
    const auto yAt=[&](double gauge){return static_cast<int>(std::lround((1-std::clamp(gauge,0.,100.)/100.)*(height-2)));};
    const int borderY=yAt(border);
    for(unsigned y=0;y<height;++y){
        const auto area=color(static_cast<int>(y)<=borderY?1:3);
        for(unsigned x=0;x<width;++x)(*pixels)[std::size_t(y)*width+x]=area;
    }
    const auto plot=[&](int x,int y0,int y1,std::uint32_t c){
        for(int y=std::max(0,std::min(y0,y1));y<=std::min<int>(height-1,std::max(y0,y1)+1);++y)
            for(int dx=0;dx<2;++dx)if(x+dx>=0&&x+dx<static_cast<int>(width))(*pixels)[std::size_t(y)*width+x+dx]=c;
    };
    int previous=-1;
    for(unsigned x=0;x<width;++x){
        const double gauge=history[std::min<std::size_t>(history.size()-1,std::size_t(x)*history.size()/width)];
        const int y=yAt(gauge);
        plot(static_cast<int>(x),previous<0?y:previous,y,color(gauge>=border?0:2));
        previous=y;
    }
    return {std::move(pixels),width,height,revision};
}
bool beatorajaResultSkinActive() {return gBeatorajaResultSkin.active();}
// Course result (beatoraja type 15): takes over after the course's last stage result, fed the course totals.
bool beatorajaCourseResultShowing() {return gCourseResultShown&&gBeatorajaCourseResultSkin.active();}
bool enterBeatorajaCourseResultSkin() {
    if(!gBeatorajaCourseResultSkin.active())return false;
    // The course record is saved as the result is left, so it still holds the best before this run.
    const auto& totals=gCourse.totals();
    const auto record=bms::course::loadRecord(courseRecordFile(),bms::course::recordKey(gCourse.course()));
    gBeatorajaResultBest={};
    gBeatorajaResultBest.played=record.played>0;
    if(record.cleared>0&&record.bestEx<=2LL*totals.noteCount)gBeatorajaResultBest.exScore=record.bestEx;
    gBeatorajaResultArtwork={};
    rebuildBeatorajaResultSkin(true);
    gBeatorajaCourseResultSkin.enterScreen(soluthm::skin::ScreenKind::Result);
    gResultAnimationPending=true;
    return true;
}
void enterBeatorajaResultSkin() {
    gResultReplayKept=gResultReplaySaved={};
    gResultRankingOffset=0;gResultRankingScrolled=false;
    if(gBeatorajaResultSkin.active()){
        // Runs before savePlayRecord, so the record still holds the best before this play.
        gBeatorajaResultBest={};
        if(gActiveChartIndex>=0)if(const auto* record=playRecordForChart(static_cast<std::size_t>(gActiveChartIndex));record&&record->played){
            const long long notes=static_cast<long long>(gResultScore.noteCount());
            auto& best=gBeatorajaResultBest;
            best.played=true;best.lamp=beatorajaLamp(record);
            if(record->bestExScore&&*record->bestExScore<=2*notes)best.exScore=static_cast<int>(*record->bestExScore);
            best.maxCombo=static_cast<int>(record->maxCombo);
            if(record->minMissCount&&*record->minMissCount<=notes)best.missCount=static_cast<int>(*record->minMissCount);
        }
        static std::uint64_t revision=0;
        const auto samples=std::min(gLr2Play.gaugeSamples,gLr2Play.gaugeHistory.size());
        auto colors=gBeatorajaResultSkin.beatorajaGaugeGraphColors();
        gBeatorajaResultGauge=colors.empty()?soluthm::skin::BeatorajaGraphImage{}:
            bakeBeatorajaGaugeGraph(std::span<const float>(gLr2Play.gaugeHistory.data(),samples),gGrooveGauge.chartBorder(),
                beatorajaGaugeType(shownGaugeMode()),colors,++revision);
        gBeatorajaResultTiming=beatorajaResultTiming(++revision);
    }
}
// Set by finishPlayback; the first result frame after the fade out builds the skin.
bool gBeatorajaResultSkinDue{};
// The skin of the finished play: built from its values where the skin asks for them, with the chart's images.
void showBeatorajaResultSkin() {
    if(!gBeatorajaResultSkin.active())return;
    const auto* chart=gActiveChartIndex>=0&&gActiveChartIndex<static_cast<int>(gCharts.size())?&gCharts[static_cast<std::size_t>(gActiveChartIndex)]:nullptr;
    if(chart)gResultReplayKept=replayStore().availableSlots(chartRecordId(*chart).key);
    std::error_code error;
    gBeatorajaResultArtwork={chart&&!chart->titleImage.empty()&&std::filesystem::is_regular_file(chart->titleImage,error),
        chart&&!chart->finishImage.empty()&&chart->finishImage!=chart->titleImage&&std::filesystem::is_regular_file(chart->finishImage,error)};
    rebuildBeatorajaResultSkin(false);
    fillBeatorajaArtwork(gBeatorajaResultSkin,chart,soluthm::skin::ScreenKind::Result);
    enterBeatorajaResultSkinScreen();
}
void emitSoluthmSkinEvent(std::string_view event) {
    if(gGhostPass)return;
    if(event=="play.reset"){gBeatorajaLastGauge=-1;gBmzBpmPreview.reset();gBmzBpmPreviewShown=SIZE_MAX;gTimingHintScratch=gTimingHintKeys=0;gBeatorajaEarlyLate={};gBeatorajaJudgeOffsetMs=0;gBeatorajaPerfectSide=0;gBeatorajaKeyJudge={};gBeatorajaJudgeBuckets.clear();gBeatorajaTimingBuckets.clear();gBeatorajaRecentJudges.reset();}
    gSkinApplication.emit(event);
}
void setBeatorajaSkinTimer(int id,bool enabled,bool restart) {if(!gGhostPass)gSkinApplication.setBeatorajaTimer(id,enabled,restart);}
void setSoluthmSkinAnimationPaused(bool paused) {gSkinApplication.setAnimationPaused(paused);}
bool beatorajaSkinActive() {return gSkinApplication.isBeatoraja();}
int beatorajaPlayEndingMilliseconds(bool failed) {return gSkinApplication.beatorajaEndingMilliseconds(failed);}
// Beatoraja play numbers and play-only timers (docs/BeatorajaSkinSupport.md, "ref 매핑").
// Identifies the loaded chart for once-per-chart caches; the chart object can be reused at the same address.
std::uint64_t beatorajaChartKey(const bms::Chart& chart) noexcept {
    std::uint64_t key=1469598103934665603ull;
    const auto mix=[&](double value){key=(key^std::hash<double>{}(value))*1099511628211ull;};
    mix(double(reinterpret_cast<std::uintptr_t>(&chart)));mix(double(chart.notes.size()));mix(double(chart.mines.size()));
    mix(chart.durationSeconds);mix(chart.initialBpm);mix(double(chart.tempos.size()));
    if(!chart.notes.empty()){mix(chart.notes.front().timeSeconds);mix(chart.notes.back().timeSeconds);mix(chart.notes[chart.notes.size()/2].timeSeconds);}
    return key;
}
// beatoraja judgegraph image: one 5 px column per second, 4 px cells with a 1 px gap stacked from the bottom
// (colour index 0 lowest); the scale grows from 20 cells in steps of 10 up to 100 (beatoraja's rule).
soluthm::skin::BeatorajaGraphImage bakeBeatorajaDistribution(const std::vector<std::array<int,10>>& buckets,
        std::span<const std::uint32_t> colors,std::uint64_t revision) {
    int scale=20;
    for(const auto& bucket:buckets){
        int total=0;for(const int count:bucket)total+=count;
        if(total>scale)scale=std::min((total+9)/10*10+10,100);
    }
    const unsigned width=static_cast<unsigned>(std::max<std::size_t>(1,buckets.size())*5),height=static_cast<unsigned>(scale*5);
    auto pixels=std::make_shared<std::vector<std::uint32_t>>(std::size_t(width)*height,0u);
    for(std::size_t b=0;b<buckets.size();++b){
        int row=0;
        for(std::size_t kind=0;kind<colors.size()&&kind<buckets[b].size();++kind)
            for(int n=0;n<buckets[b][kind]&&row<scale;++n,++row){
                const unsigned top=height-static_cast<unsigned>(row+1)*5;
                for(unsigned y=top;y<top+4;++y)for(unsigned x=0;x<4;++x)(*pixels)[std::size_t(y)*width+b*5+x]=colors[kind];
            }
    }
    return {std::move(pixels),width,height,revision};
}
// beatoraja bpmgraph image: log-scale BPM relative to the main BPM (1/8..8), coloured main/min/max/stop/other.
soluthm::skin::BeatorajaGraphImage bakeBeatorajaBpmGraph(const bms::Chart& chart,double mainBpm,std::uint64_t revision) {
    constexpr unsigned width=1024,height=256,line=4;
    auto pixels=std::make_shared<std::vector<std::uint32_t>>(std::size_t(width)*height,0u);
    std::vector<std::pair<double,double>> points{{0.,chart.initialBpm}};
    for(const auto& tempo:chart.tempos)points.emplace_back(tempo.timeSeconds,tempo.bpm);
    double low=chart.initialBpm,high=chart.initialBpm;
    for(const auto& [time,value]:points){low=std::min(low,value);high=std::max(high,value);}
    const double last=std::min(points.back().first,std::max(0.,chart.durationSeconds))+1;
    const auto xAt=[&](double t){return static_cast<int>(std::clamp(t/last,0.,1.)*(width-1));};
    const auto yAt=[&](double value){
        const double ratio=value>0&&mainBpm>0?std::clamp(value/mainBpm,1/8.,8.):1/8.;
        const double up=(std::log10(ratio)+std::log10(8.))/(2*std::log10(8.))*(height-line);
        return static_cast<int>(height-line-up);
    };
    const auto fill=[&](int x0,int y0,int x1,int y1,std::uint32_t color){
        for(int y=std::max(0,y0);y<std::min<int>(height,y1);++y)for(int x=std::max(0,x0);x<std::min<int>(width,x1);++x)
            (*pixels)[std::size_t(y)*width+x]=color;
    };
    for(std::size_t i=0;i<points.size();++i){
        const double value=points[i].second;
        const double end=i+1<points.size()?points[i+1].first:last;
        const std::uint32_t color=std::abs(value-mainBpm)<1e-6?0xff00ff00u:std::abs(value-low)<1e-6?0xff0000ffu:
            std::abs(value-high)<1e-6?0xffff0000u:value<=0?0xffff00ffu:0xffffff00u;
        const int y=yAt(value);
        fill(xAt(points[i].first),y,xAt(end)+1,y+line,color);
        if(i+1<points.size()){
            const int next=yAt(points[i+1].second),x=xAt(end);
            fill(x,std::min(y,next),x+line/2,std::max(y,next)+line,0xff7f7f7fu);
        }
    }
    return {std::move(pixels),width,height,revision};
}
soluthm::skin::BeatorajaGraphImage bakeBeatorajaNotesGraph(const bms::Chart& chart,std::uint64_t revision,
    std::vector<int>* totals=nullptr) {
    // Notes by second: scratch LN end/body/normal, key LN end/body/normal, mine.
    std::vector<std::array<int,10>> notes;
    const auto add=[&](double seconds,std::size_t kind){
        if(!(seconds>=0)||seconds>=36000)return;
        const auto bucket=static_cast<std::size_t>(seconds);
        if(notes.size()<=bucket)notes.resize(bucket+1);
        ++notes[bucket][kind];
    };
    for(const auto& note:chart.notes){
        const std::size_t base=bms::isScratchLane(chart,note.lane)?0:3;
        if(note.longNote()){add(note.timeSeconds,base+1);add(note.timeSeconds+note.lengthSeconds,base);}
        else add(note.timeSeconds,base+2);
    }
    for(const auto& mine:chart.mines)add(mine.timeSeconds,6);
    if(totals){
        totals->assign(notes.size(),0);
        for(const auto& note:chart.notes)if(note.timeSeconds>=0&&note.timeSeconds<36000){
            const auto bucket=static_cast<std::size_t>(note.timeSeconds);
            if(bucket<totals->size())++(*totals)[bucket];
        }
    }
    static constexpr std::array<std::uint32_t,7> noteColors{0xff44ff44u,0xff228822u,0xffff4444u,0xff4444ffu,0xff222288u,0xffccccccu,0xff880000u};
    return bakeBeatorajaDistribution(notes,noteColors,revision);
}
void captureBeatorajaGraphs(soluthm::skin::SkinDataProvider& provider,const bms::Chart& chart,double mainBpm,bool result=false) {
    using namespace soluthm::skin;
    static std::uint64_t bakedChart=0;
    static std::uint64_t revision=0;
    static std::array<BeatorajaGraphImage,4> images;
    static std::vector<int> totals;
    static int judgedAtBake=-1;
    static std::chrono::steady_clock::time_point bakedAt{};
    // The baked images only feed the skin's judgegraph/bpmgraph layers. A skin without them never reads
    // them, so skip the megabyte-sized bakes (and their 750 ms rebakes during play). Re-checked per frame, so a
    // skin switch is picked up; the next frame after a switch to a graph skin treats the chart as new.
    if(!result&&!gSkinApplication.usesBeatorajaGraphs()){bakedChart=0;return;}
    const auto counts=gResultScore.judgementCounts();
    int judged=0;for(const int count:counts)judged+=count;
    const auto now=std::chrono::steady_clock::now();
    const auto chartKey=beatorajaChartKey(chart);
    const bool newChart=bakedChart!=chartKey;
    if(newChart){
        bakedChart=chartKey;judgedAtBake=-1;
        images[0]=bakeBeatorajaNotesGraph(chart,++revision,&totals);
        images[3]=bakeBeatorajaBpmGraph(chart,mainBpm,++revision);
    }
    // Judge and FAST/SLOW graphs follow the play at most every 750 ms, like beatoraja.
    if(newChart||(judged!=judgedAtBake&&now-bakedAt>=std::chrono::milliseconds(750))){
        judgedAtBake=judged;bakedAt=now;
        std::vector<std::array<int,10>> judge(totals.size()),timing(totals.size());
        for(std::size_t b=0;b<totals.size();++b){
            int done=0;
            if(b<gBeatorajaJudgeBuckets.size())for(std::size_t g=0;g<5;++g){judge[b][g+1]=gBeatorajaJudgeBuckets[b][g];done+=gBeatorajaJudgeBuckets[b][g];}
            const int waiting=std::max(0,totals[b]-done);
            judge[b][0]=waiting;
            // FAST/SLOW: unjudged, PGREAT, FAST GREAT..POOR, SLOW GREAT..POOR; untimed misses count as SLOW POOR.
            timing[b][0]=waiting;timing[b][1]=judge[b][1];
            int timed=0;
            if(b<gBeatorajaTimingBuckets.size())for(std::size_t i=0;i<8;++i){timing[b][2+i]=gBeatorajaTimingBuckets[b][i];timed+=gBeatorajaTimingBuckets[b][i];}
            timing[b][9]+=std::max(0,done-judge[b][1]-timed);
        }
        static constexpr std::array<std::uint32_t,6> judgeColors{0xff555555u,0xff0088ffu,0xff00ff88u,0xffffff00u,0xffff8800u,0xffff0000u};
        static constexpr std::array<std::uint32_t,10> timingColors{0xff555555u,0xff44ff44u,0xff0088ffu,0xff0066ccu,0xff004488u,
            0xff002244u,0xffff8800u,0xffcc6600u,0xff884400u,0xff442200u};
        images[1]=bakeBeatorajaDistribution(judge,judgeColors,++revision);
        images[2]=bakeBeatorajaDistribution(timing,timingColors,++revision);
    }
    for(int slot=0;slot<4;++slot)provider.setBeatorajaGraph(slot,images[static_cast<std::size_t>(slot)]);
}
// Main (longest-lasting), lowest and highest BPM only change with the chart, but skin data is captured every
// frame; soflan charts can carry thousands of tempo events, so the scan runs once per chart.
const ChartTempoSummary& chartTempoSummary(const bms::Chart& chart) {
    static struct {const void* chart{};const void* tempos{};std::size_t count{};double initial{},duration{};ChartTempoSummary value;} cache;
    if(cache.chart==&chart&&cache.tempos==chart.tempos.data()&&cache.count==chart.tempos.size()&&
       cache.initial==chart.initialBpm&&cache.duration==chart.durationSeconds)return cache.value;
    cache={&chart,chart.tempos.data(),chart.tempos.size(),chart.initialBpm,chart.durationSeconds,calculateChartTempoSummary(chart)};
    return cache.value;
}

namespace {
void captureBeatorajaSelectAnalysis(soluthm::skin::SkinDataProvider& provider,const bms::Chart* chart,
    bool needed,Lr2SelectClock::time_point selectedAt,soluthm::skin::BeatorajaPlayState& state) {
    using soluthm::skin::BeatorajaGraphImage;
    struct Analysis {
        BeatorajaGraphImage notes,bpm;
        std::array<int,5> counts{};
        int mainBpm{};
        bms::NoteDensity density;
        bool random{},stop{};
        int judgePercent{}; // #DEFEXRANK or BMSON judge_rank, 0 without one
    };
    static std::future<Analysis> pending;
    static std::filesystem::path requested,complete;
    static Analysis result;
    static std::uint64_t revision{};
    if(pending.valid()&&pending.wait_for(std::chrono::seconds::zero())==std::future_status::ready){
        try{result=pending.get();}catch(...){result={};}
        complete=requested;
    }
    const bool available=needed&&chart&&chart->path==complete&&result.mainBpm>0;
    provider.setBeatorajaGraph(0,available?result.notes:BeatorajaGraphImage{});
    provider.setBeatorajaGraph(3,available?result.bpm:BeatorajaGraphImage{});
    if(available){
        provider.setBeatorajaSelectNumber(92,result.mainBpm);
        state.songRandom=result.random;state.bpmStop=result.stop;
        if(result.judgePercent>0)provider.setBeatorajaSelectNumber(400,result.judgePercent);
        for(std::size_t i=0;i<result.counts.size();++i)
            provider.setBeatorajaSelectNumber(350+static_cast<int>(i),result.counts[i]);
        // 360-365: peak, end and average density, each as a whole part and two decimals.
        const double densities[]{result.density.peak,result.density.end,result.density.average};
        for(int i=0;i<3;++i){
            const auto hundredths=std::llround(densities[i]*100);
            provider.setBeatorajaSelectNumber(360+2*i,hundredths/100);provider.setBeatorajaSelectNumber(361+2*i,hundredths%100);
        }
    }
    if(!needed||!chart||chart->path.empty()||chart->path==complete||pending.valid()||
        Lr2SelectClock::now()-selectedAt<std::chrono::milliseconds(350))return;
    requested=chart->path;
    try {
        pending=std::async(std::launch::async,[path=requested,rev=++revision]{
            const auto parsed=bms::BmsParser(false,0,false).parse(path);
            const auto& chart=parsed.chart;
            Analysis data;
            const double mainBpm=calculateChartTempoSummary(chart).mainBpm;
            data.mainBpm=static_cast<int>(mainBpm);
            data.notes=bakeBeatorajaNotesGraph(chart,rev);
            data.bpm=bakeBeatorajaBpmGraph(chart,mainBpm,rev);
            for(const auto& note:chart.notes){
                const bool scratch=bms::isScratchLane(chart,note.lane);
                ++data.counts[static_cast<std::size_t>(scratch?note.longNote()?3:2:note.longNote()?1:0)];
            }
            data.counts[4]=static_cast<int>(chart.mines.size());
            data.density=bms::noteDensity(chart);
            data.random=!chart.randomSelections.empty();data.stop=!chart.stops.empty();
            data.judgePercent=chart.extendedRank>0?static_cast<int>(std::lround(std::min(chart.extendedRank,1e6))):0;
            return data;
        });
    }catch(...){complete=requested;result={};}
}
}
// beatoraja -100 (stage file) and -101 (BACKBMP) on the play skin: read once per play, while it loads.
void captureBeatorajaPlayArtwork(const bms::Chart& chart) {
    if(!gPlayArtworkStale)return;
    gPlayArtworkStale=false;
    fillBeatorajaArtwork(gSkinApplication,&chart,soluthm::skin::ScreenKind::Play);
}
// The same two images on any screen, clear without a file.
void fillBeatorajaArtwork(soluthm::skin::SkinApplication& skin,const bms::Chart* chart,soluthm::skin::ScreenKind screen) {
    const std::uint32_t clear=0;
    std::error_code error;
    if(skin.hasBox("title",screen)){
        const auto& pixels=chart&&!chart->titleImage.empty()&&std::filesystem::is_regular_file(chart->titleImage,error)?
            gSkinTitleBackdrop.render(chart,2,{},0,100,640,480,0):std::vector<uint32_t>{};
        if(pixels.size()==640u*480u)skin.updateBox("title",pixels.data(),640,480,screen);
        else skin.updateBox("title",&clear,1,1,screen);
        gSkinTitleRevision=0; // the music select restores its own image
    }
    if(skin.hasBox("backbmp",screen)){
        TurntableImage image;
        bool available=chart&&!chart->finishImage.empty()&&chart->finishImage!=chart->titleImage&&std::filesystem::is_regular_file(chart->finishImage,error);
        if(available){Gdiplus::Bitmap bitmap(chart->finishImage.c_str());available=loadRasterBitmap(bitmap,image,0,0,true);}
        skin.updateBox("backbmp",available?image.pixels():&clear,available?image.width():1,available?image.height():1,screen);
    }
}
// Notes by kind (350-354): normal, long, scratch, long scratch, mines. Counted once per chart.
const std::array<int,5>& beatorajaNoteKinds(const bms::Chart& chart) {
    static std::uint64_t countedChart=0;static std::array<int,5> kinds{};
    if(const auto chartKey=beatorajaChartKey(chart);countedChart!=chartKey){countedChart=chartKey;
        kinds={};
        for(const auto& note:chart.notes){
            const bool scratch=bms::isScratchLane(chart,note.lane);
            if(note.longNote())++kinds[scratch?3:1];else if(scratch)++kinds[2];else ++kinds[0];
        }
        kinds[4]=static_cast<int>(chart.mines.size());
    }
    return kinds;
}
void captureBeatorajaPlayNumbers(soluthm::skin::SkinDataProvider& provider,const bms::Chart& chart,double bpm,double minBpm,double maxBpm) {
    captureBeatorajaPlayArtwork(chart);
    using namespace soluthm::skin;
    const auto set=[&](BindingId id,double value){provider.set(id,static_cast<std::int64_t>(std::clamp(std::floor(value+1e-9),-1e9,1e9)));};
    // Time: played and left of the chart, minutes and seconds.
    const double elapsed=std::max(0.,gPlayhead),left=std::max(0.,chart.durationSeconds-gPlayhead);
    set(BindingId::PlayElapsedMinute,std::floor(elapsed/60));set(BindingId::PlayElapsedSecond,std::fmod(std::floor(elapsed),60.));
    set(BindingId::PlayRemainMinute,std::floor(left/60));set(BindingId::PlayRemainSecond,std::fmod(std::floor(left),60.));
    const bool loaded=gPlaying&&!gPlaybackLoad.preparing();
    set(BindingId::PlayLoadProgress,loaded?100:0);
    // Speed, cover, lift, judge timing.
    const double speed=gGreenTarget?gEffectiveSpeed:(gChartOptions.hiSpeed>0?gChartOptions.hiSpeed:gNoteSpeed);
    set(BindingId::PlayHiSpeed,std::floor(speed));set(BindingId::PlayHiSpeedDecimal,std::fmod(std::floor(speed*100+1e-6),100.));
    const int cover=std::clamp(std::max(gLaneCoverPercent,gChartOptions.hidden==L"m-sudden"?gAuthoredCoverPercent:0),0,100);
    set(BindingId::PlayLaneCover,cover*10);
    set(BindingId::PlayLaneCoverFull,gBeatorajaSpeedNumbers.white);
    set(BindingId::PlayHidden,std::clamp(gLaneHiddenPercent,0,100)*10);
    set(BindingId::PlayLift,gBeatorajaSpeedNumbers.lift);
    set(BindingId::PlayJudgeTiming,gTimingOffsets.judgeMs);
    // Duration (white) and green number at the current, main, min and max BPM, with and without the cover.
    const double mainBpm=chartTempoSummary(chart).mainBpm;
    set(BindingId::PlayMainBpm,mainBpm);
    captureBeatorajaGraphs(provider,chart,mainBpm);
    provider.setBeatorajaRecentJudges(gBeatorajaRecentJudges);
    const double coverOn=gBeatorajaDurationMs,coverOff=gBeatorajaDurationWithoutCoverMs;
    set(BindingId::PlayDuration,coverOn);
    if(gBeatorajaSpeedNumbers.green)set(BindingId::PlayDurationGreen,*gBeatorajaSpeedNumbers.green);
    const auto atBpm=[&](double duration,double target){return gHiSpeedFix!=bms::HiSpeedFix::Constant && target>0?duration*bpm/target:duration;};
    const std::array<double,4> bpms{bpm,mainBpm,minBpm,maxBpm};
    for(std::size_t i=0;i<bpms.size();++i){
        const auto base=static_cast<int>(BindingId::PlayDurationRef1312)+static_cast<int>(i)*4;
        set(static_cast<BindingId>(base),atBpm(coverOn,bpms[i]));set(static_cast<BindingId>(base+1),atBpm(coverOn,bpms[i])*.6);
        set(static_cast<BindingId>(base+2),atBpm(coverOff,bpms[i]));set(static_cast<BindingId>(base+3),atBpm(coverOff,bpms[i])*.6);
    }
    set(BindingId::PlayGaugeDecimal,std::fmod(std::floor(gGrooveGauge.value()*10+1e-6),10.));
    // Score rate so far, FAST/SLOW, miss sums, last offset.
    const auto counts=gResultScore.judgementCounts();
    int judged=0;for(const int count:counts)judged+=count;
    const int ex=gResultScore.exScore(),notes=gResultScore.noteCount();
    const double rate=judged>0?std::clamp(ex*100./(judged*2.),0.,100.):0;
    set(BindingId::PlayRate,std::floor(rate));set(BindingId::PlayRateDecimal,std::fmod(std::floor(rate*100+1e-6),100.));
    int early=0,late=0;
    for(std::size_t grade=0;grade<gBeatorajaEarlyLate.size();++grade){
        set(static_cast<BindingId>(static_cast<int>(BindingId::PlayEarlyPerfect)+static_cast<int>(grade)*2),gBeatorajaEarlyLate[grade][0]);
        set(static_cast<BindingId>(static_cast<int>(BindingId::PlayLatePerfect)+static_cast<int>(grade)*2),gBeatorajaEarlyLate[grade][1]);
        early+=gBeatorajaEarlyLate[grade][0];late+=gBeatorajaEarlyLate[grade][1];
    }
    const int emptyPoors=gResultScore.emptyPoorCount();
    set(BindingId::PlayMiss,emptyPoors);
    set(BindingId::PlayEarlyMiss,gResultScore.emptyPoors(true));set(BindingId::PlayLateMiss,gResultScore.emptyPoors(false));
    set(BindingId::PlayTotalEarly,early+gResultScore.emptyPoors(true));set(BindingId::PlayTotalLate,late+gResultScore.emptyPoors(false));
    set(BindingId::PlayComboBreak,counts[3]+counts[4]);set(BindingId::PlayPoorMiss,counts[4]+emptyPoors);set(BindingId::PlayBadPoorMiss,counts[3]+counts[4]+emptyPoors);
    set(BindingId::PlayJudgeOffset,gBeatorajaJudgeOffsetMs);
    // Best and target EX: totals, pace differences (scaled to the notes judged so far) and the next rank.
    const PlayRecord* record=gActiveChartIndex>=0?playRecordForChart(static_cast<std::size_t>(gActiveChartIndex)):nullptr;
    const auto bestEx=record?record->bestExScore:std::nullopt;
    const int target=currentTargetExScore(bestEx,notes);
    const double progress=notes>0?std::clamp(judged/double(notes),0.,1.):0;
    set(BindingId::PlayBestExScore,bestEx.value_or(0));
    set(BindingId::PlayTargetExScore,target);
    set(BindingId::PlayDiffBest,ex-std::floor(bestEx.value_or(0)*progress));
    set(BindingId::PlayDiffTarget,ex-std::floor(target*progress));
    const int ninths=judged>0?ex*9/(judged*2):0;
    set(BindingId::PlayDiffNextRank,ninths>=8?0:ex-std::ceil((ninths+1)*judged*2/9.));
    set(BindingId::PlayDiffNextBorder,bmzNextBorderDiff(int(ex),int(notes)));
    captureBeatorajaJudgeTotals(provider);
    const double targetRate=notes>0?std::clamp(target*100./(notes*2.),0.,100.):0;
    set(BindingId::PlayTargetRate,std::floor(targetRate));set(BindingId::PlayTargetRateDecimal,std::fmod(std::floor(targetRate*100+1e-6),100.));
    // Graph and slider fractions: music/load progress, score rates against all notes or the notes judged so far.
    const double maxEx=notes*2.;
    provider.setBeatorajaRate(BeatorajaRate::MusicProgress,chart.durationSeconds>0?elapsed/chart.durationSeconds:0);
    provider.setBeatorajaRate(BeatorajaRate::LoadProgress,loaded?1:0);
    provider.setBeatorajaRate(BeatorajaRate::Score,maxEx>0?ex/maxEx:0);
    provider.setBeatorajaRate(BeatorajaRate::ScoreNow,judged>0?ex/(judged*2.):0);
    provider.setBeatorajaRate(BeatorajaRate::Best,maxEx>0?bestEx.value_or(0)/maxEx:0);
    provider.setBeatorajaRate(BeatorajaRate::BestNow,maxEx>0?bestEx.value_or(0)*progress/maxEx:0);
    provider.setBeatorajaRate(BeatorajaRate::Target,maxEx>0?target/maxEx:0);
    provider.setBeatorajaRate(BeatorajaRate::TargetNow,maxEx>0?target*progress/maxEx:0);
    provider.setBeatorajaRate(BeatorajaRate::Cover1,cover/100.);
    provider.setBeatorajaRate(BeatorajaRate::Cover2,cover/100.);
    const auto& kinds=beatorajaNoteKinds(chart);
    set(BindingId::PlayNotesNormal,kinds[0]);set(BindingId::PlayNotesLong,kinds[1]);set(BindingId::PlayNotesScratch,kinds[2]);
    set(BindingId::PlayNotesBss,kinds[3]);set(BindingId::PlayNotesMine,kinds[4]);
    // Timers: rhythm (every beat of the current tempo), end of notes, full combo, failed.
    static long long beat=-1;
    const long long now=bpm>0?static_cast<long long>(std::floor(elapsed*bpm/60)):-1;
    if(now!=beat){beat=now;if(now>=0)gSkinApplication.setBeatorajaTimer(140,true,true);}
    const bool allJudged=notes>0&&judged>=notes;
    gSkinApplication.setBeatorajaTimer(143,allJudged);
    // 348-350: the EX score reached A, AA, AAA over all notes (it only grows, so the timers stay on).
    for(int grade=0;grade<3;++grade)gSkinApplication.setBeatorajaTimer(348+grade,maxEx>0&&ex*9.>=(6+grade)*maxEx);
    set(BindingId::PlayChartTotal,static_cast<std::int64_t>(std::max(0.,chart.total)));
    set(BindingId::PlayFps,static_cast<std::int64_t>(gMeasuredFps));
    gSkinApplication.setBeatorajaTimer(48,allJudged&&counts[3]+counts[4]==0);
    // Timer 3 (FAILED) runs the fail shutters, also for a quit; timer 2 (FADEOUT) the clear fade.
    const bool ending=gLr2Play.endingAt!=std::chrono::steady_clock::time_point{};
    gSkinApplication.setBeatorajaTimer(3,gGrooveGauge.depleted()||(ending&&gLr2Play.endingFailed));
    gSkinApplication.setBeatorajaTimer(2,ending&&!gLr2Play.endingFailed);
}
// The name of the target currentTargetExScore gives (texts 1 and 3 of the play and result screens).
std::wstring currentTargetName(int notes) {
    if(gIrBattleEx)return gOnlineTarget;
    if(gGhost)return L"GHOST";
    if(!gCourse.active()&&rivalProfileId(gOnlineTarget)&&rivalProfileTarget(notes))return gRivalProfile;
    if(!gOnlineTarget.empty()&&ruleSuffix().empty()&&!gCourse.active()&&playJudgementProfile()==JudgementProfile::Normal&&onlineTarget(notes))return L"IR";
    soluthm::skin::lr2::SelectFrame labels;
    labels.targetKind=static_cast<int>(gTargetKind);
    return labels.optionText(1);
}
// Refs filled by number (beatorajaHostNumberSlot) that play and one song's result share.
void captureBeatorajaPlayRefs(soluthm::skin::SkinDataProvider& provider,const bms::Chart& chart) {
    for(int side=0;side<2;++side)for(int key=0;key<10;++key)
        provider.setBeatorajaHostNumber(450+side*10+key,gBeatorajaLaneMap[static_cast<std::size_t>(side)][static_cast<std::size_t>(key)]);
    captureBeatorajaTableTexts(provider,&chart);
}
// 372 / 373: how far off this play's judged presses were on average, in ms and hundredths.
void captureBeatorajaAverageError(soluthm::skin::SkinDataProvider& provider) {
    const auto hundredths=static_cast<std::int64_t>(std::floor(std::min(gTimingStats.meanAbsolute(),1e6)*100+1e-6));
    provider.setBeatorajaHostNumber(372,hundredths/100);
    provider.setBeatorajaHostNumber(373,hundredths%100);
}
// BMZ's statistics of the day on music select: numbers 1930-1942, rank text 1943, last played titles 1950-1959.
void captureBmzDailyStats(soluthm::skin::SkinDataProvider& provider) {
    static const bms::history::RecentStats none;
    const bool today=localDayStart(static_cast<long long>(std::time(nullptr)))==gHistorySets.today;
    const auto& stats=today?gHistorySets.stats:none;
    provider.setBeatorajaHostNumber(1930,stats.plays);
    provider.setBeatorajaHostNumber(1931,stats.clears);
    std::int64_t judged=0;
    for(int grade=0;grade<5;++grade){
        const auto count=static_cast<std::int64_t>(stats.judgements[static_cast<std::size_t>(grade)]);
        provider.setBeatorajaHostNumber(1932+grade,count);
        if(grade<4)judged+=count; // BMZ leaves POOR and the empty POORs out of what the day's rates divide by
    }
    provider.setBeatorajaHostNumber(1937,static_cast<std::int64_t>(stats.emptyPoors));
    provider.setBeatorajaHostNumber(1938,judged);
    provider.setBeatorajaHostNumber(1939,judged+stats.judgements[4]+stats.emptyPoors);
    provider.setBeatorajaHostNumber(1940,static_cast<std::int64_t>(stats.ex));
    provider.setBeatorajaHostNumber(1941,judged*2);
    provider.setBeatorajaHostNumber(1942,judged>0?std::clamp<std::int64_t>(stats.ex*10000/(judged*2),0,10000):0); // 10000 = 100%
    constexpr std::array ranks{L"F",L"E",L"D",L"C",L"B",L"A",L"AA",L"AAA"}; // by ninths of the EX rate, from 2/9 up
    const auto ninths=judged>0?static_cast<int>(std::clamp<std::int64_t>(stats.ex*9/(judged*2),1,8)):1;
    provider.setBeatorajaHostText(1943,ranks[static_cast<std::size_t>(ninths-1)]);
    // Titles are looked up again only when the plays or the library change.
    static std::array<std::wstring,bms::history::RecentStats::chartLimit> titles;
    static std::uint64_t revision=~std::uint64_t{};static const void* library{};static std::size_t charts{};static bool shownToday{};
    if(gChartRecordKeys.size()==gCharts.size()&&(revision!=gHistoryStatsRevision||library!=gChartRecordKeys.data()||charts!=gCharts.size()||shownToday!=today)){
        revision=gHistoryStatsRevision;library=gChartRecordKeys.data();charts=gCharts.size();shownToday=today;
        for(auto& title:titles)title.clear();
        if(!stats.charts.empty())for(std::size_t i=0;i<gChartRecordKeys.size();++i)
            for(std::size_t slot=0;slot<stats.charts.size()&&slot<titles.size();++slot)
                if(titles[slot].empty()&&stats.charts[slot]==gChartRecordKeys[i])
                    titles[slot]=gCharts[i].subtitle.empty()?gCharts[i].title:gCharts[i].title+L" "+gCharts[i].subtitle;
    }
    for(std::size_t slot=0;slot<titles.size();++slot)provider.setBeatorajaHostText(1950+static_cast<int>(slot),titles[slot]);
}
// The ranking as the result shows it: from the row the player scrolled to, or the opening row of a new answer.
std::shared_ptr<const soluthm::skin::IrRankingView> resultRankingView() {
    static std::shared_ptr<const soluthm::skin::IrRankingView> from,shown;
    const auto view=irSkinView();
    if(from!=view){
        from=view;shown=view;
        if(!gResultRankingScrolled)gResultRankingOffset=view->openingOffset();
    }
    // An empty answer on the way (a refresh) keeps the player's place for the next one.
    const auto offset=std::min(gResultRankingOffset,view->rowCount?view->rowCount-1:std::size_t{});
    if(shown->offset!=offset){
        auto moved=std::make_shared<soluthm::skin::IrRankingView>(*view);
        moved->offset=offset;shown=std::move(moved);
    }
    return shown;
}
bool captureSoluthmSkinData(soluthm::skin::SkinDataProvider& provider) {
    HUD_SCOPE(Snapshot);
    if(GetCurrentThreadId()!=gSkinDataOwnerThread)return false;
    using namespace soluthm::skin;
    const auto screen=(gPlaying||gPlaybackLoad.preparing())?ScreenKind::Play:gShowingResult?ScreenKind::Result:ScreenKind::Select;
    provider.beginFrame(screen);
    if(screen==ScreenKind::Select)provider.resetBeatorajaSelectRefs();
    // beatoraja's LNMODE sprite shares three cells between AUTO and FORCE.
    int lnCell=gLnChoice%3;
    if(screen!=ScreenKind::Select && gActiveChartIndex>=0 && gActiveChartIndex<int(gCharts.size()))
        lnCell=static_cast<int>(gCharts[gActiveChartIndex].longNoteMode)-1;
    provider.setBeatorajaSelectEventIndex(308,lnCell);
    // The lane option on every screen: beatoraja 42/43 (0..9) and BMZ's arrange index 344/345 (same cells; BMZ's
    // F-RANDOM 10 and MF-RANDOM 11 are not Soluthm options). A replay shows the option it was played with.
    if(screen!=ScreenKind::Select){
        // The result names what was played: a course or a retry can differ from the setting.
        const bool result=screen==ScreenKind::Result;
        const int laneOption=result?static_cast<int>(gPlayLaneOption):gReplay?gReplay->laneOption:static_cast<int>(gLaneOption);
        const int laneOption2P=result?static_cast<int>(gPlayLaneOption2P):gReplay?gReplay->laneOption2P:static_cast<int>(gLaneOption2P);
        provider.setBeatorajaSelectEventIndex(40,beatorajaGaugeType(shownGaugeMode()));
        provider.setBeatorajaSelectEventIndex(54,gPlayDpOption==bms::DpOption::Ghost?0:static_cast<int>(gPlayDpOption));
        if(result&&gActiveChartIndex>=0&&gActiveChartIndex<int(gCharts.size()))
            provider.setBeatorajaSelectEventIndex(90,isIgnoredChart(gCharts[gActiveChartIndex])?2:isFavoriteChart(gCharts[gActiveChartIndex])?1:0);
        for(const auto [ids,option]:{std::pair{std::pair{42,344},laneOption},std::pair{std::pair{43,345},laneOption2P}}){
            const int cell=bms::beatorajaLaneOptionCell(bms::laneOptionFromInt(option));
            provider.setBeatorajaSelectEventIndex(ids.first,cell);provider.setBeatorajaSelectEventIndex(ids.second,cell);
        }
    }
    provider.setWide(BindingId::PlayerName,displayPlayerName());
    provider.setBeatorajaHostNumber(1902,gGreenTarget); // BMZ: the FLOATING green number target, 0 when off
    if(screen==ScreenKind::Select&&gBeatorajaSelectSkin.active()){
        const int row=selectedIndex();
        captureBeatorajaTableTexts(provider,row>=0&&row<static_cast<int>(gCharts.size())?&gCharts[static_cast<std::size_t>(row)]:nullptr);
        captureBmzDailyStats(provider);
    }
    if(screen==ScreenKind::Select){
        constexpr std::array<const wchar_t*,4> judgementNames{L"BASIC",L"EASY",L"NORMAL",L"HARD"};
        provider.setWide(BindingId::SelectSpeedText,number(gNoteSpeed,2)+L"x");
        provider.setWide(BindingId::SelectJudgementText,judgementNames[static_cast<size_t>(gJudgementProfile)]);
        provider.setWide(BindingId::SelectGaugeMode,activeGaugeModeText());
        provider.setWide(BindingId::SelectKeyMode,bms::keyModeFilterLabel(gKeyModeFilter));
        provider.set(BindingId::SelectAccuracyLimit,static_cast<std::int64_t>(gAccuracyLimit));
        provider.setWide(BindingId::SelectAccuracyLimitText,accuracyLimitLabels[static_cast<size_t>(gAccuracyLimit)]);
        const int selected=selectedIndex();
        captureSongMemoSkinData(provider,selected);
        const PlayRecord* record=selected>=0&&selected<static_cast<int>(gCharts.size())?playRecordForChart(static_cast<size_t>(selected)):nullptr;
        provider.setWide(BindingId::SelectRecordBestScore,record?L"BEST "+groupedRecordScore(record->bestAccuracyScore):L"NO RECORD");
        provider.setWide(BindingId::SelectRecordBestRank,record?L"RANK "+std::wstring(ResultScore::rankForScore(record->bestAccuracyScore)):L"");
        provider.setWide(BindingId::SelectRecordClearType,record?(record->cleared?L"CLEAR":L"FAILED"):L"");
        provider.setWide(BindingId::SelectRecordMaxCombo,record?L"MAX COMBO "+std::to_wstring(record->maxCombo):L"");
    }
    {
        SYSTEMTIME local{};GetLocalTime(&local);
        provider.set(BindingId::ClockYear,static_cast<std::int64_t>(local.wYear));provider.set(BindingId::ClockMonth,static_cast<std::int64_t>(local.wMonth));
        provider.set(BindingId::ClockDay,static_cast<std::int64_t>(local.wDay));provider.set(BindingId::ClockHour,static_cast<std::int64_t>(local.wHour));
        provider.set(BindingId::ClockMinute,static_cast<std::int64_t>(local.wMinute));provider.set(BindingId::ClockSecond,static_cast<std::int64_t>(local.wSecond));
        FILETIME created{},exited{},kernel{},user{},now{};
        if(GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user)){
            GetSystemTimeAsFileTime(&now);
            const auto ticks=[](FILETIME t){return (static_cast<std::uint64_t>(t.dwHighDateTime)<<32)|t.dwLowDateTime;};
            const auto up=static_cast<std::int64_t>(ticks(now)>ticks(created)?(ticks(now)-ticks(created))/10000000:0);
            provider.set(BindingId::AppUptimeHour,up/3600);provider.set(BindingId::AppUptimeMinute,up/60%60);provider.set(BindingId::AppUptimeSecond,up%60);
        }
    }
    if(screen==ScreenKind::Play){constexpr std::array<const wchar_t*,4> names{L"BASIC",L"EASY",L"NORMAL",L"HARD"};provider.setWide(BindingId::PlayJudgementProfile,names[static_cast<size_t>(gJudgementProfile)]);}
    if(screen==ScreenKind::Play){
        provider.set(BindingId::PlayAccuracyLimit,static_cast<std::int64_t>(gAccuracyLimit));
        provider.setWide(BindingId::PlayAccuracyLimitText,accuracyLimitLabels[static_cast<size_t>(gAccuracyLimit)]);
        provider.set(BindingId::PlayAccuracyLimitActive,accuracyLimitArmed());
    }
    const int index=screen==ScreenKind::Select?selectedIndex():gActiveChartIndex;
    if((!gLoading||gPlaybackLoad.preparing())&&!gStartupSplash&&index>=0&&index<static_cast<int>(gCharts.size())) {
        const auto& chart=gCharts[static_cast<std::size_t>(index)];
        provider.setWide(BindingId::SongTitle,chart.title);
        provider.setWide(BindingId::SongArtist,chart.artist);
        if(screen==ScreenKind::Select||screen==ScreenKind::Play){
            provider.setWide(BindingId::SongSubtitle,chart.subtitle);
            provider.setWide(BindingId::SongFullTitle,chart.subtitle.empty()?chart.title:chart.title+L" "+chart.subtitle);
            provider.setWide(BindingId::SongSubartist,chart.subartist);
            provider.setWide(BindingId::SongFullArtist,chart.subartist.empty()?chart.artist:chart.artist+L" "+chart.subartist);
        }
        provider.setWide(BindingId::SongGenre,chart.genre.empty()?uiText(L"장르 미표기"):chart.genre);
        provider.setWide(BindingId::ChartLevelText,chart.playLevel);
        if(screen==ScreenKind::Select)provider.set(BindingId::ChartDifficultyColor,static_cast<std::int64_t>(songDifficultyColor(chart)));
        if(const auto level=bms::numericPlayLevel(chart))provider.set(BindingId::ChartLevel,*level);
        double bpm=chart.initialBpm;
        if(screen==ScreenKind::Play) {
            if(gSkinApplication.isBeatoraja()) {
                BeatorajaPlayState state;if(gCourse.active()){state.courseStage=int(gCourse.stage());state.courseFinal=gCourse.finalStage();}
                state.keyMode=beatorajaKeyMode(chart.mode);
                state.gaugeType=beatorajaGaugeType(shownGaugeMode());
                state.difficulty=chart.difficulty;
                state.autoplay=gAutoplay;state.paused=gPaused;state.replay=replaying();
                const auto bgaOutput=playBgaOutput(false);
                state.hasBga=bgaOutput.hasContent(!chart.bga.empty()||!chart.fallbackVideo.empty());state.bgaEnabled=bgaOutput.visible(bgaShownBrightness());
                state.longNotes=chart.catalogSummary.hasLongNotes;state.gauge=gGrooveGauge.value();state.border=gGrooveGauge.chartBorder();
                state.cover=std::max(gLaneCoverPercent,gChartOptions.hidden==L"m-sudden"?gAuthoredCoverPercent:0);
                state.hidden=gLaneHiddenPercent;
                state.adjustingCover=gControls.modifierHeld()&&!gPaused;
                state.lift=std::min(0,gJudgeLineOffset); // LIFT only raises, like the note judge line
                state.timing=gTimingHint;
                state.timingScratch=gTimingHintScratch;state.timingKeys=gTimingHintKeys;
                state.loaded=gPlaying&&!gPlaybackLoad.preparing();
                state.practice=gPracticeStandby; // beatoraja STATE_PRACTICE: the setup only, not a run
                state.judgeRank=std::clamp(chart.rank,0,4); // beatoraja 180-184: the chart's #RANK, as on the select screen
                fillBeatorajaChartOptions(state,chart);
                {
                    const auto& tempos=chartTempoSummary(chart);
                    state.bpmChange=tempos.maxBpm-tempos.minBpm>1e-6;
                    const auto counts=gResultScore.judgementCounts();
                    std::uint64_t judged=0;
                    for(std::size_t i=0;i<counts.size()&&i<6;++i){judged+=counts[i];if(counts[i]>0)state.judgeExists|=1<<i;}
                    if(gResultScore.emptyPoorCount()>0)state.judgeExists|=1<<5; // beatoraja's MS
                    if(judged>0){
                        const auto ninths=static_cast<int>(gResultScore.exScore()*9/(judged*2));
                        state.playRank=std::clamp(8-ninths,0,7);
                    }
                }
                if(!gChartOptions.crazy.contains(L"hidjudge")&&gSkinJudgementGrade>=0&&
                    (gPaused||std::chrono::steady_clock::now()<gJudgementUntil))
                    state.judgement=gBeatorajaEmptyPoor?5:gSkinJudgementGrade;
                if(gBeatorajaLastGauge>=0&&state.gauge>gBeatorajaLastGauge)gSkinApplication.setBeatorajaTimer(42,true,true);
                gSkinApplication.setBeatorajaTimer(44,state.gauge>=100);
                gBeatorajaLastGauge=state.gauge;
                for(int lane=0;lane<bms::maxLanes;++lane){
                    const int slot=beatorajaTimerSlot(lane);
                    if(slot<0)continue;
                    const auto& hold=gHolds[lane];
                    const bool held=gPlaying&&hold.active();
                    const bool hcn=held&&hold.noteIndex()<chart.notes.size()&&chart.notes[hold.noteIndex()].mode==bms::LongNoteMode::HCN;
                    gSkinApplication.setBeatorajaTimer(beatorajaKeyTimer(70,slot),held);
                    gSkinApplication.setBeatorajaTimer(beatorajaKeyTimer(250,slot),hcn&&gPressed[lane]);
                    gSkinApplication.setBeatorajaTimer(beatorajaKeyTimer(270,slot),hcn&&!gPressed[lane]);
                }
                // BMZ BPM CHANGE PREVIEW, only for a skin that asks for it: 19062 -> 19061, options 19064-19066 and
                // timer 19068, restarted for each change that comes within the skin's lead time.
                if(const int leadMs=gSkinApplication.bmzBpmChangePreviewLeadMs();leadMs>0){
                    const auto preview=gBmzBpmPreview.update(chart.tempos,chart.initialBpm,gPlayhead,leadMs/1000.);
                    const auto shown=[](double value){return static_cast<std::int64_t>(std::lround(std::clamp(value,-1e9,1e9)));};
                    provider.set(BindingId::PlayBpmPreviewFrom,preview.active?shown(preview.from):0);
                    provider.set(BindingId::PlayBpmPreviewTo,preview.active?shown(preview.to):0);
                    state.bpmPreview=!preview.active?0:preview.to>preview.from?1:-1;
                    if(preview.active!=(gBmzBpmPreviewShown!=SIZE_MAX)||(preview.active&&preview.index!=gBmzBpmPreviewShown))
                        gSkinApplication.setBeatorajaTimer(19068,preview.active,true);
                    gBmzBpmPreviewShown=preview.active?preview.index:SIZE_MAX;
                }
                state.ruleMode=playUsesLr2Judgement()?1:0;
                state.floating=gGreenTarget>0;
                state.selectHeld=gControls.held(bms::input::Button::Select);
                provider.setBeatorajaPlay(state);
                provider.setBeatorajaHostText(1,currentTargetName(gResultScore.noteCount()));
                captureBeatorajaPlayRefs(provider,chart);
                captureBeatorajaAverageError(provider);
                provider.setBeatorajaHostNumber(19170,gBeatorajaPerfectSide);
                for(std::size_t key=0;key<gBeatorajaKeyJudge.size();++key)
                    provider.setBeatorajaHostNumber(static_cast<int>(key<20?500+key:1490+key),gBeatorajaKeyJudge[key]);
            }
            // Last tempo at or before the playhead (the first one if none has started yet).
            const auto after=std::upper_bound(chart.tempos.begin(),chart.tempos.end(),gPlayhead,
                [](double time,const bms::TempoEvent& item){return time<item.timeSeconds;});
            if(!chart.tempos.empty())bpm=(after==chart.tempos.begin()?chart.tempos.front():*std::prev(after)).bpm;
        }
        provider.set(BindingId::SongBpm,bpm);
        if(screen==ScreenKind::Play) {
            provider.set(BindingId::PlayCombo,static_cast<std::int64_t>(gFeedback.combo()));
            provider.set(BindingId::PlayMaxCombo,static_cast<std::int64_t>(gFeedback.maxCombo()));
            provider.set(BindingId::PlayExScore,static_cast<std::int64_t>(gResultScore.exScore()));
            if(gSkinApplication.isBeatoraja()){
                const auto counts=gResultScore.judgementCounts();
                const std::array ids{BindingId::ResultPerfect,BindingId::ResultGreat,BindingId::ResultGood,BindingId::ResultBad,BindingId::ResultPoor};
                for(std::size_t i=0;i<ids.size()&&i<counts.size();++i)provider.set(ids[i],static_cast<std::int64_t>(counts[i]));
                provider.set(BindingId::ResultTotalNotes,static_cast<std::int64_t>(gResultScore.noteCount()));
            }
            const double minBpm=chartTempoSummary(chart).minBpm,maxBpm=chartTempoSummary(chart).maxBpm;
            const auto skinInteger=[](double value){
                return static_cast<std::int64_t>(std::clamp(value,0.0,double(INT32_MAX)));
            };
            provider.set(BindingId::PlayMinBpm,skinInteger(minBpm));
            provider.set(BindingId::PlayMaxBpm,skinInteger(maxBpm));
            provider.set(BindingId::PlayCurrentBpm,skinInteger(bpm));
            if(gSkinApplication.isBeatoraja())captureBeatorajaPlayNumbers(provider,chart,bpm,minBpm,maxBpm);
            provider.set(BindingId::PlayBeatorajaGauge,skinInteger(gGrooveGauge.value()));
            provider.set(BindingId::PlayBeatorajaPoint,gResultScore.beatorajaPoint(chart.mode,gFeedback.maxCombo()));
            provider.set(BindingId::PlayScore,static_cast<std::int64_t>(gResultScore.value()));
            provider.set(BindingId::PlayGauge,gGrooveGauge.value());
            provider.setWide(BindingId::PlayGaugeMode,activeGaugeModeText());
            provider.set(BindingId::PlayPaused,gPaused);provider.set(BindingId::PlayKeyGuide,skinKeyGuideShown());
            if(!gChartOptions.crazy.contains(L"hidjudge")&&!gJudgementText.empty()&&gSkinJudgementGrade>=0){
                provider.set(BindingId::PlayJudgementGrade,static_cast<std::int64_t>(gSkinJudgementGrade));
                provider.set(BindingId::PlayJudgementAge,std::chrono::duration<double>(std::chrono::steady_clock::now()-gSkinJudgementAt).count());}
            if(skinNeedsJudgementText()&&!gChartOptions.crazy.contains(L"hidjudge") && !gJudgementText.empty() && std::chrono::steady_clock::now()<gJudgementUntil){provider.setWide(BindingId::PlayJudgement,gJudgementText);provider.setWide(BindingId::PlayJudgementCombo,combinedJudgementText(gJudgementText,gFeedback.combo()));}
        } else if(screen==ScreenKind::Result) {
            provider.set(BindingId::ResultScore,static_cast<std::int64_t>(gResultScore.value()));
            provider.setWide(BindingId::ResultRank,gResultScore.rank());
            provider.setWide(BindingId::ResultClearType,gPractice.enabled?L"PRACTICE":gAutoplay?L"AUTO PLAY":replaying()?L"REPLAY":gResultGaugeFailed?L"FAILED":gResultGaugeCleared?L"CLEAR":L"NO CLEAR");
            provider.set(BindingId::ResultMaxCombo,static_cast<std::int64_t>(gFeedback.maxCombo()));
            provider.set(BindingId::ResultCleared,gResultGaugeCleared);
            const bool courseResult=beatorajaCourseResultShowing();
            if(gBeatorajaResultSkin.active()||courseResult) {
                // Beatoraja result refs (docs/BeatorajaSkinSupport.md): judgement counts, EX score, rate and rank options.
                // The course result reads the same refs from the whole run's totals.
                const auto& totals=gCourse.totals();
                const bool cleared=courseResult?gCourse.state()==bms::course::State::Cleared:gResultGaugeCleared;
                const auto counts=courseResult?totals.judgements:gResultScore.judgementCounts();
                const std::array ids{BindingId::ResultPerfect,BindingId::ResultGreat,BindingId::ResultGood,BindingId::ResultBad,BindingId::ResultPoor};
                for(std::size_t i=0;i<ids.size();++i)provider.set(ids[i],static_cast<std::int64_t>(counts[i]));
                if(!courseResult){ // course totals keep BP only, not the empty POORs on their own
                    provider.set(BindingId::PlayMiss,static_cast<std::int64_t>(gResultScore.emptyPoorCount()));
                    provider.set(BindingId::PlayEarlyMiss,static_cast<std::int64_t>(gResultScore.emptyPoors(true)));
                    provider.set(BindingId::PlayLateMiss,static_cast<std::int64_t>(gResultScore.emptyPoors(false)));
                }
                const long long ex=courseResult?totals.exScore:gResultScore.exScore(),notes=courseResult?totals.noteCount:gResultScore.noteCount();
                provider.set(BindingId::ResultExScore,static_cast<std::int64_t>(ex));
                provider.set(BindingId::ResultTotalNotes,static_cast<std::int64_t>(notes));
                provider.set(BindingId::ResultBeatorajaPoint,courseResult?static_cast<std::int64_t>(totals.points()):gResultScore.beatorajaPoint(chart.mode,gFeedback.maxCombo()));
                const double rate=notes>0?std::clamp(ex*100.0/(notes*2.0),0.0,100.0):0.0;
                const auto hundredths=static_cast<std::int64_t>(std::floor(rate*100+1e-6));
                provider.set(BindingId::ResultRate,hundredths/100);
                provider.set(BindingId::ResultRateDecimal,hundredths%100);
                const auto setRate=[&](std::initializer_list<int> whole,std::initializer_list<int> decimals,std::optional<int> score){
                    std::optional<std::int64_t> value;
                    if(score&&notes>0)value=std::clamp<std::int64_t>(*score*10000LL/(notes*2),0,10000);
                    for(const int ref:whole)provider.setBeatorajaHostNumber(ref,value?std::optional<std::int64_t>(*value/100):std::nullopt);
                    for(const int ref:decimals)provider.setBeatorajaHostNumber(ref,value?std::optional<std::int64_t>(*value%100):std::nullopt);
                };
                setRate({155},{156},static_cast<int>(ex));
                setRate({183},{184},gBeatorajaResultBest.exScore); // before this play; blank without a record
                provider.setBeatorajaHostText(1,currentTargetName(static_cast<int>(std::clamp<long long>(notes,0,INT32_MAX))));
                provider.setBeatorajaHostNumber(407,static_cast<std::int64_t>(std::fmod(std::floor(gGrooveGauge.value()*10+1e-6),10.)));
                if(courseResult){
                    // The course's charts, as music select lists them (150-159). Table texts and arrangements name one chart.
                    // The last stage's result was the same screen, so what it filled is still there: clear it.
                    captureBeatorajaTableTexts(provider,nullptr);
                    for(int ref=450;ref<470;++ref)provider.setBeatorajaHostNumber(ref,std::nullopt);
                    for(const int ref:{350,351,352,353,354,368,372,373})provider.setBeatorajaHostNumber(ref,std::nullopt);
                    const auto charts=bms::course::resolve(gCourse.course(),gCourseLibrary);
                    for(std::size_t i=0;i<10;++i){
                        const auto* stage=i<charts.size()&&charts[i]>=0&&static_cast<std::size_t>(charts[i])<gCharts.size()?&gCharts[static_cast<std::size_t>(charts[i])]:nullptr;
                        provider.setBeatorajaHostText(150+static_cast<int>(i),stage?(stage->subtitle.empty()?stage->title:stage->title+L" "+stage->subtitle):
                            i<charts.size()?uiText(L"미보유 채보"):std::wstring{});
                    }
                } else {
                    captureBeatorajaPlayRefs(provider,chart);
                    captureBeatorajaAverageError(provider);
                    const auto& kinds=beatorajaNoteKinds(chart);
                    for(std::size_t i=0;i<kinds.size();++i)provider.setBeatorajaHostNumber(350+static_cast<int>(i),kinds[i]);
                    provider.setBeatorajaHostNumber(368,static_cast<std::int64_t>(std::clamp(chart.total,0.,1e9)));
                }
                const auto& [mainBpm,minBpm,maxBpm]=chartTempoSummary(chart);
                provider.set(BindingId::PlayMinBpm,static_cast<std::int64_t>(std::clamp(minBpm,0.0,double(INT32_MAX))));
                provider.set(BindingId::PlayMaxBpm,static_cast<std::int64_t>(std::clamp(maxBpm,0.0,double(INT32_MAX))));
                provider.setBeatorajaHostNumber(92,static_cast<std::int64_t>(std::clamp(mainBpm,0.0,double(INT32_MAX))));
                const auto length=static_cast<std::int64_t>(std::clamp(chart.durationSeconds,0.,1e6));
                provider.setBeatorajaHostNumber(1163,length/60);
                provider.setBeatorajaHostNumber(1164,length%60);
                provider.setBeatorajaHostNumber(154,beatorajaNextRankDiff(static_cast<int>(ex),static_cast<int>(notes*2)));
                if(courseResult){
                    provider.setWide(BindingId::SongTitle,gCourse.course().name);provider.setWide(BindingId::SongSubtitle,L"");
                    provider.setWide(BindingId::SongFullTitle,gCourse.course().name);
                } else {
                    if (const auto rank = irSkinView()->rank) provider.set(BindingId::ResultIrRank, static_cast<std::int64_t>(*rank));
                    provider.setWide(BindingId::SongSubtitle,chart.subtitle);
                    provider.setWide(BindingId::SongFullTitle,chart.subtitle.empty()?chart.title:chart.title+L" "+chart.subtitle);
                }
                provider.setWide(BindingId::SongSubartist,chart.subartist);
                provider.setWide(BindingId::SongFullArtist,chart.subartist.empty()?chart.artist:chart.artist+L" "+chart.subartist);
                const auto ranking=courseResult?nullptr:resultRankingView();
                provider.setBeatorajaRate(BeatorajaRate::RankingPosition,ranking&&ranking->rowCount?double(ranking->offset)/double(ranking->rowCount):0.);
                provider.setInternetRanking(ranking);
                BeatorajaPlayState state;if(gCourse.active()){state.courseStage=int(gCourse.stage());state.courseFinal=gCourse.finalStage();}
                // Beatoraja ranks by EX ratio in ninths: AAA >= 8/9 ... E >= 2/9, else F.
                const int ninths=notes>0?static_cast<int>(std::floor(ex*9.0/(notes*2.0)+1e-9)):0;
                state.resultRank=std::clamp(8-ninths,0,7);
                state.playRank=state.resultRank;
                state.resultCleared=cleared;
                // The chart that was played (a course: its last one), as on the play screen.
                state.keyMode=beatorajaKeyMode(chart.mode);
                state.judgeRank=std::clamp(chart.rank,0,4);
                fillBeatorajaChartOptions(state,chart);
                state.longNotes=chart.catalogSummary.hasLongNotes;
                state.bpmChange=maxBpm-minBpm>1e-6;
                state.hasBga=!chart.bga.empty()||!chart.fallbackVideo.empty();state.bgaEnabled=bgaShownBrightness()>0;
                state.stageFile=gBeatorajaResultArtwork.stageFile;state.backBmp=gBeatorajaResultArtwork.backBmp;
                state.gauge=gGrooveGauge.value();state.border=gGrooveGauge.chartBorder();
                for(std::size_t i=0;i<counts.size();++i)if(counts[i]>0)state.judgeExists|=1<<i;
                if(!courseResult&&gResultScore.emptyPoorCount()>0)state.judgeExists|=1<<5; // beatoraja's MS
                if(!courseResult){
                    state.replay=gResultReplayKept[0];state.secondReplay=gResultReplayKept[1];
                    state.thirdReplay=gResultReplayKept[2];state.fourthReplay=gResultReplayKept[3];
                    for(std::size_t slot=0;slot<gResultReplaySaved.size();++slot)if(gResultReplaySaved[slot])state.replaySaved|=1u<<slot;
                }
                state.autoplay=gAutoplay;state.difficulty=chart.difficulty;
                state.gaugeType=beatorajaGaugeType(shownGaugeMode());
                state.ruleMode=playUsesLr2Judgement()?1:0;
                state.floating=gGreenTarget>0;
                state.selectHeld=gControls.held(bms::input::Button::Select);
                captureBeatorajaJudgeTotals(provider);
                provider.set(BindingId::PlayDiffNextBorder,static_cast<std::int64_t>(bmzNextBorderDiff(int(ex),int(notes))));
                // Best before this play and the difference (beatoraja hides these without a record).
                const auto& best=gBeatorajaResultBest;
                const auto miss=static_cast<std::int64_t>(courseResult?totals.missCount:gResultScore.missCount());
                const auto combo=static_cast<std::int64_t>(courseResult?totals.maxCombo:gFeedback.maxCombo());
                provider.set(BindingId::ResultMissCount,miss);
                if(best.exScore){provider.set(BindingId::ResultBestExScore,std::int64_t(*best.exScore));provider.set(BindingId::ResultDiffBest,std::int64_t(ex)-*best.exScore);}
                // The target this play raced against (beatoraja 121 / 151) and the final difference (153).
                const int target=currentTargetExScore(best.exScore,static_cast<int>(std::clamp<long long>(notes,0,INT32_MAX)));
                provider.set(BindingId::ResultTargetExScore,std::int64_t(target));
                setRate({122,157},{123,158},target);
                provider.set(BindingId::ResultDiffTarget,std::int64_t(ex)-target);
                compareBeatorajaResult(state,{int(ex),int(combo),int(miss),int(notes*2),best.exScore,best.maxCombo,best.missCount,target});
                if(courseResult)state.resultUpdated&=~6u,state.resultEqual&=~6u; // a course record keeps no combo or miss count
                if(gAutoplay)state.resultUpdated=state.resultEqual=0; // nothing was scored
                provider.setBeatorajaPlay(state);
                {
                    const double maxEx=notes*2.,score=maxEx>0?ex/maxEx:0,bestRate=maxEx>0?best.exScore.value_or(0)/maxEx:0,targetRate=maxEx>0?target/maxEx:0;
                    for(const auto [slot,value]:{std::pair{BeatorajaRate::Score,score},std::pair{BeatorajaRate::ScoreNow,score},std::pair{BeatorajaRate::Best,bestRate},
                        std::pair{BeatorajaRate::BestNow,bestRate},std::pair{BeatorajaRate::Target,targetRate},std::pair{BeatorajaRate::TargetNow,targetRate}})
                        provider.setBeatorajaRate(slot,value);
                }
                if(best.played&&best.maxCombo){provider.set(BindingId::ResultBestMaxCombo,std::int64_t(*best.maxCombo));provider.set(BindingId::ResultDiffMaxCombo,combo-*best.maxCombo);}
                if(best.missCount){provider.set(BindingId::ResultBestMissCount,std::int64_t(*best.missCount));provider.set(BindingId::ResultDiffMissCount,miss-*best.missCount);}
                PlayRecord thisPlay;thisPlay.played=true;thisPlay.cleared=cleared;thisPlay.bestKnownClear=currentClearInfo(cleared);
                provider.set(BindingId::ResultClearLamp,static_cast<std::int64_t>(beatorajaLamp(&thisPlay)));
                provider.set(BindingId::ResultBestClearLamp,static_cast<std::int64_t>(best.lamp));
                provider.setBeatorajaTimingDistribution(courseResult?nullptr:gBeatorajaResultTiming);
                // No course-wide gauge or judgement history is kept, so the course result has no graphs.
                if(!courseResult&&gBeatorajaResultSkin.usesBeatorajaGraphs()){
                    captureBeatorajaGraphs(provider,chart,mainBpm,true);
                    provider.setBeatorajaGraph(4,gBeatorajaResultGauge);
                }
            }
        }
    }
    if (screen == ScreenKind::Select && index < 0 && !gLoading && !gStartupSplash &&
        isCustomRandomListRow(ListView_GetNextItem(gList, -1, LVNI_SELECTED))) {
        provider.setWide(BindingId::SongTitle, gCustomRandomTitle);
        provider.setWide(BindingId::SongFullTitle, gCustomRandomTitle);
    }
    provider.endFrame();
    return true;
}
#endif

namespace {
#include "QuitHold.inl"
#include "PlayerLoop.inl"
#include "PlayerStartup.inl"
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    if (const auto result = handlePlayerArguments()) return *result;
    const int exitCode = runPlayer(instance, show);
    // After runPlayer, so the settings gate is released before the next process takes it.
    if (gRestartForProfile) {
        std::wstring self(32768, L'\0');
        self.resize(GetModuleFileNameW(nullptr, self.data(), static_cast<DWORD>(self.size())));
        std::wstring command = GetCommandLineW();
        STARTUPINFOW startup{sizeof(startup)};
        PROCESS_INFORMATION process{};
        if (CreateProcessW(self.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                executableFolder().c_str(), &startup, &process)) {
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
        }
    }
    return exitCode;
}
