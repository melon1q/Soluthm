#include "AsyncBgaRaster.h"
#include "VideoComposite.h"
#include "BgaRaster.h"
#include "UserBackground.h"
#include "PlayBgaOutput.h"
#include "BgaKeyViewer.h"
#include <filesystem>
#include <iostream>
#include <stdexcept>

void require(bool condition, const char* text) { if (!condition) throw std::runtime_error(text); }
void savePng(const std::filesystem::path& path, int width, int height, const std::vector<uint32_t>& pixels) {
    UINT count{}, bytes{}; Gdiplus::GetImageEncodersSize(&count, &bytes);
    std::vector<BYTE> storage(bytes);
    auto* encoders = reinterpret_cast<Gdiplus::ImageCodecInfo*>(storage.data());
    Gdiplus::GetImageEncoders(count, bytes, encoders);
    CLSID png{};
    for (UINT i = 0; i < count; ++i) if (wcscmp(encoders[i].MimeType, L"image/png") == 0) png = encoders[i].Clsid;
    Gdiplus::Bitmap image(width, height, width * 4, PixelFormat32bppARGB,
        reinterpret_cast<BYTE*>(const_cast<uint32_t*>(pixels.data())));
    require(image.Save(path.c_str(), &png) == Gdiplus::Ok, "PNG fixture could not be saved");
}

int wmain(int argc, wchar_t** argv) {
    ULONG_PTR token{}; Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) return 1;
    int result = 0;
    try {
        using namespace bms;
        const auto normal = resolvePlayBgaOutput(BgaOutputMode::ChartBga, false);
        require(normal.usesChartBga() && !normal.hasContent(false) && normal.hasContent(true) &&
            !normal.visible(0) && normal.visible(50), "chart BGA output policy changed");
        for (const auto mode : {BgaOutputMode::ChartBga, BgaOutputMode::UniversalBga, BgaOutputMode::KeyViewer, BgaOutputMode::Webcam}) {
            const auto practice = resolvePlayBgaOutput(mode, true);
            require(practice.isPracticePanel() && practice.hasContent(false) && practice.visible(0) && !practice.usesChartBga(),
                "practice panel must take priority over BGA output settings");
        }
        require(resolvePlayBgaOutput(BgaOutputMode::UniversalBga, false).usesChartBga(), "unconfigured universal BGA must fall back to chart BGA");
        const auto universal = resolvePlayBgaOutput(BgaOutputMode::UniversalBga, false, true);
        require(universal.isUniversalBga() && universal.hasContent(false) && !universal.visible(0), "configured universal BGA policy failed");
        const auto viewer = resolvePlayBgaOutput(BgaOutputMode::KeyViewer, false);
        require(viewer.isKeyViewer() && viewer.hasContent(false) && viewer.visible(0), "key viewer must be visible without chart BGA or BGA brightness");
        const auto webcam = resolvePlayBgaOutput(BgaOutputMode::Webcam, false);
        require(webcam.isWebcam() && webcam.hasContent(false) && webcam.visible(0) && !webcam.usesChartBga(), "webcam BGA policy failed");
        WebcamPlayState cameraPlay{};cameraPlay.playing=true;cameraPlay.foreground=true;
        require(webcamCaptureAllowed(BgaOutputMode::Webcam,cameraPlay)&&!webcamCaptureAllowed(BgaOutputMode::ChartBga,cameraPlay),"webcam must be opt-in for manual play");
        for(auto member:{&WebcamPlayState::paused,&WebcamPlayState::loading,&WebcamPlayState::practice,&WebcamPlayState::autoplay,&WebcamPlayState::replay,&WebcamPlayState::ending}) {
            auto inactive=cameraPlay;inactive.*member=true;
            require(!webcamCaptureAllowed(BgaOutputMode::Webcam,inactive),"webcam allowed an inactive play state");
        }
        for(auto member:{&WebcamPlayState::playing,&WebcamPlayState::foreground,&WebcamPlayState::hasBgaArea}) {
            auto inactive=cameraPlay;inactive.*member=false;
            require(!webcamCaptureAllowed(BgaOutputMode::Webcam,inactive),"webcam allowed an invisible or inactive play");
        }
        const auto findViewerKey=[](const BgaViewerLayout& layout,int lane){
            for(int i=0;i<layout.count;++i)if(layout.keys[i].lane==lane)return layout.keys[i];
            throw std::runtime_error("key viewer lane is missing");
        };
        const RECT viewerArea{0,0,320,200};
        const auto leftDeck=bgaViewerLayout(viewerArea,LaneLayout{},false);
        const auto rightDeck=bgaViewerLayout(viewerArea,LaneLayout{},true);
        require(leftDeck.count==8&&rightDeck.count==8,"7K key viewer lanes missing");
        require(findViewerKey(leftDeck,1).rect.top>findViewerKey(leftDeck,2).rect.top&&
            findViewerKey(leftDeck,3).rect.top==findViewerKey(leftDeck,1).rect.top,"key viewer keys are not staggered");
        const auto leftScratch=findViewerKey(leftDeck,0),rightScratch=findViewerKey(rightDeck,0);
        require(leftScratch.scratch&&leftScratch.rect.right<findViewerKey(leftDeck,1).rect.left&&
            rightScratch.rect.left>findViewerKey(rightDeck,7).rect.right&&
            leftScratch.rect.right-leftScratch.rect.left==leftScratch.rect.bottom-leftScratch.rect.top,"key viewer scratch side or shape failed");
        const auto dpDeck=bgaViewerLayout(viewerArea,LaneLayout{0,60,108,5,2},false);
        require(dpDeck.count==12&&findViewerKey(dpDeck,0).rect.left<findViewerKey(dpDeck,1).rect.left&&
            findViewerKey(dpDeck,8).rect.left>findViewerKey(dpDeck,13).rect.left,"DP key viewer scratch placement failed");
        BgaKeyCounter counter;
        counter.press(ChartMode::SevenKey,1);counter.press(ChartMode::SevenKey,1);
        counter.press(ChartMode::SevenKey,0);counter.press(ChartMode::FiveKey,1);
        counter.press(ChartMode::TenKey,6);counter.press(ChartMode::TenKey,9);
        require(counter.counts(ChartMode::SevenKey)[1]==2&&counter.counts(ChartMode::SevenKey)[0]==1&&
            counter.counts(ChartMode::FiveKey)[1]==1&&counter.counts(ChartMode::TenKey)[6]==0&&counter.counts(ChartMode::TenKey)[9]==1,"key count lane/profile tracking failed");
        counter.transition(true);
        require(counter.counts(ChartMode::SevenKey)[1]==2,"retained key count was cleared");
        counter.transition(false);
        require(counter.counts(ChartMode::SevenKey)[1]==0&&counter.counts(ChartMode::FiveKey)[1]==0,"key counts did not clear with retention off");
        {
            constexpr int width=320, height=200;
            BITMAPINFO info{}; info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth=width; info.bmiHeader.biHeight=-height;
            info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=32; info.bmiHeader.biCompression=BI_RGB;
            HDC dc=CreateCompatibleDC(nullptr); void* bits{};
            HBITMAP bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
            require(dc && bitmap && bits,"key viewer canvas allocation failed");
            const auto original=SelectObject(dc,bitmap);
            auto* pixels=static_cast<uint32_t*>(bits);
            std::array<bool,LaneLayout::maxLanes> keys{};
            BgaKeyCounter::Counts counts{};
            const auto countPressed=[&]{GdiFlush();return std::count_if(pixels,pixels+width*height,[](uint32_t pixel){return (pixel&0xffffffu)==0x49caffu;});};
            for(const auto layout:{LaneLayout{},LaneLayout{0,60,108,5,2},LaneLayout{0,60,108,7,1,false,true}}) {
                std::fill_n(pixels,width*height,0u);
                keys.fill(false); drawBgaKeyViewer(dc,{0,0,width,height},layout,false,keys,counts,nullptr);
                require(countPressed()==0,"idle key viewer showed a pressed key");
                keys[layout.laneAt(0)]=true; drawBgaKeyViewer(dc,{0,0,width,height},layout,false,keys,counts,nullptr);
                require(countPressed()>0,"key viewer did not highlight the pressed lane");
                keys.fill(false); drawBgaKeyViewer(dc,{0,0,width,height},layout,false,keys,counts,nullptr);
                require(countPressed()==0,"key viewer did not clear a released lane");
            }
            const auto font=static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
            std::fill_n(pixels,width*height,0u);
            drawBgaKeyViewer(dc,viewerArea,LaneLayout{},false,keys,counts,font);GdiFlush();
            const std::vector<uint32_t> before(pixels,pixels+width*height);
            const auto scratch=leftScratch.rect;
            const auto center=static_cast<size_t>((scratch.top+scratch.bottom)/2)*width+(scratch.left+scratch.right)/2;
            require((pixels[static_cast<size_t>(scratch.top)*width+scratch.left]&0xffffffu)==0&&
                (pixels[center]&0xffffffu)!=0,"scratch viewer did not draw a round button");
            counts[1]=42;drawBgaKeyViewer(dc,viewerArea,LaneLayout{},false,keys,counts,font);GdiFlush();
            require(!std::equal(before.begin(),before.end(),pixels),"key count text did not update pixels");
            SelectObject(dc,original); DeleteObject(bitmap); DeleteDC(dc);
        }
        require(normalizeBgaOutputMode(-1) == BgaOutputMode::ChartBga && normalizeBgaOutputMode(4) == BgaOutputMode::ChartBga &&
            normalizeBgaOutputMode(1) == BgaOutputMode::UniversalBga && normalizeBgaOutputMode(2) == BgaOutputMode::KeyViewer && normalizeBgaOutputMode(3) == BgaOutputMode::Webcam,
            "BGA output mode setting normalization failed");
        const auto root = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path(L"Validation/BgaTests");
        std::filesystem::create_directories(root);
        const auto colors = root / L"colors.png", alpha = root / L"alpha.png";
        savePng(colors, 2, 2, { 0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff });
        savePng(alpha, 2, 1, { 0x80ff0000, 0x00000000 });
        bms::Chart chart; chart.bitmaps[L"01"] = colors; chart.bitmaps[L"02"] = alpha;
        BgaRaster raster; raster.canvas(2, 2);
        std::vector<uint32_t> target(4, 0xff000000);
        require(raster.draw(chart, L"01", target.data()), "opaque fixture did not draw");
        require(target == std::vector<uint32_t>({ 0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff }), "original colors changed");
        {
            const auto imported = root / L"import-source.png", assets = root / L"Assets";
            std::filesystem::copy_file(colors, imported, std::filesystem::copy_options::overwrite_existing);
            std::wstring savedName, error;
            require(copyUserBackgroundImage(imported, assets, savedName, error), "custom background import failed");
            require(savedName == L"browse-background.png", "custom background kept an external source path");
            std::filesystem::remove(imported);
            BgaRaster restored; restored.canvas(2, 2);
            bms::Chart restoredChart; restoredChart.bitmaps[L"01"] = assets / savedName;
            std::vector<uint32_t> restoredPixels(4);
            require(restored.draw(restoredChart, L"01", restoredPixels.data()) && restoredPixels == target,
                "copied background could not be used after original removal");
            require(copyUserBackgroundImage(assets / savedName, assets, savedName, error), "reimporting the managed copy failed");
            require(!copyUserBackgroundImage(root / L"missing.png", assets, savedName, error) && savedName == L"browse-background.png",
                "invalid custom image replaced the working setting");
            std::filesystem::remove(assets / savedName);
            std::filesystem::remove(assets);
        }
        target.assign(4, 0xff000000);
        require(raster.draw(chart, L"01", target.data(), 128), "faded title fixture did not draw");
        require(target[0] == 0xff800000 && target[1] == 0xff008000 && target[2] == 0xff000080,
            "image opacity did not blend smoothly over the loading backdrop");
        require(raster.coversCanvas(chart, L"01"), "opaque full canvas was not detected");
        require(!raster.coversCanvas(chart, L"02"), "transparent miss image must retain lower layers");
        raster.canvas(4, 4); target.assign(16, 0xff000000);
        require(raster.draw(chart, L"01", target.data()), "resized fixture did not draw");
        const uint32_t center = target[5];
        require(std::abs(static_cast<int>((center >> 16) & 255) - 159) <= 1 &&
            std::abs(static_cast<int>((center >> 8) & 255) - 64) <= 1 &&
            std::abs(static_cast<int>(center & 255) - 64) <= 1, "bilinear center has incorrect weights");
        const auto resized = target;
        const bms::BgaColor redKey{255,255,0,0};
        target.assign(16,0xff000000u);
        require(raster.draw(chart,L"01",target.data(),255,true,&redKey) &&
            target[0]==0xff000000u && target[1]==0xff003f00u,
            "color key must be applied before bilinear interpolation");
        target.assign(16, 0xff000000); raster.draw(chart, L"01", target.data());
        require(target == resized, "cached resize changed pixels");
        raster.canvas(2, 1); target.assign(2, 0xff0000ff);
        require(raster.draw(chart, L"02", target.data()), "alpha fixture did not draw");
        require(target[0] == 0xff80007f && target[1] == 0xff0000ff, "premultiplied alpha blend is incorrect");
        raster.canvas(640, 480); target.assign(640 * 480, 0xff112233);
        chart.bgaClips[L"03"] = { L"01", 1, 0, 1, 1, 10, 20, true };
        require(raster.draw(chart, L"03", target.data()), "crop fixture did not draw");
        require(!raster.coversCanvas(chart, L"03"), "cropped image must retain lower layers");
        require(target[38 * 640 + 25] == 0xff00ff00 && target[38 * 640 + 24] == 0xff112233 &&
            target[40 * 640 + 25] == 0xff112233, "crop destination or extent is incorrect");
        chart.bgaClips[L"04"] = { L"01", 0, 0, 1, 1, 800, 800, true };
        const auto previous = target;
        require(raster.draw(chart, L"04", target.data()) && target == previous, "off-screen crop wrote outside canvas");
        require(!raster.draw(chart, L"missing", target.data()) && target == previous, "missing image changed canvas");
        chart.bitmaps[L"bad"] = root / L"missing.png";
        require(!raster.draw(chart, L"bad", target.data()) && target == previous, "missing file changed canvas");
        BgaRaster::tint(target.data(), 640, 480, RECT{ -5, -5, 1, 1 }, 0xffffffff, 255);
        require(target[0] == 0xffffffff && target[1] == 0xff112233, "tint clipping is incorrect");
        for (unsigned opacity : {0u, 1u, 51u, 128u, 204u, 254u, 255u}) for (uint32_t black : {0xff000000u, 0x00000000u}) {
            std::vector<uint32_t> actual(37 * 3);
            for (size_t i = 0; i < actual.size(); ++i) actual[i] = static_cast<uint32_t>(i * 39097183u + 0x10203040u);
            auto expected = actual;
            const unsigned weight = (opacity * 256 + 127) / 255;
            for (int y = 0; y < 3; ++y) for (int x = 3; x < 29; ++x) {
                const uint32_t original = expected[y * 37 + x]; uint32_t resultPixel = 0;
                for (unsigned channel = 0; channel < 4; ++channel) {
                    const unsigned shift = channel * 8;
                    const unsigned value = (((original >> shift) & 255) * (256 - weight) + ((black >> shift) & 255) * weight) >> 8;
                    resultPixel |= value << shift;
                }
                expected[y * 37 + x] = resultPixel;
            }
            BgaRaster::tint(actual.data(), 37, 3, {3, -1, 29, 4}, black, opacity);
            require(actual == expected, "SIMD black tint differs from independent scalar result");
            BgaRaster::tint(actual.data(), 37, 3, {29, 0, 3, 2}, black, opacity);
            require(actual == expected, "inverted tint bounds modified pixels");
        }
        // Compare opaque-copy, keyed-copy and alpha paths to an independent
        // scalar reference, including negative origins and clipped rows.
        for(unsigned alphaValue:{0u,1u,128u,254u,255u})for(int origin:{-30,-3,0,4,15,30})for(int keyMode:{0,1,2}) {
            constexpr int sw=23,sh=6,tw=19,th=4;
            std::vector<uint32_t> source(sw*sh),actual(tw*th,0xff123456),expected=actual;
            for(size_t i=0;i<source.size();++i)source[i]=i%3?0xff000000u|(static_cast<uint32_t>(i*39097183u)&0xffffffu):0xff000000u;
            const bms::BgaColor key{255,keyMode==2?90:0,keyMode==2?110:0,keyMode==2?130:0};
            for(int y=0;y<th;++y)for(int x=0;x<tw;++x) {
                const int sx=x-origin;if(sx<0 || sx>=sw)continue;const auto c=source[y*sw+sx];
                if(keyMode && int((c>>16)&255)<=key.red && int((c>>8)&255)<=key.green && int(c&255)<=key.blue)continue;
                uint32_t pixel=0xff000000u;for(unsigned shift:{0u,8u,16u})pixel|=(((c>>shift&255)*alphaValue+(expected[y*tw+x]>>shift&255)*(255-alphaValue))/255)<<shift;
                expected[y*tw+x]=pixel;
            }
            videoComposite::blend(source.data(),sw,sh,actual.data(),tw,th,origin,alphaValue,keyMode?&key:nullptr);
            require(actual==expected,"video fast paths changed alpha, color key or clipping");
        }
        raster.reset(); raster.canvas(2, 1);
        chart.bitmaps[L"01"] = alpha; target.assign(2, 0xff0000ff);
        require(raster.draw(chart, L"01", target.data()) && target[0] == 0xff80007f, "chart reset kept stale image");
        {
            bms::Chart asyncChart;asyncChart.bitmaps[L"01"]=colors;asyncChart.bitmaps[L"02"]=alpha;
            asyncChart.bga={{0,bms::BgaLayer::Base,L"01"},{1,bms::BgaLayer::Layer,L"02"}};
            BgaRaster::gpuSourceEnabled = true;
            AsyncBgaRaster background;background.start(asyncChart,7,5,0);
            auto original = background.gpuSourceFrame(asyncChart,L"01",false);
            require(original && original->pixels.size()==4,"GPU still lost its source pixels");
            BgaRaster baseline;baseline.canvas(7,5);
            std::vector<uint32_t> expected(35,0xff123456u),actual=expected;
            require(baseline.draw(asyncChart,L"01",expected.data())&&background.draw(asyncChart,L"01",actual.data())&&actual==expected,"async first image pixels changed");
            std::vector<uint32_t> hud(35);
            BgaRaster::sampleRegions(*original,7,5,{{1,1,6,4}},hud.data());
            for(int y=0;y<5;++y)for(int x=0;x<7;++x)
                require(hud[y*7+x]==(x>=1&&x<6&&y>=1&&y<4?expected[y*7+x]:0u),"HUD scaling changed coverage or color");
            auto retained = background.canvasFrame(asyncChart,L"01",false,true);
            require(retained && std::equal(expected.begin(),expected.end(),retained.get()),"direct image differs from CPU composition");
            require(!background.canvasFrame(asyncChart,L"02",true,true),"transparent layer incorrectly occludes the backdrop");
            const auto oldPixels = expected;
            require(baseline.draw(asyncChart,L"02",expected.data(),128,true)&&background.draw(asyncChart,L"02",actual.data(),128,true)&&actual==expected,"async keyed layer pixels changed");
            // A cache hit must survive source removal; resize must obtain a new worker result.
            background.canvas(9,7);background.update(0);
            for(int attempt=0;attempt<1000;++attempt){background.update(0);actual.assign(63,0xff000000);if(background.draw(asyncChart,L"01",actual.data()))break;std::this_thread::sleep_for(std::chrono::milliseconds(1));}
            baseline.canvas(9,7);expected.assign(63,0xff000000);require(baseline.draw(asyncChart,L"01",expected.data())&&actual==expected,"async resize failed");
            require(std::equal(oldPixels.begin(),oldPixels.end(),retained.get()),"resize invalidated retained backdrop");
            background.reset();background.start(asyncChart,2,2,1);background.reset();
            BgaRaster::gpuSourceEnabled = false;
        }
        std::cout << "BGA colors, bilinear resize, cached frames, alpha layers, crop, bounds, missing assets, tint, reset: passed\n";
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 1; }
    Gdiplus::GdiplusShutdown(token);
    return result;
}
