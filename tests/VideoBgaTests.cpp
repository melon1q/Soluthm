#include "AsyncVideoBga.h"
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
        // Optional, read-only checks against real song video formats.
        for (int argument = 2; argument < argc; ++argument) {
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
        std::cout << "Video first-frame preparation, chart-clock updates, restart, missing media and cancellation passed.\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    AVIFileExit(); MFShutdown(); CoUninitialize();
    return result;
}
