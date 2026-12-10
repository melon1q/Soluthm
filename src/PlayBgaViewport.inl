// beatoraja BGA destination alpha (0..1), refreshed by playBgaViewport.
double gBgaSkinAlpha=1;
// The BGA sits on black, so a skin alpha below 1 is the same as darkening it further.
int bgaDarknessShown(){return 100-static_cast<int>(std::lround((100-gBgaDarkness)*std::clamp(gBgaSkinAlpha,0.,1.)));}
RECT playBgaViewport(bool* fixedSize){
 if(fixedSize)*fixedSize=false;
 RECT full{0,0,gWindowWidth,gWindowHeight};
 gBgaSkinAlpha=1;
#ifdef BMS_ENABLE_SKIN_BINDINGS
 using namespace soluthm::skin;
 if(const auto* screen=gSkinApplication.screenLayout(ScreenKind::Play))for(const auto& e:screen->elements)if(e.id=="play-bga-viewport"){
  // Same height-based scale and anchors as the skin renderer.
  const auto view=bms::ui::viewport(gWindowWidth,gWindowHeight,screen->resolution.width,screen->resolution.height);
  const auto anchors=computeAnchors(screen->elements,screen->resolution);
  bms::ui::Rect place{e.x,e.y,e.width,e.height};
  // beatoraja BGA: [seconds,x,y,w,h,alpha] keyframes on the play clock; loop (seconds, <0 none) restarts there.
  if(fixedSize)*fixedSize=e.extensions[L"bgaFrames"].array.size()<=1;
  if(const auto& frames=e.extensions[L"bgaFrames"].array;frames.size()==1){
   if(frames[0].array.size()>5)gBgaSkinAlpha=frames[0].array[5].number;
  } else if(frames.size()>1){
   const double end=frames.back().array[0].number,loop=e.extensions[L"bgaLoop"].num(-1);
   double t=std::max(0.,gPlayhead);
   if(loop>=0&&end>loop&&t>end)t=loop+std::fmod(t-loop,end-loop);
   std::size_t i=0;while(i+2<frames.size()&&frames[i+1].array[0].number<=t)++i;
   const auto& a=frames[i].array;const auto& b=frames[i+1].array;
   const double span=b[0].number-a[0].number,k=span>0?std::clamp((t-a[0].number)/span,0.,1.):1.;
   const auto mix=[&](std::size_t n){return a[n].number+(b[n].number-a[n].number)*k;};
   place={mix(1),mix(2),mix(3),mix(4)};
   if(a.size()>5&&b.size()>5)gBgaSkinAlpha=mix(5);
  }
  const auto r=bms::ui::mapRect(view,place,anchors[static_cast<size_t>(&e-screen->elements.data())]);
  const RECT out{LONG(std::lround(r.x)),LONG(std::lround(r.y)),LONG(std::lround(r.x+r.width)),LONG(std::lround(r.y+r.height))};
  static RECT last{};
  if(!EqualRect(&out,&last)){last=out;gBgaBackplateDirty=true;}
  return out;
 }
#endif
 return full;
}
// Where a beatoraja skin puts its practice setup (its second, STATE_PRACTICE BGA box), else its BGA box.
RECT practicePanelViewport(){
#ifdef BMS_ENABLE_SKIN_BINDINGS
 using namespace soluthm::skin;
 if(const auto* screen=gSkinApplication.screenLayout(ScreenKind::Play))for(const auto& e:screen->elements)if(e.id=="play-bga-viewport"){
  const auto& box=e.extensions[L"practiceRect"].array;
  if(box.size()!=4)break;
  // Drawn every frame of a practice run, and computeAnchors walks every pair of elements: keep the last answer.
  const std::array<double,7> key{double(reinterpret_cast<std::uintptr_t>(screen)),double(gWindowWidth),double(gWindowHeight),
   box[0].number,box[1].number,box[2].number,box[3].number};
  static std::array<double,7> cachedKey{};
  static RECT cached{};
  if(key==cachedKey)return cached;
  cachedKey=key;
  const auto view=bms::ui::viewport(gWindowWidth,gWindowHeight,screen->resolution.width,screen->resolution.height);
  const auto anchors=computeAnchors(screen->elements,screen->resolution);
  const auto r=bms::ui::mapRect(view,{box[0].number,box[1].number,box[2].number,box[3].number},
   anchors[static_cast<size_t>(&e-screen->elements.data())]);
  return cached=RECT{LONG(std::lround(r.x)),LONG(std::lround(r.y)),LONG(std::lround(r.x+r.width)),LONG(std::lround(r.y+r.height))};
 }
#endif
 return playBgaViewport();
}
