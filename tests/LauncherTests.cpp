#include "SharedStartupSettings.h"
#include "SongLibrarySources.h"
#include <cstring>
#include <fstream>
#include <iostream>
#include <thread>
#include <atomic>
void require(bool v,const char* message){if(!v)throw std::runtime_error(message);}
int wmain(int argc,wchar_t** argv){if(argc!=2)return 2;try{
    auto folder=std::filesystem::absolute(argv[1]);std::filesystem::create_directories(folder);
    auto file=folder/(L"설정 日本語 "+std::to_wstring(GetCurrentProcessId())+L".ini");
    {std::ofstream f(file);f<<"[Unknown]\nKeep=original\n[Display]\nFPS=999999\nScreenMode=99\nBGADarkness=25\n[Sound]\nBufferFrames=999\n";}
    const auto autoFile=file.parent_path()/L"auto-buffer.ini";
    {std::ofstream f(autoFile);f<<"[Sound]\nBufferFrames=0\n";}
    require(soluthm::readStartupSettings(autoFile).buffer==0,"automatic buffer not preserved");
    auto s=soluthm::readStartupSettings(file);require(s.fps==240&&s.mode==2&&s.buffer==256&&s.brightness==80,"legacy/default normalization failed");
    require(soluthm::atomicSettingsUpdate(file,[&](auto temp){return WritePrivateProfileStringW(L"Display",L"FPS",L"-1",temp.c_str())!=0;}),"atomic settings save failed");
    require(soluthm::readStartupSettings(file).fps==-1&&soluthm::iniText(file,L"Unknown",L"Keep")==L"original","VSync roundtrip or unknown fields lost");
    require(!soluthm::atomicSettingsUpdate(file,[&](auto temp){WritePrivateProfileStringW(L"Display",L"FPS",L"60",temp.c_str());return false;}),"failed transaction committed");
    require(soluthm::readStartupSettings(file).fps==-1,"failed edit changed live config");
    std::atomic_bool ready{},finish{},acquired{};std::thread game([&]{soluthm::SettingsGate gate(file);acquired=gate.acquire();ready=true;while(!finish)std::this_thread::yield();});
    while(!ready)std::this_thread::yield();bool blocked=!soluthm::atomicSettingsUpdate(file,[](auto){return true;});finish=true;game.join();require(acquired&&blocked,"game/launcher concurrency gate failed");
    require(soluthm::atomicSettingsUpdate(file,[&](auto temp){bms::SongLibrarySources sources;sources.initialize(folder/L"Songs",temp);sources.add(folder/L"外部 曲");return sources.save();}),"source transaction failed");
    bms::SongLibrarySources sources;sources.initialize(folder/L"Songs",file);require(sources.roots.size()==1,"shared sources lost after restart");
    SetEnvironmentVariableW(L"BMS_PLAYER_CONFIG_PATH",file.c_str());require(soluthm::settingsPath()==file,"game/launcher config resolution differs");
    require(soluthm::iniText(file,L"Unknown",L"Keep")==L"original","source save overwrote existing keys");
    {
        // Settings files must stay UTF-16LE with a BOM. A BOM-less ANSI file holding long hex paths is
        // later taken for UTF-16 by Windows, which then appends UTF-16 copies of its sections.
        const auto bytesOf=[](const std::filesystem::path& p){std::ifstream stream(p,std::ios::binary);return std::string(std::istreambuf_iterator<char>(stream),{});};
        const auto unicodeText=[&](const std::filesystem::path& p){
            const auto b=bytesOf(p);require(b.size()>=2&&b[0]=='\xff'&&b[1]=='\xfe',"settings file has no UTF-16LE BOM");
            std::wstring w((b.size()-2)/2,L'\0');std::memcpy(w.data(),b.data()+2,w.size()*2);return w;
        };
        const auto count=[](const std::wstring& text,std::wstring_view what){std::size_t n=0;for(auto i=text.find(what);i!=text.npos;i=text.find(what,i+1))++n;return n;};
        const auto mixed=folder/L"mixed.ini";
        {
            std::ofstream stream(mixed,std::ios::binary);stream<<"[A]\r\nk=1\r\nx=old\r\n";
            const std::wstring tail=L"\r\n[A]\r\nx=new\r\n[B]\r\ny=2\r\n";stream.write(reinterpret_cast<const char*>(tail.data()),std::streamsize(tail.size()*2));
        }
        require(soluthm::ensureUnicodeSettingsFile(mixed,false),"mixed settings file was not repaired");
        require(count(unicodeText(mixed),L"[A]")==1&&soluthm::iniText(mixed,L"A",L"k")==L"1"&&
            soluthm::iniText(mixed,L"A",L"x")==L"new"&&soluthm::iniText(mixed,L"B",L"y")==L"2","mixed settings merge lost or kept stale values");
        const auto ansi=folder/L"ansi.ini";
        {std::ofstream stream(ansi,std::ios::binary);stream<<"[C]\r\nz=3\r\n";}
        require(soluthm::ensureUnicodeSettingsFile(ansi,false)&&count(unicodeText(ansi),L"[C]")==1&&
            soluthm::iniText(ansi,L"C",L"z")==L"3","ANSI settings file was not converted");
        const auto absent=folder/L"absent.ini";std::filesystem::remove(absent);
        require(soluthm::ensureUnicodeSettingsFile(absent,false)&&!std::filesystem::exists(absent),"conversion created a missing file");
        // A new game profile: first-run seed, then the long "utf8:<hex>" paths the LR2 slots store.
        const auto fresh=folder/L"fresh.ini";std::filesystem::remove(fresh);
        require(soluthm::seedLr2SetupForNewSettings(fresh,fresh),"fresh profile seed failed");
        std::wstring hex=L"utf8:";for(char c:std::string("C:\\Users\\player\\Soluthm\\Assets/Skins\\20th tricoro for HD\\Select\\select.lr2skin"))
            {constexpr wchar_t digits[]=L"0123456789abcdef";hex+=digits[(unsigned char)c>>4];hex+=digits[(unsigned char)c&15];}
        for(const auto* key:{L"Select",L"Decide",L"Play7",L"Play5",L"Play14",L"Play10",L"Play9",L"Result"})
            WritePrivateProfileStringW(L"LR2Skin",key,hex.c_str(),fresh.c_str());
        WritePrivateProfileStringW(L"LR2Skin",L"SetupPending",L"0",fresh.c_str());
        WritePrivateProfileStringW(nullptr,nullptr,nullptr,fresh.c_str());
        require(count(unicodeText(fresh),L"[LR2Skin]")==1&&GetPrivateProfileIntW(L"LR2Skin",L"SetupPending",1,fresh.c_str())==0&&
            soluthm::iniText(fresh,L"LR2Skin",L"Result")==hex,"fresh profile split into ANSI and UTF-16 sections");
    }
    std::cout<<"Shared launcher settings: legacy defaults, VSync, atomic rollback, game exclusion, Unicode source persistence, UTF-16 settings files and shared path passed.\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
