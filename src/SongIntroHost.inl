// Selection-time foreground. The UI owns this snapshot; no decoder-owned PCM/video is touched.
#ifdef BMS_ENABLE_SKIN_BINDINGS
sevenmania::skin::SkinDataProvider gSongEntryData;

struct Lr2LaunchOptions {
 std::filesystem::path play,decide;
 unsigned width{},height{};
};
std::optional<Lr2LaunchOptions> parseLr2LaunchOptions(int count,wchar_t* const* args) {
 if(count<3)return std::nullopt;
 Lr2LaunchOptions options;
 const bool preview=std::wstring_view(args[1])==L"--lr2-preview";
 for(int i=1;i<count;i+=2) {
  const std::wstring_view flag=args[i];
  if(i+1==count)return std::nullopt;
  const std::wstring_view value=args[i+1];
  if(value.empty()||value.starts_with(L"--"))return std::nullopt;
  if(((preview&&i==1)||(!preview&&flag==L"--lr2-play-skin"))&&options.play.empty())
   options.play=value;
  else if(!preview&&flag==L"--lr2-decide-skin"&&options.decide.empty())
   options.decide=value;
  else if(flag==L"--resolution"&&!options.width) {
   if(value==L"640x480"){options.width=640;options.height=480;}
   else if(value==L"1280x720"){options.width=1280;options.height=720;}
   else if(value==L"1920x1080"){options.width=1920;options.height=1080;}
   else if(value==L"3840x2160"){options.width=3840;options.height=2160;}
   else return std::nullopt;
  } else return std::nullopt;
 }
 if(options.play.empty()&&(options.decide.empty()||options.width))return std::nullopt;
 return options;
}

void loadLr2Decide() {
 using namespace sevenmania::skin::lr2;
 gLr2DecideScene.reset();
 if(gLr2DecideFile.empty()||!gCompositionEnabled||gGpuUnavailable)return;
 try {
  Options options;
  options.screen=ScreenType::Decide;
  options.previewIncludes=true;
  // Use the stock skin's compatible wallpaper path. Stage-file references are
  // song assets and are not resolved as files under the skin's permitted root.
  options.initialOptions={{52,true},{53,false},{190,true},{191,false}};
  auto result=parse(gLr2DecideFile,options);
  auto scene=std::make_unique<PreviewScene>();
  if(result&&scene->load(*result.document,result.diagnostics))gLr2DecideScene=std::move(scene);
 } catch(const std::exception&) {
  gLr2DecideScene.reset();
 }
 if(!gLr2DecideScene)OutputDebugStringW(L"LR2 Decide skin could not be loaded. Using the configured song intro.\n");
}

bool presentLr2Decide(int width,int height) {
 gCompositionPresenter.setModernDrawing(true);
 gCompositionPresenter.setDirectComposition(gDirectCompositionEnabled);
 gCompositionPresenter.setVsync(gTargetFps==vsyncFps);
 if(!gCompositionPresenter.prepare(gWindow,width,height))return false;
 auto* target=static_cast<ID2D1DeviceContext*>(gCompositionPresenter.renderTarget());
 if(!gLr2DecideScene->prepare(target))return false;
 gCompositionPresenter.setFrameOverlay(nullptr);
 gCompositionPresenter.setFrameForeground(nullptr);
 gCompositionPresenter.setFrameIntro(nullptr);
 double elapsed=gSongIntro.elapsedMilliseconds();
 return gCompositionPresenter.present(gWindow,gBackBufferPixels,width,height,nullptr,0,0,0,
  {[](void* time,ID2D1RenderTarget* drawing,int w,int h) {
   drawing->Clear(D2D1::ColorF(D2D1::ColorF::Black));
   gLr2DecideScene->draw(static_cast<ID2D1DeviceContext*>(drawing),*static_cast<const double*>(time),w,h);
  },&elapsed});
}
#endif
void beginSongEntry(const bms::Chart& chart){
 gSongIntro.reset();
#ifdef BMS_ENABLE_SKIN_BINDINGS
 gLr2DecideScene.reset();
#endif
 if(!gIntroEnabled)return;
 gSongIntro.prepare(chart,RECT{0,0,gWindowWidth,gWindowHeight},SongIntroOverlay::kFixedMilliseconds,nullptr);
#ifdef BMS_ENABLE_SKIN_BINDINGS
 loadLr2Decide();
 using namespace sevenmania::skin;
 gSongEntryData.beginFrame(ScreenKind::SongIntro);
 gSongEntryData.setWide(BindingId::SongTitle,chart.title);gSongEntryData.setWide(BindingId::SongSubtitle,chart.subtitle);
 gSongEntryData.setWide(BindingId::SongArtist,chart.artist);gSongEntryData.setWide(BindingId::SongGenre,chart.genre);
 gSongEntryData.set(BindingId::SongBpm,chart.initialBpm);gSongEntryData.setWide(BindingId::ChartLevelText,chart.playLevel);
 if(const auto level=bms::numericPlayLevel(chart))gSongEntryData.set(BindingId::ChartLevel,*level);
 gSongEntryData.endFrame();
 if(gSkinApplication.supports(ScreenKind::SongIntro)&&gSkinApplication.hasBox("title",ScreenKind::SongIntro)){
  const int w=std::clamp(gWindowWidth,1,1920),h=std::clamp(gWindowHeight,1,1080);
  std::error_code ec;const std::vector<uint32_t> empty;
  const auto& pixels=!chart.titleImage.empty()&&std::filesystem::is_regular_file(chart.titleImage,ec)?gSkinTitleBackdrop.render(&chart,2,{},0,100,w,h,0):empty;
  if(!pixels.empty())gSkinApplication.updateBox("title",pixels.data(),w,h,ScreenKind::SongIntro);
  else {const std::uint32_t blank=0;gSkinApplication.updateBox("title",&blank,1,1,ScreenKind::SongIntro);}
  gSkinTitleRevision=0; // Browse refresh must restore its own selected image.
 }
#endif
 gSongIntro.start();
}
bool songEntryActive(){return gSongIntro.active();}
void drawSongEntry(HDC dc){
 RECT all{0,0,gWindowWidth,gWindowHeight};FillRect(dc,&all,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
#ifdef BMS_ENABLE_SKIN_BINDINGS
 if(gSkinApplication.supports(sevenmania::skin::ScreenKind::SongIntro)&&gSkinApplication.drawDc(dc,gWindowWidth,gWindowHeight,gSongEntryData.snapshot()))return;
#endif
 gSongIntro.draw(dc);
}
