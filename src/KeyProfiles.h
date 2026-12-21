#pragma once
#include <array>
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>
#include <windows.h>
namespace bms {
struct KeyProfiles {
    inline static constexpr int modes[]{5,7,9,10,14,24,4,6,8};
    inline static constexpr int counts[]{6,8,9,12,16,26,4,6,8};
    inline static constexpr int profileCount=9;
    std::array<std::array<UINT,26>,profileCount> keys{};
    // The scratch's second key (beatoraja's scratch B), per profile and side; 0 where there is no second key.
    std::array<std::array<UINT,2>,profileCount> scratchB{};
    // The lane slot of a side's scratch, or -1 if that side has none in the profile.
    static int scratchSlot(int mode,int side){
        if(mode==2||mode>=5)return -1;
        if(side==0)return 0;
        return mode==3?6:mode==4?8:-1;
    }
    // Human-readable notes about lanes that were reset to defaults by load().
    std::vector<std::wstring> warnings;
    KeyProfiles(){
        // Slot order per profile: 1P scratch, 1P keys 1-N, then (DP) 2P scratch, 2P keys 1-N.
        // beatoraja's defaults. Its 14K leaves the 2P key 7 unbound; here it is the backslash key so the lane is playable.
        keys[0]={VK_LSHIFT,'Z','S','X','D','C'};
        keys[1]={VK_LSHIFT,'Z','S','X','D','C','F','V'};
        keys[2]={'Z','S','X','D','C','F','V','G','B'};
        keys[3]={VK_LSHIFT,'Z','S','X','D','C',VK_RSHIFT,VK_OEM_COMMA,'L',VK_OEM_PERIOD,VK_OEM_1,VK_OEM_2};
        keys[4]={VK_LSHIFT,'Z','S','X','D','C','F','V',VK_RSHIFT,VK_OEM_COMMA,'L',VK_OEM_PERIOD,VK_OEM_1,VK_OEM_2,VK_OEM_7,VK_OEM_5};
        // 24KEY: two piano octaves (naturals on the lower row, sharps above them), then wheel up and wheel down.
        // The second octave has no free row of its own, so it runs along the row right of Q and W.
        keys[5]={'Z','S','X','D','C','V','G','B','H','N','J','M',
            'E','R','T','Y','U','I','O','P',VK_OEM_4,VK_OEM_6,VK_OEM_5,VK_OEM_7,VK_LSHIFT,VK_LCONTROL};
        // 4K and 6K: the 7KEY keys without the middle one. 8K: 7KEY's keys and the next one.
        keys[6]={'Z','S','D','C'};
        keys[7]={'Z','S','X','C','F','V'};
        keys[8]={'Z','S','X','D','C','F','V','G'};
        scratchB={{{VK_LCONTROL,0},{VK_LCONTROL,0},{0,0},{VK_LCONTROL,VK_RCONTROL},{VK_LCONTROL,VK_RCONTROL}}};
    }
    void warn(const std::wstring& text){warnings.push_back(text);OutputDebugStringW((text+L"\n").c_str());}
    // Keys the screens themselves use: Enter, Esc, the arrows, the function keys, the number row and
    // Q / W (START / SELECT).
    static bool reservedKey(UINT v){
        return v==0||v>255||v==VK_ESCAPE||v==VK_RETURN||(v>=VK_LEFT&&v<=VK_DOWN)||(v>=VK_F1&&v<=VK_F12)||(v>='0'&&v<='9')||
            v=='Q'||v=='W'||v==VK_LWIN||v==VK_RWIN||v==VK_APPS||v==VK_LMENU||v==VK_RMENU;
    }
    // Moving to the beatoraja control scheme: once, the saved lane keys give way to its defaults. The old
    // sections are kept as "<name>.bak", and what the player changes afterwards is left alone.
    static bool migrateControlScheme(const std::filesystem::path& file){
        if(GetPrivateProfileIntW(L"Controls",L"SchemeVersion",0,file.c_str())>=1)return false;
        std::vector<std::wstring> sections{L"KeyBindings"};
        for(const int mode:modes)sections.push_back(L"KeyBindings"+std::to_wstring(mode));
        std::vector<wchar_t> data(8192);
        for(const auto& section:sections){
            if(!GetPrivateProfileSectionW(section.c_str(),data.data(),static_cast<DWORD>(data.size()),file.c_str()))continue;
            if(!WritePrivateProfileSectionW((section+L".bak").c_str(),data.data(),file.c_str()))return false; // keep the old keys
        }
        const KeyProfiles defaults;
        for(int m=0;m<profileCount;++m)defaults.save(file,m);
        constexpr const wchar_t* names[]{L"Scratch",L"Key1",L"Key2",L"Key3",L"Key4",L"Key5",L"Key6",L"Key7"};
        for(int i=0;i<8;++i)WritePrivateProfileStringW(L"KeyBindings",names[i],std::to_wstring(defaults.keys[1][i]).c_str(),file.c_str());
        return WritePrivateProfileStringW(L"Controls",L"SchemeVersion",L"1",file.c_str())!=FALSE;
    }
    // A single invalid or duplicate lane resets only that lane to its default; the rest of the
    // profile is kept. If the defaults then collide with kept keys, the whole mode is reset.
    void load(const std::filesystem::path& file){
        for(int m=0;m<profileCount;++m){
            const auto section=L"KeyBindings"+std::to_wstring(modes[m]);
            const auto defaults=keys[m];auto loaded=defaults;
            for(int i=0;i<counts[m];++i){
                const auto key=L"Lane"+std::to_wstring(i);
                UINT v=GetPrivateProfileIntW(section.c_str(),key.c_str(),defaults[i],file.c_str());
                // Older captures stored the side-less Shift/Ctrl codes, which key events never report
                // (they are normalized to the left/right code), so such a lane could never fire.
                if(v==VK_SHIFT)v=defaults[i]==VK_RSHIFT?VK_RSHIFT:VK_LSHIFT;
                else if(v==VK_CONTROL)v=VK_LCONTROL;
                if(reservedKey(v)||std::find(loaded.begin(),loaded.begin()+i,v)!=loaded.begin()+i){
                    warn(section+L" "+key+L": 사용할 수 없거나 중복된 키라 기본값으로 되돌렸습니다.");
                    v=defaults[i];
                }
                loaded[i]=v;
            }
            bool unique=true;
            for(int i=0;i<counts[m]&&unique;++i)unique=std::find(loaded.begin(),loaded.begin()+i,loaded[i])==loaded.begin()+i;
            if(!unique){warn(section+L": 키가 겹쳐 전체 기본값을 사용합니다.");loaded=defaults;}
            keys[m]=loaded;
            for(int side=0;side<2;++side){
                const int slot=scratchSlot(m,side);
                if(slot<0)continue;
                const auto key=L"Lane"+std::to_wstring(slot)+L"B";
                UINT v=GetPrivateProfileIntW(section.c_str(),key.c_str(),scratchB[m][side],file.c_str());
                // 0 is "no second key"; a key that a lane or the other scratch already has is dropped.
                const auto lanesEnd=loaded.begin()+counts[m];
                const bool taken=std::find(loaded.begin(),lanesEnd,v)!=lanesEnd||(side==1&&v==scratchB[m][0]);
                scratchB[m][side]=v&&!reservedKey(v)&&!taken?v:0;
            }
        }
    }
    void save(const std::filesystem::path& file,int mode)const{
        const auto section=L"KeyBindings"+std::to_wstring(modes[mode]);
        for(int i=0;i<counts[mode];++i){const auto key=L"Lane"+std::to_wstring(i);WritePrivateProfileStringW(section.c_str(),key.c_str(),std::to_wstring(keys[mode][i]).c_str(),file.c_str());}
        for(int side=0;side<2;++side){
            const int slot=scratchSlot(mode,side);
            if(slot>=0)WritePrivateProfileStringW(section.c_str(),(L"Lane"+std::to_wstring(slot)+L"B").c_str(),std::to_wstring(scratchB[mode][side]).c_str(),file.c_str());
        }
    }
};
}
