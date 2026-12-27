#include "skin/BeatorajaTimingDistribution.h"
#include "skin/beatoraja/BeatorajaSkin.h"
#include "skin/beatoraja/LuaExecution.h"
#include "skin/SkinData.h"
#include "skin/BeatorajaBitmapFont.h"
#include "ResultScore.h"
#include "BpmChangePreview.h"
#include <chrono>
#include <cmath>
#include <limits>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace soluthm::skin;
static void check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
static void write(const std::filesystem::path& path, const std::string& bytes) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    check(bool(out), "fixture write failed");
}
static const SkinElement* findBinding(const SkinScreen& screen, const std::string& binding) {
    for (const auto& e : screen.elements) if (e.binding == binding) return &e;
    return nullptr;
}

// A finished 7KEYS play of 1000 notes, as the host fills it: EX 1700 (AA), with or without a best before it.
static void fillResult(SkinDataProvider& provider, bool record, IrStatus ranking = IrStatus::Offline) {
    provider.beginFrame(ScreenKind::Result);
    auto view = std::make_shared<IrRankingView>();
    view->status = ranking;
    provider.setInternetRanking(view);
    const auto set = [&](const char* name, std::int64_t value) { check(provider.set(SkinBindingRegistry::find(name)->id, value), name); };
    set("result.totalNotes", 1000); set("result.exScore", 1700); set("result.maxCombo", 400); set("result.missCount", 20);
    set("result.perfect", 750); set("result.great", 200); set("result.good", 30); set("result.bad", 5); set("result.poor", 15);
    set("result.targetExScore", 1778); set("result.diffTarget", 1700 - 1778); set("result.clearLamp", 5);
    set("result.bestClearLamp", record ? 4 : 0);
    if (record) {
        set("result.bestExScore", 1500); set("result.diffBest", 200); set("result.bestMaxCombo", 400); set("result.diffMaxCombo", 0);
        set("result.bestMissCount", 12); set("result.diffMissCount", 8);
    }
    BeatorajaPlayState state;
    state.keyMode = 0; state.judgeRank = 2; state.resultRank = 1; state.playRank = 1; state.resultCleared = true; state.gaugeType = 2;
    compareBeatorajaResult(state, {1700, 400, 20, 2000, record ? std::optional(1500) : std::nullopt,
        record ? std::optional(400) : std::nullopt, record ? std::optional(12) : std::nullopt, 1778});
    provider.setBeatorajaPlay(state);
    provider.setBeatorajaHostNumber(154, beatorajaNextRankDiff(1700, 2000));
    provider.setBeatorajaHostNumber(1163, 2);
    provider.setBeatorajaSelectEventIndex(40, 2);
    provider.endFrame();
}

int wmain(int argc, wchar_t** argv) {
    try {
        // Manual check of an installed skin: --real <file> [result|select|decide] [first|record] [dump]
        // first / record: a result skin built from a finished play, without or with a best before it.
        if (argc >= 3 && std::wstring(argv[1]) == L"--real") {
            const auto target = argc >= 4 && std::wstring(argv[3]) == L"result" ? ScreenKind::Result : argc >= 4 && std::wstring(argv[3]) == L"select" ? ScreenKind::Select : argc >= 4 && std::wstring(argv[3]) == L"decide" ? ScreenKind::SongIntro : ScreenKind::Play;
            SkinDataProvider provider;
            const std::wstring play = argc >= 5 ? argv[4] : L"";
            if (play == L"first" || play == L"record") fillResult(provider, play == L"record");
            const beatoraja::LoadStateScope scope(provider.snapshot().active() ? &provider.snapshot() : nullptr);
            const auto started = std::chrono::steady_clock::now();
            const auto converted = beatoraja::convert(argv[2], {}, target);
            std::cout << "took " << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count()
                      << " ms, " << (beatoraja::loadReadState() ? "reads the play" : "does not read the play") << "\n";
            for (const auto& note : converted.notes) std::cout << "note: " << note << "\n";
            if (!converted.loaded) { std::cout << "FAILED " << converted.loaded.error->path << ": " << converted.loaded.error->message << "\n"; return 1; }
            const auto& screen = converted.loaded.package->screens.begin()->second;
            std::cout << "OK " << screen.elements.size() << " elements, " << converted.loaded.package->resources.size() << " resources\n";
            if (argc >= 4 && std::wstring(argv[argc - 1]) == L"dump")
                for (const auto& e : screen.elements) {
                    const auto& source = e.extensions[L"beatorajaId"].string;
                    std::cout << e.id << " " << std::string(source.begin(), source.end()) << " kind=" << int(e.kind)
                              << " layer=" << (e.beatoraja ? int(e.beatoraja->kind) : -1) << " xywh=" << e.x << "," << e.y << ","
                              << e.width << "," << e.height << " op=" << (e.beatoraja ? e.beatoraja->conditions.size() : 0)
                              << " lua=" << (e.lua ? e.lua->conditions.size() : 0) << " timer=" << e.extensions[L"beatorajaTimer"].num(0) << "\n";
                }
            return 0;
        }
        const std::filesystem::path root = (argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::temp_directory_path()) / L"BeatorajaSkin";
        std::filesystem::remove_all(root);
        // 8x4 opaque red RGBA PNG.
        const unsigned char png[] = {0x89,0x50,0x4e,0x47,0xd,0xa,0x1a,0xa,0x0,0x0,0x0,0xd,0x49,0x48,0x44,0x52,0x0,0x0,0x0,0x8,0x0,0x0,0x0,0x4,0x8,0x6,0x0,0x0,0x0,0xb3,0xcd,0x7e,0xf0,0x0,0x0,0x0,0x12,0x49,0x44,0x41,0x54,0x78,0x9c,0x63,0xf8,0xcf,0xc0,0xf0,0x1f,0x1f,0x66,0xa0,0xbd,0x2,0x0,0x70,0xf4,0x3f,0xc1,0x7e,0x0,0x28,0x3e,0x0,0x0,0x0,0x0,0x49,0x45,0x4e,0x44,0xae,0x42,0x60,0x82};
        write(root / L"parts" / L"frame-a.png", std::string(reinterpret_cast<const char*>(png), sizeof png));

        // Sanitizer: comments, trailing commas, strings untouched.
        const auto clean = beatoraja::sanitizeJson(L"{\"a\":[1,2,],// c\n\"b\":\"x//y,]\",/* z */}");
        check(clean.find(L"x//y,]") != std::wstring::npos, "string content changed");
        check(clean.find(L"2,]") == std::wstring::npos && clean.find(L"c\n") == std::wstring::npos, "comment/trailing comma kept");

        const std::string json = R"({
  // beatoraja-style header
  "type": 0, "name": "Test Skin", "author": "tester", "w": 1280, "h": 720,
  "property": [{"name": "Frame", "item": [{"name": "On", "op": 900}, {"name": "Off", "op": 901}]}],
  "filepath": [{"name": "Parts", "path": "parts/*.png", "def": "frame-a"}],
  "source": [{"id": 0, "path": "parts/*.png"},],
  "image": [{"id": "bg", "src": 0, "x": 0, "y": 0, "w": 8, "h": 4, "divx": 2}],
  "value": [{"id": "score", "src": 0, "digit": 6, "ref": 101}, {"id": "odd", "src": 0, "ref": 9999}],
  "text": [{"id": "title", "font": 0, "size": 24, "ref": 12}],
  "destination": [
    {"id": "bg", "op": [900], "dst": [{"time": 0, "x": 100, "y": 20, "w": 200, "h": 50, "a": 0}, {"time": 500, "a": 255}]},
    {"id": "bg", "op": [901], "dst": [{"x": 0, "y": 0, "w": 10, "h": 10}]},
    {"id": "score", "dst": [{"x": 10, "y": 600, "w": 120, "h": 40}]},
    {"id": "odd", "dst": [{"x": 10, "y": 600, "w": 120, "h": 40}]},
    {"id": "title", "timer": 46, "dst": [{"x": 0, "y": 0, "w": 300, "h": 30}]},
    {"id": "title", "timer": 141, "dst": [{"x": 0, "y": 0, "w": 300, "h": 30}]},
    {"id": "notes", "dst": [{"x": 0, "y": 0, "w": 300, "h": 30}]},
  ]
})";
        write(root / L"play.json", json);
        check(beatoraja::isBeatorajaSkin(root / L"play.json"), "skin not detected");
        const auto converted = beatoraja::convert(root / L"play.json");
        if (!converted.loaded) { std::cerr << converted.loaded.error->path << ": " << converted.loaded.error->message << "\n"; return 1; }
        const auto& pkg = *converted.loaded.package;
        check(pkg.manifest.resolution.width == 1280 && pkg.manifest.resolution.height == 720, "resolution");
        check(pkg.manifest.supportedScreens.size() == 1 && pkg.manifest.supportedScreens[0] == ScreenKind::Play, "screens");
        const auto& screen = pkg.screens.at(ScreenKind::Play);
        check(screen.elements.size() == 3, "element count");
        const auto& bg = screen.elements[0];
        check(bg.kind == ElementKind::Image && bg.source && std::abs(bg.source->width - 4) < 1e-9, "first sprite frame");
        check(std::abs(bg.y - (720 - 20 - 50)) < 1e-9 && std::abs(bg.x - 100) < 1e-9, "bottom-left origin flip");
        check(bg.opacity == 1 && bg.extensions[L"animations"].array.size() == 1, "fade-in track");
        const auto* score = findBinding(screen, "play.exScore");
        check(score && score->kind == ElementKind::Number, "score binding");
        {   // Graph and slider: supported rate types convert to imported layers, distribution graphs are skipped.
            write(root / L"graph.json", R"({"type": 0, "name": "Graph", "w": 1280, "h": 720,
  "source": [{"id": 0, "path": "parts/frame-a.png"}],
  "graph": [{"id": "progress", "src": 0, "x": 0, "y": 0, "w": 4, "h": 4, "type": 101},
            {"id": "spread", "src": 0, "x": 0, "y": 0, "w": 4, "h": 4, "type": -1}],
  "slider": [{"id": "cover", "src": 0, "x": 0, "y": 0, "w": 4, "h": 4, "angle": 2, "range": 300, "type": 4},
             {"id": "pitch", "src": 0, "x": 0, "y": 0, "w": 4, "h": 4, "type": 20}],
  "judgegraph": [{"id": "density", "type": 1, "backTexOff": 1}], "bpmgraph": [{"id": "tempo"}],
  "destination": [{"id": "progress", "dst": [{"x": 0, "y": 0, "w": 100, "h": 10}]},
                  {"id": "spread", "dst": [{"x": 0, "y": 0, "w": 100, "h": 10}]},
                  {"id": "cover", "dst": [{"x": 0, "y": 0, "w": 100, "h": 10}]},
                  {"id": "pitch", "dst": [{"x": 0, "y": 0, "w": 100, "h": 10}]},
                  {"id": "density", "dst": [{"x": 0, "y": 0, "w": 100, "h": 10}]},
                  {"id": "tempo", "dst": [{"x": 0, "y": 0, "w": 100, "h": 10}]}]
})");
            const auto graphs = beatoraja::convert(root / L"graph.json");
            check(static_cast<bool>(graphs.loaded), "graph skin load");
            if (graphs.loaded) {
                const auto& items = graphs.loaded.package->screens.at(ScreenKind::Play).elements;
                check(items.size() == 4 && items[2].beatoraja && items[2].beatoraja->kind == BeatorajaLayer::Kind::Distribution &&
                      items[2].beatoraja->ref == 1 && !items[2].beatoraja->background && items[3].beatoraja->ref == 3,
                      "judgegraph and bpmgraph layers");
                check(items.size() >= 2 && items[0].beatoraja && items[0].beatoraja->kind == BeatorajaLayer::Kind::Graph &&
                      items[0].beatoraja->ref == 101 && items[0].beatoraja->direction == 1 &&
                      items[1].beatoraja && items[1].beatoraja->kind == BeatorajaLayer::Kind::Slider &&
                      items[1].beatoraja->direction == 2 && items[1].beatoraja->range == 300, "graph and slider layers");
            }
            SkinDataProvider rates;
            rates.beginFrame(ScreenKind::Play);
            rates.setBeatorajaRate(BeatorajaRate::MusicProgress, 0.25);
            rates.setBeatorajaRate(BeatorajaRate::Cover1, 2.0);
            check(rates.snapshot().beatorajaRate(101, false) == 0.25 && rates.snapshot().beatorajaRate(6, true) == 0.25 &&
                  rates.snapshot().beatorajaRate(4, true) == 1.0 && !rates.snapshot().beatorajaRate(-1, false), "graph rate slots");
        }
        const auto* title = findBinding(screen, "song.fullTitle");
        check(title && title->extensions[L"beatorajaTimer"].num() == 46, "single-frame judgement timer");
        check(!converted.notes.empty(), "skips must be reported");

        check(std::string(beatoraja::numberBinding(75)) == "play.maxCombo", "maximum combo");
        check(std::string(beatoraja::numberBinding(179, ScreenKind::Result)) == "result.irRank", "result IR rank");
        {
            struct Entry { struct { int lamp; } score; };
            auto ranked = std::make_shared<IrRankingView>();
            ranked->status = IrStatus::Loaded;
            ranked->rank = 2;
            ranked->previousRank = 5;
            ranked->rows[0] = {L"first", 1900, 1, 8};
            ranked->rows[1] = {L"second", 1800, 2, 3};
            ranked->rowCount = 2;
            ranked->count(std::vector<Entry>{{{8}}, {{3}}});
            check(ranked->beatorajaNumber(380) == 1900 && ranked->beatorajaNumber(391) == 2 && !ranked->beatorajaNumber(382) &&
                  ranked->beatorajaText(121) == L"second", "ranking rows");
            check(ranked->beatorajaClearImage(390) == 9 && ranked->beatorajaClearImage(391) == 4 &&
                  ranked->beatorajaClearImage(392) == -1, "row clear types");
            check(ranked->beatorajaNumber(180) == 2 && ranked->beatorajaNumber(212) == 1 && ranked->beatorajaNumber(222) == 1 &&
                  ranked->beatorajaNumber(227) == 100 && ranked->beatorajaNumber(228) == 1, "clear distribution");
            IrRankingView full;
            full.count(std::vector<Entry>(IrRankingView::serverRows, Entry{{4}}));
            check(!full.players && !full.lamps && !full.beatorajaNumber(180), "a cut-off answer gives no totals");

            SkinDataProvider provider;
            provider.beginFrame(ScreenKind::Result);
            check(*beatorajaOption(provider.snapshot().beatorajaPlay(), 50) && !*beatorajaOption(provider.snapshot().beatorajaPlay(), 602),
                  "signed out");
            provider.setInternetRanking(ranked);
            provider.setBeatorajaPlay({});
            const auto& state = provider.snapshot().beatorajaPlay();
            check(!*beatorajaOption(state, 50) && *beatorajaOption(state, 51) && *beatorajaOption(state, 334) &&
                  *beatorajaOption(state, 602) && !*beatorajaOption(state, 606) && *beatorajaOption(state, -604), "ranking options");
        }
        check(std::string(beatoraja::numberBinding(104)) == "play.combo", "current combo");
        check(std::string(beatoraja::numberBinding(90)) == "play.maxBpm", "maximum BPM");
        check(std::string(beatoraja::numberBinding(91)) == "play.minBpm", "minimum BPM");
        check(std::string(beatoraja::numberBinding(160)) == "play.currentBpm", "current BPM");
        check(SkinBindingRegistry::allowed(BindingId::SongSubtitle, ScreenKind::Play), "play subtitle");
        ResultScore points;
        points.reset(2);
        points.apply(TimingJudgement::PGreat);
        points.apply(TimingJudgement::Great);
        check(points.exScore() == 3 && points.beatorajaPoint(bms::ChartMode::SevenKey, 2) == 175000,
              "EX score and Beatoraja points");

        write(root / L"split.json", R"({
          "type": 0, "property": [{"item":[{"op":900}]}],
          "text":[{"id":"intro","constantText":"ready"},{"id":"start","constantText":"play"}],
          "destination":{"include":"parts/destinations.json"}
        })");
        write(root / L"parts/destinations.json", R"([
          {"include":"./destinations.json"},
          {"include":"missing.json"},
          {"if":[[900,901],-902],"values":[
            [{"if":901,"value":{"id":"ignored"}},{"value":{"id":"intro","timer":40,"dst":{"include":"frames.json"}}}],
            {"id":"start","timer":41,"dst":{"include":"frames.json"}}
          ]}
        ])");
        write(root / L"parts/frames.json", R"([{"time":100,"x":0,"y":0,"w":300,"h":30}])");
        check(beatoraja::isBeatorajaSkin(root / L"split.json"), "included destination detection");
        const auto split = beatoraja::convert(root / L"split.json");
        check(bool(split.loaded), "included destination conversion");
        const auto& elements = split.loaded.package->screens.at(ScreenKind::Play).elements;
        check(elements.size() == 2 && elements[0].text == "ready" && elements[1].text == "play", "conditional include order");
        check(elements[0].extensions[L"beatorajaTimer"].num() == 40 &&
              elements[1].extensions[L"beatorajaTimer"].num() == 41 &&
              elements[1].extensions[L"beatorajaFirstFrame"].num() == 0.1, "timer conversion");
        const auto warned = [&](std::string_view fragment) {
            for (const auto& note : split.notes) if (note.find(fragment) != std::string::npos) return true;
            return false;
        };
        check(warned("cyclic include") && warned("missing.json"), "include diagnostics");

        write(root / L"lanes.json", R"({
          "type":0, "w":1280, "h":720,
          "source":[{"id":"atlas","path":"parts/frame-a.png"}],
          "image":[{"id":"key","src":"atlas","w":4,"h":4,"divy":2,"cycle":400,"timer":41},
                   {"id":"scratch","src":"atlas","x":4,"w":4,"h":4}],
          "bga":{"id":"movie"},
          "note":{"id":"lanes","size":[12],
            "note":["key","key","key","key","key","key","key","scratch"],
            "lnbody":["scratch"],"lnbodyActive":["key"],"processed":["scratch"],"hidden":["key"],
            "auto":{"note":["","","","","","","","key"],"lnstart":["","","","","","","","key"]},
            "dst":[
              {"x":504,"y":100,"w":40,"h":500},{"x":544,"w":32},
              {"x":576,"w":40},{"x":616,"w":32},{"x":648,"w":40},
              {"x":688,"w":32},{"x":720,"w":40},{"x":760,"w":64}
            ]
          },
          "destination":[{"id":"key","dst":[{"x":20,"y":40,"w":200,"h":100}]},
                         {"id":"movie","dst":[{"x":850,"y":200,"w":350,"h":250}]},
                         {"id":"lanes"},
                         {"id":"scratch","dst":[{"x":760,"y":40,"w":64,"h":80}]}]
        })");
        const auto lanes = beatoraja::convert(root / L"lanes.json");
        check(bool(lanes.loaded), "7KEY playfield skin loads");
        const auto& laneScreen = lanes.loaded.package->screens.at(ScreenKind::Play);
        const auto& playfield = laneScreen.playfield;
        check(playfield && playfield->top == 120 && playfield->judgeY == 620, "playfield coordinate conversion");
        check(playfield->lanes[0].x == 760 && playfield->lanes[0].width == 64 &&
              playfield->lanes[1].x == 504 && playfield->lanes[2].width == 32, "scratch-last input reordered to parser indices");
        check(playfield->lanes[1].noteHeight == 12 && playfield->lanes[2].noteHeight == 2, "explicit and sprite-derived note height");
        const auto& keyImages = playfield->lanes[1].images;
        const auto crop = [&](NotePart part) { return keyImages[static_cast<std::size_t>(part)]->source; };
        check(crop(NotePart::LongBody).x == 4 && crop(NotePart::HeldBody).x == 0 &&
              crop(NotePart::HeldBody).height == 2, "inactive and active long-note atlas crops");
        check(crop(NotePart::Processed).x == 4 && crop(NotePart::Hidden).x == 0, "processed and hidden note images");
        {
            // BMZ note.auto: per-lane lists in beatoraja lane order; only the scratch entry is set here.
            const auto& scratchAuto = playfield->lanes[0].autoImages;
            check(scratchAuto[static_cast<std::size_t>(NotePart::Tap)] &&
                  scratchAuto[static_cast<std::size_t>(NotePart::Tap)]->source.x == 0 &&
                  scratchAuto[static_cast<std::size_t>(NotePart::LongStart)] &&
                  !scratchAuto[static_cast<std::size_t>(NotePart::LongEnd)] &&
                  playfield->lanes[0].images[static_cast<std::size_t>(NotePart::Tap)]->source.x == 4, "BMZ note.auto scratch images");
            bool keysPlain = true;
            for (int lane = 1; lane <= 7; ++lane)
                for (const auto& image : playfield->lanes[static_cast<std::size_t>(lane)].autoImages) keysPlain = keysPlain && !image;
            check(keysPlain, "BMZ note.auto empty ids leave key lanes unchanged");
        }
        const auto& layers = laneScreen.elements;
        check(layers.size() == 3 && layers.front().afterPlayfield == false && layers.back().afterPlayfield == true,
              "destination order determines note layer passes");
        const auto& viewport = layers[1];
        check(viewport.id == "play-bga-viewport" && viewport.x == 850 && viewport.y == 270 &&
              viewport.width == 350 && viewport.height == 250 && viewport.opacity == 0, "BGA viewport conversion");
        check(layers.front().sprite && layers.front().sprite->rows == 2 &&
              layers.front().spritePlayback && layers.front().spritePlayback->timer == 41 &&
              layers.front().spritePlayback->cycleSeconds == 0.4, "sprite grid, cycle and source timer");
        {
            // BMZ mz-select antique: a dim stretched BGA copy first, the sharp layer on top of it. The topmost wins.
            write(root / L"two-bga.json", R"({
              "type":0, "w":1280, "h":720,
              "bga":{"id":"movie"},
              "destination":[{"id":"movie","stretch":3,"dst":[{"x":100,"y":100,"w":500,"h":500,"a":64}]},
                             {"id":"movie","stretch":1,"dst":[{"x":100,"y":100,"w":500,"h":500}]}]
            })");
            const auto twoBga = beatoraja::convert(root / L"two-bga.json");
            check(bool(twoBga.loaded), "two-BGA skin loads");
            const auto& els = twoBga.loaded.package->screens.at(ScreenKind::Play).elements;
            const auto count = std::count_if(els.begin(), els.end(), [](const auto& e) { return e.id == "play-bga-viewport"; });
            const auto it = std::find_if(els.begin(), els.end(), [](const auto& e) { return e.id == "play-bga-viewport"; });
            check(count == 1 && it != els.end() && it->extensions[L"bgaFrames"].array.empty(),
                  "topmost BGA destination is used instead of the dim copy below it");
        }
        {
            // A Lua skin whose main BGA has a `draw` function, followed by a side copy and a larger practice-only box.
            write(root / L"draw-bga.luaskin", R"(
                return {type=0, w=1280, h=720, bga={id="movie"}, destination={
                  {id="movie", draw=function() return main_state.option(41) end, dst={{x=100,y=100,w=600,h=450}}},
                  {id="movie", op={41}, dst={{x=900,y=100,w=200,h=150}}},
                  {id="movie", draw=function() return false end, dst={{x=0,y=0,w=1280,h=720}}}}}
            )");
            const auto drawBga = beatoraja::convert(root / L"draw-bga.luaskin");
            check(bool(drawBga.loaded), "draw-condition BGA skin loads");
            const auto& els = drawBga.loaded.package->screens.at(ScreenKind::Play).elements;
            const auto it = std::find_if(els.begin(), els.end(), [](const auto& e) { return e.id == "play-bga-viewport"; });
            check(std::count_if(els.begin(), els.end(), [](const auto& e) { return e.id == "play-bga-viewport"; }) == 1 &&
                  it != els.end() && it->x == 100 && it->width == 600,
                  "first BGA destination with a draw function is the viewport, not the later copies");
        }

        write(root / L"incomplete-lanes.json", R"({
          "type":0,"note":{"id":"lanes","dst":[{"x":10,"y":100,"w":40,"h":500}]},
          "text":[{"id":"title","constantText":"Fallback"}],
          "destination":[{"id":"lanes"},{"id":"title","dst":[{"w":100,"h":20}]}]
        })");
        const auto fallback = beatoraja::convert(root / L"incomplete-lanes.json");
        check(fallback.loaded && !fallback.loaded.package->screens.at(ScreenKind::Play).playfield &&
              !fallback.notes.empty(), "incomplete playfield falls back without losing HUD");
        check(std::any_of(fallback.notes.begin(), fallback.notes.end(), [](const std::string& note) {
                  return note.find("notes skipped: note dst count 1") != std::string::npos; }),
              "playfield skip reason is reported");

        write(root / L"static.LUASKIN", R"(
            --[[ A Lua table with no executable expressions. ]]
            local skin = {
                type = 0; ["name"] = 'Literal Lua',
                source = { { id = 0, path = "parts/frame-a.png" } },
                image = { { id = "panel", src = 0, w = 8, h = 4 } },
                text = { { id = "title", ref = 12 } },
                destination = {
                    { id = "panel", dst = { { x = 1.5e1, y = 20, w = 80, h = 40 } } },
                    { id = "title", dst = { { w = 100, h = 20 } } },
                },
            }
            return skin
        )");
        check(beatoraja::isBeatorajaSkin(root / L"static.LUASKIN"), "Lua extension routes to converter");
        const auto literal = beatoraja::convert(root / L"static.LUASKIN");
        check(literal.loaded && literal.loaded.package->manifest.name == "Literal Lua", "static Lua table converts");
        const auto& luaScreen = literal.loaded.package->screens.at(ScreenKind::Play);
        check(luaScreen.elements.size() == 2 && luaScreen.elements.front().x == 15 &&
              findBinding(luaScreen, "song.fullTitle"), "Lua images and bindings reuse the play converter");

        write(root / L"nested/restricted.luaskin", R"(return {
            type = 0,
            source = { { id = 0, path = "../parts/frame-a.png" } },
            image = { { id = "outside", src = 0, w = 8, h = 4 } },
            text = { { id = "title", constantText = "Inside" } },
            destination = {
                { include = "../select.json" },
                { id = "outside", dst = { { w = 8, h = 4 } } },
                { id = "title", dst = { { w = 100, h = 20 } } },
            },
        })");
        const auto restricted = beatoraja::convert(root / L"nested/restricted.luaskin");
        check(restricted.loaded && restricted.loaded.package->resources.empty() &&
              restricted.loaded.package->screens.at(ScreenKind::Play).elements.size() == 1 &&
              restricted.notes.size() >= 2, "Lua blocks parent assets and includes");

        write(root / L"executable.luaskin", R"(return { type = 0, destination = os.execute("layout") })");
        const auto executable = beatoraja::convert(root / L"executable.luaskin");
        check(!executable.loaded && executable.loaded.error->message.find("execute") != std::string::npos,
              "OS access rejected with a Lua diagnostic");

        // LuaJ compatibility (ModernChic-style skins): pcall, dofile through skin_config.get_path,
        // an inert luajava stub, write-free io and os date helpers.
        write(root / L"compat/parts/box.lua", R"(return { load = function() return { id = "box" } end })");
        write(root / L"compat/compat.luaskin", R"(
local luajava = require("luajava")
local Gdx = luajava.bindClass("com.badlogic.gdx.Gdx")
local pressed = Gdx.input:isKeyPressed(1)
local f = io.open("history.txt", "w"); f:write("x"); f:close()
for line in io.open("history.txt"):lines() do error("io read must be empty") end
local ok = pcall(function() error("ignored") end)
local missing = pcall(dofile, "missing.lua")
local stamp = os.date("%Y-%m-%d", os.time())
-- BMZ antique: the skin folder sliced out of package.path ("?.lua;<folder>/?.lua").
assert(string.sub(package.path, 7, string.len(package.path) - 6) .. "/ex/" == "./ex/" and package.loadlib == nil)
if not skin_config then return { type = 0, name = "Compat", w = 1280, h = 720 } end
local loaded, part = pcall(function() return dofile(skin_config.get_path("parts/box.lua")).load() end)
assert(loaded and part.id == "box" and not ok and not missing and not pressed and #stamp == 10 and unpack({7}) == 7)
return { type = 0, name = "Compat", w = 1280, h = 720, source = { { id = 0, path = "panel.png" } },
  image = { { id = part.id, src = 0, x = 0, y = 0, w = 1, h = 1 } },
  destination = { { id = part.id, dst = { { x = 0, y = 0, w = 10, h = 10 } } } } })");
        std::filesystem::copy_file(root / L"parts/frame-a.png", root / L"compat/panel.png", std::filesystem::copy_options::overwrite_existing);
        const auto compat = beatoraja::convert(root / L"compat/compat.luaskin");
        check(static_cast<bool>(compat.loaded), "LuaJ compatibility helpers");
        // BMZ engine timers inside the custom timer range (19010/19011, 19068) stay engine timers in Lua skins.
        write(root / L"compat/bmztimer.luaskin", R"(
if not skin_config then return { type = 0, name = "BmzTimer", w = 1280, h = 720 } end
return { type = 0, name = "BmzTimer", w = 1280, h = 720, source = { { id = 0, path = "panel.png" } },
  bmzBpmChangePreview = { leadMs = 1500 },
  image = { { id = "mark", src = 0, x = 0, y = 0, w = 1, h = 1 } },
  destination = { { id = "mark", timer = 19010, dst = { { x = 0, y = 0, w = 10, h = 10 } } },
                  { id = "mark", timer = 19068, dst = { { x = 0, y = 0, w = 10, h = 10 } } } } })");
        const auto bmzTimer = beatoraja::convert(root / L"compat/bmztimer.luaskin");
        check(bmzTimer.loaded && [&] {
                  const auto& elements = bmzTimer.loaded.package->screens.at(ScreenKind::Play).elements;
                  return elements.size() == 2 && elements[0].extensions[L"beatorajaTimer"].num() == 19010 &&
                         elements[1].extensions[L"beatorajaTimer"].num() == 19068;
              }(), "BMZ engine timers are not Lua custom timers");
        // The Lua skin's bmzBpmChangePreview request must reach the play screen (it turns the preview on).
        check(bmzTimer.loaded && bmzTimer.loaded.package->screens.at(ScreenKind::Play)
                                         .extensions[L"bmzBpmChangePreviewLeadMs"].num(0) == 1500,
              "BMZ BPM change preview lead time from a Lua skin");
        Limits tiny;
        tiny.jsonBytes = 10;
        const auto oversized = beatoraja::convert(root / L"static.LUASKIN", tiny);
        check(!oversized.loaded && oversized.loaded.error->code == ErrorCode::LimitExceeded, "Lua byte limit");

        write(root / L"parts/choices/frame-a.png", "not a PNG");
        const std::string redAtlas(reinterpret_cast<const char*>(png), sizeof png);
        write(root / L"parts/choices/frame-b.png", redAtlas);
        write(root / L"parts/layout/local.png", redAtlas);
        write(root / L"parts/header.lua", R"(return {
          property = {
            {name = 'Panel', def = 'On', item = {{name='Off', op=900}, {name='On', op=901}}},
            {name = 'Score ref', item = {{name='EX', op=101}}},
          },
          filepath = {{name = 'Panel image', path = 'choices/*.png', def = 'frame-b'}},
          offset = {{name = 'Shift', id = 7}},
        })");
        write(root / L"parts/geometry.lua", R"(return {dst = {
          {x=504,y=100,w=40,h=500}, {x=544,w=32}, {x=576,w=40}, {x=616,w=32},
          {x=648,w=40}, {x=688,w=32}, {x=720,w=40}, {x=760,w=64},
        }})");
        write(root / L"parts/layout/init.lua", R"(
          local geometry = require('parts.geometry')
          local reused = require('parts.geometry')
          return {
            source = {{id=0,path='local.png'}, {id=1,path=skin_config.file_path['Panel image']}},
            image = {{id='tap',src=0,w=8,h=4}, {id='panel',src=1,w=8,h=4}},
            value = {{id='score',ref=skin_config.option['Score ref']}},
            note = {id='lanes',dst=reused.dst,note={'tap','tap','tap','tap','tap','tap','tap','tap'}},
            destination = {
              {id='lanes'}, {id='panel',op={900},dst={{w=90,h=30}}},
              {id='panel',op={skin_config.option.Panel,skin_config.enabled_options[1]},
               dst={{x=30,w=90,h=30},{time=500,x=skin_config.offset.Shift.x}}},
              {id='score',dst={{w=100,h=20}}},
            }
          }
        )");
        write(root / L"modular.luaskin", R"(
          local header = require('parts.header')
          local layout = require('parts.layout')
          return {type=0,property=header.property,filepath=header.filepath,offset=header.offset,
                  source=layout.source,image=layout.image,value=layout.value,note=layout.note,destination=layout.destination}
        )");
        write(root / L"modular.json", R"({
          "type":0,"property":[{"item":[{"op":901}]}],
          "source":[{"id":0,"path":"parts/layout/local.png"},{"id":1,"path":"parts/choices/frame-b.png"}],
          "image":[{"id":"tap","src":0,"w":8,"h":4},{"id":"panel","src":1,"w":8,"h":4}],
          "value":[{"id":"score","ref":101}],
          "note":{"id":"lanes","note":["tap","tap","tap","tap","tap","tap","tap","tap"],"dst":[
              {"x":504,"y":100,"w":40,"h":500},{"x":544,"w":32},{"x":576,"w":40},{"x":616,"w":32},
              {"x":648,"w":40},{"x":688,"w":32},{"x":720,"w":40},{"x":760,"w":64}]},
          "destination":[{"id":"lanes"},{"id":"panel","op":[901],"dst":[{"x":30,"w":90,"h":30},{"time":500,"x":0}]},
                         {"id":"score","dst":[{"w":100,"h":20}]}]
        })");
        Limits modularLimits;
        modularLimits.files = 6;
        const auto modular = beatoraja::convert(root / L"modular.luaskin", modularLimits);
        const auto jsonEquivalent = beatoraja::convert(root / L"modular.json");
        check(bool(modular.loaded), modular.loaded.error ? modular.loaded.error->message.c_str() : "declarative Lua modules");
        check(bool(jsonEquivalent.loaded), "equivalent JSON skin");
        const auto& modularPlay = modular.loaded.package->screens.at(ScreenKind::Play);
        const auto& jsonPlay = jsonEquivalent.loaded.package->screens.at(ScreenKind::Play);
        check(modular.loaded.package->resources.size() == 2 && modularPlay.elements.size() == jsonPlay.elements.size() &&
              modularPlay.elements.size() == 2 && findBinding(modularPlay, "play.exScore"), "module images, defaults and HUD match JSON");
        check(modularPlay.playfield && jsonPlay.playfield &&
              modularPlay.playfield->lanes[0].x == jsonPlay.playfield->lanes[0].x &&
              modularPlay.playfield->lanes[1].images[0].has_value(), "module note geometry and sprites match JSON");
        const auto& moved = modularPlay.elements.front();
        const auto& track = moved.extensions[L"animations"].array;
        check(moved.x == jsonPlay.elements.front().x && track.size() == 1 &&
              track.front()[L"keys"].array.back()[L"value"].num(-1) == 0, "Lua offset defaults to zero");

        --modularLimits.files;
        const auto exhausted = beatoraja::convert(root / L"modular.luaskin", modularLimits);
        check(!exhausted.loaded && exhausted.loaded.error->code == ErrorCode::LimitExceeded, "shared module and source count");
        write(root / L"parts/cycle-a.lua", "return require('parts.cycle-b')");
        write(root / L"parts/cycle-b.lua", "return require('parts.cycle-a')");
        write(root / L"cycle.luaskin", "return require('parts.cycle-a')");
        const auto cycle = beatoraja::convert(root / L"cycle.luaskin");
        check(!cycle.loaded && cycle.loaded.error->message.find("cycle-a.lua -> parts/cycle-b.lua") != std::string::npos,
              "module cycle reports the path chain");
        write(root / L"outside.luaskin", "return require('../outside')");
        const auto outside = beatoraja::convert(root / L"outside.luaskin");
        check(!outside.loaded && outside.loaded.error->code == ErrorCode::UnsafePath, "require cannot leave the skin folder");
        write(root / L"config-cycle.luaskin", "return {property=skin_config.option, destination={}}");
        const auto configCycle = beatoraja::convert(root / L"config-cycle.luaskin");
        check(!configCycle.loaded && configCycle.loaded.error->message.find("skin header") != std::string::npos,
              "config reads in the header are rejected");

        write(root / L"parts/calculated.lua", R"(
            return function(count, width)
                local result = {}
                for i = 1, count do
                    table.insert(result, {id="label"..i, dst={{x=i*width,y=20,w=100,h=30}}})
                end
                return result
            end
        )");
        write(root / L"calculated.luaskin", R"(
            local header = {
                type=0, name="Executable Lua", w=640, h=480,
                property={{name="Layers",def="One",item={{name="One",op=900},{name="Two",op=901}}}},
                filepath={{name="Atlas",path="parts/choices/*.png",def="frame-a"}},
                offset={{name="Shift",id=7,x=true}}
            }
            if skin_config == nil then return header end
            local create = require("parts.calculated")
            local state = require("main_state")
            local timers = require("timer_util")
            local layout = create(skin_config.option.Layers - 899, 30 + skin_config.offset.Shift.x)
            layout[1].draw = function() return state.option(skin_config.enabled_options[1]) end
            layout[1].op = {skin_config.option.Layers, function() return state.number(104)>0 end}
            layout[1].timer = timers.timer_function(41)
            local filepath = skin_config.get_path("parts/choices/*.png")
            assert(filepath == skin_config.file_path.Atlas)
            return {
                source={{id=0,path=filepath}},
                text={{id="label1",value=function() return state.text(10) end},
                      {id="label2",constantText="Second"}},
                destination=layout
            }
        )");
        auto dynamic = beatoraja::convert(root / L"calculated.luaskin");
        check(bool(dynamic.loaded), dynamic.loaded.error ? dynamic.loaded.error->message.c_str() : "execute header/body");
        check(dynamic.loaded.package->screens.at(ScreenKind::Play).elements.size()==1,"header default injected");
        write(root / L"calculated.luaskin.options.json", R"({"option":{"Layers":"Two"},"file_path":{"Atlas":"frame-b"},"offset":{"Shift":{"x":5}}})");
        dynamic = beatoraja::convert(root / L"calculated.luaskin");
        check(bool(dynamic.loaded), dynamic.loaded.error ? dynamic.loaded.error->message.c_str() : "execute with settings");
        const auto& program=*dynamic.loaded.package;
        const auto& calculated=program.screens.at(ScreenKind::Play).elements;
        check(program.manifest.name=="Executable Lua"&&program.resources.size()==1&&calculated.size()==2&&
            calculated[0].x==35&&calculated[1].x==70,"settings drive computed body, files and offset");
        check(program.lua&&calculated[0].lua&&calculated[0].lua->conditions.size()==2,"callbacks are retained as typed element properties");
        SkinDataProvider state;
        state.beginFrame(ScreenKind::Play);state.set(BindingId::PlayCombo,std::int64_t{2});
        state.set(BindingId::SongTitle,std::string("Live title"));state.endFrame();
        const auto& properties=*calculated[0].lua;
        program.lua->beginFrame(&state.snapshot(),2,{-1,0.5,-1});
        check(program.lua->evaluate(properties.value)==SkinValue(std::string("Live title"))&&
              program.lua->evaluate(properties.timer)==SkinValue(std::int64_t{1500000})&&
              program.lua->evaluate(properties.conditions[0])==SkinValue(true)&&
              program.lua->evaluate(properties.conditions[1])==SkinValue(true),"read-only state available to Lua callbacks");
        program.lua->endFrame();

        write(root / L"observe.luaskin", R"(
            if not skin_config then return {type=0} end
            local timers = require("timer_util")
            return {text={{id="label",constantText="x"}},
                    destination={{id="label",timer=timers.timer_observe_boolean(function() return true end),
                                  dst={{w=100,h=20}}}}}
        )");
        const auto observed=beatoraja::convert(root / L"observe.luaskin");
        check(bool(observed.loaded),"load observed timer fixture");
        const auto& observedPackage=*observed.loaded.package;
        const auto startedAt=[&](double sceneSeconds) {
            observedPackage.lua->beginFrame(&state.snapshot(),sceneSeconds,{-1,-1,-1});
            const auto value=observedPackage.lua->evaluate(
                observedPackage.screens.at(ScreenKind::Play).elements.front().lua->timer);
            observedPackage.lua->endFrame();
            return value;
        };
        check(startedAt(5)==SkinValue(std::int64_t{5000000})&&startedAt(6)==SkinValue(std::int64_t{5000000}),
              "observed timer keeps its start");
        check(startedAt(0.5)==SkinValue(std::int64_t{500000}),"observed timer restarts with the scene clock");

        // BMZ extensions: the bmz table, main_state.float, and string draw expressions over the grade borders.
        std::filesystem::create_directories(root / L"lua");
        write(root / L"lua/shared.lua", R"lua(return {ready=true})lua");
        write(root / L"bmz.luaskin", R"lua(
            assert(type(bmz)=="table" and bmz.get_option("mode","keep")=="keep")
            assert(require("lua/shared").ready) -- LuaJ-style path module names
            assert(main_state.offset(4).y==0)
            if not skin_config then return {type=0} end
            assert(main_state.float==main_state.float_number or type(main_state.float)=="function")
            return {text={{id="a",constantText="a"},{id="b",constantText="b"},{id="c",constantText="c"},{id="d",constantText="d"}},
                    destination={{id="a",draw="nearest_rank(AA,plus)",dst={{w=1,h=1}}},
                                 {id="b",draw="nearest_rank(AA,minus) || number(71) != 160",dst={{w=1,h=1}}},
                                 {id="c",draw="wmii_next_rank_stage(1) && timer(143) == timer_off",dst={{w=1,h=1}}},
                                 {id="d",draw="no_such_function(1)",dst={{w=1,h=1}}},
                                 {id="a",offset=1,dst={{time=0,w=10,h=0},{time=100,h=50}}}}}
        )lua");
        const auto bmzSkin=beatoraja::convert(root / L"bmz.luaskin");
        check(bool(bmzSkin.loaded),bmzSkin.loaded.error?bmzSkin.loaded.error->message.c_str():"load BMZ expression fixture");
        {
            const auto& bmzPackage=*bmzSkin.loaded.package;
            const auto& bmzElements=bmzPackage.screens.at(ScreenKind::Play).elements;
            SkinDataProvider scores;
            scores.beginFrame(ScreenKind::Play);
            scores.set(BindingId::PlayExScore,std::int64_t{160});scores.set(BindingId::ResultTotalNotes,std::int64_t{100});
            scores.endFrame();
            bmzPackage.lua->beginFrame(&scores.snapshot(),0,{-1,-1,-1});
            // 160 of 200: AA border 156 (4 above), AAA border 178 (18 below), so AA plus and next AAA (stage 1).
            const auto shown=[&](std::size_t i){return bmzElements[i].lua&&!bmzElements[i].lua->conditions.empty()&&
                bmzPackage.lua->evaluate(bmzElements[i].lua->conditions.front())==SkinValue(true);};
            check(bmzElements.size()==5&&bmzElements[4].height==50&&bmzElements[4].beatoraja&&bmzElements[4].beatoraja->turntable==1&&shown(0)&&!shown(1)&&shown(2)&&!shown(3),"BMZ draw expressions");
            bmzPackage.lua->endFrame();
        }

        // beatoraja bitmap font: a .fnt glyph table with a TGA page, two 2x2 glyphs (A red, B blue).
        std::filesystem::create_directories(root / L"fnt");
        write(root / L"fnt/font.fnt",
            "info face=\"t\" size=2 bold=0\ncommon lineHeight=2 base=2 scaleW=4 scaleH=2 pages=1\n"
            "page id=0 file=\"p.tga\"\nchars count=2\n"
            "char id=65 x=0 y=0 width=2 height=2 xoffset=0 yoffset=0 xadvance=2 page=0 chnl=0\n"
            "char id=66 x=2 y=0 width=2 height=2 xoffset=0 yoffset=0 xadvance=2 page=0 chnl=0\n");
        {
            std::string tga{0,0,2,0,0,0,0,0,0,0,0,0,4,0,2,0,32,0x28};
            for(int row=0;row<2;++row)for(int x=0;x<4;++x)tga+=x<2?std::string{0,0,char(255),char(255)}:std::string{char(255),0,0,char(255)};
            write(root / L"fnt/p.tga",tga);
        }
        write(root / L"fnt.luaskin", R"lua(
            if not skin_config then return {type=0} end
            return {font={{id=0,path="fnt/font.fnt"}},text={{id="t",font=0,size=8,constantText="AB"}},
                    destination={{id="t",dst={{w=16,h=8}}}}}
        )lua");
        const auto fntSkin=beatoraja::convert(root / L"fnt.luaskin");
        check(bool(fntSkin.loaded),fntSkin.loaded.error?fntSkin.loaded.error->message.c_str():"load bitmap font fixture");
        {
            const auto& text=fntSkin.loaded.package->screens.at(ScreenKind::Play).elements.front();
            check(text.beatoraja&&text.beatoraja->bitmapFont&&text.beatoraja->bitmapFontSize==8,"text keeps its bitmap font and size");
            const auto& font=*text.beatoraja->bitmapFont;
            check(font.size==2&&!font.codepoints(L"AC"),"bitmap font lacks C");
            BitmapFontCache cache;std::vector<std::uint32_t> pixels;int w{},h{};
            check(cache.compose(font,*font.codepoints(L"BA"),pixels,w,h)&&w==4&&h==2&&
                  pixels[0]==0xff0000ffu&&pixels[2]==0xffff0000u&&pixels[7]==0xffff0000u,"bitmap font composes glyphs");
            // Pages decoded by the worker: never on the caller, and the same picture once they are ready.
            const auto waitUntilReady=[](BitmapFontCache& pages,const BitmapFont& face,const std::u32string& body) {
                const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(10);
                while(pages.collect(),!pages.ready(face,body)){
                    if(std::chrono::steady_clock::now()>limit)return false;
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                }
                return true;
            };
            const BitmapFontCache::Fonts fonts{text.beatoraja->bitmapFont};
            const auto body=*font.codepoints(L"BA");
            BitmapFontCache deferred;deferred.hold(fonts);
            check(deferred.holds(fonts)&&!deferred.holds({}),"font cache names its fonts");
            check(!deferred.ready(font,body),"a page is not decoded on the caller");
            std::vector<std::uint32_t> later;
            check(waitUntilReady(deferred,font,body)&&deferred.compose(font,body,later,w,h,true)&&later==pixels,"deferred page composes the same glyphs");
            check(deferred.ready(font,body),"a decoded page stays ready");
            BitmapFontCache preloaded;preloaded.hold(fonts);preloaded.preload();
            check(waitUntilReady(preloaded,font,body)&&preloaded.compose(font,body,later,w,h,true)&&later==pixels,"preloaded page composes the same glyphs");
            auto broken=font;broken.pages.front()=root / L"fnt/none.tga";
            BitmapFontCache unreadable;
            check(waitUntilReady(unreadable,broken,body)&&!unreadable.compose(broken,body,later,w,h,true),"an unreadable page fails instead of waiting forever");
        }

        // BMZ select skins (Luxez-Flat): parts listed in a text file and loaded by beatoraja-relative paths,
        // the event_util module, and BMZ's id-filled mode text.
        std::filesystem::create_directories(root / L"parts");
        write(root / L"parts/enable.txt", "a.lua\r\nb.lua\r\n");
        write(root / L"parts/a.lua", R"lua(return {text={{id="bmz_select_mode",font=0,size=20,align=1}}})lua");
        write(root / L"parts/b.lua", R"lua(return {destination={{id="bmz_select_mode",dst={{w=100,h=20}}}}})lua");
        write(root / L"bmzselect.luaskin", R"lua(
            assert(type(require("event_util").event_observe_turn_true)=="function")
            if not skin_config then return {type=5} end
            assert(type(bmz)=="table")
            local skin={text={},destination={}}
            local f=io.open("skin/AnyFolder/parts/enable.txt","r")
            for line in f:lines() do
                local part=dofile("skin/AnyFolder/parts/"..line)
                for _,t in ipairs(part.text or {}) do table.insert(skin.text,t) end
                for _,d in ipairs(part.destination or {}) do table.insert(skin.destination,d) end
            end
            f:close()
            for _ in io.open("skin/AnyFolder/missing.txt","r"):lines() do error("missing file must be empty") end
            io.open("skin/AnyFolder/log.txt","w"):write("ignored")
            return skin
        )lua");
        const auto bmzSelect=beatoraja::convert(root / L"bmzselect.luaskin",{},ScreenKind::Select);
        check(bool(bmzSelect.loaded),bmzSelect.loaded.error?bmzSelect.loaded.error->message.c_str():"load BMZ select fixture");
        {
            const auto& elements=bmzSelect.loaded.package->screens.at(ScreenKind::Select).elements;
            check(elements.size()==1&&elements[0].beatoraja&&elements[0].beatoraja->selectText==beatorajaBmzSelectModeText,
                  "BMZ select mode text");
            check(!std::filesystem::exists(root / L"log.txt"),"Lua writes are discarded");
        }
        // Decide, key config and skin select skins see the bmz table too.
        for(const int type:{6,8,9}){
            write(root / L"bmzscreen.luaskin",("if not skin_config then return {type="+std::to_string(type)+
                "} end assert(type(bmz)=='table') return {destination={{id='-110',dst={{w=1,h=1}}}}}"));
            const auto converted=beatoraja::convert(root / L"bmzscreen.luaskin",{},
                type==6?ScreenKind::SongIntro:ScreenKind::Select);
            check(bool(converted.loaded),converted.loaded.error?converted.loaded.error->message.c_str():"load BMZ screen fixture");
        }

        // Skin custom timers (10000+): set_timer from a callback, a customTimers function, and destinations
        // timed by those ids.
        write(root / L"customtimer.luaskin", R"lua(
            if not skin_config then return {type=5} end
            return {text={{id="a",constantText="a"},{id="b",constantText="b"}},
                    customTimers={{id=10000},{id=10001,timer=function() return 7 end}},
                    destination={{id="a",timer=10000,dst={{w=1,h=1}}},
                                 {id="b",timer=10001,draw=function() main_state.set_timer(10000,5000000) return true end,dst={{w=1,h=1}}}}}
        )lua");
        const auto customTimer=beatoraja::convert(root / L"customtimer.luaskin",{},ScreenKind::Select);
        check(bool(customTimer.loaded),customTimer.loaded.error?customTimer.loaded.error->message.c_str():"load custom timer fixture");
        {
            const auto& package=*customTimer.loaded.package;
            const auto& elements=package.screens.at(ScreenKind::Select).elements;
            check(elements.size()==2&&elements[0].lua&&elements[0].lua->timer&&elements[1].lua&&elements[1].lua->timer,"custom timer destinations kept");
            SkinDataProvider data;data.beginFrame(ScreenKind::Select);data.endFrame();
            const auto timerOf=[&](std::size_t i){return package.lua->evaluate(elements[i].lua->timer);};
            package.lua->beginFrame(&data.snapshot(),10,{});
            check(timerOf(0)==SkinValue(std::numeric_limits<std::int64_t>::min())&&timerOf(1)==SkinValue(std::int64_t{7}),"custom timers start off / from their function");
            package.lua->evaluate(elements[1].lua->conditions.front());
            package.lua->endFrame();
            package.lua->beginFrame(&data.snapshot(),11,{});
            check(timerOf(0)==SkinValue(std::int64_t{5000000}),"set_timer sets a custom timer");
            package.lua->endFrame();
        }

        // Luxez-Flat option buttons: two keyframes at the same time take the last one (fully visible), and a
        // mouseRect hover highlight keeps its rectangle for the renderer.
        write(root / L"samekey.json", R"({"type":5,"w":1920,"h":1080,"text":[{"id":"t","constantText":"t"},{"id":"h","constantText":"h"}],
            "destination":[{"id":"t","loop":300,"dst":[{"time":300,"x":0,"y":0,"w":175,"h":45,"a":0},{"time":300,"a":255}]},
                           {"id":"h","dst":[{"x":0,"y":0,"w":175,"h":45}],"mouseRect":{"x":0,"y":5,"w":175,"h":40}}]})");
        const auto sameKey=beatoraja::convert(root / L"samekey.json",{},ScreenKind::Select);
        check(bool(sameKey.loaded),sameKey.loaded.error?sameKey.loaded.error->message.c_str():"load same-time keyframe fixture");
        {
            const auto& elements=sameKey.loaded.package->screens.at(ScreenKind::Select).elements;
            check(elements.size()==2&&elements[0].opacity==1,"same-time keyframes: the last one wins");
            const auto& hover=elements[1].beatoraja;
            check(hover&&hover->mouseRect&&hover->mouseRect->y==5&&hover->mouseRect->height==40,"mouseRect kept");
        }

        // BMZ panel (Luxez-Flat option bar): a see-through panel with the action on the destination is a click
        // area; a coloured one is drawn. An image region 1 px past the edge is drawn, 3 px past is skipped.
        std::filesystem::copy_file(root / L"parts/frame-a.png", root / L"edge.png", std::filesystem::copy_options::overwrite_existing);
        std::filesystem::create_directories(root/L"0-folder-edge.png");
        write(root / L"panel.json", R"({"type":5,"w":1920,"h":1080,"source":[{"id":1,"path":"*edge.png"}],
            "panel":[{"id":"hit","color":"00000000"},{"id":"red","color":"#ff0000ff"}],
            "image":[{"id":"near","src":1,"x":0,"y":0,"w":9,"h":4},{"id":"far","src":1,"x":0,"y":0,"w":11,"h":4}],
            "destination":[{"id":"hit","act":42,"dst":[{"x":10,"y":10,"w":100,"h":20}]},{"id":"red","dst":[{"x":0,"y":0,"w":5,"h":5}]},
                           {"id":"near","dst":[{"x":0,"y":0,"w":9,"h":4}]},{"id":"far","dst":[{"x":0,"y":0,"w":11,"h":4}]}]})");
        const auto panelSkin=beatoraja::convert(root / L"panel.json",{},ScreenKind::Select);
        check(bool(panelSkin.loaded),panelSkin.loaded.error?panelSkin.loaded.error->message.c_str():"load panel fixture");
        {
            const auto& elements=panelSkin.loaded.package->screens.at(ScreenKind::Select).elements;
            check(elements.size()==3,"far-out image region is skipped");
            check(elements[1].beatoraja->fill==4&&elements[1].beatoraja->panelColor==0xffff0000u,"coloured panel keeps its colour");
            check(elements[0].kind==ElementKind::Box&&elements[0].beatoraja->fill==3&&elements[0].beatoraja->selectButton==42,
                "see-through panel takes the destination's action");
            check(elements[2].kind==ElementKind::Image&&elements[2].source&&elements[2].source->width==8,"region 1 px past the edge is clamped");
        }

        // Play (Rmz-skin): stage file / BACKBMP boxes, TOTAL, FPS and uptime numbers, and the A / AA / AAA timers.
        write(root / L"playextra.json", R"({"type":0,"w":1920,"h":1080,"source":[{"id":1,"path":"*edge.png"}],
            "image":[{"id":"mark","src":1,"x":0,"y":0,"w":8,"h":4}],
            "value":[{"id":"total","src":1,"x":0,"y":0,"w":8,"h":4,"divx":1,"digit":4,"ref":368},
                     {"id":"fps","src":1,"x":0,"y":0,"w":8,"h":4,"divx":1,"digit":4,"ref":20},
                     {"id":"up","src":1,"x":0,"y":0,"w":8,"h":4,"divx":1,"digit":2,"ref":27},
                     {"id":"bpmto","src":1,"x":0,"y":0,"w":8,"h":4,"divx":1,"digit":3,"ref":19061},
                     {"id":"bpmfrom","src":1,"x":0,"y":0,"w":8,"h":4,"divx":1,"digit":3,"ref":19062}],
            "bmzBpmChangePreview":{"leadMs":1500},
            "destination":[{"id":"-100","dst":[{"x":0,"y":0,"w":64,"h":48}]},{"id":"-101","dst":[{"x":0,"y":0,"w":64,"h":48}]},
                           {"id":"total","dst":[{"x":0,"y":0,"w":8,"h":4}]},{"id":"fps","dst":[{"x":0,"y":0,"w":8,"h":4}]},
                           {"id":"up","dst":[{"x":0,"y":0,"w":8,"h":4}]},{"id":"mark","timer":350,"dst":[{"x":0,"y":0,"w":8,"h":4}]},
                           {"id":"mark","timer":19010,"op":[19030],"dst":[{"x":0,"y":0,"w":8,"h":4}]},
                           {"id":"bpmfrom","timer":19068,"op":[19064,19065],"dst":[{"x":0,"y":0,"w":8,"h":4}]},
                           {"id":"bpmto","timer":19068,"op":[19064,19066],"dst":[{"x":0,"y":0,"w":8,"h":4}]}]})");
        const auto playExtra=beatoraja::convert(root / L"playextra.json",{},ScreenKind::Play);
        check(bool(playExtra.loaded),playExtra.loaded.error?playExtra.loaded.error->message.c_str():"load play extra fixture");
        for(const auto& n:playExtra.notes)check(n.find("not supported")==std::string::npos&&n.find("engine-drawn")==std::string::npos,n.c_str());
        {
            const auto& elements=playExtra.loaded.package->screens.at(ScreenKind::Play).elements;
            check(elements.size()==9&&elements[0].boxMode=="title"&&elements[1].boxMode=="backbmp","play stage file and BACKBMP boxes");
            check(playExtra.loaded.package->screens.at(ScreenKind::Play).extensions[L"bmzBpmChangePreviewLeadMs"].num(0)==1500,
                  "BMZ BPM change preview lead time");
        }
        {
            // BMZ BPM CHANGE PREVIEW: numbers 19061/19062, options 19064-19066, timer 19068, and the cursor.
            check(std::string_view(beatoraja::numberBinding(19061,ScreenKind::Play))=="play.bpmPreviewTo"&&
                  std::string_view(beatoraja::numberBinding(19062,ScreenKind::Play))=="play.bpmPreviewFrom","BMZ BPM preview numbers");
            BeatorajaPlayState faster; faster.bpmPreview = 1;
            check(beatorajaOption(faster,19064)==true&&beatorajaOption(faster,19065)==true&&beatorajaOption(faster,19066)==false&&
                  beatorajaOption(BeatorajaPlayState{},19064)==false,"BMZ BPM preview options");
            check(beatorajaTimerIds[beatorajaTimerIndex(19068)]==19068&&beatorajaTimerIds[beatorajaTimerIndex(19011)]==19011,
                  "BMZ BPM preview timer");
            struct Tempo{double timeSeconds,bpm;};
            const std::vector<Tempo> tempos{{0,150},{4,150},{10,180},{10,120},{20,-60}};
            bms::BpmChangeCursor cursor;
            auto p=cursor.update(tempos,150,1,2);
            check(!p.active&&p.from==150,"no change within the lead time");
            p=cursor.update(tempos,150,8.5,2);
            check(p.active&&p.from==150&&p.to==120&&p.changeSeconds==10&&p.index==3,"same-time events: the last one wins, same tempo skipped");
            p=cursor.update(tempos,150,10,2);
            check(!p.active&&p.from==120,"the change has happened");
            p=cursor.update(tempos,150,19,2);
            check(p.active&&p.to==-60&&p.index==4,"next change, negative tempo");
            p=cursor.update(tempos,150,30,2);
            check(!p.active&&p.from==-60,"no change after the last one");
            p=cursor.update(tempos,150,9,2);
            check(p.active&&p.from==150&&p.to==120,"going back starts over");
        }

        // A movie source becomes a "movie" box that the renderer decodes; its image rectangle is ignored.
        write(root / L"movie" / L"bg.mp4", "not decoded by the converter");
        write(root / L"movie" / L"select.json", R"({"type":5,"w":1920,"h":1080,
            "source":[{"id":1,"path":"bg.mp4"},{"id":2,"path":"missing.mp4"}],
            "image":[{"id":"bg","src":1,"x":0,"y":0,"w":1920,"h":1080},{"id":"gone","src":2}],
            "destination":[{"id":"bg","dst":[{"x":0,"y":0,"w":1920,"h":1080}]},{"id":"gone","dst":[{"x":0,"y":0,"w":10,"h":10}]}]})");
        const auto movie=beatoraja::convert(root / L"movie" / L"select.json",{},ScreenKind::Select);
        check(bool(movie.loaded),movie.loaded.error?movie.loaded.error->message.c_str():"load movie fixture");
        {
            const auto& elements=movie.loaded.package->screens.at(ScreenKind::Select).elements;
            check(elements.size()==1&&elements[0].kind==ElementKind::Box&&elements[0].boxMode=="movie"&&elements[0].beatoraja&&
                  elements[0].beatoraja->fill==3&&elements[0].beatoraja->video.filename()==L"bg.mp4","movie source becomes a movie box");
        }

        write(root / L"busy.luaskin", R"(while true do end)");
        const auto busy=beatoraja::convert(root / L"busy.luaskin");
        check(!busy.loaded&&busy.loaded.error->code==ErrorCode::LimitExceeded,"Lua load instruction limit");
        write(root / L"busy-callback.luaskin", R"(
            if not skin_config then return {type=0} end
            return {text={{id="late",value=function() while true do end end}},
                    destination={{id="late",dst={{w=100,h=20}}}}}
        )");
        const auto busyFrame=beatoraja::convert(root / L"busy-callback.luaskin");
        check(bool(busyFrame.loaded),"load bounded callback fixture");
        const auto& busyPackage=*busyFrame.loaded.package;
        busyPackage.lua->beginFrame(&state.snapshot(),0,{-1,-1,-1});
        check(std::holds_alternative<std::monostate>(busyPackage.lua->evaluate(
            busyPackage.screens.at(ScreenKind::Play).elements.front().lua->value)),"Lua callback exceeds its frame budget");
        busyPackage.lua->endFrame();

        // Broken text empties its own value; a late frame ends with that frame. Late frames in a row stop the Lua.
        write(root / L"late-frame.luaskin", R"(
            if not skin_config then return {type=0} end
            local state=require("main_state")
            return {text={{id="cut",value=function() return string.sub("\234\176\128\235\130\152",1,4) end},
                          {id="fine",value=function() return "ok" end}},
                    destination={{id="cut",dst={{w=100,h=20}}},{id="fine",dst={{w=100,h=20}}}}}
        )");
        const auto lateFrame=beatoraja::convert(root / L"late-frame.luaskin");
        check(bool(lateFrame.loaded),"load late frame fixture");
        {
            auto& lua=*lateFrame.loaded.package->lua;
            const auto& texts=lateFrame.loaded.package->screens.at(ScreenKind::Play).elements;
            const auto frame=[&](bool late){
                lua.beginFrame(&state.snapshot(),0,{-1,-1,-1});
                if(late)Sleep(5);
                const bool cut=std::holds_alternative<std::monostate>(lua.evaluate(texts[0].lua->value));
                const bool fine=std::holds_alternative<std::string>(lua.evaluate(texts[1].lua->value));
                lua.endFrame();
                return std::pair{cut,fine};
            };
            const auto settled=[&]{for(int i=0;i<10;++i)if(frame(false)==std::pair{true,true})return true;return false;};
            check(settled(),"broken text stopped the other callbacks");
            check(frame(true)==std::pair{true,false}&&settled(),"one late frame stopped the skin's Lua");
            for(int i=0;i<40;++i)frame(true);
            check(!settled(),"a skin that is always late kept running");
        }

        write(root / L"configured.json", R"({
            "type":0,
            "property":[{"name":"Panel","item":[{"name":"A","op":900},{"name":"B","op":901}]}],
            "filepath":[{"name":"Atlas","path":"parts/choices/*.png","def":"frame-a"}],
            "offset":[{"name":"Shift","id":7,"x":true}],
            "source":[{"id":0,"path":"parts/choices/*.png"}],
            "image":[{"id":"panel","src":0,"w":8,"h":4}],
            "destination":[{"id":"panel","offsets":[7],"op":[901,33],
                "timer":101,"filter":1,"center":9,"dst":[{"time":100,"x":10,"w":20,"h":10},{"time":900,"w":40,"angle":45}]}]
        })");
        write(root / L"configured.json.options.json",
            R"({"option":{"Panel":"B"},"file_path":{"Atlas":"frame-b.png"},"offset":{"Shift":{"x":15,"y":50}}})");
        const auto configured=beatoraja::convert(root / L"configured.json");
        check(bool(configured.loaded)&&configured.loaded.package->resources.size()==1,"JSON option file and image selection");
        const auto& panel=configured.loaded.package->screens.at(ScreenKind::Play).elements.front();
        check(panel.x==25&&panel.y==710&&panel.beatoraja&&panel.beatoraja->linear&&panel.beatoraja->pivotX==1&&
            panel.beatoraja->conditions==std::vector<int>{33},"offset permissions and live condition preserved");
        check(panel.extensions[L"beatorajaTimer"].num()==101&&panel.extensions[L"animations"].array.size()>=2,
            "per-key timer and rotation/size tracks imported");

        write(root / L"select.json", R"({"type": 5, "destination": []})");
        check(!beatoraja::convert(root / L"select.json").loaded, "select skin must be rejected");
        write(root / L"select.luaskin", R"(
            local state=require("main_state")
            if not skin_config then return {type=5} end
            local panelOpen=false
            return {
                source={{id=0,path="parts/frame-a.png"}},
                image={{id="button",src=0,act=12,click=2},
                       {id="lua",src=0,act=function(direction)
                           panelOpen=not panelOpen
                           local settings=io.open(skin_config.get_path("settings/sidemenu"),"w")
                           settings:write(tostring(panelOpen))
                           settings:close()
                           state.audio_play(skin_config.get_path("sounds/menu.ogg"))
                           state.set_volume_key(state.volume_key()+direction/4)
                       end},
                       {id="bad-action",src=0,act=function()
                           state.set_volume_key(0)
                           dofile(skin_config.get_path("parts/late.lua"))
                       end}},
                slider={{id="scroll",src=0,type=1,angle=2,range=100}},
                value={{id="score",ref=71},{id="live",value=function()
                    state.set_volume_key(0)
                    return state.number(71)+state.event_index(12)+state.event_index(308)
                end}},
                text={{id="search",ref=30}},
                destination={
                    {id="button",op={21},timer=21,dst={{w=40,h=20}}},
                    {id="lua",dst={{w=40,h=20}}},
                    {id="scroll",draw=function() return panelOpen end,dst={{w=10,h=20}}},
                    {id="score",dst={{w=40,h=20}}},
                    {id="live",dst={{w=40,h=20}}},
                    {id="search",dst={{w=40,h=20}}},
                    {id=-102,timer=11,dst={{w=40,h=20}}},
                    {id=-101,timer=141,dst={{w=40,h=20}}},
                    {id="bad-action",dst={{w=40,h=20}}}
                }
            }
        )");
        const auto selectSkin=beatoraja::convert(root / L"select.luaskin",{},ScreenKind::Select);
        check(bool(selectSkin.loaded),"select skin imports interactive elements");
        const auto& selectPackage=*selectSkin.loaded.package;
        const auto& selectElements=selectPackage.screens.at(ScreenKind::Select).elements;
        check(selectElements.size()==9&&selectElements[0].beatoraja->selectButton==12&&selectElements[0].beatoraja->clickMode==2&&
            selectElements[0].beatoraja->conditions==std::vector<int>{21},"select button retains its event and panel condition");
        check(selectElements[2].beatoraja->selectSlider&&selectElements[3].beatoraja->selectNumber==71&&
            selectElements[5].beatoraja->selectSearch&&selectElements[6].boxMode=="banner"&&selectElements[7].boxMode=="backbmp"&&
            selectElements[7].extensions[L"beatorajaTimer"].num()==141,"select slider, score, search and timed artwork imported");
        SkinDataProvider selectData;
        selectData.beginFrame(ScreenKind::Select);
        selectData.setBeatorajaSelectNumber(71,425);
        selectData.setBeatorajaSelectEventIndex(12,4);
        selectData.setBeatorajaSelectEventIndex(308,2);
        selectData.setBeatorajaRate(BeatorajaRate::KeyVolume,.5);
        selectData.endFrame();
        selectPackage.lua->beginFrame(&selectData.snapshot(),0,{});
        const auto live=selectPackage.lua->evaluate(selectElements[4].lua->value);
        const auto volumeWrites=selectPackage.lua->activate(selectElements[1].beatoraja->selectAction,1);
        selectPackage.lua->endFrame();
        check(std::get_if<std::int64_t>(&live)&&std::get<std::int64_t>(live)==431&&volumeWrites[1]==.75,
            "select Lua reads records and option cells, with volume writes scoped to click events");
        selectPackage.lua->beginFrame(&selectData.snapshot(),0.1,{});
        const auto failedWrite=selectPackage.lua->activate(selectElements[8].beatoraja->selectAction,1);
        selectPackage.lua->endFrame();
        check(!failedWrite[1],"failed input callback discards pending volume changes");
        const int panelVisible=selectElements[2].lua->conditions.front();
        selectPackage.lua->beginFrame(&selectData.snapshot(),0.2,{});
        const auto opened=selectPackage.lua->evaluate(panelVisible);
        const auto closeWrite=selectPackage.lua->activate(selectElements[1].beatoraja->selectAction,-1);
        selectPackage.lua->endFrame();
        check(opened==SkinValue{true}&&closeWrite[1]==.25,"one failed input leaves the panel and other buttons usable");
        selectPackage.lua->beginFrame(&selectData.snapshot(),0.3,{});
        const auto closed=selectPackage.lua->evaluate(panelVisible);
        selectPackage.lua->endFrame();
        check(closed==SkinValue{false},"side panel closes after a second click");
        {
            // Ranking rows a skin builds only for a signed-in player (Luxez-Flat's SCORE window).
            write(root / L"selectonline.luaskin", R"(
                local state=require("main_state")
                if not skin_config then return {type=5} end
                local skin={source={{id=0,path="parts/frame-a.png"}},value={{id="score",src=0,digit=4,ref=380}},
                    destination={{id="score",dst={{w=40,h=20}}}}}
                if state.option(51) then table.insert(skin.destination,{id="score",dst={{y=20,w=40,h=20}}}) end
                return skin
            )");
            const auto rows=[&](bool online){
                beatoraja::setLoadOnline(online);
                const auto skin=beatoraja::convert(root / L"selectonline.luaskin",{},ScreenKind::Select);
                const bool asked=beatoraja::loadReadOnline();
                beatoraja::setLoadOnline(false);
                return asked&&skin.loaded?skin.loaded.package->screens.at(ScreenKind::Select).elements.size():0;
            };
            check(rows(false)==1&&rows(true)==2&&!beatoraja::loadReadOnline(),"ranking rows follow the sign-in state and the skin is known to ask for it");
        }
        {
            // Music select refs: rival and chart values, level graphs, the ranking slider and the options beside them.
            write(root / L"selectrefs.luaskin", R"(
                local state=require("main_state")
                if not skin_config then return {type=5} end
                return {
                    source={{id=0,path="parts/frame-a.png"}},
                    slider={{id="ranking",src=0,type=8,angle=2,range=100}},
                    graph={{id="level",src=0,type=103}},
                    value={{id="rival",src=0,digit=4,ref=271},
                           {id="missing",value=function() return state.number(271) end},
                           {id="folder",value=function() return state.number(300) end}},
                    text={{id="name",ref=1},{id="hash",ref=1031}},
                    destination={
                        {id="ranking",dst={{w=10,h=20}}},
                        {id="level",op={1177,-1008},dst={{w=10,h=20}}},
                        {id="rival",dst={{w=40,h=20}}},
                        {id="missing",dst={{w=40,h=20}}},
                        {id="folder",dst={{w=40,h=20}}},
                        {id="name",dst={{w=40,h=20}}},
                        {id="hash",dst={{w=40,h=20}}}
                    }
                }
            )");
            const auto refsSkin=beatoraja::convert(root / L"selectrefs.luaskin",{},ScreenKind::Select);
            check(bool(refsSkin.loaded),"select refs skin loads");
            if(refsSkin.loaded){
                const auto& refsPackage=*refsSkin.loaded.package;
                const auto& refs=refsPackage.screens.at(ScreenKind::Select).elements;
                check(refs.size()==7&&refs[0].beatoraja->selectSlider&&refs[0].beatoraja->ref==8&&refs[1].beatoraja->ref==103&&
                    refs[1].beatoraja->conditions==std::vector<int>{1177,-1008}&&refs[2].beatoraja->selectNumber==271&&
                    refs[5].beatoraja->selectText==1&&refs[6].beatoraja->selectText==1031,"rival, level, ranking and hash refs imported");
                if(refs.size()==7){
                    SkinDataProvider none;
                    none.beginFrame(ScreenKind::Select);none.resetBeatorajaSelectRefs();none.endFrame();
                    refsPackage.lua->beginFrame(&none.snapshot(),0,{});
                    const auto missing=refsPackage.lua->evaluate(refs[3].lua->value);
                    const auto folder=refsPackage.lua->evaluate(refs[4].lua->value);
                    refsPackage.lua->endFrame();
                    check(missing==SkinValue{std::int64_t(INT32_MIN)}&&folder==SkinValue{std::int64_t(0)},
                        "a missing chart number is Integer.MIN_VALUE, a folder count 0");
                }
            }
            // Luxez-Flat's ranking DIFF: the larger of 170 and 171 minus the row's score.
            write(root / L"selectdiff.luaskin", R"(
                local state=require("main_state")
                if not skin_config then return {type=5} end
                return {
                    source={{id=0,path="parts/frame-a.png"}},
                    value={{id="diff",value=function() return math.max(state.number(170),state.number(171))-state.number(380) end},
                           {id="best",src=0,digit=4,ref=170},{id="score",src=0,digit=4,ref=171}},
                    destination={{id="diff",dst={{w=40,h=20}}},{id="best",dst={{w=40,h=20}}},{id="score",dst={{w=40,h=20}}}}
                }
            )");
            const auto diffSkin=beatoraja::convert(root / L"selectdiff.luaskin",{},ScreenKind::Select);
            check(bool(diffSkin.loaded),"ranking difference skin loads");
            if(diffSkin.loaded){
                const auto& diffPackage=*diffSkin.loaded.package;
                const auto& parts=diffPackage.screens.at(ScreenKind::Select).elements;
                check(parts.size()==3&&parts[1].beatoraja->selectNumber==170&&parts[2].beatoraja->selectNumber==171,"select best score refs imported");
                if(parts.size()==3){
                    auto ranking=std::make_shared<IrRankingView>();
                    ranking->status=IrStatus::Loaded;ranking->rowCount=1;ranking->rows[0].exScore=669;
                    const auto diff=[&](int best,bool record){
                        SkinDataProvider data;
                        data.beginFrame(ScreenKind::Select);data.resetBeatorajaSelectRefs();
                        data.setBeatorajaSelectNumber(170,best);
                        if(record)data.setBeatorajaSelectNumber(171,best);
                        data.setInternetRanking(ranking);data.endFrame();
                        diffPackage.lua->beginFrame(&data.snapshot(),0,{});
                        const auto value=diffPackage.lua->evaluate(parts[0].lua->value);
                        diffPackage.lua->endFrame();
                        return value;
                    };
                    check(diff(669,true)==SkinValue{std::int64_t(0)}&&diff(700,true)==SkinValue{std::int64_t(31)}&&
                        diff(0,false)==SkinValue{std::int64_t(-669)},"select 170 and 171 give the player's best to a ranking difference");
                }
            }
            BeatorajaPlayState state;
            check(beatorajaOption(state,624)==true&&beatorajaOption(state,625)==false&&beatorajaOption(state,178)==true&&
                beatorajaOption(state,1177)==false&&beatorajaOption(state,1008)==false&&beatorajaOption(state,1030)==false,"select options off");
            state.rival=state.songRandom=state.bpmStop=state.tableSong=state.selectRandom=true;state.selectBar=5;
            check(beatorajaOption(state,625)==true&&beatorajaOption(state,179)==true&&beatorajaOption(state,1177)==true&&
                beatorajaOption(state,1008)==true&&beatorajaOption(state,1030)==true&&beatorajaOption(state,1)==false,"select options on");
            state.courseOptions=beatorajaCourseOptions({L"grade_mirror",L"no_good",L"gauge_7k",L"cn"});
            check(beatorajaOption(state,1002)==true&&beatorajaOption(state,1003)==true&&beatorajaOption(state,1006)==true&&
                beatorajaOption(state,1012)==true&&beatorajaOption(state,1016)==true&&beatorajaOption(state,1007)==false,"course constraint options");
            check(beatorajaLevelRate(0,6)==.5&&beatorajaLevelRate(4,60)==1.&&beatorajaLevelRate(22,5)==0.,"level graph rate");
            check(beatorajaSelectTextSlot(200)>=0&&beatorajaSelectTextSlot(219)>=0&&
                beatorajaRateSlot(109,false)==int(BeatorajaRate::LevelInsane),"target wheel ends and level graph slots");
        }

        // Result skin (type 7): judgement-count refs, clear/fail options and screen routing.
        write(root / L"result.json", R"({
  "type": 7, "name": "Result", "w": 1280, "h": 720,
  "source": [{"id": 0, "path": "parts/frame-a.png"}],
  "image": [{"id": "clear", "src": 0, "x": 0, "y": 0, "w": 8, "h": 4}, {"id": "fail", "src": 0, "x": 0, "y": 0, "w": 8, "h": 4}],
  "value": [{"id": "pg", "src": 0, "digit": 4, "ref": 110}, {"id": "ex", "src": 0, "digit": 5, "ref": 101}],
  "destination": [
    {"id": "clear", "op": [90], "dst": [{"x": 0, "y": 0, "w": 100, "h": 40}]},
    {"id": "fail", "op": [91], "dst": [{"x": 0, "y": 0, "w": 100, "h": 40}]},
    {"id": "pg", "dst": [{"x": 10, "y": 300, "w": 80, "h": 20}]},
    {"id": "ex", "dst": [{"x": 10, "y": 200, "w": 100, "h": 20}]}
  ]
})");
        const auto resultSkin = beatoraja::convert(root / L"result.json", {}, ScreenKind::Result);
        if (!resultSkin.loaded) { std::cerr << resultSkin.loaded.error->message << '\n'; return 1; }
        const auto& resultPackage = *resultSkin.loaded.package;
        check(resultPackage.screens.size() == 1 && resultPackage.screens.contains(ScreenKind::Result), "result screen only");
        const auto& resultScreen = resultPackage.screens.at(ScreenKind::Result);
        check(findBinding(resultScreen, "result.perfect") && findBinding(resultScreen, "result.exScore"), "result refs bound");
        int clearLayers = 0, failLayers = 0;
        for (const auto& e : resultScreen.elements) if (e.beatoraja) {
            for (int c : e.beatoraja->conditions) { clearLayers += c == 90; failLayers += c == 91; }
        }
        check(clearLayers == 1 && failLayers == 1, "clear/fail options kept as live conditions");
        BeatorajaPlayState cleared; cleared.resultRank = 1; cleared.resultCleared = true;
        check(beatorajaOption(cleared, 90) == true && beatorajaOption(cleared, 91) == false, "clear option");
        {
            // BMZ FAST / SLOW SEPARATION: scratch 19030/19040 and keys 19031/19041, timers 19010/19011.
            BeatorajaPlayState split; split.timingScratch = -1; split.timingKeys = 1;
            check(beatorajaOption(split, 19030) == true && beatorajaOption(split, 19040) == false &&
                  beatorajaOption(split, 19031) == false && beatorajaOption(split, 19041) == true, "BMZ FAST/SLOW separation options");
            check(beatorajaTimerIds[beatorajaTimerIndex(19010)] == 19010 && beatorajaTimerIds[beatorajaTimerIndex(19011)] == 19011,
                  "BMZ FAST/SLOW separation timers");
        }
        check(beatorajaOption(cleared, 301) == true && beatorajaOption(cleared, 300) == false, "rank option");
        check(beatorajaOption(BeatorajaPlayState{}, 90) == false, "clear option is off outside the result screen");
        BeatorajaPlayState cover;
        cover.adjustingCover = true; cover.cover = 20; cover.lift = -30;
        check(beatorajaOption(cover, 270) == true && beatorajaOption(cover, 271) == true &&
              beatorajaOption(cover, 272) == true && beatorajaOption(cover, 273) == false, "play cover options");
        check(std::string_view(beatoraja::numberBinding(316, ScreenKind::Play)) == "play.laneCoverFull" &&
              std::string_view(beatoraja::numberBinding(313, ScreenKind::Play)) == "play.durationGreen",
              "IIDX cover and green number refs");
        // beatoraja gauge types 0 assist easy .. 5 hazard: 42 groove, 43 hard family, 1046 EX-style gauges.
        for (int type = 0; type <= 5; ++type) {
            BeatorajaPlayState gauge; gauge.gaugeType = type;
            check(beatorajaOption(gauge, 42) == (type <= 2) && beatorajaOption(gauge, 43) == (type >= 3) &&
                  beatorajaOption(gauge, 1046) == (type != 2 && type != 3), "gauge type options");
        }
        check(!beatoraja::convert(root / L"result.json").loaded, "result skin is not a play skin");
        check(!beatoraja::convert(root / L"play.json", {}, ScreenKind::Result).loaded, "play skin is not a result skin");
        // Course result (15) loads as a result screen; key config (8) and skin select (9) as select screens.
        {
            std::ifstream in(root / L"result.json", std::ios::binary);
            std::string text((std::istreambuf_iterator<char>(in)), {});
            const auto retype = [&](const wchar_t* name, const char* type) {
                auto copy = text; copy.replace(copy.find("\"type\": 7"), 10, std::string("\"type\": ") + type);
                write(root / name, copy);
            };
            retype(L"course.json", "15"); retype(L"keyconfig.json", " 8"); retype(L"skinselect.json", " 9");
            check(bool(beatoraja::convert(root / L"course.json", {}, ScreenKind::Result).loaded), "course result skin loads");
            check(bool(beatoraja::convert(root / L"keyconfig.json", {}, ScreenKind::Select).loaded), "key config skin loads");
            check(bool(beatoraja::convert(root / L"skinselect.json", {}, ScreenKind::Select).loaded), "skin select skin loads");
            check(!beatoraja::convert(root / L"skinselect.json", {}, ScreenKind::Result).loaded, "skin select is not a result skin");
            check(beatorajaSelectTextSlot(50) >= 0 && beatorajaSelectTextSlot(115) >= 0 && beatorajaRateSlot(7, true) >= 0, "skin select refs");
            // A key config skin may draw nothing: the key list is drawn over it. A select skin may not.
            for (const char* type : {"8", "5"}) {
                write(root / L"empty.json", std::string("{\"type\": ") + type + ", \"w\": 1280, \"h\": 720, \"destination\": []}");
                check(bool(beatoraja::convert(root / L"empty.json", {}, ScreenKind::Select).loaded) == (type[0] == '8'),
                    "only an empty key config skin loads");
            }
        }
        // Custom settings: options, file choices and offsets round-trip through <skin>.options.json.
        {
            std::filesystem::create_directories(root / L"custom" / L"bg");
            write(root / L"custom" / L"bg" / L"a.png", "x"); write(root / L"custom" / L"bg" / L"b.png", "x");
            write(root / L"custom" / L"skin.json", R"({
  "type": 7, "name": "Custom", "w": 1280, "h": 720,
  "property": [{"name": "Style", "item": [{"name": "Dark", "op": 900}, {"name": "Light", "op": 901}], "def": "Light"}],
  "filepath": [{"name": "Background", "path": "bg/*.png", "def": "b"}],
  "offset": [{"name": "Panel", "id": 40, "x": true, "y": true}],
  "destination": []
})");
            auto custom = beatoraja::readCustomization(root / L"custom" / L"skin.json");
            check(custom && custom->options.size() == 1 && custom->options[0].selected == 1, "default option read");
            check(custom && custom->files.size() == 1 && custom->files[0].choices.size() == 2 && custom->files[0].selected == 1, "file choice read");
            check(custom && custom->offsets.size() == 1 && custom->offsets[0].axes[0] && !custom->offsets[0].axes[2], "offset axes read");
            if (custom) {
                custom->options[0].selected = 0; custom->files[0].selected = 0; custom->offsets[0].values[1] = -7;
                check(beatoraja::saveCustomization(root / L"custom" / L"skin.json", *custom), "settings saved");
                const auto again = beatoraja::readCustomization(root / L"custom" / L"skin.json");
                check(again && again->options[0].selected == 0 && again->files[0].selected == 0 && again->offsets[0].values[1] == -7, "settings round-trip");
            }
            // Two options of one name (Luxez-Flat): stored once, with the choice that changed, and a file that has it twice still loads.
            const auto twin = root / L"custom" / L"twin.luaskin";
            write(twin, R"(local p = {name = "Info", item = {{name = "A", op = 901}, {name = "B", op = 902}}}
local note = "bmz" -- bmz in a comment or a string is not a use of it
return {type = 5, name = "Twin", w = 1280, h = 720, property = {p, p}, destination = {}})");
            auto twins = beatoraja::readCustomization(twin);
            check(twins && twins->options.size() == 2, "both options listed");
            if (twins) {
                twins->options[1].selected = 1;
                check(beatoraja::saveCustomization(twin, *twins), "same-named options saved");
                twins = beatoraja::readCustomization(twin);
                check(twins && twins->options[0].selected == 1 && twins->options[1].selected == 1, "the changed one of two same-named options is kept");
            }
            write(root / L"custom" / L"twin.luaskin.options.json", R"({"option": {"Info": "B", "Info": "B"}})");
            const auto plain = beatoraja::readHeader(twin);
            check(plain && !plain->bmz, "a skin whose options were stored twice still loads, and is no BMZ skin");
            write(root / L"custom" / L"bmz.luaskin", R"(local on = type(bmz) == "table"
return {type = 5, name = "Bmz", w = 1280, h = 720, destination = {}})");
            const auto bmz = beatoraja::readHeader(root / L"custom" / L"bmz.luaskin");
            check(bmz && bmz->bmz && std::string(beatoraja::formatTag(*bmz)) == "[BMZ] ", "a skin that asks for the bmz table is a BMZ skin");
        }
        // soluthm block: names work there only, a bad name hides its element, root definitions stay.
        {
            std::string skin = R"({
  "type": 0, "w": 1280, "h": 720,
  "source": [{"id": 0, "path": "parts/frame-a.png"}],
  "image": [{"id": "bg", "src": 0, "x": 0, "y": 0, "w": 8, "h": 4}],
  "destination": [{"id": "bg", "op": ["play.accuracyLimitActive"], "dst": [{"x": 0, "y": 0, "w": 10, "h": 10}]}],
  "soluthm": {"version": 1,
    "image": [{"id": "bg", "src": 0, "x": 0, "y": 0, "w": 4, "h": 4}],
    "value": [{"id": "number", "ref": "play.accuracyLimit"}, {"id": "wrong", "ref": "play.accuracyLimitText"}],
    "text": [{"id": "label", "size": 24, "ref": "play.accuracyLimitText"}],
    "destination": [
      {"id": "label", "op": ["play.accuracyLimitActive"], "dst": [{"x": 0, "y": 0, "w": 100, "h": 20}]},
      {"id": "number", "op": ["!play.accuracyLimitActive"], "dst": [{"x": 0, "y": 0, "w": 100, "h": 20}]},
      {"id": "wrong", "dst": [{"x": 0, "y": 0, "w": 100, "h": 20}]},
      {"id": "bg", "op": ["play.noSuchName"], "dst": [{"x": 0, "y": 0, "w": 10, "h": 10}]}
    ]}
})";
            write(root / L"soluthm.json", skin);
            const auto extended = beatoraja::convert(root / L"soluthm.json");
            check(bool(extended.loaded), "soluthm skin loads");
            const auto& placed = extended.loaded.package->screens.at(ScreenKind::Play).elements;
            check(placed.size() == 3 && placed[0].source && placed[0].source->width == 8 &&
                placed[0].beatoraja->bindingConditions.empty(), "root image and placement unchanged");
            check(placed[1].binding == "play.accuracyLimitText" &&
                placed[1].beatoraja->bindingConditions == std::vector<std::string>{"play.accuracyLimitActive"} &&
                placed[2].binding == "play.accuracyLimit" &&
                placed[2].beatoraja->bindingConditions == std::vector<std::string>{"!play.accuracyLimitActive"},
                "named refs and conditions");
            const auto noted = [&](const char* text) {
                for (const auto& note : extended.notes) if (note.find(text) != std::string::npos) return true;
                return false;
            };
            check(noted("play.noSuchName") && noted("is not a number") && noted("already used"), "bad names reported");
            skin.replace(skin.find("\"version\": 1"), 12, "\"version\": 2");
            write(root / L"soluthm.json", skin);
            const auto newer = beatoraja::convert(root / L"soluthm.json");
            check(newer.loaded && newer.loaded.package->screens.at(ScreenKind::Play).elements.size() == 1, "newer block ignored");

            write(root / L"soluthm-after.json", R"({
  "type": 0, "w": 1280, "h": 720,
  "source": [{"id": 0, "path": "parts/frame-a.png"}],
  "image": [{"id": "low", "src": 0, "x": 0, "y": 0, "w": 8, "h": 4}, {"id": "high", "src": 0, "x": 0, "y": 0, "w": 8, "h": 4}],
  "destination": [{"id": "low", "dst": [{"x": 0, "y": 0, "w": 10, "h": 10}]}, {"id": "high", "dst": [{"x": 0, "y": 0, "w": 10, "h": 10}]}],
  "soluthm": {"version": 1,
    "text": [{"id": "label", "size": 24, "ref": "play.accuracyLimitText"}],
    "destination": [{"id": "label", "after": "low", "dst": [{"x": 0, "y": 0, "w": 100, "h": 20}]}]}
})");
            const auto ordered = beatoraja::convert(root / L"soluthm-after.json");
            check(ordered.loaded && ordered.loaded.package->screens.at(ScreenKind::Play).elements.size() == 3 &&
                ordered.loaded.package->screens.at(ScreenKind::Play).elements[1].binding == "play.accuracyLimitText",
                "block placement drawn after a root one");

            write(root / L"soluthm-select.json", R"({
  "type": 5, "w": 1280, "h": 720,
  "source": [{"id": 0, "path": "parts/frame-a.png"}],
  "destination": [],
  "soluthm": {"version": 1,
    "image": [{"id": "limit", "src": 0, "x": 0, "y": 0, "w": 8, "h": 4, "act": "accuracyLimit"}],
    "destination": [{"id": "limit", "dst": [{"x": 0, "y": 0, "w": 40, "h": 20}]}]}
})");
            const auto button = beatoraja::convert(root / L"soluthm-select.json", {}, ScreenKind::Select);
            check(button.loaded && button.loaded.package->screens.at(ScreenKind::Select).elements.size() == 1 &&
                button.loaded.package->screens.at(ScreenKind::Select).elements[0].beatoraja->selectButton ==
                    beatoraja::soluthmAccuracyLimitAction, "named select action");

            write(root / L"soluthm.luaskin", R"(return { type = 0, w = 1280, h = 720, destination = {},
  soluthm = { version = 1, text = { { id = "label", size = 24, ref = "play.accuracyLimitText" } },
    destination = { { id = "label", op = { "play.accuracyLimitActive" }, dst = { { x = 0, y = 0, w = 100, h = 20 } } } } } })");
            const auto lua = beatoraja::convert(root / L"soluthm.luaskin");
            check(lua.loaded && lua.loaded.package->screens.at(ScreenKind::Play).elements.size() == 1 &&
                lua.loaded.package->screens.at(ScreenKind::Play).elements[0].binding == "play.accuracyLimitText",
                "soluthm block from a Lua skin");

            // A skin built by running Lua keeps the same objects as a declarative one.
            write(root / L"executed-result.luaskin", R"(if not skin_config then return {type=7} end
return { type = 7, w = 1280, h = 720, gaugegraph = { { id = "gauge" } },
  timingdistributiongraph = { { id = "timing", graphColor = "f5f5f5", drawDev = 0 } },
  destination = { { id = "gauge", dst = { { x = 0, y = 0, w = 100, h = 50 } } }, { id = "timing", dst = { { x = 0, y = 60, w = 100, h = 50 } } } } })");
            const auto executedResult = beatoraja::convert(root / L"executed-result.luaskin", {}, ScreenKind::Result);
            check(executedResult.loaded && executedResult.notes.empty() &&
                executedResult.loaded.package->screens.at(ScreenKind::Result).elements.size() == 2, "result graphs from an executed Lua skin");
            {
                const auto& timing = executedResult.loaded.package->screens.at(ScreenKind::Result).elements.at(1).beatoraja->visualizer;
                check(timing.type == 2 && timing.colors[0] == 0xf5f5f5ffu && timing.colors[2] == 0x000088ffu &&
                    timing.drawAverage && !timing.drawDeviation, "timingdistributiongraph settings");
                BeatorajaTimingDistribution play;
                play.area = {-20,20,-60,60,-100,100,-200,200,0,1000};
                play.counts[BeatorajaTimingDistribution::center + 30] = 12; // twelve presses 30 ms early
                std::vector<std::uint32_t> pixels; unsigned width{}, height{};
                bakeTimingDistribution(timing, play, pixels, width, height);
                const auto at = [&](unsigned x, unsigned y) { return pixels[y * width + x]; };
                check(width == 301 && height == 20, "timing distribution size");
                check(at(180, 19) == 0xfff5f5f5u && at(180, 8) == 0xfff5f5f5u && at(180, 7) == 0xffffffffu, "early bar over the average line, right of the centre");
                check(at(150, 19) == 0xff000088u && at(121, 19) == 0xff008800u && at(1, 19) == 0xff880000u, "judge bands behind the bars");
            }
            write(root / L"executed-play.luaskin", R"(if not skin_config then return {type=0} end
return { type = 0, w = 1280, h = 720, timingvisualizer = { { id = "timing" } }, hiterrorvisualizer = { { id = "error" } },
  destination = { { id = "timing", dst = { { x = 0, y = 0, w = 100, h = 20 } } }, { id = "error", dst = { { x = 0, y = 30, w = 100, h = 20 } } } },
  soluthm = { version = 1, text = { { id = "label", size = 24, ref = "play.accuracyLimitText" } },
    destination = { { id = "label", dst = { { x = 0, y = 60, w = 100, h = 24 } } } } } })");
            const auto executedPlay = beatoraja::convert(root / L"executed-play.luaskin");
            check(executedPlay.loaded && executedPlay.notes.empty() &&
                executedPlay.loaded.package->screens.at(ScreenKind::Play).elements.size() == 3, "visualizers and soluthm block from an executed Lua skin");
            write(root / L"soluthm-set.json", R"({
  "type": 5, "w": 1280, "h": 720,
  "source": [{"id": 0, "path": "parts/frame-a.png"}],
  "destination": [],
  "soluthm": {"version": 1,
    "image": [{"id": "off", "src": 0, "x": 0, "y": 0, "w": 4, "h": 4}, {"id": "on", "src": 0, "x": 4, "y": 0, "w": 4, "h": 4}],
    "imageset": [{"id": "mark", "ref": "select.hasMemo", "images": ["off", "on"]}, {"id": "bad", "ref": "select.memo", "images": ["off"]}],
    "destination": [{"id": "mark", "dst": [{"x": 0, "y": 0, "w": 4, "h": 4}]}, {"id": "bad", "dst": [{"x": 0, "y": 0, "w": 4, "h": 4}]}]}
})");
            const auto set = beatoraja::convert(root / L"soluthm-set.json", {}, ScreenKind::Select);
            check(set.loaded && set.loaded.package->screens.at(ScreenKind::Select).elements.size() == 1 &&
                set.loaded.package->screens.at(ScreenKind::Select).elements[0].beatoraja->imageBinding == "select.hasMemo",
                "named imageset ref");
        }
        {
            // Result options against the best before the play and the target.
            SkinDataProvider provider;
            fillResult(provider, true);
            auto state = provider.snapshot().beatorajaPlay();
            const auto on = [&](int id) { return beatorajaOption(state, id).value(); };
            check(on(330) && !on(331) && !on(332) && on(335) && !on(336), "record updates");
            check(on(1331) && !on(1330) && !on(1332) && !on(1335) && !on(1336), "equal to the record");
            check(on(322) && !on(321) && on(310) && !on(311) && on(353) && !on(352) && !on(354), "best rank, target rank and winner");
            check(on(201) && on(341) && on(160) && on(182), "rank, key mode and judge rank");
            state.replay = state.secondReplay = true; state.replaySaved = 1 | 4;
            check(on(198) && !on(197) && !on(196) && on(1197) && !on(1198) && !on(1196), "a saved slot is not also kept");
            check(on(1201) && !on(1200) && !on(1199) && on(1202) && !on(1203) && !on(1204), "slots 3 and 4");
            check(beatorajaNextRankDiff(1700, 2000) == 78 && beatorajaNextRankDiff(1900, 2000) == 100 && beatorajaNextRankDiff(0, 2000) == 223,
                "score to the next rank");
            fillResult(provider, false);
            state = provider.snapshot().beatorajaPlay();
            check(on(330) && on(331) && on(332) && on(335) && on(327) && !on(1332), "without a record everything is new and the best rank is F");

            // A skin that computes its layout from the play: loadable before one, built from it afterwards.
            write(root / L"result-state.luaskin", R"(if not skin_config then return {type=7} end
local ms = main_state
local destination = { { id = "bar", dst = { { x = 0, y = 0, w = ms.number(71) / ms.number(74) * 100, h = 20 } } } }
if ms.option(160) then destination[#destination+1] = { id = "bar", dst = { { x = 0, y = 40, w = 10, h = 20 } } } end
if ms.option(51) then destination[#destination+1] = { id = "bar", dst = { { x = 0, y = 160, w = 10, h = 20 } } } end
if ms.number(176) < 0 then destination[#destination+1] = { id = "bar", dst = { { x = 0, y = 80, w = 10, h = 20 } } } end
if ms.event_index(40) == 2 and ms.number(154) == 78 and ms.number(1163) == 2 then destination[#destination+1] = { id = "bar", dst = { { x = 0, y = 120, w = 10, h = 20 } } } end
return { type = 7, w = 1280, h = 720, source = { { id = 0, path = "parts/frame-a.png" } },
  image = { { id = "bar", src = 0, x = 0, y = 0, w = 8, h = 4 }, { id = "save", src = 0, x = 0, y = 0, w = 8, h = 4, act = 316 },
    { id = "gauge", src = 0, x = 0, y = 0, w = 8, h = 4, act = 40 }, { id = "own", src = 0, x = 0, y = 0, w = 8, h = 4, act = function() end } },
  slider = { { id = "list", src = 0, x = 0, y = 0, w = 8, h = 4, angle = 2, range = 100, type = 8 } },
  destination = (function() for _, id in ipairs({"save", "gauge", "own", "list", "-100", "-101"}) do
    destination[#destination+1] = { id = id, dst = { { x = 200, y = 0, w = 10, h = 20 } } } end return destination end)() })");
            const auto build = [&](const SkinDataSnapshot* play) {
                const beatoraja::LoadStateScope scope(play);
                auto result = beatoraja::convert(root / L"result-state.luaskin", {}, ScreenKind::Result);
                check(bool(result.loaded), "result skin that reads the play");
                check(beatoraja::loadReadState(), "reading the play is noticed");
                return result;
            };
            const auto before = build(nullptr);
            // 0/0 becomes 0, so the bar has no width yet: noted and left out.
            check(before.notes.size() == 2 && before.loaded.package->screens.at(ScreenKind::Result).elements.size() == 6, "built before any play");
            const auto first = build(&provider.snapshot());
            check(first.notes.empty() && first.loaded.package->screens.at(ScreenKind::Result).elements.size() == 10, "built from a first play");
            fillResult(provider, true);
            const auto again = build(&provider.snapshot());
            const auto& elements = again.loaded.package->screens.at(ScreenKind::Result).elements;
            check(elements.size() == 9 && std::abs(elements[0].width - 170) < 1e-6, "built from a play with a record");
            check(elements[3].beatoraja->selectButton == 316 && elements[4].beatoraja->selectButton == 0 && elements[5].beatoraja->selectAction > 0 &&
                elements[6].beatoraja->selectSlider && elements[7].boxMode == "title" && elements[8].boxMode == "backbmp", "result buttons, ranking slider and images");
            fillResult(provider, true, IrStatus::Waiting);
            check(build(&provider.snapshot()).loaded.package->screens.at(ScreenKind::Result).elements.size() == 10, "signed in while built from the play");
            {
                const beatoraja::LoadStateScope scope(nullptr);
                check(!beatoraja::loadReadState(), "a new load starts over");
            }
        }
        {
            // The ranking list scrolls over every row the server sent.
            IrRankingView view;
            view.status = IrStatus::Loaded; view.rowCount = 15; view.rank = 12;
            for (int i = 0; i < 15; ++i) view.rows[std::size_t(i)] = {L"P" + std::to_wstring(i + 1), 2000 - i, i + 1, 4};
            check(view.beatorajaNumber(390) == 1 && view.beatorajaText(129) == L"P10" && view.openingOffset() == 7, "ranking from the top");
            view.offset = view.openingOffset();
            check(view.beatorajaNumber(390) == 8 && view.beatorajaNumber(380) == 1993 && view.beatorajaText(127) == L"P15" &&
                !view.beatorajaNumber(398) && view.beatorajaClearImage(398) == -1 && view.beatorajaClearImage(397) == 5, "ranking from the eighth row");
            view.rank = 300;
            check(view.openingOffset() == 0, "a rank outside the rows sent opens at the top");
        }
        std::cout << "BeatorajaSkinTests passed (" << converted.notes.size() << " notes)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
