void prepareSongIntro(){
 gSongIntro.reset();if(!gIntroEnabled||gActiveChartIndex<0||gActiveChartIndex>=int(gCharts.size()))return;
 const auto& chart=gCharts[gActiveChartIndex];const int gear=bms::chartLayout(chart,0,LaneLayout::defaultKeyWidth,LaneLayout::defaultScratchWidth).totalWidth();const int available=std::max(0,gWindowWidth-gear),edge=std::min(64,available/2);
 const int left=gGearPosition==0?edge:gGearPosition==2?available-edge:available/2;const int right=left+gear;
 const RECT area=left>gWindowWidth-right?RECT{16,64,left-16,gWindowHeight-32}:RECT{right+16,64,gWindowWidth-16,gWindowHeight-32};
 gSongIntro.prepare(chart,area,gIntroDuration,gCompositionPresenter.renderTarget());
}
void drawSongIntroGpu(ID2D1RenderTarget* target,int,int){if(gPlaying&&!gPaused)gSongIntro.draw(target);}
