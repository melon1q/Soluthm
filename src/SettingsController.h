#pragma once
#include "BgaVideoResolution.h"
#include "BgaVideoCadence.h"
#include "ControllerModel.h"
#include "SelectFrameClock.h"
#include "FrameRateSettings.h"
#include <algorithm>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include <utility>

namespace bms {
struct SettingResult { bool applied{}; int value{}; std::wstring error; };
// Numeric command IDs preserve the existing native/RML mapping. Values are
// domain values (FPS, quarter-speed steps, percentages), never HWNDs.
class SettingsController {
public:
    using Read = std::function<int(int)>;
    using Apply = std::function<bool(int, int, std::wstring&)>;
    SettingsController(Read read, Apply apply, std::function<void()> save)
        : read_(std::move(read)), apply_(std::move(apply)), save_(std::move(save)) {}
    static int canonicalId(int id) {
        constexpr int originals[]{1012, 1021, 1013, 1026, 1023, 1029, 1049};
        return id >= 1260 && id <= 1266 ? originals[id - 1260] : id;
    }
    static bool normalize(int id, int& value) {
        if(id==1096||id==1054){value=std::clamp(value,0,100);return true;}
        if(id==1055||id==1056){value=std::clamp(value,-200,200);return true;}
        if(id==1057){value=std::clamp(value,-100,100);return true;}
        if(id==1058)return value>=0&&value<=2;
        if(id==1290)return value>=0&&value<=5;          // HI-SPEED FIX: off, start, max, main, min, constant.
        if(id==1291)return value==0||value==60||value==120; // Select screen FPS; 0 follows the monitor.
        if(id==1295||id==1297)return value>=0&&value<=11; // 1P / 2P lane option: off, mirror, random, S-random, H-random, ALL-SCR, R-random, spiral, cross, random-EX, S-random-EX, adaptive random.
        if(id==1097)return value==0||value==1;
        if(id==1296||id==1298||id==1300||id==1301)return value==0||value==1;          // 3 second wait before the song.
        if(id>=1302&&id<=1304)return value==0||value==1;                              // BPM guide, hidden / processed notes.
        if(id==1305)return value>=0&&value<=4;          // DP option: off, FLIP, BATTLE, L-ASSIST, G-BATTLE.
        if(id==1306)return value>=0&&value<=4;          // Gauge auto shift: off, continue, survival to groove, best clear, select to under.
        if(id==1308)return normalizeBgaVideoScalePercent(value)==value;
        if(id==1309)return value>=0&&value<=bgaSharpeningMax;
        if(id==1310)return normalizeBgaVideoFps(value)==value;
        if(id==1347)return value>=0&&value<=3;
        if(id==1351)return value==0||value==1;
        if(id==1352)return value>=0&&value<=2;          // ADAPTIVE RANDOM: performance, balanced, training.
        if(id==1353){value=std::clamp(value,0,100);return true;} // Its strength, and what it works on.
        if(id>=1354&&id<=1360)return value==0||value==1;
        if(id==1311||(id>=1315&&id<=1317))return value==0||value==1;
        if(id==1318)return controller::validPollingRate(value);
        if(id==1320){value=std::clamp(value,0,2000);return true;}                      // Green number; 0 is CLASSIC.
        if(id>=1321&&id<=1325)return value==0||value==1;                              // Normalize play / preview, NO MINE, LEGACY NOTE, per-lane auto judge.
        if(id>=1330&&id<=1346)return value==0||value==1;                              // Lane auto play, one per key, and hiding its notes.
        if(id==1314)return value>=0&&value<=2;          // Top menu bar: auto-hide, pinned, hidden.
        if(id==1312)return std::ranges::find(SelectFrameClock::powerSavingDelays,value)!=SelectFrameClock::powerSavingDelays.end();
        if(id==1313)return std::ranges::find(SelectFrameClock::powerSavingRates,value)!=SelectFrameClock::powerSavingRates.end();
        if(id==1307)return value>=0&&value<=2;          // Bottom shiftable gauge: ASSIST EASY, EASY, NORMAL.
        if(id==1098)return value>=800&&value<=1500;
        if(id==1099)return value>=0&&value<=2;
        if(id==1052)return value>=0&&value<=3;
        if(id==1050||id==1051)return value>=-1&&value<=1;
        if(id==1053)return value>=0&&value<=321;         // Exact bounds checked against the current output choices.
        if (id == 1049) return value >= 0 && value <= 4;
        if (id == 1012) return validFpsSetting(value);
        if (id == 1013) { value = std::clamp(value, 2, 40); return true; }
        if (id == 1018) { value = std::clamp(value, -4096, 4096); return true; }
        if (id == 1045 || id == 1046) { value = std::clamp(value, -256, 256); return true; }
        if (id >= 1041 && id <= 1043) { value = std::clamp(value, 10, 100); return true; }
        if (id == 1020 || id == 1021 || id == 1022 || id == 1276 || (id >= 1030 && id <= 1033) || id == 1037 || id == 1038 || id == 1040) {
            value = std::clamp(value, 0, 100); if (id == 1021) value = (value + 5) / 10 * 10; return true;
        }
        if (id == 1025 || (id >= 1270 && id <= 1274) || id == 1039 || id == 1044 || id == 1059 || id == 1067 || id == 1068 || id == 1047 || (id >= 1200 && id <= 1206))
            return value == 0 || value == 1;
        if (id == 1029) return value >= 0 && value <= 8; // NORMAL, EASY, HARD, DEATH, P-ATTACK, G-ATTACK, ASSIST EASY, EX-HARD, HAZARD
        if (id == 1023 || id == 1024) return value >= 0 && value <= 2;
        if (id == 1026 || id == 1035 || id == 1275) return value >= 0 && value <= 3;
        if (id == 1027) return value == 36;   // the note height is fixed to the sheet cell height
        if (id == 1034) return value == 0 || value == 32 || value == 64 || value == 128 || value == 256 || value == 512 || value == 1024;
        if (id >= 1100 && id <= 1107) return value >= 0 && value < 10;
        if (id == 1048) return value >= 0; // Backend checks the current resolution enumeration.
        return false;
    }
    SettingResult set(int id, int value) {
        id = canonicalId(id);
        if (!normalize(id, value)) return {false, read_(id), L"지원하지 않는 설정 값입니다."};
        std::wstring error;
        if (!apply_(id, value, error)) return {false, read_(id), std::move(error)};
        save_(); return {true, read_(id), {}};
    }
    bool enqueue(int id, int value) {
        id = canonicalId(id); if (!normalize(id, value)) return false;
        pending_.push_back({id, value}); return true;
    }
    // Drain outside RmlUi event dispatch before the next UI update. Failed
    // hardware commands return the unchanged actual value and do not persist.
    std::vector<SettingResult> drain() {
        std::vector<SettingResult> results;
        while (!pending_.empty()) { const auto item = pending_.front(); pending_.pop_front(); results.push_back(set(item.first, item.second)); }
        return results;
    }
    void clearPending() { pending_.clear(); }
    std::map<int, int> snapshot() const {
        std::map<int, int> values;
        for (int id : {1012,1013,1018,1020,1021,1022,1023,1024,1025,1026,1027,1029,1034,1035,1037,1038,1039,1040,1041,1042,1043,1044,1045,1046,1047,1048,1049,1050,1051,1052,1053,1054,1055,1056,1057,1058,1059,1067,1068,1096,1097,1098,1099,1290,1291,1295,1296,1297,1298,1300,1301,1302,1303,1304,1305,1306,1307,1308,1309,1310,1311,1312,1313,1314,1315,1316,1317,1318,1320,1321,1322,1323,1324,1325,1347,1351,1352,1353,1270,1271,1272,1273,1274,1275,1276}) values[id] = read_(id);
        for (const auto& range : {std::pair{1030,1033}, std::pair{1100,1107}, std::pair{1200,1206}, std::pair{1330,1346}, std::pair{1354,1360}})
            for (int id = range.first; id <= range.second; ++id) values[id] = read_(id);
        return values;
    }
private:
    Read read_; Apply apply_; std::function<void()> save_;
    std::deque<std::pair<int,int>> pending_;
};
}
