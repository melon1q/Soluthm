#include "SkinData.h"
#include <windows.h>
#include <charconv>
#include <cmath>
#include <algorithm>
#include <unordered_map>

namespace soluthm::skin {
std::optional<bool> beatorajaOption(const BeatorajaPlayState& state,int id) noexcept {
    if(id==INT32_MIN)return {};
    const bool negate=id<0;
    const int option=negate?-id:id;
    bool value;
    if(option>=150&&option<=155)value=state.difficulty==option-150;
    else if(option>=160&&option<=164)value=state.keyMode==option-160;
    else if(option>=230&&option<=240)value=int(std::clamp(state.gauge,0.,100.))/10==option-230;
    else if(option>=241&&option<=246)value=state.judgement==option-241;
    else if(option>=300&&option<=307)value=state.resultRank==option-300;
    else if(option>=310&&option<=317)value=state.targetRank==option-310;
    else if(option>=320&&option<=327)value=state.bestRank==option-320;
    else if((option>=330&&option<=332)||option==335||option==336)value=(state.resultUpdated>>(option-330))&1;
    else if((option>=1330&&option<=1332)||option==1335||option==1336)value=(state.resultEqual>>(option-1330))&1;
    else if(option>=340&&option<=347)value=state.playRank==option-340;
    else if(option>=180&&option<=184)value=state.judgeRank==option-180;
    else if(option>=200&&option<=207)value=state.playRank==option-200;
    else if(option>=220&&option<=227)value=state.playRank==option-220;
    else if(option>=2241&&option<=2246)value=(state.judgeExists>>(option-2241))&1;
    else if(option>=1988&&option<=1990)value=state.ruleMode==option-1988;
    // BMZ key mode options: 1905-1912 one mode each (4K 5K 6K 7K 8K 9K 10K 14K), 1913 no scratch, 1914 single
    // play, 1915 double play, 20500 / 20501 24K and 48K (which Soluthm has not).
    else if(option>=1905&&option<=1912){constexpr int modes[]{22,1,23,0,24,4,3,2};value=state.keyMode==modes[option-1905];}
    else if(option==1913)value=state.keyMode==4||(state.keyMode>=22&&state.keyMode<=24);
    else if(option==1914)value=state.keyMode==0||state.keyMode==1||state.keyMode==16;
    else if(option==1915)value=state.keyMode==2||state.keyMode==3;
    else if(option==20500||option==20501)value=option==20500&&state.keyMode==16;
    else if(option==1921)value=state.selectHeld;
    else if(option==1901)value=state.floating;
    else if(option>=1002&&option<=1017&&option!=1008)value=(state.courseOptions>>(option-1002))&1;
    else switch(option){
    // Select screen bar kind and lamp of the highlighted bar.
    case 1:value=!state.selectRandom&&(state.selectBar==1||state.selectBar==2||state.selectBar==5||state.selectBar==6);break;
    case 2:value=state.selectBar==0||state.selectBar==4;break;    // song (with or without the file)
    case 3:value=state.selectBar==3;break;                        // grade course
    case 5:value=state.selectPlayable;break;
    case 100:value=state.selectLamp==0;break;
    case 101:value=state.selectLamp==1;break;
    case 1100:value=state.selectLamp==2;break;
    case 1101:value=state.selectLamp==3;break;
    case 102:value=state.selectLamp==4;break;
    case 103:value=state.selectLamp==5;break;
    case 104:value=state.selectLamp==6;break;
    case 1102:value=state.selectLamp==7;break;
    case 105:value=state.selectLamp==8;break;
    case 1103:value=state.selectLamp==9;break;
    case 1104:value=state.selectLamp==10;break;
    // Replay slots: none, kept, and (result screen) saved by this play. A saved slot is not "kept" as well.
    case 196:value=!state.replay&&!(state.replaySaved&1);break;
    case 197:value=state.replay&&!(state.replaySaved&1);break;
    case 198:value=state.replaySaved&1;break;
    case 1196:value=!state.secondReplay&&!(state.replaySaved&2);break;
    case 1197:value=state.secondReplay&&!(state.replaySaved&2);break;
    case 1198:value=(state.replaySaved>>1)&1;break;
    case 1199:value=!state.thirdReplay&&!(state.replaySaved&4);break;
    case 1200:value=state.thirdReplay&&!(state.replaySaved&4);break;
    case 1201:value=(state.replaySaved>>2)&1;break;
    case 1202:value=!state.fourthReplay&&!(state.replaySaved&8);break;
    case 1203:value=state.fourthReplay&&!(state.replaySaved&8);break;
    case 1204:value=(state.replaySaved>>3)&1;break;
    case 1205:value=state.selectReplaySlot==0;break;
    case 1206:value=state.selectReplaySlot==1;break;
    case 1207:value=state.selectReplaySlot==2;break;
    case 1208:value=state.selectReplaySlot==3;break;
    // Internet ranking: offline / online, rank updated and the request states (605 banned and 607 never).
    case 50:value=!(state.irOptions&1);break;
    case 51:case 334:case 601:case 602:case 603:case 604:case 606:case 608:
        value=(state.irOptions>>(std::find(irStateOptions.begin(),irStateOptions.end(),option)-irStateOptions.begin()))&1;break;
    case 605:case 607:value=false;break;
    // Result: this play against its target; music select: my best against the rival's (352 won, 353 lost, 354 the same EX score).
    case 352:value=state.targetSide==1;break;
    case 353:value=state.targetSide==-1;break;
    case 354:value=state.targetSide==0;break;
    case 21:case 22:case 23:case 24:case 25:case 26:value=state.selectPanel==option-20;break;
    case 624:value=!state.rival;break;
    case 625:value=state.rival;break;
    case 1030:value=state.selectRandom;break;
    // Not provided by Soluthm: random course bar (1031), 24KEY DOUBLE (1161).
    case 1031:case 1161:value=false;break;
    case 178:value=!state.songRandom;break;
    case 179:value=state.songRandom;break;
    case 1008:value=state.tableSong;break;
    case 1177:value=state.bpmStop;break;
    case 1160:value=state.keyMode==16;break;
    case 80:value=!state.loaded;break;
    case 81:value=state.loaded;break;
    case 82:value=!state.replay;break;
    case 83:value=false;break;
    case 84:value=state.replay;break;
    case 176:value=!state.bpmChange;break;
    case 177:value=state.bpmChange;break;
    case 190:value=!state.stageFile;break;
    case 191:value=state.stageFile;break;
    case 192:value=!state.banner;break;
    case 193:value=state.banner;break;
    case 194:value=!state.backBmp;break;
    case 195:value=state.backBmp;break;
    case 270:value=state.adjustingCover;break;
    // Course stages: the last stage is FINAL, the ones before it STAGE1-4 by position.
    case 280:case 281:case 282:case 283:value=state.courseStage==option-280&&!state.courseFinal;break;
    case 289:value=state.courseStage>=0&&state.courseFinal;break;
    case 290:value=state.courseStage>=0;break; // course mode
    case 19168:value=state.lnForce;break; // BMZ: FORCE LN / CN / HCN chosen
    // BMZ G-BATTLE opponent (active, known, pattern, loading): Soluthm has no G-BATTLE.
    case 20200:case 20201:case 20202:case 20203:value=false;break;
    case 400:value=false;break; // constant (no hi-speed change) option
    case 1080:value=state.practice;break;
    case 90:value=state.resultRank>=0&&state.resultCleared;break;
    case 91:value=state.resultRank>=0&&!state.resultCleared;break;
    case 30:value=!state.bgaExtended;break;
    case 31:value=state.bgaExtended;break;
    case 32:value=!state.autoplay;break;
    case 33:value=state.autoplay!=0;break;
    case 40:value=!state.bgaEnabled;break;
    case 41:value=state.bgaEnabled;break;
    case 42:value=state.gaugeType<=2;break;
    case 43:value=state.gaugeType>=3;break;
    case 1046:value=state.gaugeType==0||state.gaugeType==1||state.gaugeType==4||state.gaugeType==5||state.gaugeType==7||state.gaugeType==8;break;
    case 170:value=!state.hasBga;break;
    case 171:value=state.hasBga;break;
    case 172:value=!state.longNotes;break;
    case 173:value=state.longNotes;break;
    case 174:value=!state.songDocument;break;
    case 175:value=state.songDocument;break;
    case 1240:value=state.gauge>=state.border;break;
    case 1242:value=state.timing<0;break;
    case 1243:value=state.timing>0;break;
    // BMZ 19030/19031 FAST and 19040/19041 SLOW of the last scratch / key judgement (timers 19010/19011).
    case 19030:value=state.timingScratch<0;break;
    case 19031:value=state.timingKeys<0;break;
    case 19040:value=state.timingScratch>0;break;
    case 19041:value=state.timingKeys>0;break;
    // BMZ BPM CHANGE PREVIEW: 19064 a change is within the skin's lead time, 19065 faster, 19066 slower.
    case 19064:value=state.bpmPreview!=0;break;
    case 19065:value=state.bpmPreview>0;break;
    case 19066:value=state.bpmPreview<0;break;
    case 271:value=state.cover>0;break;
    case 272:value=state.lift!=0;break;
    case 273:value=state.hidden>0;break;
    default:return {};
    }
    return negate?!value:value;
}
unsigned beatorajaCourseOptions(const std::vector<std::wstring>& constraints) noexcept {
    constexpr std::pair<std::wstring_view,int> options[]{{L"grade",1002},{L"grade_mirror",1003},{L"grade_random",1004},
        {L"no_speed",1005},{L"no_good",1006},{L"no_great",1007},{L"gauge_lr2",1010},{L"gauge_5k",1011},{L"gauge_7k",1012},
        {L"gauge_9k",1013},{L"gauge_24k",1014},{L"ln",1015},{L"cn",1016},{L"hcn",1017}};
    unsigned bits=0;
    for(const auto& name:constraints)for(const auto& [text,option]:options)if(name==text){
        bits|=1u<<(option-1002);
        if(option==1003||option==1004)bits|=1u; // these are class courses too
    }
    return bits;
}
double beatorajaLevelRate(int keyMode,int level) noexcept {
    const int highest=keyMode==1||keyMode==3?9:keyMode==0||keyMode==2?12:keyMode==4?50:keyMode==16?10:0;
    return highest&&level>0?std::min(1.,double(level)/highest):0.;
}
void compareBeatorajaResult(BeatorajaPlayState& state,const BeatorajaResultComparison& play) noexcept {
    const auto rank=[&](int ex){return play.maxEx>0?std::clamp(8-static_cast<int>(ex*9LL/play.maxEx),0,7):7;};
    const int bestEx=play.bestEx.value_or(0),bestCombo=play.bestCombo.value_or(0),bestMiss=play.bestMiss.value_or(INT32_MAX);
    state.resultUpdated=state.resultEqual=0;
    const auto compare=[&](int bit,long long better){
        if(better>0)state.resultUpdated|=1u<<bit;else if(better==0)state.resultEqual|=1u<<bit;
    };
    compare(0,static_cast<long long>(play.ex)-bestEx);
    compare(1,static_cast<long long>(play.maxCombo)-bestCombo);
    compare(2,static_cast<long long>(bestMiss)-play.missCount);
    compare(5,static_cast<long long>(play.ex)-bestEx); // beatoraja's SCORERANK compares the rates, not the letters
    state.bestRank=rank(bestEx);
    state.targetRank=-1;state.targetSide=2;
    if(play.targetEx){
        compare(6,static_cast<long long>(play.ex)-*play.targetEx);
        state.targetRank=rank(*play.targetEx);
        state.targetSide=(play.ex>*play.targetEx)-(play.ex<*play.targetEx);
    }
}
int beatorajaNextRankDiff(int ex,int maxEx) noexcept {
    for(int ninths=1;ninths<=8;++ninths)
        if(ex*9LL<ninths*static_cast<long long>(maxEx))return static_cast<int>((ninths*static_cast<long long>(maxEx)+8)/9-ex);
    return std::max(0,maxEx-ex);
}
namespace {
constexpr BindingDefinition definitions[]{
    {BindingId::SongTitle,"song.title",BindingType::String,31},
    {BindingId::SongArtist,"song.artist",BindingType::String,31},
    {BindingId::SongGenre,"song.genre",BindingType::String,31},
    {BindingId::SongBpm,"song.bpm",BindingType::Real,31},
    {BindingId::ChartLevel,"chart.level",BindingType::Real,31},
    {BindingId::ChartLevelText,"chart.levelText",BindingType::String,31},
    {BindingId::ChartDifficultyColor,"chart.difficultyColor",BindingType::Integer,1},
    {BindingId::PlayCombo,"play.combo",BindingType::Integer,2},
    {BindingId::PlayScore,"play.score",BindingType::Integer,2},
    {BindingId::PlayGauge,"play.gauge",BindingType::Real,2},
    {BindingId::PlayJudgement,"play.judgement",BindingType::String,2},
    {BindingId::PlayJudgementCombo,"play.judgementCombo",BindingType::String,2},
    {BindingId::PlayPaused,"play.paused",BindingType::Boolean,2},
    {BindingId::ResultScore,"result.score",BindingType::Integer,4},
    {BindingId::ResultRank,"result.rank",BindingType::String,4},
    {BindingId::ResultClearType,"result.clearType",BindingType::String,4},
    {BindingId::ResultMaxCombo,"result.maxCombo",BindingType::Integer,4},
    {BindingId::ResultCleared,"result.cleared",BindingType::Boolean,4},
    {BindingId::PlayGaugeMode,"play.gaugeMode",BindingType::String,2},
    {BindingId::SelectSpeedText,"select.speedText",BindingType::String,1},
    {BindingId::SelectJudgementText,"select.judgementText",BindingType::String,1},
    {BindingId::SelectGaugeMode,"select.gaugeMode",BindingType::String,1},
    {BindingId::PlayJudgementGrade,"play.judgementGrade",BindingType::Integer,2},
    {BindingId::PlayJudgementAge,"play.judgementAge",BindingType::Real,2},
    {BindingId::PlayJudgementProfile,"play.judgementProfile",BindingType::String,2},
    {BindingId::SelectRecordBestScore,"select.record.bestScore",BindingType::String,1},
    {BindingId::SelectRecordBestRank,"select.record.bestRank",BindingType::String,1},
    {BindingId::SelectRecordClearType,"select.record.clearType",BindingType::String,1},
    {BindingId::SelectRecordMaxCombo,"select.record.maxCombo",BindingType::String,1},
    {BindingId::InfoNormalNotes,"songinformation.normalNotes",BindingType::Integer,8},
    {BindingId::InfoLongNotes,"songinformation.longNotes",BindingType::Integer,8},
    {BindingId::InfoDuration,"songinformation.duration",BindingType::Real,8},
    {BindingId::SongSubtitle,"song.subtitle",BindingType::String,23},
    {BindingId::SummarySpeed,"summary.speed",BindingType::String,32},
    {BindingId::SummaryGauge,"summary.gauge",BindingType::String,32},
    {BindingId::SummaryAccuracy,"summary.accuracy",BindingType::String,32},
    {BindingId::SummaryVolume,"summary.volume",BindingType::String,32},
    {BindingId::SelectKeyMode,"select.keyMode",BindingType::String,1},
    {BindingId::PlayKeyGuide,"play.keyGuide",BindingType::Boolean,2},
    {BindingId::SongFullTitle,"song.fullTitle",BindingType::String,23},
    {BindingId::PlayMaxCombo,"play.maxCombo",BindingType::Integer,2},
    {BindingId::PlayExScore,"play.exScore",BindingType::Integer,2},
    {BindingId::PlayBeatorajaPoint,"play.beatorajaPoint",BindingType::Integer,2},
    {BindingId::PlayBeatorajaGauge,"play.beatorajaGauge",BindingType::Integer,6},
    {BindingId::PlayMinBpm,"play.minBpm",BindingType::Integer,6},
    {BindingId::PlayMaxBpm,"play.maxBpm",BindingType::Integer,6},
    {BindingId::PlayCurrentBpm,"play.currentBpm",BindingType::Integer,2},
    {BindingId::ResultExScore,"result.exScore",BindingType::Integer,4},
    {BindingId::ResultBeatorajaPoint,"result.beatorajaPoint",BindingType::Integer,4},
    {BindingId::ResultPerfect,"result.perfect",BindingType::Integer,6},
    {BindingId::ResultGreat,"result.great",BindingType::Integer,6},
    {BindingId::ResultGood,"result.good",BindingType::Integer,6},
    {BindingId::ResultBad,"result.bad",BindingType::Integer,6},
    {BindingId::ResultPoor,"result.poor",BindingType::Integer,6},
    {BindingId::ResultTotalNotes,"result.totalNotes",BindingType::Integer,6},
    {BindingId::ResultRate,"result.rate",BindingType::Integer,4},
    {BindingId::ResultRateDecimal,"result.rateDecimal",BindingType::Integer,4},
    {BindingId::PlayElapsedMinute,"play.elapsedMinute",BindingType::Integer,2},
    {BindingId::PlayElapsedSecond,"play.elapsedSecond",BindingType::Integer,2},
    {BindingId::PlayRemainMinute,"play.remainMinute",BindingType::Integer,2},
    {BindingId::PlayRemainSecond,"play.remainSecond",BindingType::Integer,2},
    {BindingId::PlayLoadProgress,"play.loadProgress",BindingType::Integer,2},
    {BindingId::PlayHiSpeed,"play.hiSpeed",BindingType::Integer,2},
    {BindingId::PlayHiSpeedDecimal,"play.hiSpeedDecimal",BindingType::Integer,2},
    {BindingId::PlayDuration,"play.duration",BindingType::Integer,2},
    {BindingId::PlayDurationGreen,"play.durationGreen",BindingType::Integer,2},
    {BindingId::PlayDurationRef1312,"play.duration1312",BindingType::Integer,2},
    {BindingId::PlayDurationRef1313,"play.duration1313",BindingType::Integer,2},
    {BindingId::PlayDurationRef1314,"play.duration1314",BindingType::Integer,2},
    {BindingId::PlayDurationRef1315,"play.duration1315",BindingType::Integer,2},
    {BindingId::PlayDurationRef1316,"play.duration1316",BindingType::Integer,2},
    {BindingId::PlayDurationRef1317,"play.duration1317",BindingType::Integer,2},
    {BindingId::PlayDurationRef1318,"play.duration1318",BindingType::Integer,2},
    {BindingId::PlayDurationRef1319,"play.duration1319",BindingType::Integer,2},
    {BindingId::PlayDurationRef1320,"play.duration1320",BindingType::Integer,2},
    {BindingId::PlayDurationRef1321,"play.duration1321",BindingType::Integer,2},
    {BindingId::PlayDurationRef1322,"play.duration1322",BindingType::Integer,2},
    {BindingId::PlayDurationRef1323,"play.duration1323",BindingType::Integer,2},
    {BindingId::PlayDurationRef1324,"play.duration1324",BindingType::Integer,2},
    {BindingId::PlayDurationRef1325,"play.duration1325",BindingType::Integer,2},
    {BindingId::PlayDurationRef1326,"play.duration1326",BindingType::Integer,2},
    {BindingId::PlayDurationRef1327,"play.duration1327",BindingType::Integer,2},
    {BindingId::PlayLaneCover,"play.laneCover",BindingType::Integer,2},
    {BindingId::PlayLaneCoverFull,"play.laneCoverFull",BindingType::Integer,2},
    {BindingId::PlayLift,"play.lift",BindingType::Integer,2},
    {BindingId::PlayHidden,"play.hidden",BindingType::Integer,2},
    {BindingId::PlayJudgeTiming,"play.judgeTiming",BindingType::Integer,2},
    {BindingId::PlayMainBpm,"play.mainBpm",BindingType::Integer,2},
    {BindingId::PlayGaugeDecimal,"play.gaugeDecimal",BindingType::Integer,2},
    {BindingId::PlayRate,"play.rate",BindingType::Integer,2},
    {BindingId::PlayRateDecimal,"play.rateDecimal",BindingType::Integer,2},
    {BindingId::PlayEarlyPerfect,"play.earlyPerfect",BindingType::Integer,6},
    {BindingId::PlayLatePerfect,"play.latePerfect",BindingType::Integer,6},
    {BindingId::PlayEarlyGreat,"play.earlyGreat",BindingType::Integer,6},
    {BindingId::PlayLateGreat,"play.lateGreat",BindingType::Integer,6},
    {BindingId::PlayEarlyGood,"play.earlyGood",BindingType::Integer,6},
    {BindingId::PlayLateGood,"play.lateGood",BindingType::Integer,6},
    {BindingId::PlayEarlyBad,"play.earlyBad",BindingType::Integer,6},
    {BindingId::PlayLateBad,"play.lateBad",BindingType::Integer,6},
    {BindingId::PlayEarlyPoor,"play.earlyPoor",BindingType::Integer,6},
    {BindingId::PlayLatePoor,"play.latePoor",BindingType::Integer,6},
    {BindingId::PlayMiss,"play.miss",BindingType::Integer,6},
    {BindingId::PlayEarlyMiss,"play.earlyMiss",BindingType::Integer,6},
    {BindingId::PlayLateMiss,"play.lateMiss",BindingType::Integer,6},
    {BindingId::PlayTotalEarly,"play.totalEarly",BindingType::Integer,6},
    {BindingId::PlayTotalLate,"play.totalLate",BindingType::Integer,6},
    {BindingId::PlayComboBreak,"play.comboBreak",BindingType::Integer,6},
    {BindingId::PlayPoorMiss,"play.poorMiss",BindingType::Integer,6},
    {BindingId::PlayBadPoorMiss,"play.badPoorMiss",BindingType::Integer,6},
    {BindingId::PlayJudgeOffset,"play.judgeOffset",BindingType::Integer,2},
    {BindingId::PlayBestExScore,"play.bestExScore",BindingType::Integer,2},
    {BindingId::PlayTargetExScore,"play.targetExScore",BindingType::Integer,2},
    {BindingId::PlayDiffBest,"play.diffBest",BindingType::Integer,2},
    {BindingId::PlayDiffTarget,"play.diffTarget",BindingType::Integer,2},
    {BindingId::PlayDiffNextRank,"play.diffNextRank",BindingType::Integer,2},
    {BindingId::PlayTargetRate,"play.targetRate",BindingType::Integer,2},
    {BindingId::PlayTargetRateDecimal,"play.targetRateDecimal",BindingType::Integer,2},
    {BindingId::PlayNotesNormal,"play.notesNormal",BindingType::Integer,2},
    {BindingId::PlayNotesLong,"play.notesLong",BindingType::Integer,2},
    {BindingId::PlayNotesScratch,"play.notesScratch",BindingType::Integer,2},
    {BindingId::PlayNotesBss,"play.notesBss",BindingType::Integer,2},
    {BindingId::PlayNotesMine,"play.notesMine",BindingType::Integer,2},
    {BindingId::ClockYear,"clock.year",BindingType::Integer,23},
    {BindingId::ClockMonth,"clock.month",BindingType::Integer,23},
    {BindingId::ClockDay,"clock.day",BindingType::Integer,23},
    {BindingId::ClockHour,"clock.hour",BindingType::Integer,23},
    {BindingId::ClockMinute,"clock.minute",BindingType::Integer,23},
    {BindingId::ClockSecond,"clock.second",BindingType::Integer,23},
    {BindingId::SongSubartist,"song.subartist",BindingType::String,23},
    {BindingId::SongFullArtist,"song.fullArtist",BindingType::String,23},
    {BindingId::ResultBestExScore,"result.bestExScore",BindingType::Integer,4},
    {BindingId::ResultDiffBest,"result.diffBest",BindingType::Integer,4},
    {BindingId::ResultBestMaxCombo,"result.bestMaxCombo",BindingType::Integer,4},
    {BindingId::ResultDiffMaxCombo,"result.diffMaxCombo",BindingType::Integer,4},
    {BindingId::ResultMissCount,"result.missCount",BindingType::Integer,4},
    {BindingId::ResultBestMissCount,"result.bestMissCount",BindingType::Integer,4},
    {BindingId::ResultDiffMissCount,"result.diffMissCount",BindingType::Integer,4},
    {BindingId::ResultClearLamp,"result.clearLamp",BindingType::Integer,4},
    {BindingId::ResultBestClearLamp,"result.bestClearLamp",BindingType::Integer,4},
    {BindingId::ResultIrRank,"result.irRank",BindingType::Integer,4},
    {BindingId::PlayAccuracyLimit,"play.accuracyLimit",BindingType::Integer,2},
    {BindingId::PlayAccuracyLimitText,"play.accuracyLimitText",BindingType::String,2},
    {BindingId::PlayAccuracyLimitActive,"play.accuracyLimitActive",BindingType::Boolean,2},
    {BindingId::SelectAccuracyLimit,"select.accuracyLimit",BindingType::Integer,1},
    {BindingId::SelectAccuracyLimitText,"select.accuracyLimitText",BindingType::String,1},
    {BindingId::ResultTargetExScore,"result.targetExScore",BindingType::Integer,4},
    {BindingId::ResultDiffTarget,"result.diffTarget",BindingType::Integer,4},
    {BindingId::PlayerName,"player.name",BindingType::String,31},
    {BindingId::PlayDiffNextBorder,"play.diffNextBorder",BindingType::Integer,6},
    {BindingId::PlayTimingMean,"play.timingMean",BindingType::Integer,6},
    {BindingId::PlayTimingMeanDecimal,"play.timingMeanDecimal",BindingType::Integer,6},
    {BindingId::PlayTimingDeviation,"play.timingDeviation",BindingType::Integer,6},
    {BindingId::PlayTimingDeviationDecimal,"play.timingDeviationDecimal",BindingType::Integer,6},
    {BindingId::PlayChartTotal,"play.chartTotal",BindingType::Integer,2},
    {BindingId::PlayFps,"play.fps",BindingType::Integer,2},
    {BindingId::AppUptimeHour,"app.uptimeHour",BindingType::Integer,23},
    {BindingId::AppUptimeMinute,"app.uptimeMinute",BindingType::Integer,23},
    {BindingId::AppUptimeSecond,"app.uptimeSecond",BindingType::Integer,23},
    {BindingId::PlayBpmPreviewFrom,"play.bpmPreviewFrom",BindingType::Integer,2},
    {BindingId::PlayBpmPreviewTo,"play.bpmPreviewTo",BindingType::Integer,2},
    {BindingId::SelectMemo,"select.memo",BindingType::String,1},
    {BindingId::SelectHasMemo,"select.hasMemo",BindingType::Boolean,1},
    {BindingId::SelectMemoCount,"select.memoCount",BindingType::Integer,1},

};
static_assert(std::size(definitions)==static_cast<std::size_t>(BindingId::Count));
static_assert([]{for(std::size_t i=0;i<std::size(definitions);++i)if(static_cast<std::size_t>(definitions[i].id)!=i)return false;return true;}());
bool matches(BindingType type,const SkinValue& value) {
    return (type==BindingType::String&&std::holds_alternative<std::string>(value))||
        (type==BindingType::Integer&&std::holds_alternative<std::int64_t>(value))||
        (type==BindingType::Real&&std::holds_alternative<double>(value))||
        (type==BindingType::Boolean&&std::holds_alternative<bool>(value));
}
void format(const SkinValue& value,const SkinElement& element,std::string& output) {
    if(const auto* s=std::get_if<std::string>(&value)){output.assign(*s);return;}
    if(const auto* b=std::get_if<bool>(&value)){output.assign(*b?"true":"false");return;}
    char buffer[512];std::to_chars_result result{buffer,{}};
    const bool numeric=element.kind==ElementKind::Number;
    if(const auto* i=std::get_if<std::int64_t>(&value)) {
        result=std::to_chars(buffer,buffer+sizeof(buffer),*i);
        if(numeric&&element.numberFormat.decimals&&result.ec==std::errc{}) {
            *result.ptr++='.';std::fill_n(result.ptr,element.numberFormat.decimals,'0');result.ptr+=element.numberFormat.decimals;
        }
    } else if(const auto* d=std::get_if<double>(&value)) {
        if(!std::isfinite(*d)){output.assign(element.text);return;}
        result=std::to_chars(buffer,buffer+sizeof(buffer),*d,std::chars_format::fixed,numeric?element.numberFormat.decimals:2);
    } else {output.assign(element.text);return;}
    if(result.ec!=std::errc{}){output.assign(element.text);return;}
    std::string_view raw(buffer,static_cast<std::size_t>(result.ptr-buffer));
    const auto dot=raw.find('.');const auto end=dot==std::string_view::npos?raw.size():dot;
    const auto sign=raw.starts_with('-')?1u:0u;
    const std::size_t digits=end-sign;
    const std::size_t count=numeric?std::max<std::size_t>(digits,element.numberFormat.minDigits):digits;
    output.clear();if(sign)output.push_back('-');
    for(std::size_t i=0;i<count;++i) {
        if(numeric&&element.numberFormat.grouping&&i&&(count-i)%3==0)output.push_back(',');
        output.push_back(i<count-digits?'0':raw[sign+i-(count-digits)]);
    }
    if(dot!=std::string_view::npos)output.append(raw.substr(dot));
}
}
std::span<const BindingDefinition> SkinBindingRegistry::definitions() noexcept {return soluthm::skin::definitions;}
const BindingDefinition* SkinBindingRegistry::find(std::string_view name) noexcept {
    // Hot in Lua number()/option()/text() calls and per-layer lookups; built once, first definition wins.
    static const auto index=[]{
        std::unordered_map<std::string_view,const BindingDefinition*> names;
        names.reserve(std::size(soluthm::skin::definitions)*2);
        for(const auto& d:soluthm::skin::definitions)names.emplace(d.name,&d);
        return names;
    }();
    const auto found=index.find(name);
    return found==index.end()?nullptr:found->second;
}
const BindingDefinition* SkinBindingRegistry::find(BindingId id) noexcept {
    const auto index=static_cast<std::size_t>(id);
    return index<std::size(soluthm::skin::definitions)?&soluthm::skin::definitions[index]:nullptr;
}
bool SkinBindingRegistry::allowed(BindingId id,ScreenKind screen) noexcept {
    const auto* d=find(id);const unsigned s=static_cast<unsigned>(screen);
    return d&&s<6&&(d->screens&(1u<<s));
}
const SkinValue& SkinDataSnapshot::value(BindingId id) const noexcept {
    static const SkinValue absent;
    const auto i=static_cast<std::size_t>(id);return active_&&i<values_.size()?values_[i]:absent;
}
int beatorajaRateSlot(int type,bool slider) noexcept {
    using R=BeatorajaRate;
    if(slider){
        switch(type){
        case 1:return int(R::SelectPosition);
        case 4:return int(R::Cover1);case 5:return int(R::Cover2);case 6:return int(R::MusicProgress);
        case 7:return int(R::SkinSelectScroll); // skin select: custom option list position
        case 8:return int(R::RankingPosition);  // result: the first ranking row shown
        case 17:return int(R::MasterVolume);case 18:return int(R::KeyVolume);case 19:return int(R::BgmVolume);
        default:return -1;
        }
    }
    switch(type){
    // beatoraja reads graph and slider types from one table, so a graph may show a volume (BMZ settings window).
    case 17:return int(R::MasterVolume);case 18:return int(R::KeyVolume);case 19:return int(R::BgmVolume);
    case 103:return int(R::Level); // music select
    case 105:case 106:case 107:case 108:case 109:return int(R::LevelBeginner)+type-105;
    case 101:return int(R::MusicProgress);case 102:return int(R::LoadProgress);
    case 110:return int(R::Score);case 111:return int(R::ScoreNow);case 112:return int(R::BestNow);case 113:return int(R::Best);
    case 114:return int(R::TargetNow);case 115:return int(R::Target);
    case 140:case 141:case 142:case 143:case 144:return int(R::SelectPerfect)+type-140;
    // beatoraja scores only in EX, so 146 (score rate) and 147 (EX score rate) are the same value.
    case 145:return int(R::SelectCombo);case 146:case 147:return int(R::SelectExScore);
    default:return -1;
    }
}
bool beatorajaSelectNumberRef(int ref) noexcept {
    return (ref>=17&&ref<=19)||(ref>=27&&ref<=29)||(ref>=57&&ref<=59)||
        (ref>=30&&ref<=37)||(ref>=45&&ref<=49)||(ref>=71&&ref<=89)||(ref>=360&&ref<=365)||ref==333||
        (ref>=90&&ref<=92)||(ref>=101&&ref<=106)||(ref>=110&&ref<=114)||
        (ref>=280&&ref<=289)||(ref>=320&&ref<=330)||(ref>=350&&ref<=354)||
        ref==96||ref==170||ref==171||ref==271||ref==371||ref==400||
        ref==10||ref==12||ref==300||ref==310||ref==311||ref==312||ref==313||ref==368||ref==370||
        ref==1163||ref==1164;
}
int beatorajaSelectTextSlot(int ref) noexcept {
    if(ref>=150&&ref<=159)return ref-150;
    // Skin select (type 9): 50 skin name, 100-105 custom option names, 110-115 their values.
    if(ref>=100&&ref<=105)return 14+ref-100;
    if(ref>=110&&ref<=115)return 20+ref-110;
    // Target list around the current target (text 3): 200-209 the 10th..1st previous, 210-219 the 1st..10th next.
    // 1 the rival's name, 1030/1031 the chart's MD5 and SHA-256.
    if(ref>=201&&ref<=218)return 27+ref-201;
    switch(ref){case 200:return 45;case 219:return 46;case 1:return 47;case 1030:return 48;case 1031:return 49;case 3:return 10;case 30:return 11;case 1000:return 12;case 50:return 13;
    case beatorajaBmzSelectModeText:return 26;default:return -1;}
}
int beatorajaHostNumberSlot(int ref,ScreenKind screen) noexcept {
    const bool play=screen==ScreenKind::Play,result=screen==ScreenKind::Result,select=screen==ScreenKind::Select;
    if(ref==1902)return play||select?0:-1;
    if(ref==19170)return play?1:-1;
    if(ref>=450&&ref<470)return play||result?2+ref-450:-1;
    if(beatorajaKeyJudgeRef(ref))return !play?-1:ref<1000?22+ref-500:71+ref-1510;
    if(ref>=1930&&ref<=1941)return select?42+ref-1930:-1;
    if(ref==1942)return select?69:-1;
    if(ref==19250)return select?88:-1;
    if(ref==372||ref==373)return play||result?54+ref-372:-1;
    if(!result)return -1;
    if(ref>=350&&ref<=354)return 56+ref-350;
    switch(ref){
    case 183:return 61;case 184:return 62;
    case 155:return 63;case 156:return 64;
    case 122:case 135:case 157:return 65;case 123:case 136:case 158:return 66;
    case 368:return 67;case 407:return 68;
    case 92:return 89;case 154:return 90;case 1163:return 91;case 1164:return 92; // main BPM, next rank, length
    default:return -1;
    }
}
int beatorajaHostTextSlot(int ref,ScreenKind screen) noexcept {
    const bool play=screen==ScreenKind::Play,result=screen==ScreenKind::Result,select=screen==ScreenKind::Select;
    if(ref>=1001&&ref<=1003)return play||result||select||screen==ScreenKind::SongIntro?ref-1001:-1;
    if(ref==1||ref==3)return play||result?3:-1; // the target's name; on music select 3 is a select text
    if(ref==1943)return select?4:-1;
    if(ref>=1950&&ref<=1959)return select?5+ref-1950:-1;
    if(ref>=150&&ref<=159)return result?15+ref-150:-1;
    return -1;
}
std::optional<std::int64_t> SkinDataSnapshot::beatorajaHostNumber(int ref) const noexcept {
    const int slot=active_?beatorajaHostNumberSlot(ref,screen_):-1;
    return slot<0?std::nullopt:hostNumbers_[static_cast<std::size_t>(slot)];
}
std::string_view SkinDataSnapshot::beatorajaHostText(int ref) const noexcept {
    const int slot=active_?beatorajaHostTextSlot(ref,screen_):-1;
    return slot<0?std::string_view{}:hostTexts_[static_cast<std::size_t>(slot)];
}
std::optional<std::int64_t> SkinDataSnapshot::beatorajaSelectNumber(int ref) const noexcept {
    if(ref<0||ref>=static_cast<int>(selectNumbers_.size()))return {};
    return selectNumbers_[static_cast<std::size_t>(ref)];
}
std::string_view SkinDataSnapshot::beatorajaSelectText(int ref) const noexcept {
    const int slot=beatorajaSelectTextSlot(ref);
    return slot<0?std::string_view{}:selectTexts_[static_cast<std::size_t>(slot)];
}
std::optional<int> SkinDataSnapshot::beatorajaSelectEventIndex(int ref) const noexcept {
    if(ref<0||ref>=static_cast<int>(selectEvents_.size()))return {};
    return selectEvents_[static_cast<std::size_t>(ref)];
}
void SkinDataProvider::resetBeatorajaSelectRefs() noexcept {
    snapshot_.selectNumbers_.fill(std::nullopt);
    snapshot_.selectEvents_.fill(std::nullopt);
    for(auto& text:snapshot_.selectTexts_)text.clear();
}
void SkinDataProvider::setBeatorajaSelectEventIndex(int ref,int value) noexcept {
    if(ref>=0&&ref<static_cast<int>(snapshot_.selectEvents_.size()))
        snapshot_.selectEvents_[static_cast<std::size_t>(ref)]=value;
}
void SkinDataProvider::setBeatorajaSelectNumber(int ref,std::int64_t value) noexcept {
    if(ref>=0&&ref<static_cast<int>(snapshot_.selectNumbers_.size()))
        snapshot_.selectNumbers_[static_cast<std::size_t>(ref)]=value;
}
void SkinDataProvider::setBeatorajaSelectText(int ref,std::wstring_view value) {
    const int slot=beatorajaSelectTextSlot(ref);
    if(slot<0||value.empty())return;
    const int length=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);
    auto& text=snapshot_.selectTexts_[static_cast<std::size_t>(slot)];
    text.resize(static_cast<std::size_t>(length));
    if(length)WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),text.data(),length,nullptr,nullptr);
}
void SkinDataProvider::setBeatorajaHostNumber(int ref,std::optional<std::int64_t> value) noexcept {
    const int slot=snapshot_.active_?beatorajaHostNumberSlot(ref,snapshot_.screen_):-1;
    if(slot<0)return;
    auto& old=snapshot_.hostNumbers_[static_cast<std::size_t>(slot)];
    if(old!=value){old=value;++snapshot_.revision_;}
}
void SkinDataProvider::setBeatorajaHostText(int ref,std::wstring_view value) {
    const int slot=snapshot_.active_?beatorajaHostTextSlot(ref,snapshot_.screen_):-1;
    if(slot<0)return;
    value=value.substr(0,4096);
    auto& wide=hostWide_[static_cast<std::size_t>(slot)];
    if(wide==value)return;
    wide=value;
    auto& text=snapshot_.hostTexts_[static_cast<std::size_t>(slot)];
    const int length=value.empty()?0:WideCharToMultiByte(CP_UTF8,0,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);
    text.resize(static_cast<std::size_t>(length));
    if(length)WideCharToMultiByte(CP_UTF8,0,value.data(),static_cast<int>(value.size()),text.data(),length,nullptr,nullptr);
    ++snapshot_.revision_;
}
void SkinDataProvider::clear() {
    snapshot_.hostNumbers_.fill(std::nullopt);
    for(auto& text:snapshot_.hostTexts_)text.clear();
    for(auto& wide:hostWide_)wide.clear();
    for(auto& value:snapshot_.values_)value=std::monostate{};
    snapshot_.rates_={};
    snapshot_.graphs_={};
    snapshot_.ir_.reset();
    snapshot_.beatoraja_.irOptions=0;
    snapshot_.active_=false;++snapshot_.revision_;seen_.reset();
}
void SkinDataProvider::beginFrame(ScreenKind screen) {
    if(!screenName(screen)){clear();return;}
    if(!snapshot_.active_||snapshot_.screen_!=screen){clear();snapshot_.screen_=screen;snapshot_.active_=true;}
    seen_.reset();
}
bool SkinDataProvider::set(BindingId id,const SkinValue& value) {
    const auto* d=SkinBindingRegistry::find(id);
    if(!snapshot_.active_||!d||!SkinBindingRegistry::allowed(id,snapshot_.screen_)||!matches(d->type,value))return false;
    if(const auto* real=std::get_if<double>(&value);real&&!std::isfinite(*real))return false;
    if(const auto* s=std::get_if<std::string>(&value);s) {
        if(s->size()>16384||s->find('\0')!=std::string::npos)return false;
        const auto count=s->empty()?0:MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s->data(),static_cast<int>(s->size()),nullptr,0);
        if((!s->empty()&&!count)||count>4096)return false;
    }
    const auto i=static_cast<std::size_t>(id);seen_.set(i);
    wideValid_.reset(i);
    auto& old=snapshot_.values_[i];if(old!=value){old=value;++snapshot_.revision_;}return true;
}
bool SkinDataProvider::setWide(BindingId id,std::wstring_view value) {
    const auto* d=SkinBindingRegistry::find(id);
    if(!snapshot_.active_||!d||d->type!=BindingType::String||!SkinBindingRegistry::allowed(id,snapshot_.screen_)||value.size()>4096)return false;
    const auto i=static_cast<std::size_t>(id);
    if(wideValid_[i]&&wideCache_[i]==value&&std::holds_alternative<std::string>(snapshot_.values_[i])){seen_.set(i);return true;}
    const auto length=value.empty()?0:WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);
    if(!value.empty()&&!length)return false;
    std::string utf8(static_cast<std::size_t>(length),'\0');
    if(length)WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,value.data(),static_cast<int>(value.size()),utf8.data(),length,nullptr,nullptr);
    if(!set(id,utf8))return false;wideCache_[i].assign(value);wideValid_.set(i);return true;
}
void SkinDataProvider::endFrame() {
    for(std::size_t i=0;i<snapshot_.values_.size();++i)if(!seen_[i]&&!std::holds_alternative<std::monostate>(snapshot_.values_[i])) {
        snapshot_.values_[i]=std::monostate{};++snapshot_.revision_;
    }
}
CompiledBinding SkinBindingResolver::compile(const SkinElement& e,ScreenKind screen,std::vector<BindingDiagnostic>& diagnostics) {
    if(e.binding.empty())return {};
    const auto* d=SkinBindingRegistry::find(e.binding);
    const char* message=nullptr;
    if(!d)message="Unknown binding";
    else if(!SkinBindingRegistry::allowed(d->id,screen))message="Binding belongs to a different screen";
    else if(e.kind==ElementKind::Number&&d->type!=BindingType::Integer&&d->type!=BindingType::Real)message="Number element needs a numeric binding";
    if(message){diagnostics.push_back({e.id,e.binding,message});return {BindingId::Invalid,true,screen};}
    return {d->id,true,screen};
}
void SkinBindingResolver::resolve(const SkinElement& e,CompiledBinding binding,const SkinDataSnapshot* snapshot,std::string& output) {
    if(e.numberFormat.decimals>9||e.numberFormat.minDigits>32){output.assign(e.text);return;}
    const SkinValue* value=&e.defaultValue;
    if(binding.declared&&snapshot&&snapshot->active()&&snapshot->screen()==binding.screen&&SkinBindingRegistry::allowed(binding.id,snapshot->screen())) {
        const auto& current=snapshot->value(binding.id);
        if(!std::holds_alternative<std::monostate>(current))value=&current;
    } else if(!binding.declared&&e.kind==ElementKind::Text){output.assign(e.text);return;}
    format(*value,e,output);
}
void SkinBindingResolver::formatValue(const SkinElement& e,const SkinValue& value,std::string& output) {
    format(value,e,output);
}
}
