#include "SkinRenderTestSupport.h"
#include "skin/SkinApplication.h"
#include "skin/BeatorajaBitmapFont.h"
#include "skin/beatoraja/BeatorajaSkin.h"
using namespace skin_test;
#include <d3d11.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <iostream>
#include <cmath>
#include <limits>
#include <fstream>
#include <algorithm>
#include <chrono>

using namespace soluthm::skin;
using Microsoft::WRL::ComPtr;
namespace {
void verifyBeatorajaPlayObjects(const std::filesystem::path& output,D3D_DRIVER_TYPE driver) {
    const auto path=output/"play-objects.json";
    save(output/"play-objects.png",Bytes{0,0,255,255,0,255,0,255,255,255,255,255,255,0,0,255,
        255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255,255},10,1);
    std::ofstream(path)<<R"({
        "type":0,"w":320,"h":180,
        "source":[{"id":0,"path":"play-objects.png"}],
        "image":[{"id":"red","src":0,"x":0,"w":1,"h":1},{"id":"green","src":0,"x":1,"w":1,"h":1},
                 {"id":"white","src":0,"x":2,"w":1,"h":1}],
        "value":[{"id":"digits","src":0,"w":10,"h":1,"divx":10,"digit":2,"ref":101}],
        "imageset":[{"id":"variant","ref":104,"images":["red","green"]}],
        "judge":[{"id":"judge","index":0,"images":[{}, {}, {"id":"green","dst":[{"x":20,"y":140,"w":20,"h":12}]}]}],
        "gauge":{"id":"gauge","nodes":["green","green","red","red"],"parts":4,"type":3},
        "destination":[
            {"id":"judge"},
            {"id":"digits","dst":[{"x":60,"y":140,"w":10,"h":12}]},
            {"id":"gauge","dst":[{"x":100,"y":140,"w":80,"h":12}]},
            {"id":"variant","op":[33],"dst":[{"x":200,"y":140,"w":15,"h":12}]},
            {"id":"variant","op":[33],"dst":[{"x":400,"y":140,"w":15,"h":12}]},
            {"id":"white","timer":41,"loop":500,"dst":[
                {"time":100,"x":5,"y":100,"w":10,"h":12,"r":255,"g":0,"b":0},
                {"time":900,"x":85,"w":30,"r":0,"g":255}]},
            {"id":"white","dst":[{"x":220,"y":100,"w":20,"h":12}]},
            {"id":"green","blend":4,"dst":[{"x":225,"y":100,"w":10,"h":12}]}
        ]
    })";
    const auto loaded=beatoraja::convert(path);
    require(bool(loaded.loaded),"load Beatoraja gameplay objects");
    Surface surface(320,180,driver,true);
    SkinRenderer renderer;
    require(!renderer.prepare(loaded.loaded.package,ScreenKind::Play,surface.target.Get()),"prepare Beatoraja gameplay objects");
    SkinDataProvider provider;
    auto render=[&](int autoplay,double elapsed){
        provider.beginFrame(ScreenKind::Play);
        BeatorajaPlayState state;state.autoplay=autoplay;state.judgement=2;state.gauge=50;state.border=80;state.gaugeType=2;
        provider.setBeatorajaPlay(state);
        provider.set(BindingId::PlayExScore,std::int64_t{13});provider.set(BindingId::PlayCombo,std::int64_t{1});
        provider.endFrame();
        renderer.setBeatorajaTimerAges({-1,elapsed,.01});
        require(!renderer.update(&provider.snapshot()),"update Beatoraja gameplay objects");
        return surface.render(renderer);
    };
    auto pixels=render(0,.05);
    const auto channel=[&](int x,int y,int channel){return pixels[(y*320+x)*4+channel];};
    require(channel(25,32,1)==255,"judge displays the image for the current grade");
    require(channel(65,32,1)==255&&channel(75,32,0)==255,"two digits use atlas cells");
    require(channel(110,32,1)==255&&channel(170,32,2)==255,"gauge draws filled and empty segments");
    require(channel(205,32,1)==0&&channel(8,72,2)==0,"live option and first keyframe hide sprites");
    require(channel(222,72,2)==255&&channel(229,72,2)==0&&channel(229,72,1)==255,"multiply affects only the sprite bounds");
    const auto before=renderer.stats().optionEvaluations;
    pixels=render(1,1.1);
    require(channel(205,32,1)==255,"imageset renders by live value and option");
    require(renderer.stats().optionEvaluations==before+1,"layers sharing option 33 caused repeated evaluation");
    require(channel(72,72,1)>175&&channel(72,72,2)>0,"animation loops from its authored partial-loop point and interpolates RGB");
    std::cout<<"beatoraja gameplay: "<<renderer.stats().batchedSprites<<" sprites submitted through batches, one option evaluation for two layers\n";
}

// beatoraja blend 2 (ADD) on the game's opaque swap-chain target (D2D1_ALPHA_MODE_IGNORE): an opaque black
// hit-effect background must add nothing instead of covering what is below it (WMII bombs, turntable light).
void verifyBeatorajaAdditiveBlend(const std::filesystem::path& output,D3D_DRIVER_TYPE driver) {
    const auto path=output/"additive.json";
    save(output/"additive.png",Bytes{0,0,0,255, 0,0,128,255, 128,128,128,255},3,1);
    std::ofstream(path)<<R"({"type":0,"w":320,"h":180,
        "source":[{"id":0,"path":"additive.png"}],
        "image":[{"id":"black","src":0,"x":0,"w":1,"h":1},{"id":"red","src":0,"x":1,"w":1,"h":1},{"id":"gray","src":0,"x":2,"w":1,"h":1}],
        "timingvisualizer":[{"id":"timing","width":121}],
        "destination":[
            {"id":"gray","dst":[{"x":0,"y":0,"w":320,"h":180}]},
            {"id":"black","blend":2,"dst":[{"x":10,"y":10,"w":40,"h":40}]},
            {"id":"red","blend":2,"dst":[{"x":60,"y":10,"w":40,"h":40}]},
            {"id":"red","blend":2,"dst":[{"x":110,"y":10,"w":40,"h":40,"a":128}]},
            {"id":"black","dst":[{"x":160,"y":10,"w":40,"h":40}]},
            {"id":"black","blend":2,"dst":[{"x":210,"y":10,"w":60,"h":40}]},
            {"id":"gray","blend":4,"dst":[{"x":235,"y":10,"w":30,"h":40}]},
            {"id":"gray","dst":[{"x":400,"y":10,"w":20,"h":20}]},
            {"id":"timing","dst":[{"x":10,"y":100,"w":100,"h":50}]},
            {"id":"bga","dst":[{"x":240,"y":10,"w":20,"h":40}]}],
        "bga":{"id":"bga"}})";
    const auto loaded=beatoraja::convert(path);
    require(bool(loaded.loaded),"load additive fixture");
    for(const bool ignoreAlpha:{false,true}){
        Surface surface(320,180,driver,true);
        if(ignoreAlpha){
            ComPtr<ID2D1DeviceContext> context;hr(surface.target.As(&context));
            ComPtr<IDXGISurface> dxgi;hr(surface.texture.As(&dxgi));ComPtr<ID2D1Bitmap1> bitmap;
            hr(context->CreateBitmapFromDxgiSurface(dxgi.Get(),D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96),&bitmap));
            context->SetTarget(bitmap.Get());
        }
        SkinRenderer renderer;
        require(!renderer.prepare(loaded.loaded.package,ScreenKind::Play,surface.target.Get()),"prepare additive fixture");
        renderer.setBeatorajaTimerAges({-1,1.0,.01});
        SkinDataProvider provider;
        for(std::uint64_t revision=1;revision<=6;++revision){
            provider.beginFrame(ScreenKind::Play);
            auto judges=std::make_shared<BeatorajaRecentJudges>();
            judges->revision=revision;
            judges->offsets[0]=int(revision);
            provider.setBeatorajaRecentJudges(std::move(judges));
            provider.endFrame();
            require(!renderer.update(&provider.snapshot()),"update additive fixture");
        }
        const auto pixels=surface.render(renderer);
        const auto stats=renderer.stats();
        if(!ignoreAlpha)std::cout<<"beatoraja: "<<stats.bgaBandDraws<<" BGA-band submissions, "<<stats.culledSprites
            <<" culled layer, "<<stats.visualizerBitmaps<<" bitmap for 6 visualizer updates\n";
        require(stats.visualizerBitmaps==1,"visualizer reuses one bitmap for six updates");
        require(stats.culledSprites==1&&stats.bgaBandDraws==8,"skip offscreen image and unnecessary pre-BGA bands");
        require(stats.blendCopyPixels==480,"multiply copied pixels beyond the BGA bands");
        if(!ignoreAlpha)std::cout<<"Multiply backdrop: "<<stats.blendCopyPixels<<" copied pixels (2400 before clip intersection)\n";
        const auto at=[&](int x,int y,int c){return int(pixels[(std::size_t(y)*320+x)*4+c]);};
        const auto approx=[](int value,int expected){return std::abs(value-expected)<=3;};
        require(approx(at(237,150,0),64)&&approx(at(262,150,0),64),"multiply uses the existing backdrop on both sides of BGA");
        require(approx(at(30,150,0),128)&&approx(at(30,150,2),128),"additive opaque black leaves the backdrop unchanged");
        require(approx(at(80,150,2),255)&&approx(at(80,150,1),128),"additive red adds to the backdrop");
        require(approx(at(130,150,2),192)&&approx(at(130,150,1),128),"additive alpha scales the added colour");
        require(approx(at(180,150,2),0),"normal blend still covers the backdrop");
        // Layers before the BGA are cut around it; an additive layer crossing the BGA edge still adds outside it.
        require(approx(at(220,150,0),128)&&approx(at(265,150,0),128),"additive layer crossing the BGA cut stays additive");
        require(at(250,150,0)==0&&at(250,150,1)==0,"layers before the BGA leave the BGA rectangle empty");
    }
}

// The result's timing distribution is drawn from the host's data and stays empty without it (course result).
void verifyBeatorajaTimingDistribution(const std::filesystem::path& output,D3D_DRIVER_TYPE driver) {
    const auto path=output/"timing-distribution.json";
    std::ofstream(path)<<R"({"type":7,"w":320,"h":180,"timingdistributiongraph":[{"id":"timing","graphColor":"ff0000"}],
        "destination":[{"id":"timing","dst":[{"x":0,"y":0,"w":301,"h":100}]}]})";
    const auto loaded=beatoraja::convert(path,{},ScreenKind::Result);
    require(bool(loaded.loaded),"load timing distribution fixture");
    Surface surface(320,180,driver,true);
    SkinRenderer renderer;
    require(!renderer.prepare(loaded.loaded.package,ScreenKind::Result,surface.target.Get()),"prepare timing distribution fixture");
    SkinDataProvider provider;
    const auto red=[&](std::shared_ptr<const BeatorajaTimingDistribution> timing){
        provider.beginFrame(ScreenKind::Result);
        provider.setBeatorajaTimingDistribution(std::move(timing));
        provider.endFrame();
        require(!renderer.update(&provider.snapshot()),"update timing distribution fixture");
        const auto pixels=surface.render(renderer);
        return int(pixels[(std::size_t(170)*320+200)*4+2]);
    };
    auto timing=std::make_shared<BeatorajaTimingDistribution>();
    timing->revision=1;
    for(int i=45;i<=55;++i)timing->counts[static_cast<std::size_t>(BeatorajaTimingDistribution::center+i)]=9;
    require(red(timing)>200,"early presses draw bars right of the centre");
    require(red(nullptr)==0,"no timing data draws nothing");
}

// Full-screen art that slides in from off screen (Luxez-Flat option panels: x -1920 -> 0) is clipped by its
// own rectangle, which must move with the animation instead of staying off screen.
void verifyBeatorajaSlideIn(const std::filesystem::path& output,D3D_DRIVER_TYPE driver) {
    const auto path=output/"slide-in.json";
    save(output/"slide-in.png",Bytes{255,255,255,255},1,1);
    std::ofstream(path)<<R"({"type":0,"w":320,"h":180,
        "source":[{"id":0,"path":"slide-in.png"}],
        "image":[{"id":"panel","src":0,"w":1,"h":1}],
        "destination":[{"id":"panel","timer":41,"loop":300,"dst":[{"time":0,"x":-320,"y":0,"w":320,"h":180},{"time":300,"x":0}]}]})";
    const auto loaded=beatoraja::convert(path);
    require(bool(loaded.loaded),"load slide-in fixture");
    Surface surface(320,180,driver,true);
    SkinRenderer renderer;
    require(!renderer.prepare(loaded.loaded.package,ScreenKind::Play,surface.target.Get()),"prepare slide-in fixture");
    renderer.setBeatorajaTimerAges({-1,1.0,.01});
    require(!renderer.update(nullptr),"update slide-in fixture");
    const auto pixels=surface.render(renderer);
    require(pixels[(90*320+160)*4]==255&&pixels[(90*320+300)*4+1]==255,"slid-in full-screen art is drawn");
}

void verifyLuaCallbacks(const std::filesystem::path& output,D3D_DRIVER_TYPE driver) {
    const auto path=output/"callbacks.luaskin";
    save(output/"callback-pixel.png",Bytes{255,255,255,255},1,1);
    std::ofstream(path)<<R"(
        if not skin_config then return {type=0,w=320,h=180} end
        local state=require("main_state")
        local calls=0
        local function sharedText()
            calls=calls+1
            return string.rep("x",256)..calls
        end
        return {
            source={{id=0,path="callback-pixel.png"}},
            image={{id="lamp",src=0,w=1,h=1}},
            value={{id="score",value=function() return state.number(101)*2 end}},
            text={{id="callback-text",value=sharedText}},
            destination={
                {id="lamp",draw=function() return state.number(104)>0 end,
                 timer=function() return state.timer(41) end,dst={{x=5,y=150,w=25,h=25}}},
                {id="score",dst={{x=200,y=100,w=80,h=24}}},
                {id="callback-text",dst={{x=5,y=25,w=150,h=18}}},
                {id="callback-text",dst={{x=5,y=5,w=150,h=18}}}
            }
        }
    )";
    const auto loaded=beatoraja::convert(path);
    require(bool(loaded.loaded),"load executable render fixture");
    Surface surface(320,180,driver);
    SkinRenderer renderer;
    require(!renderer.prepare(loaded.loaded.package,ScreenKind::Play,surface.target.Get()),"prepare Lua renderer");
    SkinDataProvider data;
    const auto update=[&](std::int64_t combo,const BeatorajaTimerAges& ages) {
        data.beginFrame(ScreenKind::Play);
        data.set(BindingId::PlayCombo,combo);
        data.set(BindingId::PlayExScore,std::int64_t{12});
        data.endFrame();
        renderer.setBeatorajaTimerAges(ages);
        require(!renderer.update(&data.snapshot()),"update Lua renderer");
        return surface.render(renderer)[(10*320+10)*4];
    };
    require(update(0,{-1,.25,-1})==0,"Lua draw condition hides the lamp");
    require(update(1,{-1,-1,-1})==0,"Lua timer OFF hides the lamp");
    require(update(1,{-1,.25,-1})==255,"Lua condition and timer reveal the lamp");
    require(renderer.displayText("bj-1")=="24","Lua number callback updates rendered text");
    const std::string expected=std::string(256,'x')+"3";
    require(renderer.displayText("bj-2")==expected&&renderer.displayText("bj-3")==expected,
        "two text layers must share the same long Lua result once per frame");
    std::cout<<"Lua shared text: 3 evaluations across 6 layer updates\n";
}

// A signed digit set (12 symbols for plus, 12 for minus): the sign stands beside the number unless zeropadding fixes it.
void verifySignedDigits(const std::filesystem::path& output,D3D_DRIVER_TYPE driver) {
    // Digits white, the back zero blue, the sign red; 4x4 pixels a symbol.
    Bytes sheet;
    for(int y=0;y<8;++y)for(int x=0;x<48;++x){
        const int symbol=x/4;
        const Bytes pixel=symbol==11?Bytes{0,0,255,255}:symbol==10?Bytes{255,0,0,255}:Bytes{255,255,255,255};
        sheet.insert(sheet.end(),pixel.begin(),pixel.end());
    }
    save(output/"signed-digits.png",sheet,48,8);
    const auto path=output/"signed-digits.luaskin";
    std::ofstream(path)<<R"(
        if not skin_config then return {type=5,w=320,h=180} end
        local function number(id,padding,value)
            return {id=id,src=0,w=48,h=8,divx=12,divy=2,digit=7,align=2,zeropadding=padding,value=function() return value end}
        end
        return {
            source={{id=0,path="signed-digits.png"}},
            value={number("floating",nil,-669),number("zeros",1,-669),number("back",2,-669),number("full",nil,-1234567)},
            destination={
                {id="floating",dst={{x=0,y=140,w=10,h=20}}},
                {id="zeros",dst={{x=0,y=100,w=10,h=20}}},
                {id="back",dst={{x=0,y=60,w=10,h=20}}},
                {id="full",dst={{x=0,y=20,w=10,h=20}}}
            }
        }
    )";
    const auto loaded=beatoraja::convert(path,{},ScreenKind::Select);
    require(bool(loaded.loaded),"load signed digits fixture");
    Surface surface(320,180,driver);
    SkinRenderer renderer;
    require(!renderer.prepare(loaded.loaded.package,ScreenKind::Select,surface.target.Get()),"prepare signed digits renderer");
    SkinDataProvider data;data.beginFrame(ScreenKind::Select);data.endFrame();
    require(!renderer.update(&data.snapshot()),"update signed digits renderer");
    const auto pixels=surface.render(renderer);
    // '.' nothing, '-' sign, 'b' back zero, '0' digit: the cells from x on, 10 px each.
    const auto cells=[&](int x,int y) {
        std::string out;
        for(int i=0;i<8;++i){
            const auto* p=&pixels[std::size_t((y*320+x+i*10+5)*4)];
            out+=p[0]>127&&p[2]>127?'0':p[0]>127?'b':p[2]>127?'-':'.';
        }
        return out;
    };
    require(cells(15,30)=="-000....","a signed number keeps its sign beside the digits, centred without filler");
    require(cells(0,70)=="-000000.","zeropadding 1 fixes the sign in the first cell and fills with zeros");
    require(cells(0,110)=="-bbb000.","zeropadding 2 fixes the sign in the first cell and fills with the back zero");
    require(cells(0,150)=="0000000.","a number that fills every cell has no sign");
}

// Luxez-Flat's SCORE window: a draw condition compares a global that only a hidden number's value function sets.
void verifyLuaHiddenNumbers(const std::filesystem::path& output,D3D_DRIVER_TYPE driver) {
    const auto path=output/"hidden-number.luaskin";
    save(output/"callback-pixel.png",Bytes{255,255,255,255},1,1);
    std::ofstream(path)<<R"(
        if not skin_config then return {type=5,w=320,h=180} end
        return {
            source={{id=0,path="callback-pixel.png"}},
            image={{id="lamp",src=0,w=1,h=1}},
            value={{id="rate",value=function() hiddenRate=1; return 1 end}},
            destination={
                {id="lamp",draw=function() return hiddenRate>=0.5 end,dst={{x=5,y=150,w=25,h=25}}},
                {id="rate",draw=function() return false end,dst={{x=200,y=100,w=80,h=24}}}
            }
        }
    )";
    const auto loaded=beatoraja::convert(path,{},ScreenKind::Select);
    require(bool(loaded.loaded),"load hidden number fixture");
    Surface surface(320,180,driver);
    SkinRenderer renderer;
    require(!renderer.prepare(loaded.loaded.package,ScreenKind::Select,surface.target.Get()),"prepare hidden number renderer");
    SkinDataProvider data;
    const auto update=[&] {
        data.beginFrame(ScreenKind::Select);data.endFrame();
        require(!renderer.update(&data.snapshot()),"update hidden number renderer");
        return surface.render(renderer)[(10*320+10)*4];
    };
    require(update()==0,"a draw condition that fails hides its layer");
    require(update()==255,"a hidden number still runs, and the failed condition runs again");
}

void verifyOverlayPassCache(const std::filesystem::path& output,D3D_DRIVER_TYPE driver) {
    const auto path=output/"overlay-passes.json";
    std::ofstream(path)<<R"({
        "type":0,"w":320,"h":180,
        "text":[{"id":"background","constantText":"PLAIN"}],
        "value":[{"id":"score","ref":101,"digit":3}],
        "note":{"id":"notes","dst":[
            {"x":0,"y":20,"w":10,"h":120},{"x":10,"y":20,"w":10,"h":120},
            {"x":20,"y":20,"w":10,"h":120},{"x":30,"y":20,"w":10,"h":120},
            {"x":40,"y":20,"w":10,"h":120},{"x":50,"y":20,"w":10,"h":120},
            {"x":60,"y":20,"w":10,"h":120},{"x":70,"y":20,"w":10,"h":120}]},
        "destination":[
            {"id":"background","dst":[{"x":20,"y":120,"w":100,"h":24}]},
            {"id":"notes"},
            {"id":"score","dst":[{"x":140,"y":120,"w":100,"h":24}]}]
    })";
    SkinApplication application;
    require(!application.load(path,320,180)&&application.playfieldPackage(),"imported playfield failed to load");
    struct Destination {
        HDC dc=CreateCompatibleDC(nullptr);
        HBITMAP bitmap=CreateBitmap(320,180,1,32,nullptr);
        HGDIOBJ previous=SelectObject(dc,bitmap);
        ~Destination(){SelectObject(dc,previous);DeleteObject(bitmap);DeleteDC(dc);}
    } destination;
    SkinDataProvider data;
    const auto update=[&](std::int64_t score) {
        data.beginFrame(ScreenKind::Play);data.set(BindingId::PlayExScore,score);data.endFrame();
    };
    const auto draw=[&](SkinDrawPass pass) {
        require(application.drawDc(destination.dc,320,180,data.snapshot(),pass),"draw to overlay DC failed");
    };
    update(1);
    draw(SkinDrawPass::BeforeNotes);draw(SkinDrawPass::AfterNotes);
    const auto cached=application.readbacks();
    require(cached==2,"both overlay passes must populate their own cache");
    draw(SkinDrawPass::BeforeNotes);draw(SkinDrawPass::AfterNotes);
    require(application.readbacks()==cached,"alternating passes invalidated cached overlays");
    update(2);
    draw(SkinDrawPass::BeforeNotes);draw(SkinDrawPass::AfterNotes);
    require(application.readbacks()==cached+1,"changing the foreground score must keep the background cached");
    Surface gpu(320,180,driver);
    require(application.prepareGpu(gpu.target.Get(),data.snapshot()),"direct GPU skin prepare failed");
    gpu.target->BeginDraw();
    const bool drawn=application.drawGpuAll(320,180);
    hr(gpu.target->EndDraw());
    require(drawn&&application.readbacks()==cached+1,"direct GPU draw used overlay readback");

    const auto lua=output/"split-overlay-frame.luaskin";
    save(output/"split-overlay-frame.png",Bytes{0,0,255,255,255,0,0,255},2,1);
    std::ofstream(lua)<<R"(
        if not skin_config then return {type=0,w=320,h=180} end
        local calls=0
        local function oddFrame() calls=calls+1; return calls%2==1 end
        return {
            source={{id=0,path="split-overlay-frame.png"}},
            image={{id="red",src=0,x=0,y=0,w=1,h=1},{id="blue",src=0,x=1,y=0,w=1,h=1}},
            note={id="notes",dst={
                {x=0,y=20,w=10,h=120},{x=10,y=20,w=10,h=120},
                {x=20,y=20,w=10,h=120},{x=30,y=20,w=10,h=120},
                {x=40,y=20,w=10,h=120},{x=50,y=20,w=10,h=120},
                {x=60,y=20,w=10,h=120},{x=70,y=20,w=10,h=120}}},
            destination={
                {id="red",draw=oddFrame,dst={{x=100,y=120,w=30,h=30}}},
                {id="notes"},
                {id="blue",draw=oddFrame,dst={{x=115,y=120,w=30,h=30}}}}
        }
    )";
    require(!application.load(lua,320,180)&&application.playfieldPackage(),"Lua split overlay failed to load");
    constexpr int frames=12;
    for(int frame=0;frame<frames;++frame){
        PatBlt(destination.dc,0,0,320,180,BLACKNESS);
        draw(SkinDrawPass::BeforeNotes);
        SetPixel(destination.dc,106,40,RGB(0,255,0));
        SetPixel(destination.dc,121,40,RGB(0,255,0));
        require(application.drawPreparedPlayDc(destination.dc,320,180),"prepared foreground did not draw");
        GdiFlush();
        const bool visible=frame%2==0;
        require(GetPixel(destination.dc,104,40)==(visible?RGB(255,0,0):RGB(0,0,0))&&
            GetPixel(destination.dc,106,40)==RGB(0,255,0)&&
            GetPixel(destination.dc,121,40)==(visible?RGB(0,0,255):RGB(0,255,0)),
            "split overlay did not share one Lua update or changed note stacking");
    }
    std::cout<<"GDI split gameplay: "<<frames<<" Lua frame callbacks across "<<2*frames<<" overlay passes\n";

    const auto hidden=output/"hidden-overlay-animation.luaskin";
    std::ofstream(hidden)<<R"(
        if not skin_config then return {type=0,w=320,h=180} end
        local calls=0
        return {
            source={{id=0,path="split-overlay-frame.png"}},
            image={{id="red",src=0,x=0,y=0,w=1,h=1},{id="blue",src=0,x=1,y=0,w=1,h=1}},
            destination={
                {id="red",op={33},loop=-1,dst={{x=100,y=120,w=30,h=30},{time=100000}}},
                {id="blue",draw=function() calls=calls+1; return calls==14 end,
                    dst={{x=150,y=120,w=30,h=30}}}}
        }
    )";
    require(!application.load(hidden,320,180),"hidden animation overlay failed to load");
    const auto render=[&](int frame,bool visible){
        BeatorajaPlayState state;state.autoplay=visible?1:0;state.gauge=frame;
        data.beginFrame(ScreenKind::Play);data.setBeatorajaPlay(state);data.endFrame();
        PatBlt(destination.dc,0,0,320,180,BLACKNESS);
        draw(SkinDrawPass::All);
        GdiFlush();
        require(GetPixel(destination.dc,110,40)==(visible?RGB(255,0,0):RGB(0,0,0))&&
            GetPixel(destination.dc,160,40)==(visible?RGB(0,0,255):RGB(0,0,0)),
            "hidden overlay suppressed state updates or retained stale pixels");
    };
    render(0,false);
    const auto first=application.readbacks();
    for(int frame=1;frame<=12;++frame)render(frame,false);
    const auto hiddenReads=application.readbacks()-first;
    require(first==1&&hiddenReads==0,"hidden animations invalidated the cached overlay");
    render(13,true);
    render(14,false);
    require(application.readbacks()==first+2,"visibility transitions did not invalidate the cached overlay");
    std::cout<<"Hidden GDI animations: 12 frames, "<<hiddenReads<<" additional synchronous readbacks\n";
}

void verifyHiddenMovieUploads(const std::filesystem::path& output,D3D_DRIVER_TYPE driver) {
    const auto file=output/"hidden-movie.json";
    const auto video=std::filesystem::path(__FILE__).parent_path()/"fixtures"/"lr2-movie-red-blue.mpg";
    std::filesystem::copy_file(video,output/"hidden-movie.mpg",std::filesystem::copy_options::overwrite_existing);
    std::ofstream(file)<<R"({"type":0,"w":320,"h":180,
        "source":[{"id":0,"path":"hidden-movie.mpg"}],"image":[{"id":"movie","src":0}],
        "destination":[{"id":"movie","op":[33],"dst":[{"x":0,"y":0,"w":160,"h":160}]}]})";
    auto skin=beatoraja::convert(file);
    require(bool(skin.loaded),"hidden beatoraja movie conversion failed");
    Surface surface(320,180,driver);
    SkinRenderer renderer;
    require(!renderer.prepare(skin.loaded.package,ScreenKind::Play,surface.target.Get()),"hidden beatoraja movie preparation failed");
    SkinDataProvider data;
    const auto update=[&](bool visible){
        BeatorajaPlayState state;state.autoplay=visible?1:0;
        data.beginFrame(ScreenKind::Play);data.setBeatorajaPlay(state);data.endFrame();
        require(!renderer.update(&data.snapshot()),"beatoraja movie update failed");
    };
    for(int attempt=0;attempt<12;++attempt){update(false);Sleep(5);}
    require(renderer.stats().movieUploads==0,"hidden beatoraja movie uploaded frames");
    for(int attempt=0;!renderer.stats().movieUploads&&attempt<100;++attempt){update(true);Sleep(5);}
    require(renderer.stats().movieUploads>0,"beatoraja movie did not upload after reveal");
    std::cout<<"beatoraja movie: 0 uploads across 12 hidden frames\n";
}

void verify(Surface& surface,const Bytes& pixels) {
    const double scale=std::min(surface.width/320.0,surface.height/180.0);
    const double ox=(surface.width-320*scale)/2,oy=(surface.height-180*scale)/2;
    const auto color=[&](double x,double y,int r,int g,int b) {
        const auto px=unsigned(ox+x*scale),py=unsigned(oy+y*scale);const auto i=(std::size_t(py)*surface.width+px)*4;
        const bool ok=std::abs(int(pixels[i])-b)<=2&&std::abs(int(pixels[i+1])-g)<=2&&std::abs(int(pixels[i+2])-r)<=2;
        if(!ok)std::cerr<<surface.width<<"x"<<surface.height<<" at "<<x<<","<<y<<": RGB "<<int(pixels[i+2])<<","<<int(pixels[i+1])<<","<<int(pixels[i])<<" expected "<<r<<","<<g<<","<<b<<"\n";
        require(ok,"rendered pixel mismatch");
    };
    color(50,50,255,128,128);color(30,30,255,0,0);color(70,70,0,255,0);color(90,90,0,0,255);
    color(190,30,128,128,128);color(230,90,0,0,255);color(205,110,0,0,0);
    color(30,150,0,0,255);color(115,150,255,255,0);color(105,150,0,0,0);
    color(270,30,0,0,255);color(270,70,128,128,128);color(5,5,0,0,0);
    require(pixels[0]==0&&pixels[1]==0&&pixels[2]==0,"contain margin not preserved");
}
}
// A beatoraja play skin at 1920x1080 mid-play (7KEY, NORMAL gauge, some judgements), written to a PNG.
// failedMs >= 0: the gauge failed that long before the capture (timer 3, the fail shutters).
void renderBeatorajaPlay(const std::filesystem::path& skin,const std::filesystem::path& png,int failedMs=-1) {
    SkinApplication application;
    if(const auto error=application.load(skin,1920,1080)){std::cerr<<error->message<<"\n";require(false,"beatoraja skin load failed");}
    application.enterScreen(ScreenKind::Play);
    for(const int timer:{40,41})application.setBeatorajaTimer(timer,true);
    SkinDataProvider data;
    const auto frame=[&]{
        data.beginFrame(ScreenKind::Play);
        data.set(BindingId::PlayExScore,std::int64_t(54));data.set(BindingId::PlayBeatorajaPoint,std::int64_t(12071));
        data.set(BindingId::PlayCombo,std::int64_t(12));data.set(BindingId::PlayMaxCombo,std::int64_t(37));
        data.set(BindingId::PlayCurrentBpm,std::int64_t(262));data.set(BindingId::PlayMinBpm,std::int64_t(262));data.set(BindingId::PlayMaxBpm,std::int64_t(262));
        data.set(BindingId::PlayBeatorajaGauge,std::int64_t(2));
        data.set(BindingId::ResultPerfect,std::int64_t(15));data.set(BindingId::ResultGreat,std::int64_t(24));data.set(BindingId::ResultGood,std::int64_t(10));
        data.set(BindingId::ResultBad,std::int64_t(7));data.set(BindingId::ResultPoor,std::int64_t(255));data.set(BindingId::ResultTotalNotes,std::int64_t(1000));
        data.set(BindingId::PlayElapsedMinute,std::int64_t(0));data.set(BindingId::PlayElapsedSecond,std::int64_t(30));
        data.set(BindingId::PlayRemainMinute,std::int64_t(0));data.set(BindingId::PlayRemainSecond,std::int64_t(56));
        BeatorajaPlayState state;
        state.keyMode=0;state.difficulty=1;state.gaugeType=2;state.gauge=2;state.border=80;state.loaded=true;state.judgeRank=2;
        data.setBeatorajaPlay(state);
        data.setBeatorajaRate(BeatorajaRate::MusicProgress,.3);data.setBeatorajaRate(BeatorajaRate::LoadProgress,1);
        data.endFrame();
    };
    Surface gpu(1920,1080,D3D_DRIVER_TYPE_WARP,true);
    if(failedMs>=0)std::cout<<"close: "<<application.beatorajaEndingMilliseconds(true)<<" ms, fadeout: "<<application.beatorajaEndingMilliseconds(false)<<" ms\n";
    for(int step=0;step<60;++step){ // let entry animations settle (about 6 s of skin time)
        if(failedMs>=0&&step==60-failedMs/100)application.setBeatorajaTimer(3,true);
        frame();
        require(application.prepareGpu(gpu.target.Get(),data.snapshot()),"beatoraja prepare failed");
        Sleep(100);
    }
    gpu.target->BeginDraw();gpu.target->Clear(D2D1::ColorF(0,0,0,1));
    require(application.drawGpuAll(1920,1080),"beatoraja draw failed");
    hr(gpu.target->EndDraw());
    gpu.context->CopyResource(gpu.staging.Get(),gpu.texture.Get());
    D3D11_MAPPED_SUBRESOURCE m{};hr(gpu.context->Map(gpu.staging.Get(),0,D3D11_MAP_READ,0,&m));
    Bytes pixels(std::size_t(1920)*1080*4);
    for(unsigned y=0;y<1080;++y)std::copy_n(static_cast<const BYTE*>(m.pData)+std::size_t(y)*m.RowPitch,1920*4,pixels.data()+std::size_t(y)*1920*4);
    gpu.context->Unmap(gpu.staging.Get(),0);
    for(std::size_t i=3;i<pixels.size();i+=4)pixels[i]=255;
    save(png,pixels,1920,1080);
}
// A beatoraja select skin (type 5) with sample song bars around the cursor.
void renderBeatorajaSelect(const std::filesystem::path& skin,const std::filesystem::path& png,bool modernChicMenu=false) {
    SkinApplication application;
    if(const auto error=application.load(skin,1920,1080,ScreenKind::Select)){std::cerr<<error->path<<": "<<error->message<<"\n";require(false,"beatoraja select load failed");}
    for(const auto& warning:application.warnings())std::wcerr<<warning<<L"\n";
    application.enterScreen(ScreenKind::Select);
    application.setBeatorajaTimer(1,true);
    application.setBeatorajaTimer(11,true);
    auto list=std::make_shared<BeatorajaSelectList>();
    const char* titles[]={"Folder: Insane","Folder: Normal","Clear Blue Sky","Night Drive [ANOTHER]","Starlight","Gravity Well","Echo Chamber",
        "Moonlit Path","Selected Song [HYPER]","Rainfall","Tachyon","Paper Plane","Missing Song","Polaris","Vortex","Last Light","Ending"};
    for(int slot=0;slot<17;++slot){
        BeatorajaSelectBar bar;
        bar.row=slot;
        bar.title=titles[slot];
        bar.type=slot<2?1:slot==12?4:0;
        bar.text=slot<2?4:slot==12?8:slot==5?3:2;
        bar.difficulty=1+slot%5;bar.level=3+slot;bar.lamp=slot<2||slot==12?-1:slot%11;
        bar.labels=slot==3?1:slot==6?6:0;
        list->bars.push_back(bar);
    }
    SkinDataProvider data;
    const auto frame=[&]{
        data.beginFrame(ScreenKind::Select);
        data.setWide(BindingId::SongTitle,L"Selected Song");data.setWide(BindingId::SongArtist,L"Sample Artist");data.setWide(BindingId::SongGenre,L"TECHNO");
        data.setBeatorajaSelectText(30,L"Selected");
        data.setBeatorajaSelectNumber(71,1360);
        data.setBeatorajaSelectNumber(72,1600);
        data.setBeatorajaSelectNumber(74,800);
        data.setBeatorajaSelectNumber(90,175);
        data.setBeatorajaSelectNumber(91,175);
        data.setBeatorajaSelectNumber(92,175);
        data.setBeatorajaRate(BeatorajaRate::SelectPosition,.5);
        data.setBeatorajaRate(BeatorajaRate::SelectExScore,.85);
        data.setBeatorajaSelect(list);
        BeatorajaPlayState state;state.keyMode=0;state.difficulty=3;state.selectBar=0;state.selectLamp=5;state.playRank=2;state.hasBga=true;
        state.selectPlayable=true;
        data.setBeatorajaPlay(state);
        data.endFrame();
    };
    Surface gpu(1920,1080,D3D_DRIVER_TYPE_WARP,true);
    for(int step=0;step<40;++step){frame();require(application.prepareGpu(gpu.target.Get(),data.snapshot()),"select prepare failed");Sleep(100);}
    const auto draw=[&]{
        require(application.prepareGpu(gpu.target.Get(),data.snapshot()),"select prepare failed");
        gpu.target->BeginDraw();gpu.target->Clear(D2D1::ColorF(0,0,0,1));
        require(application.drawGpuAll(1920,1080),"select draw failed");
        hr(gpu.target->EndDraw());
    };
    draw();
    if(modernChicMenu){
        // ModernChic 4.4 places four 62-pixel menu buttons at x=2, 80 pixels apart.
        for(const float y:{339.f,419.f,499.f,579.f}){
            const auto closed=application.beatorajaSelectControlAt(32,y);
            require(closed&&closed->action>0,"ModernChic side menu button did not accept a click");
            application.activateBeatorajaSelect(closed->action,1,data.snapshot());
            draw();
            const auto open=application.beatorajaSelectControlAt(32,y);
            require(open&&open->action>0&&open->action!=closed->action,"ModernChic side menu did not open");
            if(y==499.f){
                Sleep(210);
                draw();
                const auto volume=application.beatorajaSelectControlAt(500,445);
                require(volume&&volume->slider==17,"ModernChic master volume slider did not accept input");
            }
            application.activateBeatorajaSelect(open->action,1,data.snapshot());
            draw();
            const auto restored=application.beatorajaSelectControlAt(32,y);
            require(restored&&restored->action==closed->action,"ModernChic side menu did not close");
        }
        Sleep(210);
        draw();
    }
    gpu.context->CopyResource(gpu.staging.Get(),gpu.texture.Get());
    D3D11_MAPPED_SUBRESOURCE m{};hr(gpu.context->Map(gpu.staging.Get(),0,D3D11_MAP_READ,0,&m));
    Bytes pixels(std::size_t(1920)*1080*4);
    for(unsigned y=0;y<1080;++y)std::copy_n(static_cast<const BYTE*>(m.pData)+std::size_t(y)*m.RowPitch,1920*4,pixels.data()+std::size_t(y)*1920*4);
    gpu.context->Unmap(gpu.staging.Get(),0);
    for(std::size_t i=3;i<pixels.size();i+=4)pixels[i]=255;
    save(png,pixels,1920,1080);
}
// Replay a fixed scroll through a large catalog against an actual beatoraja skin,
// on an off-screen hardware target with no desktop capture or presentation queue.
// deferred runs as the select screen does: font pages on the worker, one frame every 1/120 s. It then
// releases the GPU resources as a play does and counts the texts the first frame after that can draw.
void profileBeatorajaScroll(const std::filesystem::path& skin, bool fullCatalog, bool deferred) {
    using Clock = std::chrono::steady_clock;
    constexpr int width = 1920, height = 1080, rows = 1536, framesPerRow = 4;
    SkinApplication application;
    if (const auto error = application.load(skin, width, height, ScreenKind::Select))
        throw std::runtime_error(error->path + ": " + error->message);
    const auto [slots, center] = application.beatorajaSongBars();
    require(slots > 0 && center >= 0 && center < slots, "select skin has no song bars");
    std::vector<const BitmapFont*> titleFonts;
    for (const auto& element : application.screenLayout(ScreenKind::Select)->elements) {
        const auto* bar = element.beatoraja.get();
        if (!bar || bar->barPart != BeatorajaLayer::BarPart::Text || bar->barSlot < 0 || !bar->bitmapFont) continue;
        const auto* font = bar->bitmapFont.get();
        if (std::find(titleFonts.begin(), titleFonts.end(), font) == titleFonts.end()) titleFonts.push_back(font);
    }
    std::vector<wchar_t> cjk;
    if (!titleFonts.empty()) {
        for (const auto [first, last] : {std::pair{0x3040, 0x3100}, std::pair{0x4e00, 0xa000},
                 std::pair{0xac00, 0xd7a4}}) {
            for (int code = first; code < last; ++code)
                if (std::all_of(titleFonts.begin(), titleFonts.end(), [code](const auto* font) { return font->glyph(code); }))
                    cjk.push_back(static_cast<wchar_t>(code));
        }
    }
    if (!fullCatalog && cjk.size() > 512) {
        std::vector<wchar_t> sampled;
        for (std::size_t i = 0; i < 512; ++i) sampled.push_back(cjk[i * cjk.size() / 512]);
        cjk = std::move(sampled);
    }
    std::vector<std::string> titles;
    for (int row = 0; row < rows; ++row) {
        auto wide = L"Library chart " + std::to_wstring(row) + L" ";
        for (int letter = 0; letter < 5 && !cjk.empty(); ++letter)
            wide += cjk[(row * 5 + letter) * 17 % cjk.size()];
        wide += L" [ANOTHER]";
        const int length = static_cast<int>(wide.size());
        const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), length, nullptr, 0, nullptr, nullptr);
        require(bytes > 0, "unable to encode chart title");
        auto& title = titles.emplace_back(bytes, '\0');
        require(WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), length, title.data(), bytes, nullptr, nullptr)
            == bytes, "unable to encode chart title");
    }
    Surface gpu(width, height, D3D_DRIVER_TYPE_HARDWARE, true);
    application.enterScreen(ScreenKind::Select);
    application.setBeatorajaTimer(1, true);
    application.setBeatorajaTimer(11, true);
    application.setAnimationPaused(true);

    SkinDataProvider data;
    std::vector<double> updateTimes, frameTimes;
    auto nextFrame = Clock::now();
    const auto render = [&](int count, bool measure) {
        for (int row = 0; row < count; ++row) {
            auto list = std::make_shared<BeatorajaSelectList>();
            for (int slot = 0; slot < slots; ++slot) {
                auto& bar = list->bars.emplace_back();
                bar.row = (row + slot - center + rows) % rows;
                bar.title = titles[bar.row];
                bar.type = 0; bar.text = 2; bar.difficulty = 1 + bar.row % 5;
                bar.level = 1 + bar.row % 24; bar.lamp = bar.row % 11;
            }
            for (int frame = 0; frame < framesPerRow; ++frame) {
                data.beginFrame(ScreenKind::Select);
                data.set(BindingId::SongFullTitle, list->bars[center].title);
                data.setBeatorajaSelect(list, 1.f - float(frame + 1) / framesPerRow);
                data.setBeatorajaRate(BeatorajaRate::SelectPosition, double(row) / rows);
                BeatorajaPlayState state;
                state.keyMode = 0; state.selectBar = 0; state.selectPlayable = true;
                state.selectLamp = list->bars[center].lamp;
                data.setBeatorajaPlay(state);
                data.endFrame();
                if (deferred) {
                    application.deferFontPages();
                    nextFrame = std::max(nextFrame + std::chrono::microseconds(8333), Clock::now());
                    std::this_thread::sleep_until(nextFrame);
                }
                const auto start = Clock::now();
                if (!application.prepareGpu(gpu.target.Get(), data.snapshot())) {
                    const auto& error = application.error();
                    throw std::runtime_error("scroll skin update failed at row " + std::to_string(row) +
                        (error ? " (" + error->path + ": " + error->message + ")" : ""));
                }
                const auto updated = Clock::now();
                gpu.target->BeginDraw();
                gpu.target->Clear(D2D1::ColorF(0, 0, 0, 1));
                require(application.drawGpuAll(width, height), "scroll skin draw failed");
                hr(gpu.target->EndDraw());
                if (measure) {
                    updateTimes.push_back(std::chrono::duration<double, std::milli>(updated - start).count());
                    frameTimes.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
                }
            }
        }
    };
    render(1, false);
    const auto entryLayouts = application.gpuStats().textLayouts;
    render(11, false);
    const auto prior = application.gpuStats();
    render(deferred ? 400 : rows, true);
    const auto current = application.gpuStats();
    const auto printTimes = [](const char* stage, std::vector<double>& times) {
        std::sort(times.begin(), times.end());
        const auto quantile = [&](double q) { return times[static_cast<size_t>(std::ceil(q * times.size())) - 1]; };
        std::cout << stage << ',' << times.size() << ',' << quantile(.50) << ',' << quantile(.99)
                  << ',' << quantile(.999) << ',' << times.back() << '\n';
    };
    std::cout << "stage,frames,p50_ms,p99_ms,p999_ms,max_ms\n";
    printTimes("skin_update", updateTimes);
    printTimes("skin_update_and_submit", frameTimes);
    std::cout << "text_layouts," << current.textLayouts - prior.textLayouts
              << "\ntext_uploads," << current.textUploads - prior.textUploads
              << "\nshared_cjk_glyphs," << cjk.size() << '\n';
    if (deferred) {
        application.releaseGpu();
        render(1, false);
        std::cout << "texts_after_first_entry," << entryLayouts
                  << "\ntexts_after_reentry," << application.gpuStats().textLayouts << '\n';
    }
}

// Beatoraja decide skin (type 6) as the host shows it: song texts, a stage image in the title box, then
// the fade-out (timer 2) started fadeMs into the scene when fadeMs >= 0.
void renderBeatorajaDecide(const std::filesystem::path& skin,const std::filesystem::path& png,int fadeMs) {
    SkinApplication application;
    beatoraja::setLoadDifficulty(4);
    const auto loadError=application.load(skin,1920,1080,ScreenKind::SongIntro);
    beatoraja::setLoadDifficulty(-1);
    if(const auto& error=loadError){std::cerr<<error->path<<": "<<error->message<<"\n";require(false,"beatoraja decide load failed");}
    for(const auto& warning:application.warnings())std::wcerr<<warning<<L"\n";
    const auto times=application.beatorajaSceneTimes(ScreenKind::SongIntro);
    std::cout<<"scene "<<times.scene<<" input "<<times.input<<" fadeout "<<times.fadeout<<"\n";
    application.enterScreen(ScreenKind::SongIntro);
    std::vector<std::uint32_t> stage(64*48);
    for(unsigned y=0;y<48;++y)for(unsigned x=0;x<64;++x)stage[y*64+x]=0xff000000u|((x*4)<<16)|((y*5)<<8)|0x80u;
    application.updateBox("title",stage.data(),64,48,ScreenKind::SongIntro);
    SkinDataProvider data;
    data.beginFrame(ScreenKind::SongIntro);
    data.setWide(BindingId::SongTitle,L"Selected Song");data.setWide(BindingId::SongSubtitle,L"[ANOTHER]");
    data.setWide(BindingId::SongFullTitle,L"Selected Song [ANOTHER]");
    data.setWide(BindingId::SongArtist,L"Sample Artist");data.setWide(BindingId::SongGenre,L"TECHNO");
    data.endFrame();
    Surface gpu(1920,1080,D3D_DRIVER_TYPE_WARP,true);
    for(int step=0;step<12;++step){
        if(fadeMs>=0&&step*100>=fadeMs)application.setBeatorajaTimer(2,true);
        require(application.prepareGpu(gpu.target.Get(),data.snapshot()),"decide prepare failed");Sleep(100);
    }
    gpu.target->BeginDraw();gpu.target->Clear(D2D1::ColorF(0,0,0,1));
    require(application.drawGpuAll(1920,1080),"decide draw failed");
    hr(gpu.target->EndDraw());
    gpu.context->CopyResource(gpu.staging.Get(),gpu.texture.Get());
    D3D11_MAPPED_SUBRESOURCE m{};hr(gpu.context->Map(gpu.staging.Get(),0,D3D11_MAP_READ,0,&m));
    Bytes pixels(std::size_t(1920)*1080*4);
    for(unsigned y=0;y<1080;++y)std::copy_n(static_cast<const BYTE*>(m.pData)+std::size_t(y)*m.RowPitch,1920*4,pixels.data()+std::size_t(y)*1920*4);
    gpu.context->Unmap(gpu.staging.Get(),0);
    for(std::size_t i=3;i<pixels.size();i+=4)pixels[i]=255;
    save(png,pixels,1920,1080);
}
void verifyLazyDcSurface(const std::filesystem::path& output,D3D_DRIVER_TYPE driver) {
    for(const auto screen:{ScreenKind::Select,ScreenKind::SongIntro}){
        const auto path=output/(std::string(screenName(screen))+"-lazy-dc.json");
        std::ofstream(path)<<"{\"type\":"<<(screen==ScreenKind::Select?5:6)<<R"(,"w":320,"h":180,
            "destination":[{"id":"-100","dst":[{"x":20,"y":80,"w":100,"h":80}]}]})";
        SkinApplication app;
        require(!app.load(path,320,180,screen)&&app.hasBox("title",screen),"artwork box is known before creating any renderer");
        app.enterScreen(screen);
        const std::uint32_t blue=0xff0000ff;
        app.updateBox("title",&blue,1,1,screen);
        SkinDataProvider data;
        data.beginFrame(screen);data.endFrame();
        Surface gpu(320,180,driver,true);
        require(app.prepareGpu(gpu.target.Get(),data.snapshot()),"prepare GPU-only screen");
        gpu.target->BeginDraw();gpu.target->Clear(D2D1::ColorF(0,0,0,1));
        require(app.drawGpuAll(320,180),"draw GPU-only screen");
        hr(gpu.target->EndDraw());
        require(!app.hasDcSurface()&&app.readbacks()==0,"GPU path allocated the fallback surface");
        struct Destination {
            HDC dc=CreateCompatibleDC(nullptr);
            HBITMAP bitmap=CreateBitmap(320,180,1,32,nullptr);
            HGDIOBJ previous=SelectObject(dc,bitmap);
            ~Destination(){SelectObject(dc,previous);DeleteObject(bitmap);DeleteDC(dc);}
        } destination;
        PatBlt(destination.dc,0,0,320,180,BLACKNESS);
        require(app.drawDc(destination.dc,320,180,data.snapshot())&&app.hasDcSurface()&&app.readbacks()==1,
            "first fallback draw must create the offscreen surface");
        require(GetPixel(destination.dc,70,70)==RGB(0,0,255),"fallback retained the uploaded artwork");
    }
    std::cout<<"Select/SongIntro: 0 fallback surfaces on GPU, 1 per screen after a GDI draw\n";
}
int wmain(int argc,wchar_t** argv) {
    try {
        if ((argc == 3 || argc == 4) && std::wstring_view(argv[1]) == L"--beatoraja-scroll") {
            const std::wstring_view option = argc == 4 ? argv[3] : L"";
            require(argc == 3 || option == L"--full-catalog" || option == L"--deferred", "Unknown scroll test option");
            hr(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
            struct Apartment { ~Apartment() { CoUninitialize(); } } apartment;
            profileBeatorajaScroll(argv[2], option == L"--full-catalog", option == L"--deferred");
            return 0;
        }
        if((argc==4||argc==5)&&std::wstring_view(argv[1])==L"--beatoraja-decide"){
            hr(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
            renderBeatorajaDecide(argv[2],argv[3],argc==5?std::stoi(argv[4]):-1);
            std::wcout<<L"rendered: "<<argv[3]<<L"\n";
            CoUninitialize();
            return 0;
        }
        if((argc==4||argc==5)&&std::wstring_view(argv[1])==L"--beatoraja-select"){
            hr(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
            require(argc==4||std::wstring_view(argv[4])==L"--modern-chic-menu","Unknown select test option");
            renderBeatorajaSelect(argv[2],argv[3],argc==5);
            std::wcout<<L"rendered: "<<argv[3]<<L"\n";
            CoUninitialize();
            return 0;
        }
        if((argc==4||argc==5)&&std::wstring_view(argv[1])==L"--beatoraja-play"){
            hr(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
            renderBeatorajaPlay(argv[2],argv[3],argc==5?std::stoi(argv[4]):-1);
            std::wcout<<L"rendered: "<<argv[3]<<L"\n";
            CoUninitialize();
            return 0;
        }
        if(argc<3)throw std::runtime_error("Usage: SoluthmSkinRenderTests package.semaskin output-directory [--hardware]");
        hr(CoInitializeEx(nullptr,COINIT_MULTITHREADED));
        struct Apartment {~Apartment(){CoUninitialize();}} apartment;
        const auto output=std::filesystem::path(argv[2]);std::filesystem::create_directories(output);
        auto loaded=SkinLoader{}.load(argv[1]);require(bool(loaded),"render fixture load failed");
        const auto authored=loaded.package;
        {   // The layer fixture checks contain geometry: pin every element to the centre anchor.
            auto centered=std::make_shared<SkinPackage>(*loaded.package);
            for(auto& [kind,screen]:centered->screens){(void)kind;for(auto& e:screen.elements){e.extensions.type=bms::JsonValue::Type::Object;auto& a=e.extensions.object[L"anchor"];a.type=bms::JsonValue::Type::String;a.string=L"center";}}
            loaded.package=std::move(centered);
        }
        bool hardware=false,preview=false;
        for(int i=3;i<argc;++i) {
            const std::wstring option=argv[i];
            if(option==L"--hardware")hardware=true;
            else if(option==L"--preview")preview=true;
            else throw std::runtime_error("Unknown option");
        }
        const auto driver=hardware?D3D_DRIVER_TYPE_HARDWARE:D3D_DRIVER_TYPE_WARP;
        if(!preview){
            verifyOverlayPassCache(output,driver);
            verifyHiddenMovieUploads(output,driver);
            verifyLazyDcSurface(output,driver);
            verifyLuaCallbacks(output,driver);
            verifyLuaHiddenNumbers(output,driver);
            verifySignedDigits(output,driver);
            verifyBeatorajaPlayObjects(output,driver);
            verifyBeatorajaSlideIn(output,driver);
            verifyBeatorajaTimingDistribution(output,driver);
            verifyBeatorajaAdditiveBlend(output,driver);
        }
        if(preview) {
            loaded.package=authored;
            for(const auto& [screen,layout]:loaded.package->screens) {
                (void)layout;Surface surface(1920,1080,driver);SkinRenderer renderer;
                auto error=renderer.prepare(loaded.package,screen,surface.target.Get());
                if(error)throw std::runtime_error(error->path+": "+error->message);
                save(output/(std::string(screenName(screen))+".png"),surface.render(renderer),1920,1080);
                // The same screen at other window sizes (height-based scale, edge anchors) for visual review.
                for(const auto size:{Resolution{1280,720},Resolution{2560,1080},Resolution{1440,1080},Resolution{2560,1440}}) {
                    Surface other(size.width,size.height,driver);SkinRenderer scaled;
                    if(auto failed=scaled.prepare(loaded.package,screen,other.target.Get()))throw std::runtime_error(failed->path+": "+failed->message);
                    if(screen==ScreenKind::Play){
                        const double s=std::min(size.width/1920.0,size.height/1080.0);
                        SkinGearState state;state.active=true;state.centerX=size.width/2.0;state.lineY=std::lround(size.height*2.0/3.0);state.scale=s;state.speed=2;scaled.setGearState(state);
                        scaled.setJudgementAnchor(state.centerX,state.lineY,size.width,size.height);(void)scaled.update(nullptr);
                    }
                    save(output/(std::string(screenName(screen))+"-"+std::to_string(size.width)+"x"+std::to_string(size.height)+".png"),other.render(scaled),size.width,size.height);
                }
                if(screen==ScreenKind::Play){
                    const auto panel=std::find_if(layout.elements.begin(),layout.elements.end(),[](const auto& e){return e.id=="gear-panel";});
                    if(panel!=layout.elements.end()) {
                        for(int position=0;position<3;++position)
                            require(renderer.coversLegacySlots(position,-115,157,114,209),"Opaque default panel did not cover legacy slots");
                        require(!renderer.coversLegacySlots(1,-10000,157,114,209),"Uncovered rectangle was suppressed");
                        for(int variant=0;variant<6;++variant) {
                            auto model=*loaded.package;
                            auto& elements=model.screens.at(ScreenKind::Play).elements;
                            auto& changed=*std::find_if(elements.begin(),elements.end(),[](const auto& e){return e.id=="gear-panel";});
                            if(variant==0)changed.opacity=.5;
                            if(variant==1)changed.visible=false;
                            if(variant==2)changed.clip=SkinRect{0,0,1,1};
                            if(variant==3)changed.extensions.object[L"nativeGearPart"].boolean=false;
                            if(variant==4)changed.source=SkinRect{0,0,1,1};
                            if(variant==5){auto& a=changed.extensions.object[L"animations"];a.type=bms::JsonValue::Type::Array;}
                            SkinRenderer partial;require(!partial.prepare(std::make_shared<const SkinPackage>(model),screen,surface.target.Get()),"Partial panel prepare failed");
                            require(!partial.coversLegacySlots(1,-115,157,114,209),"Unproven panel suppressed legacy UI");
                        }
                    }
                    SkinGearState state;state.active=true;state.centerX=960;state.lineY=720;state.speed=6;renderer.setGearState(state);require(!renderer.update(nullptr),"Gear update failed");require(renderer.displayText("gear-speed-reference")=="6.00x","Live gear speed stale");
                    const auto idle=surface.render(renderer);save(output/L"gear-center.png",idle,1920,1080);
                    state.pressed[1]=true;state.gauge=80;state.rotation=90;renderer.setGearState(state);require(!renderer.update(nullptr),"Gear input update failed");
                    const auto changed=surface.render(renderer);require(changed!=idle,"Gear state did not change pixels");save(output/L"gear-active.png",changed,1920,1080);
                    SkinDataProvider judgement;judgement.beginFrame(ScreenKind::Play);judgement.set(BindingId::PlayJudgementCombo,std::string("GREAT 123"));judgement.set(BindingId::PlayJudgementGrade,std::int64_t(1));judgement.set(BindingId::PlayJudgementAge,0.0);judgement.set(BindingId::PlayCombo,std::int64_t(123));judgement.endFrame();renderer.setJudgementAnchor(960,720,1920,1080);renderer.setJudgementOffset(0);require(!renderer.update(&judgement.snapshot()),"Judgement update failed");const auto judged=surface.render(renderer);save(output/L"judgement-visible.png",judged,1920,1080);require(judged!=changed,"Judgement text invisible");renderer.setJudgementRainbow(true);judgement.beginFrame(ScreenKind::Play);judgement.set(BindingId::PlayJudgementCombo,std::string("GREAT 123"));judgement.set(BindingId::PlayJudgementGrade,std::int64_t(0));judgement.set(BindingId::PlayJudgementAge,0.0);judgement.set(BindingId::PlayCombo,std::int64_t(123));judgement.endFrame();require(!renderer.update(&judgement.snapshot()),"PGREAT update failed");const auto rainbow=surface.render(renderer);require(rainbow!=judged,"Default PGREAT colors disabled");save(output/L"judgement-pgreat.png",rainbow,1920,1080);
                    state.position=0;state.centerX=342;renderer.setGearState(state);renderer.setJudgementAnchor(342,720,1920,1080);const auto moved=surface.render(renderer);require(moved!=changed,"Gear did not follow horizontal position");save(output/L"gear-left.png",moved,1920,1080);
                }
                const auto stats=renderer.stats();std::cout<<screenName(screen)<<": "<<stats.imageLayers<<" image layers, "<<stats.decodedImages<<" decodes, "<<stats.uploadedBitmaps<<" bitmaps\n";
            }
            return 0;
        }
        for(const auto size:{Resolution{320,180},Resolution{640,480},Resolution{1920,1080},Resolution{2560,1440},Resolution{800,180}}) {
            Surface surface(size.width,size.height,driver);SkinRenderer renderer;
            auto error=renderer.prepare(loaded.package,ScreenKind::Result,surface.target.Get());
            if(error)throw std::runtime_error(error->path+": "+error->message);
            const auto stats=renderer.stats();
            require(stats.decodedImages==3,"identical images decoded more than once");
            require(stats.uploadedBitmaps==7&&stats.imageLayers==10,"tinted texture/alias cache not reused");
            auto pixels=surface.render(renderer);verify(surface,pixels);
            save(output/(std::to_wstring(size.width)+L"x"+std::to_wstring(size.height)+L".png"),pixels,size.width,size.height);
            for(int i=0;i<5;++i)surface.render(renderer);
            require(renderer.stats().decodedImages==stats.decodedImages&&renderer.stats().uploadedBitmaps==stats.uploadedBitmaps,"frame reloaded resources");
            require(!renderer.draw(0,100)&&!renderer.draw(std::numeric_limits<float>::quiet_NaN(),100),"invalid viewport accepted");
            require(bool(renderer.prepare({},ScreenKind::Result,surface.target.Get())),"null package accepted");
            require(bool(renderer.prepare(loaded.package,ScreenKind::Play,surface.target.Get())),"missing screen accepted");
            require(bool(renderer.prepare(loaded.package,ScreenKind::Result,nullptr)),"null target accepted");
            verify(surface,surface.render(renderer)); // failed switch retained old target/resources
            renderer.unload();require(!renderer.draw(320,180)&&renderer.stats().uploadedBitmaps==0,"unload failed");
        }
        {
            auto model=*loaded.package;
            SkinScreen select;select.kind=ScreenKind::Select;select.resolution={320,180};
            SkinElement box;box.id="box";box.kind=ElementKind::Box;box.boxMode="title";box.width=100;box.height=100;box.tint={20,30,40,255};select.elements.push_back(box);
            SkinElement title;title.id="title";title.kind=ElementKind::Text;title.binding="song.title";title.width=40;title.height=40;title.textStyle.fontSize=24;select.elements.push_back(title);
            SkinElement level=title;level.id="level-color";level.binding="chart.levelText";level.x=120;level.width=100;select.elements.push_back(level);
            model.screens[ScreenKind::Select]=select;model.manifest.supportedScreens.push_back(ScreenKind::Select);
            Surface testSurface(320,180,driver);SkinRenderer test;
            require(!test.prepare(std::make_shared<const SkinPackage>(model),ScreenKind::Select,testSurface.target.Get()),"box prepare failed");
            require(test.hasBox("title")&&!test.hasBox("bga"),"box mode lookup failed");
            const std::uint32_t red=0xffff0000;require(test.updateBox("title",&red,1,1),"box image update failed");
            auto pixels=testSurface.render(test);auto index=(std::size_t(80)*320+80)*4;require(pixels[index+2]>240,"box image not rendered");
            SkinDataProvider provider;provider.beginFrame(ScreenKind::Select);provider.set(BindingId::SongTitle,std::string("A very long selected song title"));provider.endFrame();
            require(!test.update(&provider.snapshot())&&test.scrolling(),"overflowing title does not scroll");
            provider.beginFrame(ScreenKind::Select);provider.set(BindingId::SongTitle,std::string("A"));provider.endFrame();
            require(!test.update(&provider.snapshot())&&!test.scrolling(),"short title scrolls");
            provider.beginFrame(ScreenKind::Select);provider.set(BindingId::ChartLevelText,std::string("12"));provider.set(BindingId::ChartDifficultyColor,std::int64_t(RGB(96,165,250)));provider.endFrame();require(!test.update(&provider.snapshot()),"Level blue update failed");const auto blue=testSurface.render(test);
            provider.beginFrame(ScreenKind::Select);provider.set(BindingId::ChartLevelText,std::string("12"));provider.set(BindingId::ChartDifficultyColor,std::int64_t(RGB(251,146,60)));provider.endFrame();require(!test.update(&provider.snapshot()),"Level orange update failed");require(testSurface.render(test)!=blue,"Same level did not change difficulty color");
        }
        {   // Height-based scale with edge anchors on a wider-than-design surface (scale 1, 160px extra).
            SkinPackage model=*authored;
            SkinScreen result;result.kind=ScreenKind::Result;result.resolution={320,180};
            const auto box=[](const char* id,double x,double y,double w,double h,SkinTint tint){SkinElement e;e.id=id;e.kind=ElementKind::Box;e.x=x;e.y=y;e.width=w;e.height=h;e.tint=tint;return e;};
            result.elements.push_back(box("full",0,0,320,180,{10,10,10,255}));
            result.elements.push_back(box("left",0,60,40,40,{255,0,0,255}));
            result.elements.push_back(box("middle",140,60,40,40,{0,255,0,255}));
            result.elements.push_back(box("right",280,60,40,40,{0,0,255,255}));
            result.elements.push_back(box("panel",200,120,120,60,{255,255,0,255}));
            result.elements.push_back(box("inside",210,130,30,30,{255,0,255,255}));   // contained: follows the panel
            model.screens[ScreenKind::Result]=result;
            Surface wide(480,180,driver);SkinRenderer anchored;
            require(!anchored.prepare(std::make_shared<const SkinPackage>(model),ScreenKind::Result,wide.target.Get()),"anchor prepare failed");
            const auto pixels=wide.render(anchored);
            const auto at=[&](unsigned x,unsigned y,int r,int g,int b){const auto i=(std::size_t(y)*480+x)*4;const bool ok=std::abs(int(pixels[i+2])-r)<=2&&std::abs(int(pixels[i+1])-g)<=2&&std::abs(int(pixels[i])-b)<=2;
                if(!ok)std::cerr<<"anchor at "<<x<<","<<y<<": RGB "<<int(pixels[i+2])<<","<<int(pixels[i+1])<<","<<int(pixels[i])<<"\n";require(ok,"anchored pixel mismatch");};
            at(20,80,255,0,0);at(240,80,0,255,0);at(460,80,0,0,255);   // left edge, centre, right edge
            at(100,80,10,10,10);at(380,80,10,10,10);at(2,2,10,10,10);at(477,110,10,10,10);   // stretched background fills the window
            at(380,170,255,255,0);at(380,145,255,0,255);   // panel and its child anchored right together
            save(output/L"anchors-480x180.png",pixels,480,180);
        }
        {   // Native gear parts scale about the engine's gear anchor.
            SkinPackage model=*authored;
            SkinScreen play;play.kind=ScreenKind::Play;play.resolution={1920,1080};
            SkinElement part;part.id="gear-test-part";part.kind=ElementKind::Box;part.x=900;part.y=700;part.width=120;part.height=40;part.tint={0,255,0,255};
            part.extensions.type=bms::JsonValue::Type::Object;part.extensions.object[L"nativeGearPart"].type=bms::JsonValue::Type::Boolean;part.extensions.object[L"nativeGearPart"].boolean=true;
            play.elements.push_back(part);
            model.screens[ScreenKind::Play]=play;
            if(std::find(model.manifest.supportedScreens.begin(),model.manifest.supportedScreens.end(),ScreenKind::Play)==model.manifest.supportedScreens.end())model.manifest.supportedScreens.push_back(ScreenKind::Play);
            Surface half(960,540,driver);SkinRenderer gearRenderer;
            require(!gearRenderer.prepare(std::make_shared<const SkinPackage>(model),ScreenKind::Play,half.target.Get()),"gear prepare failed");
            SkinGearState state;state.active=true;state.centerX=400;state.lineY=360;state.scale=.5;gearRenderer.setGearState(state);
            const auto pixels=half.render(gearRenderer);
            const auto green=[&](unsigned x,unsigned y){const auto i=(std::size_t(y)*960+x)*4;return pixels[i+1]>200&&pixels[i+2]<40;};
            // (900-960)*.5+400 = 370 .. 430, (700-720)*.5+360 = 350 .. 370
            require(green(372,352)&&green(428,368)&&!green(366,360)&&!green(434,360)&&!green(400,346)&&!green(400,374),"gear part not scaled about its anchor");
            save(output/L"gear-scale-960x540.png",pixels,960,540);
        }
        Surface surface(320,180,driver);SkinRenderer renderer;
        for(int i=0;i<100;++i) {
            require(!renderer.prepare(loaded.package,ScreenKind::Result,surface.target.Get()),"repeat prepare failed");
            surface.render(renderer);renderer.unload();
        }
        {
            Surface replacement(640,480,driver);
            require(!renderer.prepare(loaded.package,ScreenKind::Result,surface.target.Get()),"old target prepare failed");
            require(!renderer.prepare(loaded.package,ScreenKind::Result,replacement.target.Get()),"target recreation prepare failed");
            verify(replacement,replacement.render(renderer));renderer.unload();
        }
        {
            auto jpeg=*loaded.package;
            const auto file=std::filesystem::path(argv[1]).parent_path()/L"pixel.jpg";
            std::ifstream input(file,std::ios::binary);
            require(bool(input),"JPEG fixture missing");
            const Bytes data{std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
            for(const auto* id:{"white","alias"}) {
                jpeg.manifest.resourcePaths.at(id).path="assets/images/pixel.jpg";
                jpeg.resources.at(id).path="assets/images/pixel.jpg";
                jpeg.resources.at(id).bytes=std::make_shared<const Bytes>(data);
            }
            require(!renderer.prepare(std::make_shared<const SkinPackage>(jpeg),ScreenKind::Result,surface.target.Get()),"JPEG render prepare failed");
            surface.render(renderer);renderer.unload();
        }
        {
            auto model=*loaded.package;SkinElement text;text.id="bundled-font";text.kind=ElementKind::Text;text.text="HUD 123";text.x=10;text.y=10;text.width=200;text.height=60;
            for(const char* family:{"Michroma","Oxanium","Oxanium Bold","BankGothic-Bold"}){text.textStyle.font=family;model.screens.at(ScreenKind::Result).elements={text};require(!renderer.prepare(std::make_shared<const SkinPackage>(model),ScreenKind::Result,surface.target.Get()),"Bundled/legacy font renderer failed");surface.render(renderer);renderer.unload();}
        }
        {
            auto model=*loaded.package;SkinScreen play;play.kind=ScreenKind::Play;play.resolution={1920,1080};
            SkinElement text;text.id="judgement-mask";text.kind=ElementKind::Text;text.binding="play.judgementCombo";text.width=600;text.height=100;text.textStyle.font="Michroma";
            play.elements={text};model.screens[ScreenKind::Play]=play;model.manifest.supportedScreens.push_back(ScreenKind::Play);
            Surface masks(960,540,driver);SkinRenderer glyphs;SkinDataProvider provider;
            if(const auto error=glyphs.prepare(std::make_shared<const SkinPackage>(model),ScreenKind::Play,masks.target.Get()))throw std::runtime_error("Mask fixture: "+error->path+": "+error->message);
            provider.beginFrame(ScreenKind::Play);provider.set(BindingId::PlayJudgementCombo,std::string("PGREAT 123"));provider.endFrame();
            SkinGearState state;state.active=true;state.centerX=960;state.lineY=720;state.judgementColor=RGB(0,0,0);glyphs.setGearState(state);require(!glyphs.update(&provider.snapshot()),"Mask update failed");
            const auto black=masks.render(glyphs);const auto stats=glyphs.stats();
            state.judgementColor=RGB(255,255,255);glyphs.setGearState(state);glyphs.update(&provider.snapshot());const auto white=masks.render(glyphs);
            require(white!=black,"Glyph mask did not color text");
            for(const auto color:{RGB(255,32,32),RGB(32,255,32),RGB(32,32,255),RGB(255,255,32),RGB(255,32,255),RGB(32,255,255)}){
                state.judgementColor=color;glyphs.setGearState(state);require(!glyphs.update(&provider.snapshot()),"Mask color update failed");
                const auto colored=masks.render(glyphs);require(colored!=black&&colored!=white,"Glyph tint invisible");
                for(size_t pixel=0;pixel<black.size();pixel+=4)if(std::equal(black.begin()+pixel,black.begin()+pixel+4,white.begin()+pixel))
                    require(std::equal(black.begin()+pixel,black.begin()+pixel+4,colored.begin()+pixel),"Tint changed outline or background");
            }
            require(glyphs.stats().textUploads==stats.textUploads&&glyphs.stats().textLayouts==stats.textLayouts,"Color-only update rerasterized or uploaded text");
            glyphs.setJudgementRainbow(true);require(!glyphs.update(&provider.snapshot()),"Rainbow style update failed");
            const auto rainbow=masks.render(glyphs);save(output/L"judgement-mask-color.png",rainbow,960,540);
            const auto baked=glyphs.stats();Sleep(60);require(!glyphs.update(&provider.snapshot()),"Static rainbow update failed");
            require(masks.render(glyphs)==rainbow,"PGREAT still flashes over time");
            require(glyphs.stats().textUploads==baked.textUploads&&glyphs.stats().textLayouts==baked.textLayouts,"Static rainbow rerasterized or uploaded text");
            glyphs.setJudgementRainbow(false);glyphs.update(&provider.snapshot());
            require(masks.render(glyphs)!=rainbow,"Ordinary judgement retained rainbow");
            provider.beginFrame(ScreenKind::Play);provider.set(BindingId::PlayJudgementCombo,std::string("PGREAT 124"));provider.endFrame();glyphs.update(&provider.snapshot());
            require(glyphs.stats().textUploads>stats.textUploads,"Changed combo did not refresh glyph shape");
        }
        auto invalid=*loaded.package;
        invalid.screens.at(ScreenKind::Result).elements.front().rotation=std::numeric_limits<double>::infinity();
        require(!SkinLoader{}.prepare(invalid),"nonfinite rotation accepted");
        invalid=*loaded.package;invalid.screens.at(ScreenKind::Result).elements.front().source=SkinRect{0,0,999,2};
        require(!SkinLoader{}.prepare(invalid),"out-of-bounds source accepted");
        invalid=*loaded.package;invalid.screens.at(ScreenKind::Result).elements.front().clip=SkinRect{0,0,-1,2};
        require(!SkinLoader{}.prepare(invalid),"invalid clip accepted");
        require(!renderer.prepare(loaded.package,ScreenKind::Result,surface.target.Get()),"baseline prepare failed");
        invalid=*loaded.package;invalid.resources.erase("white");
        require(bool(renderer.prepare(std::make_shared<const SkinPackage>(invalid),ScreenKind::Result,surface.target.Get())),"missing image accepted");
        verify(surface,surface.render(renderer));
        invalid=*loaded.package;
        auto corrupt=std::make_shared<Bytes>(*invalid.resources.at("white").bytes);
        for(std::size_t i=42;i<corrupt->size()-12;++i)(*corrupt)[i]=0;
        invalid.resources.at("white").bytes=corrupt;invalid.resources.at("alias").bytes=corrupt;
        require(bool(renderer.prepare(std::make_shared<const SkinPackage>(invalid),ScreenKind::Result,surface.target.Get())),"corrupt pixels accepted");
        verify(surface,surface.render(renderer));
        Limits limited;limited.totalDecodedImageBytes=160;SkinRenderer bounded(limited);
        require(bool(bounded.prepare(loaded.package,ScreenKind::Result,surface.target.Get())),"tint bitmap budget ignored");
        std::cout<<"Skin render checks: "<<checks<<"; 100 load/draw/unload cycles; "<<(driver==D3D_DRIVER_TYPE_WARP?"D3D11 WARP":"D3D11 hardware")<<"\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
