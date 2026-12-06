RECT playBgaViewport(){
 RECT full{0,0,gWindowWidth,gWindowHeight};
#ifdef BMS_ENABLE_SKIN_BINDINGS
 using namespace soluthm::skin;
 if(const auto* screen=gSkinApplication.screenLayout(ScreenKind::Play))for(const auto& e:screen->elements)if(e.id=="play-bga-viewport"){
  // Same height-based scale and anchors as the skin renderer.
  const auto view=bms::ui::viewport(gWindowWidth,gWindowHeight,screen->resolution.width,screen->resolution.height);
  const auto anchors=computeAnchors(screen->elements,screen->resolution);
  bms::ui::Rect place{e.x,e.y,e.width,e.height};
  // beatoraja moving BGA: [seconds,x,y,w,h] keyframes on the play clock; loop (seconds, <0 none) restarts there.
  if(const auto& frames=e.extensions[L"bgaFrames"].array;frames.size()>1){
   const double end=frames.back().array[0].number,loop=e.extensions[L"bgaLoop"].num(-1);
   double t=std::max(0.,gPlayhead);
   if(loop>=0&&end>loop&&t>end)t=loop+std::fmod(t-loop,end-loop);
   std::size_t i=0;while(i+2<frames.size()&&frames[i+1].array[0].number<=t)++i;
   const auto& a=frames[i].array;const auto& b=frames[i+1].array;
   const double span=b[0].number-a[0].number,k=span>0?std::clamp((t-a[0].number)/span,0.,1.):1.;
   const auto mix=[&](std::size_t n){return a[n].number+(b[n].number-a[n].number)*k;};
   place={mix(1),mix(2),mix(3),mix(4)};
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
