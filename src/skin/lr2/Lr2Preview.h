#pragma once
#include "Lr2ImageModel.h"
#include "Lr2ScreenState.h"
#include "Lr2FrameScale.h"
#include "../IrRankingView.h"
#include <map>
#include <memory>
#include <span>

struct ID2D1DeviceContext;
struct ID2D1Bitmap;

namespace soluthm::skin::lr2 {
struct PlayLane { int left{}, right{}, noteBottom{}, noteHeight{}; };
struct NoteSprite { ID2D1Bitmap* bitmap{}; float x{}, y{}, width{}, height{}; };
// One side of a BATTLE screen: what the 1P or the 2P copy of the chart scored so far.
struct BattleSide {
    std::array<int,5> judgementCounts{};
    int emptyPoors{},combo{},maxCombo{},points{},exScore{},noteCount{},judgedNotes{};
    double fullComboAge=-1; // timers 48 / 49
    // The gauge of the side, used for 2P in a ghost battle.
    double gauge{},gaugeIncreaseAge=-1,gaugeMaxAge=-1;
    bool hardGauge{};
};
struct PlayFrame {
    // A battle play screen (types 12, 13): numbers 100-114 and 120-134, the combos, ranks and score bars answer
    // for each side; the gauge is one, so the 2P side repeats it, except in a ghost battle (option 623), where
    // the 2P side is the ghost's own play. A result screen keeps its usual values.
    bool battle{},ghost{};
    std::array<BattleSide,2> sides{};
    bool versus() const noexcept {return battle&&!result;}
    int comboOf(int side) const noexcept {return versus()?sides[side?1:0].combo:combo;}
    bool ghostSide(int side) const noexcept {return versus()&&ghost&&side==1;}
    double gaugeOf(int side) const noexcept {return ghostSide(side)?sides[1].gauge:gauge;}
    bool hardGaugeOf(int side) const noexcept {return ghostSide(side)?sides[1].hardGauge:hardGauge;}
    // Indexed by LR2 lane (0-9 1P, 10-19 2P), matching timers 50-69, 70-89, 100-119 and 120-139.
    std::array<double,maxPlayLanes> keyOn{}, keyOff{}, hold{}, bomb{};
    std::array<int,5> judgementCounts{};
    int emptyPoors{}; // in the POOR and BP numbers, not in judged notes or combo breaks
    std::span<const float> measureOffsets;
    double judgementAge=-1, readyAge=-1, playAge=-1, gaugeIncreaseAge=-1, gaugeMaxAge=-1;
    // Before the song: false while loading (option 80/81), and the load bar (graph 2).
    bool loaded=true;
    float loadProgress=1.f;
    // The drawn lane cover, 0 open to 1 closed (sliders 4 and 5). laneCover stays the setting.
    float laneCoverShare{};
    // Milliseconds since the last beat, or -1 outside play.
    double rhythmAge=-1;
    // Notes judged so far; the "current rank" options rate the score against these only.
    int judgedNotes{};
    // A result screen: its graph and score-update timers run from the start of the scene.
    bool result{};
    // Internet ranking of the played chart (numbers 179-182 and its options); null while signed out.
    std::shared_ptr<const IrRankingView> ir;
    // Milliseconds since the play failed, since the closing fade began and since the full combo; -1 before.
    double failedAge=-1, fadeoutAge=-1, fullComboAge=-1;
    // For the result screen: the gauge over the whole song at even intervals, 0 to 100, with -1 where
    // the play never got to; and the best max combo before this play, or -1.
    std::vector<float> gaugeHistory;
    // The result screen's EX score over the same intervals, as 0 to 100 of the chart's maximum, -1 likewise.
    std::vector<float> scoreHistory;
    // Where the chart changes from GAUGECHART index 0 (below) to index 1 (this value and above): the
    // gauge's clear border, or 0 for a gauge that fails when empty.
    float gaugeBorder=80;
    int bestMaxCombo=-1;
    std::optional<int> bestExScore;
    // MY BEST before this play for the result's target numbers (120-134) and previous min BP (176):
    // its score points, judgements and lowest miss count. Empty when the record does not hold them.
    std::optional<int> bestPoints, bestMissCount;
    std::optional<std::array<int,5>> bestJudgements;
    // EX score the play aims at (LR2's MY BEST target): the best before this play, or 0 without one.
    int targetExScore{};
    // Result numbers 45-49: the level of the first chart of each difficulty filed with the played one, or -1.
    std::array<int,5> folderLevels{-1,-1,-1,-1,-1};
    // Course result numbers 250-259: each stage's level, or -1.
    std::array<int,10> courseLevels{};
    // Option 39 (score graph shown) and 38 (hidden).
    bool scoreGraph=true;
    // Built-in offsets 1 and 2: the 1P and 2P turntable rotation in degrees.
    std::array<float,2> turntableAngle{};
    // Part of the chart judged so far, 0 to 1: the "now" graphs and the target difference scale by it.
    double judgedShare() const noexcept {return noteCount>0?std::clamp(double(judgedNotes)/noteCount,0.,1.):0.;}
    // Fill ratio of a BARGRAPH type, or nothing when the type is not a play-screen graph.
    std::optional<float> graph(int type) const noexcept;
    double gauge{}, bpm{}, minBpm{}, maxBpm{}, elapsed{}, remaining{}, hiSpeed{};
    int judge=-1, combo{}, maxCombo{}, points{}, exScore{}, noteCount{}, laneCover{}, difficulty{};
    // The 2P side of a double play skin: its latest judgement and milliseconds since it.
    int judge2P=-1;
    double judgementAge2P=-1;
    // Keys of the chart being played: 7, 5, 14, 10 or 9.
    int keys=7;
    float judgeLineOffset{};
    bool bgaEnabled{}, bgaExtended{}, hardGauge{}, autoplay{}, replay{}, hasBga{}, hasLongNotes{};
    int bgaButton{}; // button 72: the BGA setting in LR2 order (OFF, ON, AUTOPLAY ONLY), as on the select screen
    bool autoScratch{},autoScratch2P{}; // options 54-57 and buttons 44 / 45: that side's scratch is played for the player
    int stage=289;      // the course stage option that is true (Lr2ScreenState.h stageOption)
    int courseKind{};   // options 290-293 (Lr2ScreenState.h courseKindOption)
    // The chart being played, fixed for the play: its record's lamp before it (options 100-105, as
    // SelectFrame::clearLamp), #RANK (180-183, -1 unknown), and #STAGEFILE and #BACKBMP (190/191, 194/195).
    int clearLamp{}, judgeRank=-1;
    bool stageFile{}, backBmp{};
    // Play numbers 12 (judge offset in ms), 96 (level, -1 unknown), 77 and 80-84 (the record's play count
    // and best judgements, as on the select screen).
    int judgeTiming{}, playLevel=-1;
    std::optional<int> playCount;
    std::optional<std::array<int,5>> recordJudgements;
    // The settings play-screen buttons show, as their select-screen cells.
    int gaugeCell{}, laneOption{}, laneOption2P{}, hiSpeedFix{}, targetKind{};
    // Milliseconds since the last note was judged (timer 143), or -1.
    double finishAge=-1;
    // Play numbers 210/211 (the 1P and 2P latest judgement: 1 early, 2 late, 0 neither), 212 and 214 (early
    // and late presses so far). In play these IDs are the LR2 helper tools' FAST/SLOW set, not the internet
    // ranking ones the select screen has under the same numbers.
    std::array<int,2> fastSlow{};
    int fastCount{},slowCount{};
    // The miss picture of the BGA is up (options 248/268; 247/267 while it is not).
    bool poorBga{};
    // LR2HelperG numbers 302/303. A stopped scroll has no green number.
    std::optional<int> greenNumber;
    int whiteNumber{};
    bool adjustingCover{}, liftActive{}, hiddenCover{};
    // Cell of a play-screen button, or nothing for one this player does not understand.
    std::optional<int> buttonState(int id) const noexcept;
    ID2D1Bitmap* bga{};
    PlayFrame() {keyOn.fill(-1);keyOff.fill(-1);hold.fill(-1);bomb.fill(-1);courseLevels.fill(-1);}
    double timer(int id,double sceneMilliseconds) const noexcept;
    std::optional<bool> option(int id) const noexcept;
    std::optional<int> number(int id) const noexcept;
};
enum class DrawPass { All, BeforeNotes, AfterNotes, NativeBeforeNotes, OutputBeforeNotes };
struct ScreenData {
    std::array<std::wstring,7> songText; // LR2 string references 10 through 16.
    // Pictures 100 and 101: the chart's #STAGEFILE and #BACKBMP.
    std::filesystem::path stageImage,backImage;
    // String 1 on a play screen: the target's name.
    std::wstring targetName;
    // Other strings the screen answers, by ID: the result's lane options (63/64) and battle/flip (69/70).
    std::map<int,std::wstring> optionTexts;
    PlayFrame numbers;
};
struct SelectRow {
    std::wstring title,level;
    // lamp is 0 not played, 1 failed, 2 easy, 3 normal, 4 hard, 5 full combo.
    int body{},lamp{};
    // difficulty is 0 (unset) to 5; levelValue is the numeric play level or -1;
    // rank is 0 (no score), then 1 F up to 8 AAA.
    int difficulty{},levelValue=-1,rank{};
    int row=-1;
    bool levelAtDigits{}; // draw the level text centered where the skin puts its level digits
};
using SelectRows = std::array<SelectRow,maxSelectBars>;

struct SelectBanner {
    unsigned width{},height{};
    std::vector<std::uint8_t> pixels;
};
// The best record of the selected chart. A field the record does not hold is empty and is not drawn.
struct SelectRecord {
    std::optional<int> exScore, missCount, playCount, clearCount, maxCombo;
    // Number 70: the best score in LR2 points (200000 for every PGREAT).
    std::optional<int> points;
    std::optional<std::array<int,5>> judgements;
    // Notes the rates divide by: the chart's when known, else the count saved with the record.
    int noteCount{};
};
// Every saved play added up (select numbers 30-37).
struct SelectTotals {
    long long playCount{},clearCount{};
    std::array<long long,5> judgements{};
    long long playSeconds{};
};
// Event timers of the select, decide and result screens in milliseconds since each began, or -1.
struct ScreenTimers {
    double fadeout=-1;  // Timer 2: the closing fade.
    double skip=-1;     // Timer 3 on the decide screen: a key skipped it.
    // Timer 152 on the result screen (score update shown). Empty follows the scene clock (preview).
    std::optional<double> updateScore;
    // Timer 11 on the decide screen: since the song list last moved, which no decide screen restarts.
    double songBar=-1;
};
// One stage of a highlighted course. difficulty is -1 and level -1 when the library lacks the chart.
struct SelectCourseStage {
    int difficulty=-1, level=-1;
    std::wstring title,subtitle;
};
struct SelectFrame {
    ScreenData song;
    // Internet ranking of the selected chart: numbers 92-94, 200 and 210-219, options 50/51 and 601-608.
    IrRankingView ir;
    // A highlighted course row (option 3): its kind (290-293), its stage count (580+i: stage i+1 exists) and
    // its first five stages (difficulty 700-745, level 250-254, title 150-154, subtitle 160-164).
    bool courseRow{};
    int courseKind{}, courseStageCount{};
    std::array<SelectCourseStage,5> courseStages;
    SelectRecord record;
    std::filesystem::path banner;
    SelectRows rows;
    std::shared_ptr<const SelectRows> cachedRows;
    const SelectRows& songRows() const noexcept {return cachedRows?*cachedRows:rows;}
    bool songSelected{},hasBanner{};
    bool hasReplay{}; // The selected chart has a saved replay (options 196/197).
    bool favorite{};  // The selected chart is a favorite (button 90).
    bool ignored{}; // button 90's third cell
    int difficulty{},level=-1;
    // The selected chart's #PLAYLEVEL as written, for the tag panel (string 27).
    std::wstring levelText;
    // State of the selected chart. keys is 5, 7, 9, 10 or 14; judgeRank is #RANK (0 very hard .. 3 easy)
    // or -1; clearLamp is 0 not played, 1 failed, 2 easy, 3 normal, 4 hard, 5 full combo.
    int keys{},judgeRank=-1,clearLamp{};
    // Best score rank of the selected chart: 0 no score, then 1 F up to 8 AAA.
    int rank{};
    bool hasBga{},hasLongNotes{},bpmChange{};
    // Cell of the gauge button: LR2 orders groove, survival, death, easy, p-attack, g-attack.
    int gaugeCell{};
    // The clear lamp a clear would save (options 63-65): 2 easy, 3 normal, 4 hard. Not derived from the cell:
    // HAZARD shows in the DEATH cell but saves a hard lamp.
    int saveLamp=3;
    // The charts filed with the selected one, by difficulty 1 to 5: how many, and the level and clear lamp
    // (as clearLamp) of the first.
    std::array<int,5> folderCharts{},folderLevels{-1,-1,-1,-1,-1},folderLamps{};
    // Rows the list still has to travel after a move: 1 right after moving down one row, easing to 0.
    float scroll{};
    // Cursor in window pixels; negative when it is not over the window.
    float mouseX=-1,mouseY=-1;
    // Conditions this frame can answer; anything else is decided when the skin loads.
    std::optional<bool> option(int id) const noexcept;
    // Record numbers 71, 73 and 75-89; nothing for other IDs or when the record lacks the value.
    std::optional<int> recordNumber(int id) const noexcept;
    static bool isRecordNumber(int id) noexcept {return id==70||id==71||id==73||(id>=75&&id<=89);}
    // Totals of every record: 30 plays, 31 clears, 32 failures, 33-37 PG GR GD BD PR. Drawn with or without a song.
    SelectTotals totals;
    std::optional<int> totalNumber(int id) const noexcept;
    static bool isTotalNumber(int id) noexcept {return (id>=17&&id<=19)||(id>=30&&id<=37);}
    // Timer 2: milliseconds since a song was chosen and the screen began to fade out, or -1.
    double fadeoutAge=-1;
    // Fill ratio of a BARGRAPH type, or nothing when the type is not a select-screen graph.
    std::optional<float> graph(int type) const noexcept;
    // Highest level a level graph can show for the selected chart's key mode.
    int levelLimit() const noexcept {return keys==5||keys==10?9:keys==9?42:12;}
    double selectionAge{};
    int panel{},keyMode{};
    // Difficulty filter cell (0 all, 1-5 BEGINNER..INSANE), target kind (0 MY BEST, 5 none, 1-3 RANK AAA/AA/A,
    // 4 DEFAULT) and the default target's percent (number 13).
    int difficultyFilter{},targetKind{},targetRate=50;
    // Song sort cell (button 12, string 61): 0 DIRECTORY, 1 LEVEL, 2 TITLE, 3 CLEAR, 4 SCORE.
    int sortMode=2;
    // Search word (string 30) and whether it is being typed (drawn with a caret).
    std::wstring searchText;
    std::wstring playerName; // string 2
    bool searchEditing{};
    // Lane options (bms::LaneOption: 0 OFF, 1 MIRROR, 2 RANDOM, 3 S-RANDOM, 4 H-RANDOM, 5 ALL-SCR, 6 R-RANDOM, 7 SPIRAL,
    // 8 CROSS, 9 RANDOM-EX, 10 S-RANDOM-EX): 1P is button 42 / string 63,
    // 2P is button 43 / string 64. bestLaneOption is the best clear's 1P option.
    int laneOption{},laneOption2P{},bestLaneOption{};
    int dpOption{}; // bms::DpOption: OFF, FLIP, BATTLE, L-ASSIST, G-BATTLE (buttons 54 / 56, strings 70 / 69)
    bool autoScratch{},autoScratch2P{}; // buttons 44 / 45 and options 54-57
    float listPosition{};
    bool canScroll{};
    std::array<float,3> volumes{};
    // Equalizer: button 29, sliders 10-16 and numbers 50-56 (a band's gain in dB, -12..+12).
    bool equalizerOn{};
    std::array<int,7> equalizerGains{};
    // Effector slots 1-3: on (buttons 23-25), type (20-22), target (26-28) and the two parameters
    // (sliders 20-25 and numbers 60-65, 0..100).
    struct Effect {bool on{};int type{},target{},first{},second{};};
    std::array<Effect,3> effects{};
    // Pitch: on (button 32), type (33), and semitones -12..+12 (slider 26, number 66).
    bool pitchOn{};
    int pitchType{},pitchSemitones{};
    std::array<double,6> panelOn{-1,-1,-1,-1,-1,-1},panelOff{-1,-1,-1,-1,-1,-1};
    // Play settings the option panels show and change. hiSpeed is the note speed multiplier, judgeTiming
    // the judge offset in milliseconds, laneCover the lane cover percent (0 is off), autoJudge 0 off,
    // 1 suggest, 2 realtime, and screenMode 0 window, 1 borderless, 2 fullscreen.
    double hiSpeed=1;
    int judgeTiming{},laneCover{},autoJudge{},screenMode{};
    int laneHidden{}; // HIDDEN cover percent (0 off)
    bool lift{};       // LIFT on: the judge line raised
    // HID+/SUD+ state: 0 off, 1 hidden, 2 sudden, 3 hid+sud, 4 lift, 5 sud+lift.
    int laneOptionState() const noexcept {return lift?(laneCover>0?5:4):(laneHidden>0?1:0)+(laneCover>0?2:0);}
    // HI-SPEED FIX: 0 off, 1 start, 2 max, 3 main, 4 min BPM, 5 constant.
    int hiSpeedFix{};
    bool bgaEnabled=true,scoreGraph=true,bgaExtended{},bgaAutoOnly{};
    // Gauge of the selected chart's best clear as a gauge cell (0 groove, 1 survival, 3 easy), or -1.
    int bestGauge=-1;
    // Milliseconds each LR2 key (0-9 1P, 10-19 2P) has been held, or -1: timers 100-119.
    std::array<double,20> keyOn{-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1};
    // Cell of a select button: the setting it shows, or the "none" cell of a feature Soluthm lacks.
    // Nothing for buttons this player does not understand.
    std::optional<int> buttonState(int id) const noexcept;
    // Buttons a click acts on; the others only show their state.
    static bool clickableButton(int id) noexcept;
    // Option panel labels (LR2 string references 1, 60-85); empty for references without a label.
    std::wstring optionText(int ref) const;
    static bool isOptionText(int ref) noexcept;
    // The skin selector some select skins put in a panel, in the numbers of LR2's skin select screen:
    // screen tabs (buttons 170-185), skin title and maker (strings 50, 51), the skin change button (190),
    // option rows (names 100-109, values 110-119, buttons 220-229) and their scroll (slider 7).
    static constexpr int skinRowSlots=10;
    int skinTab{175};
    std::wstring skinTitle,skinMaker;
    std::array<std::wstring,skinRowSlots> skinRowNames,skinRowValues;
    float skinScroll{};
    static bool isSkinText(int ref) noexcept {return ref==50||ref==51||(ref>=100&&ref<=119);}
    // Strings of the tag panel: 20-29 mirror the selected chart (read only) and 170 a course's title.
    static bool isTagText(int ref) noexcept {return (ref>=20&&ref<=29)||ref==170;}
    // The key config screen (type 8), in LR2's numbers: the mode shown (7, 9 or 5 keys; options 400-402 and
    // button 143), the chosen input (101-133, 0 none: buttons 101-133 and 140-142), the chosen binding
    // slot (buttons 150-159) and what each slot holds (strings 40-49).
    int bindMode{},bindInput{},bindSlot{};
    std::array<std::wstring,10> bindTexts;
    // The inputs a mode has, in the order its name display (button 140, 141 or 142) lists them after "none".
    static std::span<const int> bindInputs(int mode) noexcept;
    static bool isKeyConfigButton(int id) noexcept {return (id>=101&&id<=113)||(id>=121&&id<=133)||(id>=140&&id<=143)||(id>=150&&id<=159);}
    static bool isKeyConfigText(int ref) noexcept {return ref>=40&&ref<=49;}
    // String reference 10-16 (the song), a tag panel string or an option label.
    std::wstring text(int ref) const;
    // Setting numbers: 10 hi-speed x100, 12 judge timing.
    std::optional<int> settingNumber(int id) const noexcept;
    static bool isSettingNumber(int id) noexcept {return id==10||id==11||id==12||id==13;}
};
struct SelectBar {float x{},y{},width{},height{};bool clickable{};};
struct SelectControl {
    int button{},slider{},clickMode{};
    float x{},y{},width{},height{},dx{},dy{},angle{},pivotX{},pivotY{};
    int row=-1;
    float viewportScaleX=1.f,viewportScaleY=1.f,viewportOffsetX{},viewportOffsetY{};
    // An editable SRC_TEXT (edit 1): its string ID. The select screen's search word is 30.
    int textField{};
    bool contains(float x,float y) const noexcept;
    float sliderPosition(float x,float y) const noexcept;
    bool increment(float x,float y) const noexcept;
private:
    void unrotate(float& x,float& y) const noexcept;
};
class PreviewScene {
public:
    PreviewScene();
    ~PreviewScene();
    bool load(const Document& document, std::vector<Diagnostic>& diagnostics, bool play=false,const ScreenData* screen=nullptr);
    bool prepare(ID2D1DeviceContext* target);
    void releaseDevice();
    void setStretch(bool stretch) noexcept;
    void setResultIr(std::shared_ptr<const IrRankingView> ir) noexcept;
    std::optional<FrameScale> upscale(UpscaleFilter filter, int width, int height) const noexcept;
    void draw(ID2D1DeviceContext* target, double milliseconds, int width, int height,
              const PlayFrame* play=nullptr,DrawPass pass=DrawPass::All,const SelectFrame* select=nullptr,
              const ScreenTimers& timers={}, const FrameScale* upscale=nullptr,
              bool inheritTargetTransform=false) const;
    int selectCenter() const noexcept;
    std::optional<SelectBar> selectBar(int slot,int width,int height) const noexcept;
    std::optional<SelectControl> selectControlAt(float x,float y) const noexcept;
    static std::shared_ptr<const SelectBanner> decodeSelectBanner(const std::filesystem::path& path) noexcept;
    bool updateSelectBanner(std::shared_ptr<const SelectBanner> image);
    bool hasBga() const noexcept;
    std::size_t movieUploads() const noexcept;
    std::uint64_t fontSheetDecodes() const noexcept;
    std::size_t chartGeometryBuilds() const noexcept;
    // Width over height of the skin's largest BGA box; 1 without one.
    double bgaAspect() const noexcept;
    // Zero keeps the original BGA canvas for skins with any BGA layer in the native pass.
    int outputBgaCanvasSize(const FrameScale& scale) const noexcept;
    // The skin draws the lane cover itself (play slider 4 or 5), so the player's own cover stays off.
    bool hasLaneCover() const noexcept;
    // Play #FLIPRESULT: the result screen takes its flipped side. #NOBGA: no BGA is drawn.
    bool flipsResult() const noexcept;
    bool disablesBga() const noexcept;
    // Select MOUSECURSOR: the skin draws the cursor, so the host hides the system one over the window.
    bool hasMouseCursor() const noexcept;
    int sceneMilliseconds() const noexcept;
    int startInputMilliseconds() const noexcept;
    // Result #STARTINPUT with its rank and update times.
    ResultInput resultInput() const noexcept;
    // Decide #SKIP: milliseconds after which a key ends the screen early; 0 if not declared.
    int skipMilliseconds() const noexcept;
    // Play #LOADSTART, #LOADEND, #PLAYSTART in milliseconds; 0 if not declared.
    int loadStartMilliseconds() const noexcept;
    int loadEndMilliseconds() const noexcept;
    int playStartMilliseconds() const noexcept;
    // Play #SCRATCHSIDE for player 0 (1P) or 1 (2P): 0 left, 1 right.
    int scratchSide(int player) const noexcept;
    // Play #CLOSE and #FADEOUT of play, select, decide and result, or 0.
    int closeMilliseconds() const noexcept;
    int fadeoutMilliseconds() const noexcept;
    ID2D1Bitmap* updateBga(const std::uint32_t* pixels,int width,int height,std::uint64_t revision);
    std::size_t imageCount() const noexcept;
    std::size_t layerCount() const noexcept;
    // States a select button's picture shows (the fewest among its layers), or 0 without that button.
    int buttonStates(int id) const noexcept;
    // Option rows of the skin selector this select scene lays out (buttons 220-229); 0 without one.
    int skinSelectorRows() const noexcept;
    // Indexed by Soluthm lane (see lr2Lane); lanes the key mode lacks have zero width.
    std::optional<std::array<PlayLane,16>> playLanes(int width,int height) const noexcept;
    // Draw the skin's SRC_AUTO_* notes, where it has them, instead of its usual notes.
    void setAutoplay(bool autoplay) noexcept;
    NoteSprite noteSprite(int lane,double milliseconds,PlayNotePart part=PlayNotePart::Tap,
                          double heldMilliseconds=-1) const noexcept;
private:
    std::optional<SelectBar> fittedSelectBar(int slot,int width,int height) const noexcept;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

int runPreview(const std::filesystem::path& file, unsigned designWidth=0, unsigned designHeight=0);
}
