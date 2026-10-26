#include "AsyncVideoBga.h"
#include "BgaVideoLayers.h"
#include "BgaTimeline.h"
#include <fstream>
#include <vfw.h>
#include <iostream>
#include <stdexcept>

void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }

#include "VideoFixtures.h"
using fixtures::writeVideo;

int wmain(int argc, wchar_t** argv) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    if (FAILED(MFStartup(MF_VERSION))) { CoUninitialize(); return 1; }
    AVIFileInit();
    int result = 0;
    try {
        const auto root = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path(L"Validation/VideoTests");
        std::filesystem::create_directories(root);
        const auto clip = root / L"timing.avi";
        writeVideo(clip);
        const auto offsetClip = root / L"offset.avi";
        writeVideo(offsetClip, 10);
        {
            VideoBga video;
            require(video.open(offsetClip) && video.update(0) && video.ready(), "video timestamp offset delayed the first frame");
            require(video.pixels().front() == 0xffff0000u, "wrong first frame for offset video");
            require(video.update(1.1) && video.pixels().front() == 0xff00ff00u, "offset video drifted after its first frame");
            require(video.update(0) && video.pixels().front() == 0xffff0000u, "offset video rewind used the wrong stream timestamp");
            require(video.open(offsetClip) && video.update(2.1) && video.pixels().front() == 0xff0000ffu,
                "initial preview seek treated the seek target as the stream origin");
        }
        {
            VideoBga video;
            require(video.open(clip) && video.update(0) && video.ready(), "first video frame missing at time zero");
            require(video.pixels().front() == 0xffff0000u, "wrong first video frame");
            require(video.update(1.1) && video.pixels().front() == 0xff00ff00u, "video clock advanced incorrectly");
            require(video.update(0) && video.pixels().front() == 0xffff0000u, "video rewind did not restore first frame");
        }
        {
            AsyncVideoBga video;
            video.open(root / L"missing.mp4", 32, 32);
            require(!video.waitUntilPrepared(), "missing video was marked prepared");
            for (int repeat = 0; repeat < 3; ++repeat) {
                video.open(clip, 32, 32);
                require(video.waitUntilPrepared(), "song loading finished before first video frame was prepared");
                const auto first = video.frame();
                require(first && first->width == 32 && first->pixels.front() == 0xffff0000u, "initial scaled video frame unavailable");
                video.request(1.1, 32, 32);
                require(video.waitUntilPrepared() && video.frame()->pixels.front() == 0xff00ff00u, "prepared frame does not follow requested song time");
                video.request(0, 32, 32);
                require(video.waitUntilPrepared() && video.frame()->pixels.front() == 0xffff0000u, "restart completed before rewind frame was prepared");
            }
            const std::atomic_bool cancelled{true};
            require(!video.waitUntilPrepared(&cancelled), "cancelled preparation succeeded");
            video.reset();
            require(!video.ready(), "old video survived reset");
        }
        {
            // Present but broken original + a playable, same-stem conversion.
            const auto broken=root/L"converted.mpeg";
            {std::ofstream file(broken,std::ios::binary);file<<"not a playable MPEG";}
            const auto replacement=root/L"converted.avi";writeVideo(replacement);
            bms::Chart chart;chart.bitmaps[L"01"]=broken;chart.fallbackVideo=replacement;
            chart.bga={{2,bms::BgaLayer::Base,L"01"},{4,bms::BgaLayer::Base,L"01"}};
            BgaVideoLayers layers;layers.prepare(chart,32,32);
            require(layers.declared() && layers.failures()==0,"same-stem video replacement did not prepare");
            require(!layers.frame(chart,0,1.9,32,32,true),"replacement played before its authored BGA event");
            auto frame=layers.frame(chart,0,2,32,32,true);
            require(frame && frame->pixels.front()==0xffff0000u,"replacement lost its authored start");
            frame=layers.frame(chart,0,3.1,32,32,true);
            require(frame && frame->pixels.front()==0xff00ff00u,"replacement did not follow the event-relative clock");
            frame=layers.frame(chart,0,4,32,32,true);
            require(frame && frame->pixels.front()==0xffff0000u,"repeated BGA event did not restart replacement");
            layers.reset();
            chart.bitmaps[L"01"]=root/L"unrelated.mpeg";
            layers.prepare(chart,32,32);
            require(layers.failures()==1 && !layers.frame(chart,0,2,32,32,true),"unrelated movie replaced an authored BGA");
            const std::atomic_bool cancel{true};layers.prepare(chart,32,32,&cancel);
            require(!layers.declared() && layers.failures()==0,"cancelled video preparation continued");
        }
        // Optional, read-only checks against real song video formats.
        for (int argument = 2; argument < argc; ++argument) {
            if(bms::toLower(std::filesystem::path(argv[argument]).extension().wstring())==L".bms")continue;
            {
                VideoBga probe;
                require(probe.open(argv[argument]), "real video reader could not open media");
                require(probe.update(0) && probe.ready(), "real video timestamp offset delayed the first frame");
            }
            AsyncVideoBga video;
            const auto started = std::chrono::steady_clock::now();
            video.open(argv[argument], 320, 180);
            require(video.waitUntilPrepared(), "real video has no first frame at song time zero");
            const auto firstFrame = video.frame();
            std::wcout << std::filesystem::path(argv[argument]).filename().wstring() << L": first frame prepared in "
                << std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count() << L" s\n";
            video.request(1.0, 320, 180);
            require(video.waitUntilPrepared(), "real video failed to follow song clock");
            video.request(0.0, 320, 180);
            require(video.waitUntilPrepared() && video.frame()->pixels == firstFrame->pixels,
                "real video failed to prepare the original restart frame");
        }
        // Optional complete Random chart probe, retaining actual parsed BGA events.
        if(argc>2 && bms::toLower(std::filesystem::path(argv[2]).extension().wstring())==L".bms") {
            const auto parsed=bms::BmsParser(false,0x20261025).parse(argv[2]);
            BgaVideoLayers layers;layers.prepare(parsed.chart,320,180);
            require(parsed.chart.playable && layers.declared() && layers.failures()==0,"real chart BGA failed to prepare");
            const auto first=std::find_if(parsed.chart.bga.begin(),parsed.chart.bga.end(),[](const auto& e){return e.layer==bms::BgaLayer::Base;});
            require(first!=parsed.chart.bga.end(),"real chart has no base BGA event");
            require(!layers.frame(parsed.chart,0,first->timeSeconds-.001,320,180,true),"real BGA started early");
            for(double offset:{0.,1.,10.,0.})require(layers.frame(parsed.chart,0,first->timeSeconds+offset,320,180,true)!=nullptr,"real chart movie disappeared");
            std::cout<<"Real chart BGA start="<<first->timeSeconds<<" seconds; replacement, seek and restart passed\n";
        }
        std::cout << "Video first-frame preparation, chart-clock updates, restart, missing media and cancellation passed.\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    AVIFileExit(); MFShutdown(); CoUninitialize();
    return result;
}
