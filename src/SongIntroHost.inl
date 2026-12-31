// Selection-time foreground. The UI owns this snapshot; no decoder-owned PCM/video is touched.
#ifdef BMS_ENABLE_SKIN_BINDINGS
soluthm::skin::SkinDataProvider gSongEntryData;

struct Lr2LaunchOptions {
 std::filesystem::path play,play5,play14,play10,play9,decide,result,select;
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
  else if(!preview&&flag==L"--lr2-play5-skin"&&options.play5.empty())
   options.play5=value;
  else if(!preview&&flag==L"--lr2-play14-skin"&&options.play14.empty())
   options.play14=value;
  else if(!preview&&flag==L"--lr2-play10-skin"&&options.play10.empty())
   options.play10=value;
  else if(!preview&&flag==L"--lr2-play9-skin"&&options.play9.empty())
   options.play9=value;
  else if(!preview&&flag==L"--lr2-decide-skin"&&options.decide.empty())
   options.decide=value;
  else if(!preview&&flag==L"--lr2-result-skin"&&options.result.empty())
   options.result=value;
  else if(!preview&&flag==L"--lr2-select-skin"&&options.select.empty())
   options.select=value;
  else if(flag==L"--resolution"&&!options.width) {
   if(value==L"640x480"){options.width=640;options.height=480;}
   else if(value==L"1280x720"){options.width=1280;options.height=720;}
   else if(value==L"1920x1080"){options.width=1920;options.height=1080;}
   else if(value==L"3840x2160"){options.width=3840;options.height=2160;}
   else return std::nullopt;
  } else return std::nullopt;
 }
 if(options.play.empty()&&options.play5.empty()&&options.play14.empty()&&options.play10.empty()&&options.play9.empty()&&((options.decide.empty()&&options.result.empty()&&options.select.empty())||options.width))return std::nullopt;
 return options;
}

soluthm::skin::lr2::ScreenData lr2SongData(const bms::Chart& chart) {
 const auto join=[](const std::wstring& first,const std::wstring& second) {
  return first.empty()?second:second.empty()?first:first+L" "+second;
 };
 soluthm::skin::lr2::ScreenData data;
 data.songText={chart.title,chart.subtitle,join(chart.title,chart.subtitle),chart.genre,
     chart.artist,chart.subartist,join(chart.artist,chart.subartist)};
 data.optionTexts[2]=displayPlayerName(); // the player's name on decide, play and result skins
 return data;
}

// The user's CUSTOMOPTION/CUSTOMFILE/CUSTOMOFFSET selections for one skin file.
soluthm::skin::lr2::SkinChoices lr2SkinChoices(const std::filesystem::path& skin) {
 try {
  if(!gSettingsFile.empty())
   return soluthm::skin::lr2::loadSkinChoices(gSettingsFile.parent_path()/L"lr2-skins.txt",skin);
 } catch(const std::exception&) {
 }
 return {};
}

// load() returns the inspected scene: made on the spot, or taken from a worker.
template<class Load>
std::unique_ptr<soluthm::skin::lr2::PreviewScene> finishLr2Screen(const std::filesystem::path& path,
    soluthm::skin::lr2::ScreenType screen,Load load) {
 if(path.empty())return {};
 if(!gCompositionEnabled) {
  reportLr2Failure(screen,path,L"GPU 렌더링을 사용할 수 없습니다");
  return {};
 }
 try {
  auto result=load();
  logLr2LoadProblems(result.diagnostics);
  if(result.scene) {
   gLr2RuntimeErrors[static_cast<std::size_t>(screen)].clear();
   return std::move(result.scene);
  }
  reportLr2Failure(screen,path,result.failure,result.diagnostics);
 } catch(const std::exception&) {
  reportLr2Failure(screen,path,L"스킨 로드 예외");
 }
 return {};
}

std::unique_ptr<soluthm::skin::lr2::PreviewScene> loadLr2Screen(const std::filesystem::path& path,
    soluthm::skin::lr2::Options options,const soluthm::skin::lr2::ScreenData& data) {
 return finishLr2Screen(path,options.screen,[&]{
  options.choices=lr2SkinChoices(path);
  return inspectLr2Scene(path,options,&data);
 });
}

// Defined in Lr2SelectHost.inl, which is included after this file.
const Lr2ChartSummary& lr2ChartSummary(size_t chartIndex);
int lr2ChartLevel(const bms::Chart& chart);

int lr2ChartKeys(bms::ChartMode mode) {
 constexpr std::array<int,11> keyCounts{0,5,7,10,14,9,0,24,4,6,8}; // Indexed by bms::ChartMode.
 return keyCounts[std::min<std::size_t>(static_cast<std::size_t>(mode),keyCounts.size()-1)];
}

// The charts of one chart's song in its key mode, easiest first.
std::vector<std::size_t> lr2SongCharts(std::size_t chartIndex) {
 std::vector<std::size_t> charts;
 if(chartIndex>=gCharts.size())return charts;
 if(const auto* song=songSiblings(static_cast<int>(chartIndex)))
  for(const auto index:song->charts)
   if(index<gCharts.size()&&gCharts[index].mode==gCharts[chartIndex].mode&&gCharts[index].difficulty>=1&&gCharts[index].difficulty<=5)
    charts.push_back(index);
 return charts;
}

// Those charts counted by difficulty 1 to 5.
int lr2GaugeCell(GrooveGaugeMode mode); // Lr2SelectHost.inl
std::array<int,5> lr2FolderCharts(std::size_t chartIndex) {
 std::array<int,5> counts{};
 for(const auto index:lr2SongCharts(chartIndex))++counts[static_cast<std::size_t>(gCharts[index].difficulty-1)];
 return counts;
}

// Their levels by difficulty 1 to 5: the first chart of each, as on the select screen; -1 where there is none.
std::array<int,5> lr2FolderLevels(std::size_t chartIndex) {
 std::array<int,5> levels{-1,-1,-1,-1,-1};
 for(const auto index:lr2SongCharts(chartIndex)) {
  auto& level=levels[static_cast<std::size_t>(gCharts[index].difficulty-1)];
  if(level<0)level=lr2ChartLevel(gCharts[index]);
 }
 return levels;
}

// The decide scene of the song being started, read while the select screen is torn down.
std::future<Lr2SceneLoad> gLr2DecideLoad;
void startLr2DecideLoad(const bms::Chart& chart) {
 using namespace soluthm::skin::lr2;
 gLr2DecideLoad={};
 if(!gCompositionEnabled||gLr2DecideFile.empty()||beatorajaSkinFile(gLr2DecideFile))return;
 auto data=lr2SongData(chart);
 std::error_code error;
 const bool stage=!chart.titleImage.empty()&&std::filesystem::is_regular_file(chart.titleImage,error);
 if(stage)data.stageImage=chart.titleImage;
 // The parser hands the stage file to finishImage when the chart has no back picture of its own.
 const bool back=!chart.finishImage.empty()&&chart.finishImage!=chart.titleImage&&
     std::filesystem::is_regular_file(chart.finishImage,error);
 if(back)data.backImage=chart.finishImage;
 DecideState state;
 state.difficulty=chart.difficulty;
 state.stageFile=stage;state.backBmp=back;
 state.courseKind=lr2CourseKind();
 for(std::size_t index=0;index<gCharts.size();++index) {
  if(&gCharts[index]!=&chart)continue;
  data.numbers.folderLevels=lr2FolderLevels(index);
  state.folderCharts=lr2FolderCharts(index);
  break;
 }
 Options options;
 options.screen=ScreenType::Decide;
 options.initialOptions=decideOptions(state);
 options.choices=lr2SkinChoices(gLr2DecideFile);
 // The images are only decoded here; the drawing thread uploads them when it prepares the scene.
 gLr2DecideLoad=std::async(std::launch::async,[path=gLr2DecideFile,options=std::move(options),data=std::move(data)] {
  const HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
  auto result=inspectLr2Scene(path,options,&data);
  if(SUCCEEDED(com))CoUninitialize();
  return result;
 });
}
// Waits for the scene, or loads it now when nothing was started for this song.
void loadLr2Decide(const bms::Chart& chart) {
 if(gLr2DecideFile.empty()||beatorajaSkinFile(gLr2DecideFile))return;
 if(!gLr2DecideLoad.valid())startLr2DecideLoad(chart);
 gLr2DecideScene=finishLr2Screen(gLr2DecideFile,soluthm::skin::lr2::ScreenType::Decide,[]{return gLr2DecideLoad.get();});
}

// A beatoraja decide skin (type 6) chosen in the LR2 decide slot. It is loaded once per file and reused for
// each song; gBeatorajaDecideOn says the current song entry shows it.
soluthm::skin::SkinApplication gBeatorajaDecideSkin;
std::filesystem::path gBeatorajaDecideSource; // the file last loaded (or that failed to load)
int gBeatorajaDecideDifficulty=-1;            // the chart difficulty it was built for
bool gBeatorajaDecideOn{};
int gBeatorajaDecideScene{};      // ms until timer 2 (fade-out) starts by itself
double gBeatorajaDecideSkipAt=-1; // scene time of the key that started the fade-out early; -1 before

bool lr2DecideShowing() {return gLoading&&songEntryActive()&&(gLr2DecideScene!=nullptr||gBeatorajaDecideOn);}

void resetBeatorajaDecide() {
 gBeatorajaDecideOn=false;
 gBeatorajaDecideSkin.clear();
 gBeatorajaDecideSource.clear();
}

bool loadBeatorajaDecide(const bms::Chart& chart) {
 using namespace soluthm::skin;
 gBeatorajaDecideOn=false;
 if(!beatorajaSkinFile(gLr2DecideFile))return false;
 // Skins pick colours and parts by difficulty while they are built (ModernChic), so a new difficulty rebuilds.
 if(gBeatorajaDecideSource!=gLr2DecideFile||gBeatorajaDecideDifficulty!=chart.difficulty) {
  gBeatorajaDecideSkin.clear();
  gBeatorajaDecideSource=gLr2DecideFile;
  gBeatorajaDecideDifficulty=chart.difficulty;
  soluthm::skin::beatoraja::setLoadDifficulty(chart.difficulty);
  const auto error=gBeatorajaDecideSkin.load(gLr2DecideFile,std::max(1,gWindowWidth),std::max(1,gWindowHeight),ScreenKind::SongIntro);
  soluthm::skin::beatoraja::setLoadDifficulty(-1);
  if(error) {
   appendSkinLog("beatoraja decide: "+error->path+": "+error->message);
   gBeatorajaDecideSkin.clear();
   reportLr2Failure(lr2::ScreenType::Decide,gLr2DecideFile,L"불러오기 실패");
  } else for(const auto& warning:gBeatorajaDecideSkin.warnings())logSkinWarning(warning);
 }
 if(!gBeatorajaDecideSkin.active())return false;
 // Stage file (-100): the chart's stage image, or a clear pixel without one.
 std::error_code ec;
 const auto& pixels=!chart.titleImage.empty()&&std::filesystem::is_regular_file(chart.titleImage,ec)?
     gSkinTitleBackdrop.render(&chart,2,{},0,100,640,480,0):std::vector<uint32_t>{};
 if(pixels.size()==640u*480u)gBeatorajaDecideSkin.updateBox("title",pixels.data(),640,480,ScreenKind::SongIntro);
 else {const std::uint32_t clear=0;gBeatorajaDecideSkin.updateBox("title",&clear,1,1,ScreenKind::SongIntro);}
 gSkinTitleRevision=0; // Browse refresh must restore its own selected image.
 gBeatorajaDecideSkin.setBeatorajaTimer(1,false);
 gBeatorajaDecideSkin.setBeatorajaTimer(2,false);
 gBeatorajaDecideSkin.enterScreen(ScreenKind::SongIntro);
 gBeatorajaDecideSkipAt=-1;
 gBeatorajaDecideOn=true;
 return true;
}

// Scene time of the first key on the LR2 decide screen that skipped it, and of the first key on the
// result screen (it shows the score update early); -1 before.
double gLr2DecideSkipAt=-1;
double gLr2ResultKeyAt=-1;

void loadLr2Result() {
 using namespace soluthm::skin::lr2;
 gLr2ResultScene.reset();
 if(!lr2SlotActive(gLr2ResultFile)||gActiveChartIndex<0||gActiveChartIndex>=static_cast<int>(gCharts.size()))return;
 const auto& chart=gCharts[gActiveChartIndex];
 auto data=lr2SongData(chart);
 auto& stats=data.numbers;
 stats.noteCount=static_cast<int>(bms::judgementNoteCount(chart));
 stats.points=gResultScore.value()/5;
 stats.exScore=gResultScore.exScore();
 stats.judgedNotes=stats.noteCount;
 stats.result=true;
 stats.maxCombo=static_cast<int>(gFeedback.maxCombo());
 stats.fastCount=gLr2Play.fastCount;stats.slowCount=gLr2Play.slowCount;
 stats.gaugeCell=lr2GaugeCell(shownGaugeMode()); // result button 40
 {
  SelectFrame labels;
  labels.laneOption=static_cast<int>(gPlayLaneOption);
  labels.laneOption2P=static_cast<int>(gPlayLaneOption2P);
  labels.dpOption=static_cast<int>(gPlayDpOption);
  data.optionTexts={{63,labels.optionText(63)},{64,labels.optionText(64)},{69,labels.optionText(69)},{70,labels.optionText(70)}};
 }
 for(std::size_t grade=0;grade<stats.judgementCounts.size();++grade)
  stats.judgementCounts[grade]=gLr2Play.counts[grade]/2;
 // Slots the play never reached stay -1.
 stats.hardGauge=survivalGauge(shownGaugeMode());
 // The record as it was before this play, for the new-record conditions.
 ResultState state;
 state.irOnline=!gIrSessionToken.empty();
 state.cleared=gResultGaugeCleared;
 state.exScore=stats.exScore;
 state.noteCount=stats.noteCount;
 state.maxCombo=stats.maxCombo;
 state.missCount=gResultScore.missCount();
 state.recordSaved=playSavesRecord();
 state.autoplay=gAutoplay;
 state.flipped=gLr2Play.flipResult;
 // The values the skin shows about the chart and this play.
 const auto chartIndex=static_cast<std::size_t>(gActiveChartIndex);
 const auto& summary=lr2ChartSummary(chartIndex);
 stats.minBpm=summary.minBpm;
 stats.maxBpm=summary.maxBpm;
 stats.bpm=chart.initialBpm;
 stats.gauge=gGrooveGauge.value();
 stats.gaugeBorder=static_cast<float>(gGrooveGauge.chartBorder());
 stats.remaining=chart.durationSeconds; // Numbers 163/164: the song's length on a result (Lunatic Vibes F).
 stats.folderLevels=lr2FolderLevels(chartIndex);
 std::error_code stageError;
 state.stageFile=!chart.titleImage.empty()&&std::filesystem::is_regular_file(chart.titleImage,stageError);
 if(state.stageFile)data.stageImage=chart.titleImage;
 state.hardGauge=stats.hardGauge;
 state.saveLamp=lr2SaveLamp(shownGaugeMode());
 state.autoScratch=gPlayAutoScratch1P;state.autoScratch2P=gPlayAutoScratch2P;
 state.stage=lr2StageOption();
 state.courseKind=lr2CourseKind();
 {
  PlayRecord thisPlay;
  thisPlay.played=true;
  thisPlay.cleared=gResultGaugeCleared;
  thisPlay.bestKnownClear=currentClearInfo(gResultGaugeCleared);
  state.clearLamp=lr2ClearLamp(&thisPlay);
 }
 state.difficulty=chart.difficulty;
 state.keys=lr2ChartKeys(chart.mode);
 state.judgeRank=chart.rankDefaulted?-1:chart.rank;
 state.bpmChange=summary.minBpm!=summary.maxBpm;
 if(gLr2Play.gaugeSamples>1) {
  stats.gaugeHistory.assign(gLr2Play.gaugeHistory.size(),-1.f);
  std::copy_n(gLr2Play.gaugeHistory.begin(),gLr2Play.gaugeSamples,stats.gaugeHistory.begin());
  if(stats.noteCount>0) {
   stats.scoreHistory.assign(gLr2Play.scoreHistory.size(),-1.f);
   for(std::size_t i=0;i<gLr2Play.gaugeSamples;++i)stats.scoreHistory[i]=50.f*gLr2Play.scoreHistory[i]/stats.noteCount;
  }
 }
 // The record is saved after this, so it still holds the best before this play.
 stats.targetExScore=currentTargetExScore(std::nullopt,stats.noteCount);
 if(const auto* record=playRecordForChart(static_cast<std::size_t>(gActiveChartIndex));record&&record->played) {
  stats.bestMaxCombo=static_cast<int>(record->maxCombo);
  if(record->bestExScore&&*record->bestExScore<=2LL*stats.noteCount)stats.bestExScore=record->bestExScore;
  stats.targetExScore=currentTargetExScore(stats.bestExScore,stats.noteCount);
  stats.bestPoints=record->bestAccuracyScore/5;
  state.played=true;
  state.bestExScore=stats.bestExScore;
  state.bestMaxCombo=stats.bestMaxCombo;
  // Counts beyond this chart's notes belong to a different version of it; leave them unrecorded.
  if(record->minMissCount&&*record->minMissCount<=stats.noteCount)stats.bestMissCount=record->minMissCount;
  state.bestMissCount=stats.bestMissCount;
  if(record->bestJudgements) {
   long long total=0;
   for(const int count:*record->bestJudgements)total+=count;
   if(total<=stats.noteCount)stats.bestJudgements=record->bestJudgements;
  }
 }
 Options options;
 options.screen=ScreenType::Result;
 options.initialOptions=resultOptions(state);
 gLr2ResultScene=loadLr2Screen(gLr2ResultFile,options,data);
 gLr2ResultStart={};
 gLr2ResultExitStart={};
 gLr2ResultKeyAt=-1;
 constexpr UINT resultFrameIntervalMs=(1000+30)/60;
 if(gLr2ResultScene&&!SetTimer(gWindow,ID_LR2_RESULT_ANIMATION,resultFrameIntervalMs,nullptr)) {
  reportLr2Failure(ScreenType::Result,gLr2ResultFile,L"결과 애니메이션 타이머 시작 실패");
  gLr2ResultScene.reset();
 }
}

// After the course's last result: the whole run on the LR2 course result skin, when one is chosen. The
// scene takes the result screen's place, so keys, fades and leaving work as they do there.
bool showLr2CourseResult() {
 using namespace soluthm::skin::lr2;
 if(gCourseResultShown||!gShowingResult||gLr2CourseResultFile.empty())return false;
 if(!gCourse.active()||gCourse.continues()||gCourse.aborted()||gCourse.totals().noteCount==0)return false;
 if(beatorajaSkinFile(gLr2CourseResultFile)) {
  // beatoraja course result skin: the normal result screen stays underneath, so keys and leaving work as there.
  gCourseResultShown=true; // the values the skin is built and drawn with are the course's from here on
  if(!enterBeatorajaCourseResultSkin()){gCourseResultShown=false;return false;}
  gLr2ResultScene.reset();
  resetResultFade();
  ShowWindow(gResultNext,SW_HIDE);
  SetFocus(gWindow);
  triggerSystemSound(gCourse.state()==bms::course::State::Cleared?bms::SystemSound::CourseClear:bms::SystemSound::CourseFail);
  InvalidateRect(gWindow,nullptr,FALSE);
  return true;
 }
 const auto& course=gCourse.course();
 const auto& totals=gCourse.totals();
 const bool cleared=gCourse.state()==bms::course::State::Cleared;
 ScreenData data;
 data.songText={course.name,L"",course.name};
 ResultState state;
 auto& stats=data.numbers;
 for(std::size_t stage=0;stage<gCourse.stageCount()&&stage<stats.courseLevels.size();++stage) {
  const int index=gCourse.chartAt(stage);
  if(index<0||index>=static_cast<int>(gCharts.size())){state.courseStages.push_back(0);continue;}
  const auto& chart=gCharts[static_cast<std::size_t>(index)];
  data.optionTexts[150+static_cast<int>(stage)]=chart.subtitle.empty()?chart.title:chart.title+L" "+chart.subtitle;
  stats.courseLevels[stage]=lr2ChartLevel(chart);
  state.courseStages.push_back(chart.difficulty>=0&&chart.difficulty<=5?chart.difficulty:0);
 }
 stats.noteCount=totals.noteCount;
 stats.judgedNotes=totals.noteCount;
 stats.exScore=totals.exScore;
 stats.points=totals.points();
 stats.maxCombo=totals.maxCombo;
 stats.judgementCounts=totals.judgements;
 stats.result=true;
 stats.gauge=gGrooveGauge.value();
 stats.gaugeBorder=static_cast<float>(gGrooveGauge.chartBorder());
 stats.hardGauge=survivalGauge(shownGaugeMode());
 stats.gaugeCell=lr2GaugeCell(shownGaugeMode());
 // The course record is saved as the result is left, so it still holds the best before this run.
 const auto record=bms::course::loadRecord(courseRecordFile(),bms::course::recordKey(course));
 if(record.cleared>0&&record.bestEx<=2LL*totals.noteCount){stats.bestExScore=record.bestEx;state.bestExScore=record.bestEx;}
 stats.targetExScore=currentTargetExScore(stats.bestExScore,totals.noteCount);
 state.played=record.played>0;
 state.cleared=cleared;
 state.exScore=totals.exScore;
 state.noteCount=totals.noteCount;
 state.maxCombo=totals.maxCombo;
 state.missCount=totals.missCount;
 state.hardGauge=stats.hardGauge;
 state.saveLamp=lr2SaveLamp(shownGaugeMode());
 state.clearLamp=cleared?state.saveLamp:1;
 state.courseKind=lr2CourseKind();
 Options options;
 options.screen=ScreenType::CourseResult;
 options.initialOptions=resultOptions(state);
 auto scene=loadLr2Screen(gLr2CourseResultFile,options,data);
 if(!scene)return false;
 if(!SetTimer(gWindow,ID_LR2_RESULT_ANIMATION,(1000+30)/60,nullptr))return false;
 gCourseResultShown=true;
 resetResultFade();
 ShowWindow(gResultNext,SW_HIDE); // a built-in stage result leaves its button behind
 SetFocus(gWindow);
 gLr2ResultScene=std::move(scene);
 gLr2ResultStart={};
 gLr2ResultExitStart={};
 gLr2ResultKeyAt=-1;
 triggerSystemSound(cleared?bms::SystemSound::CourseClear:bms::SystemSound::CourseFail);
 InvalidateRect(gWindow,nullptr,FALSE);
 return true;
}

void beginLr2ResultExit(std::chrono::steady_clock::time_point now) {
 if(gLr2ResultExitStart!=std::chrono::steady_clock::time_point{})return;
 if(gLr2ResultScene->fadeoutMilliseconds()==0) {
  leaveResult();
  return;
 }
 gLr2ResultExitStart=now;
 InvalidateRect(gWindow,nullptr,FALSE);
}

struct Lr2SelectBannerCache {
 using Image=soluthm::skin::lr2::SelectBanner;
 struct Entry {std::filesystem::path path;std::shared_ptr<const Image> image;};
 static constexpr std::size_t maxEntries=8,maxBytes=32u<<20;
 std::vector<Entry> entries;
 std::future<std::shared_ptr<const Image>> decode;
 std::filesystem::path pending;
 std::size_t bytes{};

 std::shared_ptr<const Image> lookup(const std::filesystem::path& path) {
  if(decode.valid()&&decode.wait_for(std::chrono::seconds::zero())==std::future_status::ready){
   auto image=decode.get();
   const auto size=image?image->pixels.size():0;
   while(entries.size()==maxEntries||bytes+size>maxBytes){
    if(entries.back().image)bytes-=entries.back().image->pixels.size();
    entries.pop_back();
   }
   entries.insert(entries.begin(),{std::move(pending),std::move(image)});
   bytes+=size;
  }
  if(path.empty())return {};
  const auto found=std::find_if(entries.begin(),entries.end(),[&](const Entry& entry){return entry.path==path;});
  if(found!=entries.end()){
   auto image=found->image;
   std::rotate(entries.begin(),found,found+1);
   return image;
  }
  // Keep one job in flight. Once it completes, only its matching path can use the result.
  if(!decode.valid()){
   pending=path;
   decode=std::async(std::launch::async,[path]{return soluthm::skin::lr2::PreviewScene::decodeSelectBanner(path);});
  }
  return {};
 }
} gLr2SelectBannerCache;

bool presentLr2Screen(soluthm::skin::lr2::PreviewScene& scene,double elapsed,int width,int height,
    soluthm::skin::lr2::SelectFrame* select=nullptr,const soluthm::skin::lr2::ScreenTimers& timers={},
    const soluthm::skin::lr2::PlayFrame* play=nullptr) {
 gCompositionPresenter.setModernDrawing(true);
 gCompositionPresenter.setDirectComposition(select||gDirectCompositionEnabled);
 gCompositionPresenter.setVsync(gTargetFps==vsyncFps);
 const auto requested=scene.upscale(gLr2UpscaleFilter,width,height);
 struct DrawData {soluthm::skin::lr2::PreviewScene& scene;double elapsed;soluthm::skin::lr2::SelectFrame* select;
  const soluthm::skin::lr2::ScreenTimers& timers;
  const soluthm::skin::lr2::PlayFrame* play;
  const soluthm::skin::lr2::FrameScale* upscale;};
 const auto present=[&](bool allowUpscale) {
  std::optional<frameprof::Scope<frameprof::Stage>> preparing(std::in_place,frameprof::Stage::Prepare);
  if(!gCompositionPresenter.prepare(gWindow,width,height))return false;
  auto* target=static_cast<ID2D1DeviceContext*>(gCompositionPresenter.renderTarget());
  if(!scene.prepare(target))return false;
  if(select)select->hasBanner=scene.updateSelectBanner(gLr2SelectBannerCache.lookup(select->banner));
  gCompositionPresenter.setFrameOverlay(nullptr);
  gCompositionPresenter.setFrameForeground(nullptr);
  gCompositionPresenter.setFrameIntro(nullptr);
  const bool scaled=allowUpscale&&requested&&gCompositionPresenter.setFrameUpscale(*requested,false);
  if((gShowingResult && gIrBattleEx)||(gLoading&&gPlaybackJob.active)){
   const bool previous=std::exchange(gGpuFrame,true);
   if(scaled)gCompositionPresenter.markOutputOverlayBoundary();
   drawIrBattle(gBackBufferDc);
   drawPlaybackProgress(gBackBufferDc);
   gGpuFrame=previous;
  }
  DrawData data{scene,elapsed,select,timers,play,scaled?&*requested:nullptr};
  preparing.reset();
  return gCompositionPresenter.present(gWindow,gBackBufferPixels,width,height,nullptr,0,0,0,
   {[](void* payload,ID2D1RenderTarget* drawing,int w,int h) {
   const auto& frame=*static_cast<DrawData*>(payload);
   drawing->Clear(D2D1::ColorF(D2D1::ColorF::Black));
   frame.scene.draw(static_cast<ID2D1DeviceContext*>(drawing),frame.elapsed,w,h,frame.play,
       soluthm::skin::lr2::DrawPass::All,frame.select,frame.timers,frame.upscale);
  },&data,true});
 };
 if(present(true))return true;
 return requested&&std::string_view(gCompositionPresenter.lastFailureStage())=="lr2-upscale-draw"&&present(false);
}
// The LR2 play scene before the song, while the chart loads. False leaves the black loading screen.
bool presentLr2PlayLeadIn(int width,int height) {
 auto& state=gLr2Play;
 if(!gPlaybackJob.active||!gPlaybackJob.applied||!gLr2PlayScene||gLr2GpuFailed||state.leadInFailed||songEntryActive())return false;
 if(state.leadInStart==std::chrono::steady_clock::time_point{})state.leadInStart=std::chrono::steady_clock::now();
 const auto lead=soluthm::skin::lr2::playLeadIn(state.leadInTimes,state.leadInAge(),state.loadedAt);
 auto frame=state.frame;
 frame.loaded=lead.loaded;frame.loadProgress=lead.progress;
 frame.readyAge=lead.readyAge;frame.playAge=-1;frame.elapsed=0;
 frame.laneCover=std::max(gLaneCoverPercent,gChartOptions.hidden==L"m-sudden"?gAuthoredCoverPercent:0);
 frame.laneCoverShare=soluthm::skin::lr2::laneCoverDisplay(frame.laneCover,-1,0);
 // The values the song starts with, so the loading screen does not show zeroes.
 frame.hiSpeed=gChartOptions.hiSpeed>0?gChartOptions.hiSpeed:gNoteSpeed;
 frame.gauge=gGrooveGauge.value();
 if(gActiveChartIndex>=0&&gActiveChartIndex<static_cast<int>(gCharts.size())) {
  const auto& chart=gCharts[gActiveChartIndex];
  frame.bpm=chart.initialBpm;
  const auto lanes=gLr2PlayScene->playLanes(width,height);
  if(lanes && !gChartOptions.crazy.contains(L"reverse")) {
   const int base=bms::optionJudgeLine(gChartOptions,0,(*lanes)[0].noteBottom,height);
   const int judge=bms::optionJudgeLine(gChartOptions,0,(*lanes)[0].noteBottom+ui(std::min(0,gJudgeLineOffset)),height);
   const auto numbers=bms::iidxSpeedNumbers(base,judge,judge*frame.laneCover/100.0,judge*gLaneHiddenPercent/100.0,
       speedNumberScrollRate(chart,playScrollPixelsPerSecond(chart,height),0));
   frame.greenNumber=numbers.green;
   frame.whiteNumber=numbers.white;
   frame.liftActive=numbers.lift>0;
   frame.hiddenCover=gLaneHiddenPercent>0;
   frame.adjustingCover=gControls.modifierHeld();
   frame.judgeLineOffset=float(judge-(*lanes)[0].noteBottom);
  }
 }
 if(!presentLr2Screen(*gLr2PlayScene,lead.sceneAge,width,height,nullptr,{},&frame)) {
  state.leadInFailed=true;
  return false;
 }
 // The loader waits for a paint before preparing GPU resources.
 gPlaybackJob.painted=true;
 return true;
}
// The decide clock starts when its first frame is on screen: preparing the scene's textures takes
// 150 ms or more, and starting earlier skipped the opening of the animation.
bool gLr2DecideClockPending{};
int gSongEntryDuration{};
bool presentLr2Decide(int width,int height) {
 if(gLr2DecideClockPending) {
  if(!presentLr2Screen(*gLr2DecideScene,0,width,height))return false;
  gLr2DecideClockPending=false;
  gSongIntro.start(gSongEntryDuration);
  return true;
 }
 const double elapsed=gSongIntro.elapsedMilliseconds();
 soluthm::skin::lr2::ScreenTimers timers;
 timers.fadeout=soluthm::skin::lr2::decideFadeoutAge(gLr2DecideScene->sceneMilliseconds(),elapsed,gLr2DecideSkipAt);
 timers.skip=soluthm::skin::lr2::decideSkipAge(elapsed,gLr2DecideSkipAt);
 if(gBrowseSelectedAt!=std::chrono::steady_clock::time_point{})
  timers.songBar=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-gBrowseSelectedAt).count();
 return presentLr2Screen(*gLr2DecideScene,elapsed,width,height,nullptr,timers);
}
// beatoraja MusicDecide: timer 1 once input is accepted, timer 2 (fade-out) at the scene time or on a key,
// and the song starts when the fade-out ends.
bool presentBeatorajaDecide(int width,int height) {
 using namespace soluthm::skin;
 if(!gBeatorajaDecideSkin.active()||!gCompositionEnabled)return false;
 gCompositionPresenter.setModernDrawing(false,true);
 gCompositionPresenter.setDirectComposition(true);
 gCompositionPresenter.setVsync(gTargetFps==vsyncFps);
 if(!gCompositionPresenter.prepare(gWindow,width,height))return false;
 auto* target=gCompositionPresenter.renderTarget();
 if(!gLr2DecideClockPending) {
  const double elapsed=gSongIntro.elapsedMilliseconds();
  const auto times=gBeatorajaDecideSkin.beatorajaSceneTimes(ScreenKind::SongIntro);
  if(elapsed>=times.input)gBeatorajaDecideSkin.setBeatorajaTimer(1,true);
  if(elapsed>=gBeatorajaDecideScene)gBeatorajaDecideSkin.setBeatorajaTimer(2,true);
 }
 if(!target||!gBeatorajaDecideSkin.prepareGpu(target,gSongEntryData.snapshot()))return false;
 gCompositionPresenter.setFrameOverlay(nullptr);
 gCompositionPresenter.setFrameForeground(nullptr);
 gCompositionPresenter.setFrameIntro(nullptr);
 const bool oldGpu=std::exchange(gGpuFrame,true);
 drawPlaybackProgress(gBackBufferDc);
 gGpuFrame=oldGpu;
 const bool shown=gCompositionPresenter.present(gWindow,gBackBufferPixels,width,height,nullptr,0,0,0,
     {[](void*,ID2D1RenderTarget* drawing,int w,int h) {
         drawing->Clear(D2D1::ColorF(D2D1::ColorF::Black));
         gBeatorajaDecideSkin.drawGpuAll(float(w),float(h));
     },nullptr,true});
 // As with the LR2 decide screen, the clock starts once the first frame (and its texture upload) is done.
 if(shown&&gLr2DecideClockPending) {
  gLr2DecideClockPending=false;
  gSongIntro.start(gSongEntryDuration);
 }
 return shown;
}
#endif
void beginSongEntry(const bms::Chart& chart){
 int duration=SongIntroOverlay::kFixedMilliseconds;
 gSongIntro.reset();
#ifdef BMS_ENABLE_SKIN_BINDINGS
 gLr2DecideScene.reset();
 gBeatorajaDecideOn=false;
#endif
 if(!gIntroEnabled)return;
 gSongIntro.prepare(chart,RECT{0,0,gWindowWidth,gWindowHeight},SongIntroOverlay::kFixedMilliseconds,nullptr);
#ifdef BMS_ENABLE_SKIN_BINDINGS
 loadLr2Decide(chart);
 gLr2DecideSkipAt=-1;
 // #SCENETIME, then timer 2 for #FADEOUT.
 if(gLr2DecideScene&&gLr2DecideScene->sceneMilliseconds()>0)
  duration=soluthm::skin::lr2::decideDuration(gLr2DecideScene->sceneMilliseconds(),gLr2DecideScene->fadeoutMilliseconds());
 if(loadBeatorajaDecide(chart)) {
  const auto times=gBeatorajaDecideSkin.beatorajaSceneTimes(soluthm::skin::ScreenKind::SongIntro);
  gBeatorajaDecideScene=times.scene>0?times.scene:3000; // beatoraja's default scene length
  duration=gBeatorajaDecideScene+std::max(0,times.fadeout);
 }
 using namespace soluthm::skin;
 gSongEntryData.beginFrame(ScreenKind::SongIntro);
 gSongEntryData.setWide(BindingId::SongTitle,chart.title);gSongEntryData.setWide(BindingId::SongSubtitle,chart.subtitle);
 gSongEntryData.setWide(BindingId::SongArtist,chart.artist);gSongEntryData.setWide(BindingId::SongGenre,chart.genre);
 gSongEntryData.set(BindingId::SongBpm,chart.initialBpm);gSongEntryData.setWide(BindingId::ChartLevelText,chart.playLevel);
 if(const auto level=bms::numericPlayLevel(chart))gSongEntryData.set(BindingId::ChartLevel,*level);
 gSongEntryData.setWide(BindingId::SongFullTitle,chart.subtitle.empty()?chart.title:chart.title+L" "+chart.subtitle);
 gSongEntryData.setWide(BindingId::SongSubartist,chart.subartist);
 gSongEntryData.setWide(BindingId::SongFullArtist,chart.subartist.empty()?chart.artist:chart.artist+L" "+chart.subartist);
 gSongEntryData.endFrame();
 captureBeatorajaTableTexts(gSongEntryData,&chart);
 if(gBeatorajaDecideOn) {
  BeatorajaPlayState state;if(gCourse.active()){state.courseStage=int(gCourse.stage());state.courseFinal=gCourse.finalStage();}
  state.keyMode=beatorajaKeyMode(chart.mode);
  state.difficulty=chart.difficulty;
  state.judgeRank=std::clamp(chart.rank,0,4); // 180-184: the chart's #RANK, as on the select and play screens
  fillBeatorajaChartOptions(state,chart);
  state.hasBga=!chart.bga.empty()||!chart.fallbackVideo.empty();
  state.bgaEnabled=gBgaBrightness>0;
  state.gaugeType=beatorajaGaugeType(playGaugeMode());
  gSongEntryData.setBeatorajaPlay(state);
 }
 if(gSkinApplication.supports(ScreenKind::SongIntro)&&gSkinApplication.hasBox("title",ScreenKind::SongIntro)){
  const int w=std::clamp(gWindowWidth,1,1920),h=std::clamp(gWindowHeight,1,1080);
  std::error_code ec;const std::vector<uint32_t> empty;
  const auto& pixels=!chart.titleImage.empty()&&std::filesystem::is_regular_file(chart.titleImage,ec)?gSkinTitleBackdrop.render(&chart,2,{},0,100,w,h,0):empty;
  if(!pixels.empty())gSkinApplication.updateBox("title",pixels.data(),w,h,ScreenKind::SongIntro);
  else {const std::uint32_t blank=0;gSkinApplication.updateBox("title",&blank,1,1,ScreenKind::SongIntro);}
  gSkinTitleRevision=0; // Browse refresh must restore its own selected image.
 }
#endif
 gSongIntro.start(duration);
#ifdef BMS_ENABLE_SKIN_BINDINGS
 gSongEntryDuration=duration;
 gLr2DecideClockPending=gLr2DecideScene!=nullptr||gBeatorajaDecideOn;
#endif
}
bool songEntryActive(){return gSongIntro.active();}
// An LR2 decide screen with #SKIP ends early on a key once that many milliseconds (and #STARTINPUT) have
// passed: timer 3 starts and the screen closes #FADEOUT later.
bool skipSongEntry(){
 if(!gSongIntro.active())return false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
 if(gBeatorajaDecideOn) {
  // beatoraja: a key after the input time starts the fade-out (timer 2) unless it already runs.
  const double elapsed=gSongIntro.elapsedMilliseconds();
  const auto times=gBeatorajaDecideSkin.beatorajaSceneTimes(soluthm::skin::ScreenKind::SongIntro);
  if(gLr2DecideClockPending||elapsed<times.input||gBeatorajaDecideSkipAt>=0||elapsed>=gBeatorajaDecideScene)return false;
  gBeatorajaDecideSkipAt=elapsed;
  gBeatorajaDecideSkin.setBeatorajaTimer(2,true);
  if(times.fadeout<=0)gSongIntro.reset();
  else gSongIntro.shorten(elapsed+times.fadeout);
  return true;
 }
 if(!gLr2DecideScene){gSongIntro.reset();return true;} // the built-in intro has nothing to fade
 const auto& scene=*gLr2DecideScene;
 const double elapsed=gSongIntro.elapsedMilliseconds();
 if(!soluthm::skin::lr2::decideCanSkip(scene.skipMilliseconds(),scene.startInputMilliseconds(),scene.sceneMilliseconds(),elapsed,gLr2DecideSkipAt))
  return false;
 if(scene.fadeoutMilliseconds()<=0) {
  gSongIntro.reset();
  return true;
 }
 gLr2DecideSkipAt=elapsed;
 gSongIntro.shorten(elapsed+scene.fadeoutMilliseconds());
 return true;
#else
 gSongIntro.reset();
 return true;
#endif
}
void drawSongEntry(HDC dc){
 RECT all{0,0,gWindowWidth,gWindowHeight};FillRect(dc,&all,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
#ifdef BMS_ENABLE_SKIN_BINDINGS
 if(gSkinApplication.supports(soluthm::skin::ScreenKind::SongIntro)&&gSkinApplication.drawDc(dc,gWindowWidth,gWindowHeight,gSongEntryData.snapshot()))return;
#endif
 gSongIntro.draw(dc);
}
