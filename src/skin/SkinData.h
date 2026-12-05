#pragma once
#include "SkinPackage.h"
#include <array>
#include <bitset>
#include <span>
#include <string_view>

namespace soluthm::skin {
enum class BindingType { String, Integer, Real, Boolean };
enum class BindingId : std::uint8_t {
    SongTitle, SongArtist, SongGenre, SongBpm, ChartLevel, ChartLevelText, ChartDifficultyColor,
    PlayCombo, PlayScore, PlayGauge, PlayJudgement, PlayJudgementCombo, PlayPaused,
    ResultScore, ResultRank, ResultClearType, ResultMaxCombo, ResultCleared, PlayGaugeMode,
    SelectSpeedText, SelectJudgementText, SelectGaugeMode,
    PlayJudgementGrade, PlayJudgementAge,
    PlayJudgementProfile,
    SelectRecordBestScore, SelectRecordBestRank, SelectRecordClearType, SelectRecordMaxCombo,
    InfoNormalNotes, InfoLongNotes, InfoDuration,
    SongSubtitle,
    SummarySpeed, SummaryGauge, SummaryAccuracy, SummaryVolume,
    SelectKeyMode,
    PlayKeyGuide,
    SongFullTitle, PlayMaxCombo, PlayExScore, PlayBeatorajaPoint, PlayBeatorajaGauge,
    PlayMinBpm, PlayMaxBpm, PlayCurrentBpm,
    ResultExScore, ResultBeatorajaPoint, ResultPerfect, ResultGreat, ResultGood, ResultBad, ResultPoor,
    ResultTotalNotes, ResultRate, ResultRateDecimal,
    // Beatoraja play numbers (docs/BeatorajaSkinSupport.md); clock.* are every screen's local time.
    PlayElapsedMinute, PlayElapsedSecond, PlayRemainMinute, PlayRemainSecond, PlayLoadProgress, PlayHiSpeed,
    PlayHiSpeedDecimal, PlayDuration, PlayDurationGreen, PlayDurationRef1312, PlayDurationRef1313, PlayDurationRef1314,
    PlayDurationRef1315, PlayDurationRef1316, PlayDurationRef1317, PlayDurationRef1318, PlayDurationRef1319, PlayDurationRef1320,
    PlayDurationRef1321, PlayDurationRef1322, PlayDurationRef1323, PlayDurationRef1324, PlayDurationRef1325, PlayDurationRef1326,
    PlayDurationRef1327, PlayLaneCover, PlayLift, PlayHidden, PlayJudgeTiming, PlayMainBpm,
    PlayGaugeDecimal, PlayRate, PlayRateDecimal, PlayEarlyPerfect, PlayLatePerfect, PlayEarlyGreat,
    PlayLateGreat, PlayEarlyGood, PlayLateGood, PlayEarlyBad, PlayLateBad, PlayEarlyPoor,
    PlayLatePoor, PlayTotalEarly, PlayTotalLate, PlayComboBreak, PlayPoorMiss, PlayBadPoorMiss,
    PlayJudgeOffset, PlayBestExScore, PlayTargetExScore, PlayDiffBest, PlayDiffTarget, PlayDiffNextRank,
    PlayTargetRate, PlayTargetRateDecimal, PlayNotesNormal, PlayNotesLong, PlayNotesScratch, PlayNotesBss,
    PlayNotesMine, ClockYear, ClockMonth, ClockDay, ClockHour, ClockMinute,
    ClockSecond,
    SongSubartist, SongFullArtist,
    Count, Invalid=255
};
struct BindingDefinition { BindingId id; std::string_view name; BindingType type; unsigned screens; };
struct BeatorajaPlayState {
    int keyMode=-1,difficulty=-1,gaugeType{},judgement=-1,autoplay{},cover{},hidden{},timing{};
    double gauge{},border{},lift{};
    bool hasBga{},bgaEnabled{},bgaExtended{},longNotes{},paused{},replay{};
    int resultRank=-1; // beatoraja result rank: 0 AAA .. 7 F, -1 outside the result screen
    bool resultCleared{};
    // Play state for beatoraja ops: loading done (80/81), BPM change (176/177), practice (1080), judge rank
    // (180 very hard .. 184 very easy as 0..4), current 1P rank (200-207 as 0..7) and judged grades (2241-2246 bits).
    bool loaded=true,bpmChange{},practice{};
    int judgeRank=-1,playRank=-1,judgeExists{};
    bool operator==(const BeatorajaPlayState&) const = default;
};
std::optional<bool> beatorajaOption(const BeatorajaPlayState&,int id) noexcept;
class SkinBindingRegistry {
public:
    static std::span<const BindingDefinition> definitions() noexcept;
    static const BindingDefinition* find(std::string_view name) noexcept;
    static const BindingDefinition* find(BindingId id) noexcept;
    static bool allowed(BindingId id,ScreenKind screen) noexcept;
};
class SkinDataSnapshot {
public:
    ScreenKind screen() const noexcept {return screen_;}
    bool active() const noexcept {return active_;}
    std::uint64_t revision() const noexcept {return revision_;}
    const SkinValue& value(BindingId id) const noexcept;
    const BeatorajaPlayState& beatorajaPlay() const noexcept {return beatoraja_;}
private:
    friend class SkinDataProvider;
    ScreenKind screen_{};
    bool active_{};
    std::uint64_t revision_{};
    std::array<SkinValue,static_cast<std::size_t>(BindingId::Count)> values_;
    BeatorajaPlayState beatoraja_;
};
// Only the host owns this writer. Skins receive a const snapshot, never engine pointers.
// begin/set/end and renderer update run on the same UI owner thread.
class SkinDataProvider {
public:
    void beginFrame(ScreenKind screen);
    bool set(BindingId id,const SkinValue& value);
    bool setWide(BindingId id,std::wstring_view value);
    void setBeatorajaPlay(BeatorajaPlayState state) noexcept {snapshot_.beatoraja_=state;}
    void endFrame();
    void clear();
    const SkinDataSnapshot& snapshot() const noexcept {return snapshot_;}
private:
    SkinDataSnapshot snapshot_;
    std::bitset<static_cast<std::size_t>(BindingId::Count)> seen_;
    std::bitset<static_cast<std::size_t>(BindingId::Count)> wideValid_;
    std::array<std::wstring,static_cast<std::size_t>(BindingId::Count)> wideCache_;
};
struct BindingDiagnostic { std::string element,binding,message; };
struct CompiledBinding { BindingId id=BindingId::Invalid; bool declared{}; ScreenKind screen{}; };
class SkinBindingResolver {
public:
    static CompiledBinding compile(const SkinElement& element,ScreenKind screen,
        std::vector<BindingDiagnostic>& diagnostics);
    // Reuses output capacity. No name lookup or JSON work after compile().
    static void resolve(const SkinElement& element,CompiledBinding binding,
        const SkinDataSnapshot* snapshot,std::string& output);
    static void formatValue(const SkinElement&,const SkinValue&,std::string& output);
};
}
