// Text and box elements must follow x/y/opacity keyframes like images do.
#include "SkinRenderTestSupport.h"
#include "skin/SkinAnimation.h"
#include "skin/SkinData.h"
#include <chrono>
#include <thread>
using namespace skin_test;
using namespace soluthm::skin;
namespace {
struct Extent{int minX=1<<30,maxX=-1;long long lit=0;};
Extent measure(const Bytes& pixels,unsigned w,unsigned h){
    Extent e;for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){const auto i=(size_t(y)*w+x)*4;if(pixels[i]+pixels[i+1]+pixels[i+2]>96){e.minX=std::min(e.minX,int(x));e.maxX=std::max(e.maxX,int(x));++e.lit;}}
    return e;
}
}
int main(int argc,char** argv){
    try{
        require(argc>1,"fixture path");
        auto loaded=SkinLoader{}.load(argv[1]);require(bool(loaded),"fixture load");
        Surface surface(640,360,D3D_DRIVER_TYPE_WARP);
        const std::string animation=R"({"animations":[{"id":"slide","property":"x","trigger":"screen.enter","duration":0.2,"finish":"hold","keys":[{"time":0,"value":10},{"time":0.2,"value":170}]}]})";
        for(const auto kind:{ElementKind::Text,ElementKind::Box}){
            auto model=*loaded.package;SkinElement element;element.id="mover";element.kind=kind;element.x=10;element.y=10;element.width=60;element.height=40;
            if(kind==ElementKind::Text){element.text="MMMM";element.textStyle.font="Michroma";element.textStyle.fontSize=30;}
            else {element.boxMode="solid";element.tint={255,255,255,255};}
            element.extensions=soluthm::skin::detail::json(Bytes(animation.begin(),animation.end()),"anim",{});
            auto& screen=model.screens.at(ScreenKind::Result);screen.elements={element};
            SkinRenderer renderer;
            if(auto error=renderer.prepare(std::make_shared<const SkinPackage>(model),ScreenKind::Result,surface.target.Get()))throw std::runtime_error("prepare: "+error->path+": "+error->message);
            SkinDataProvider provider;provider.beginFrame(ScreenKind::Result);provider.endFrame();
            if(auto error=renderer.update(&provider.snapshot()))throw std::runtime_error("update: "+error->message);
            renderer.emit("screen.enter");
            const auto first=measure(surface.render(renderer),surface.width,surface.height);
            std::this_thread::sleep_for(std::chrono::milliseconds(450));
            if(auto error=renderer.update(&provider.snapshot()))throw std::runtime_error("update: "+error->message);
            const auto last=measure(surface.render(renderer),surface.width,surface.height);
            std::cout<<(kind==ElementKind::Text?"text":"box")<<": first "<<first.minX<<".."<<first.maxX<<" lit "<<first.lit<<", last "<<last.minX<<".."<<last.maxX<<" lit "<<last.lit<<"\n";
            require(first.maxX>=0,"element not drawn at start");
            require(last.minX>first.minX+30,kind==ElementKind::Text?"text did not follow x keyframes":"box did not follow x keyframes");
        }
        {
            auto model=*loaded.package;
            auto& screen=model.screens.at(ScreenKind::Result);
            const auto layer=[&](const char* id, double x, const std::string& extensions){
                SkinElement element;
                element.id=id;element.kind=ElementKind::Box;element.boxMode="solid";
                element.x=x;element.y=10;element.width=30;element.height=30;element.tint={255,255,255,255};
                element.extensions=soluthm::skin::detail::json(Bytes(extensions.begin(),extensions.end()),"timer",{});
                return element;
            };
            screen.elements={
                layer("ready",10,R"({"beatorajaTimer":40,"beatorajaFirstFrame":0.1,"beatorajaLastFrame":0.3,"beatorajaLoopStart":-0.001})"),
                layer("play",70,R"({"beatorajaTimer":41})"),
                layer("judge",150,R"({"beatorajaTimer":46,"beatorajaLastFrame":0.4,"beatorajaLoopStart":-0.001,"animations":[{"id":"move","property":"x","duration":0.4,"keys":[{"time":0,"value":150},{"time":0.4,"value":450}]}]})")
            };
            SkinRenderer renderer;
            require(!renderer.prepare(std::make_shared<const SkinPackage>(model),ScreenKind::Result,surface.target.Get()),"timer renderer prepare");
            const auto render=[&](const BeatorajaTimerAges& ages){
                renderer.setBeatorajaTimerAges(ages);
                return measure(surface.render(renderer),surface.width,surface.height);
            };
            require(render({-1,-1,-1}).lit==0,"timers hidden before their events");
            require(render({0.05,-1,-1}).lit==0,"ready hidden before first keyframe");
            const auto ready=render({0.15,-1,-1});
            const auto play=render({0.35,0.01,-1});
            require(ready.lit>0&&play.minX>ready.maxX,"play starts separately after ready expires");
            const auto initial=render({-1,-1,0});
            const auto advanced=render({-1,-1,0.35});
            require(initial.lit>0&&advanced.minX>initial.maxX,"judgement animation advances");
            require(render({-1,-1,0}).minX==initial.minX,"new judgement restarts animation");
            require(render({-1,-1,-1}).lit==0,"next song clears timers");
        }
        {
            SkinPackage model;
            model.manifest=loaded.package->manifest;
            model.manifest.supportedScreens={ScreenKind::Play};
            model.manifest.resourcePaths.clear();
            auto& screen=model.screens[ScreenKind::Play];
            screen.kind=ScreenKind::Play;screen.resolution={640,360};
            // Opaque white and black frames make the active atlas cell observable without clock sleeps.
            const Bytes png{137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,2,0,0,0,1,8,6,0,0,0,244,34,127,138,0,0,0,20,73,68,65,84,120,1,1,9,0,246,255,0,255,255,255,255,0,0,0,255,26,238,4,252,255,126,43,42,0,0,0,0,73,69,78,68,174,66,96,130};
            model.manifest.resourcePaths["test-atlas"]={"assets/images/test-atlas.png",true};
            model.resources["test-atlas"]={"test-atlas","assets/images/test-atlas.png",ResourceKind::Png,
                std::make_shared<const Bytes>(png),2,1};
            SkinElement back;
            back.id="behind";back.kind=ElementKind::Box;back.boxMode="solid";
            back.x=10;back.y=10;back.width=20;back.height=20;back.afterPlayfield=false;
            SkinElement front=back;
            front.id="in-front";front.kind=ElementKind::Sprite;front.x=150;front.afterPlayfield=true;
            front.resource="test-atlas";front.source=SkinRect{0,0,1,1};
            front.sprite=SpriteGrid{1,1,2,1};front.spritePlayback=SpritePlayback{0.4,41};
            screen.elements={back,front};
            SkinRenderer renderer;
            if(auto error=renderer.prepare(std::make_shared<const SkinPackage>(model),ScreenKind::Play,surface.target.Get()))
                throw std::runtime_error("layered sprite renderer prepare: "+error->path+": "+error->message);
            const auto pass=[&](bool foreground) {
                return measure(surface.render(renderer,foreground,!foreground),surface.width,surface.height);
            };
            require(pass(false).minX==10,"background pass skips after-note images");
            require(pass(true).minX==150,"sprite starts at its first frame before timer turns on");
            renderer.setBeatorajaTimerAges({-1,0.25,-1});
            require(pass(true).lit==0,"play timer advances sprite to second frame");
            renderer.setBeatorajaTimerAges({-1,0.45,-1});
            require(pass(true).minX==150,"sprite wraps after one complete cycle");
        }
        std::cout<<"text and box elements follow x keyframes\n";return 0;
    }catch(const std::exception& error){std::cerr<<"FAILED: "<<error.what()<<"\n";return 1;}
}
