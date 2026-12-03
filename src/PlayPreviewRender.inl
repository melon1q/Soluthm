// Enter starts the song as soon as it is ready; hi-speed and cover are the play's controls (ControlHost.inl).
bool previewKey(WPARAM key){
 if(key!=VK_RETURN)return false;
 gPlayPreview.requested=gPlaybackLoad.canStart();return true;
}
void drawPreviewNotes(HDC dc){
 const auto widths=bms::chartDeckWidths(gCharts[gActiveChartIndex],gUiScale);const int w=widths.key,scratch=widths.scratch;
 const auto base=bms::chartLayout(gCharts[gActiveChartIndex],0,w,scratch);const int available=std::max(0,gWindowWidth-base.totalWidth()),edge=std::min(ui(64),available/2);
 const int left=gGearPosition==0?edge:gGearPosition==2?available-edge:available/2;
 const auto lanes=bms::chartLayout(gCharts[gActiveChartIndex],left,w,scratch);
 const int judge=bms::optionJudgeLine(gChartOptions,gPlayhead,judgementLineY(gWindowHeight),gWindowHeight),guard=judge*gLaneCoverPercent/100;
 for(int lane=0;lane<lanes.laneCount();++lane){const int index=lanes.separatorIndex(lane);if(index>=0&&gLaneSeparators[static_cast<size_t>(index)]){const int x=lanes.left(lane);drawLaneSeparator(dc,{x,0,x+1,judge},judge);}}
 const RECT clip{left,std::max(PLAYFIELD_TOP,guard),left+lanes.totalWidth(),judge};
 const double speed=270*bms::ui::scrollScale(gWindowHeight)*(gChartOptions.hiSpeed>0?gChartOptions.hiSpeed:gNoteSpeed)*bms::speedAt(gCharts[gActiveChartIndex],gPlayhead),time=gPlayPreview.seconds();
 // One whole chord traverses the field, followed by a short empty interval.
 const double travel=std::max(0,judge-PLAYFIELD_TOP)+gNoteHeight*2;
 const double duration=travel/std::max(.001,speed);
 const double phase=std::fmod(time,duration+.35);
 const double y=PLAYFIELD_TOP-gNoteHeight+phase*speed;
 if(gControls.held(bms::input::Button::Start)&&phase<=duration)for(int lane=0;lane<std::min(lanes.laneCount(),PlayPreview::kLanes);++lane){
  if(!gPlayPreview.group[lane]||y+gNoteHeight<clip.top||y>=judge)continue;
  fillGameRectSubpixel(dc,lanes.left(lane),y,lanes.right(lane),y+gNoteHeight,gPalette[gLaneColors[static_cast<size_t>(lanes.colorSlot(lane))]].color,clip);
 }
 if(!gPlaybackLoad.canStart()){
  RECT info{left,std::max(0,judge-ui(48)),left+lanes.totalWidth(),judge-ui(8)};
  SetTextColor(dc,RGB(230,230,230));SetBkMode(dc,TRANSPARENT);
  DrawTextW(dc,L"LOADING...",-1,&info,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
 }
}
