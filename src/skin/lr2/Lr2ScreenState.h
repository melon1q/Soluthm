#pragma once
#include <vector>
// Clocks and conditions of the LR2 decide and result screens that depend on game events, kept apart
// from drawing so they can be tested. IDs follow beatoraja's SkinProperty / BooleanPropertyFactory
// (exch-bms2/beatoraja), which reproduces LR2's numbering; see docs/Lr2SkinCompatibility.md.
#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <optional>

namespace soluthm::skin::lr2 {

// LR2 rank of an EX score out of notes*2, in ninths: 1 F (below 2/9) up to 8 AAA (8/9 and above);
// 0 for no score or a score that does not fit the note count.
constexpr int exScoreRank(long long exScore,long long notes) noexcept {
    if(exScore<=0||notes<=0||exScore>2*notes)return 0;
    const long long tier=9*exScore/(2*notes);
    return static_cast<int>(tier<1?1:tier>8?8:tier);
}

// Select and play #STARTINPUT: no key or click counts until the scene has been on screen this long.
// ageMs is the scene time (negative before the scene is first drawn, which never locks).
constexpr bool sceneInputLocked(int startInputMs,double ageMs) noexcept {
    return startInputMs>0&&ageMs>=0&&ageMs<startInputMs;
}

// Result #STARTINPUT: input (ms before any key counts), rank (when the score update is shown,
// "ランク表示後") and update (ms after the update before a key leaves, "更新表示後").
struct ResultInput {int input{},rank{},update{};};

// Scene time at which timer 152 (TIMER_RESULT_UPDATESCORE) starts. beatoraja starts it at once when the
// rank time is 0 and otherwise on the first key; Soluthm also starts it by itself once the rank time
// has passed, so a player who presses nothing still sees the update. keyAt is the scene time of that
// first key, or negative.
constexpr double resultUpdateStart(const ResultInput& input,double keyAt) noexcept {
    if(input.rank<=0)return 0;
    return keyAt>=0?std::min<double>(input.rank,keyAt):double(input.rank);
}
constexpr double resultUpdateAge(const ResultInput& input,double elapsed,double keyAt) noexcept {
    const double start=resultUpdateStart(input,keyAt);
    return elapsed>=start?elapsed-start:-1;
}
enum class ResultKey {Ignored,ShowUpdate,Leave};
// What a key pressed at scene time elapsed does: nothing before the input time, then the first key shows
// the update early, and once the update has been up for its time a key starts the closing fade.
constexpr ResultKey resultKey(const ResultInput& input,double elapsed,double keyAt) noexcept {
    if(elapsed<input.input)return ResultKey::Ignored;
    const double start=resultUpdateStart(input,keyAt);
    if(elapsed<start)return ResultKey::ShowUpdate;
    return elapsed>=start+input.update?ResultKey::Leave:ResultKey::Ignored;
}

// Decide screen: #SCENETIME ends it, then timer 2 (fade) runs for #FADEOUT. A key after #SKIP
// (and #STARTINPUT) starts timer 3 instead and the screen ends #FADEOUT later.
// Total length with the fade, or 0 when the skin gives no scene time.
constexpr int decideDuration(int scene,int fadeout) noexcept {return scene>0?scene+std::max(0,fadeout):0;}
constexpr double decideFadeoutAge(int scene,double elapsed,double skipAt) noexcept {
    return skipAt<0&&scene>0&&elapsed>=scene?elapsed-scene:-1;
}
constexpr double decideSkipAge(double elapsed,double skipAt) noexcept {return skipAt>=0&&elapsed>=skipAt?elapsed-skipAt:-1;}
// Whether a key at elapsed may skip: past #SKIP and #STARTINPUT, before the scene ends, not yet skipped.
constexpr bool decideCanSkip(int skip,int input,int scene,double elapsed,double skipAt) noexcept {
    return skip>0&&skipAt<0&&elapsed>=std::max(skip,input)&&(scene<=0||elapsed<scene);
}

// The one of options 280-283 (course stages 1-4) and 289 (the final stage; a single song counts as one) that
// is true on the play and result screens, or 0 on a middle stage past the fourth. stage counts from 0.
constexpr int stageOption(bool course,std::size_t stage,bool finalStage) noexcept {
    return !course||finalStage?289:stage<4?280+static_cast<int>(stage):0;
}

// The course kind among options 291 (nonstop), 292 (expert) and 293 (grade, the dan certification), or 0
// outside a course; 290 is true for any of them. WMIX comments name 292 expert and 293 grade, as Lunatic
// Vibes F does. Soluthm's courses are either grade courses or not, so the other ones are told apart by the
// gauge being played: a survival gauge reads as expert, a groove gauge as nonstop.
constexpr int courseKindOption(bool course,bool grade,bool survival) noexcept {
    return !course?0:grade?293:survival?292:291;
}

// The chart a decide screen introduces.
struct DecideState {
    int difficulty=-1; // #DIFFICULTY 0 (unset) to 5, or unknown.
    bool stageFile{},backBmp{};
    // Charts of each difficulty 1 to 5 filed with the chosen one.
    std::array<int,5> folderCharts{};
    int courseKind{}; // see courseKindOption
};

// Conditions the decide screen decides once when it loads. Meanings follow Lunatic Vibes F (skin_lr2_dst.cpp).
inline std::map<int,bool> decideOptions(const DecideState& state) {
    // A song is chosen (2), not a course row (3) or a battle (13); offline (50/51); no extra mode.
    std::map<int,bool> options{{2,true},{3,false},{13,false},{50,true},{51,false},{52,true},{53,false},
        {190,!state.stageFile},{191,state.stageFile},{194,!state.backBmp},{195,state.backBmp}};
    options[290]=state.courseKind!=0;
    for(const int id:{291,292,293})options[id]=state.courseKind==id;
    for(int difficulty=0;difficulty<=5;++difficulty)options[150+difficulty]=state.difficulty==difficulty;
    // 500-504 no chart of that difficulty, 505-509 any, 510-514 exactly one, 515-519 several.
    for(int i=0;i<5;++i) {
        const int count=state.folderCharts[static_cast<std::size_t>(i)];
        options[500+i]=count==0;options[505+i]=count>0;options[510+i]=count==1;options[515+i]=count>1;
    }
    return options;
}

// The play a result screen shows and the record as it was before it.
struct ResultState {
    bool irOnline{};
    bool cleared{};
    int exScore{},noteCount{},maxCombo{},missCount{};
    // False in practice, diagnostic and autoplay runs, whose plays are not saved: nothing counts as updated.
    bool recordSaved=true;
    // The play was autoplay (options 32 off / 33 on).
    bool autoplay{};
    // The chart had been played before. The best values may still be unknown for an old record.
    bool played{};
    std::optional<int> bestExScore,bestMaxCombo,bestMissCount;
    // This play's clear lamp (options 101-105): 1 failed, 2 easy, 3 normal, 4 hard, 5 full combo.
    int clearLamp{};
    // The gauge of the play (options 42/43) and the lamp a clear on it saves (63-65): 2 easy, 3 normal, 4 hard.
    bool hardGauge{};
    int saveLamp{};
    // The chart (options 10, 150-164, 176/177, 180-183, 190/191). The defaults mean unknown: difficulty is
    // #DIFFICULTY 0 (unset) to 5, keys 5, 7, 9, 10 or 14, and judgeRank #RANK 0 very hard to 3 easy.
    int difficulty=-1,keys{},judgeRank=-1;
    bool bpmChange{},stageFile{};
    // The play skin declared #FLIPRESULT (options 350 not flipped / 351 flipped).
    bool flipped{};
    // The play used auto scratch on the 1P (54/55) or 2P (56/57) side, and its course stage (see stageOption).
    bool autoScratch{}, autoScratch2P{};
    int stage=289;
    int courseKind{}; // options 290-293 (see courseKindOption)
    // A course result only: each stage's #DIFFICULTY (0 unset to 5), in order.
    std::vector<int> courseStages;
};

// Conditions the result screen decides once when it loads.
inline std::map<int,bool> resultOptions(const ResultState& state) {
    std::map<int,bool> options{
        {90,state.cleared},{91,!state.cleared},
        {80,false},{81,true},{32,!state.autoplay},{33,state.autoplay},
        // Internet ranking (50 offline, 51 online), no battle or double play (11, 13), the result flip a
        // play skin asks for (350 off, 351 on), no rival to win, lose or draw against (352-354), no dan
        // trial (333) and no IR rank (334). Soluthm never swaps 1P and 2P data, which is what a result
        // skin's #DISABLEFLIP asks for.
        {50,!state.irOnline},{51,state.irOnline},{11,false},{13,false},{350,!state.flipped},{351,state.flipped},
        {352,false},{353,false},{354,false},{333,false},{334,false},
        // No ghost battle (623; the default theme's result.lr2skin: "ゴーストバトルの場合").
        {623,false},
    };
    // The meanings below follow Lunatic Vibes F (skin_lr2_dst.cpp); docs/Lr2SkinCompatibility.md has the notes.
    // A condition left out is false even when a skin negates it, so the missing features answer too: no 2P
    // gauge (44/45) and no extra mode (52 off, 53 on).
    options[42]=!state.hardGauge;options[43]=state.hardGauge;
    for(const int id:{44,45,53})options[id]=false;
    options[290]=state.courseKind!=0;
    for(const int id:{291,292,293})options[id]=state.courseKind==id;
    options[52]=true;
    // A course result, as WMIX_HD's own comments name them: 580+i the course has an i+1th stage, and
    // 700+10*i+d that stage's difficulty (0 unset to 5).
    if(!state.courseStages.empty())
        for(int i=0;i<10;++i) {
            const bool has=i<static_cast<int>(state.courseStages.size());
            options[580+i]=has;
            for(int d=0;d<=5;++d)options[700+10*i+d]=has&&state.courseStages[static_cast<std::size_t>(i)]==d;
        }
    // Auto scratch off / on: 54/55 the 1P side, 56/57 the 2P side, as on the play screen.
    options[54]=!state.autoScratch;options[55]=state.autoScratch;
    options[56]=!state.autoScratch2P;options[57]=state.autoScratch2P;
    for(const int id:{280,281,282,283,289})options[id]=state.stage==id;
    // 10: double play. 60/61: this play's score is not saved / saved. 62-66: the lamp it can save.
    options[10]=state.keys==10||state.keys==14;
    options[60]=!state.recordSaved;options[61]=state.recordSaved;
    options[62]=!state.recordSaved;
    for(int lamp=2;lamp<=4;++lamp)options[61+lamp]=state.recordSaved&&state.saveLamp==lamp;
    options[66]=false;
    // The lamp of this play, not of the record; 100 (never played) cannot be true on a result.
    for(int lamp=0;lamp<=5;++lamp)options[100+lamp]=lamp>0&&state.clearLamp==lamp;
    for(int difficulty=0;difficulty<=5;++difficulty)options[150+difficulty]=state.difficulty==difficulty;
    constexpr int keyCounts[]{7,5,14,10,9};
    for(int i=0;i<5;++i)options[160+i]=state.keys==keyCounts[i];
    for(int judge=0;judge<=3;++judge)options[180+judge]=state.judgeRank==judge;
    options[176]=!state.bpmChange;options[177]=state.bpmChange;
    options[190]=!state.stageFile;options[191]=state.stageFile;
    const int rank=exScoreRank(state.exScore,state.noteCount); // 0, then 1 F .. 8 AAA.
    for(int i=0;i<8;++i) {
        options[300+i]=rank==8-i;          // This play's rank, AAA .. F.
        options[340+i]=rank==8-i||(rank==0&&i==7); // The rank now, F also for no score.
        options[310+i]=false;              // 2P side.
        options[320+i]=false;              // Best rank before this play, set below.
    }
    options[308]=rank==0; // No score.
    options[318]=true;    // 2P: no score.
    const std::optional<int> previousEx=state.played?state.bestExScore:std::optional(0);
    if(const int best=exScoreRank(previousEx.value_or(0),state.noteCount);best>0)options[328-best]=true;
    // 110 AAA to 117 F: the best rank as the select screen showed it before this play.
    for(int i=0;i<8;++i)options[110+i]=options[320+i];
    // New records (beatoraja update_score, update_maxcombo, update_misscount, update_scorerank). The target
    // is MY BEST, so beating the target (336) is beating the best score.
    const bool scoreUpdate=state.recordSaved&&previousEx&&state.exScore>*previousEx;
    options[330]=scoreUpdate;
    options[336]=scoreUpdate;
    options[331]=state.recordSaved&&(!state.played||state.bestMaxCombo)&&state.maxCombo>state.bestMaxCombo.value_or(0);
    options[332]=state.recordSaved&&(!state.played||(state.bestMissCount&&state.missCount<*state.bestMissCount));
    options[335]=state.recordSaved&&previousEx&&rank>exScoreRank(*previousEx,state.noteCount);
    return options;
}
}
