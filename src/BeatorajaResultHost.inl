// The result screen of a beatoraja / BMZ skin as the player uses it: the replay buttons, the favourite mark,
// the ranking list's scroll and the skin's own buttons. What the skin shows is filled in Main.cpp.

void changeFavorite(int index,bool wholeSong);
void saveResultReplay(int slot);

#ifdef BMS_ENABLE_SKIN_BINDINGS
std::optional<soluthm::skin::BeatorajaSelectControl> gBeatorajaResultDrag;

// The ranking slider (type 8) or the wheel: which row the list starts at.
void scrollResultRanking(std::ptrdiff_t first) {
    const auto view=irSkinView();
    const auto last=static_cast<std::ptrdiff_t>(view->rowCount?view->rowCount-1:0);
    gResultRankingOffset=static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(first,0,last));
    gResultRankingScrolled=true;
}
void dragResultRanking(float position) {
    // beatoraja ignores the very end of the slider, which would start the list after its last row.
    if(position>=0&&position<1)scrollResultRanking(static_cast<std::ptrdiff_t>(position*float(std::max<std::size_t>(1,irSkinView()->rowCount))));
}

bool beatorajaResultInput(HWND window,UINT message,WPARAM wParam,LPARAM lParam) {
    if(gBeatorajaResultDrag&&(message==WM_CAPTURECHANGED||message==WM_CANCELMODE||!gShowingResult)){
        gBeatorajaResultDrag.reset();
        return false;
    }
    if(!gShowingResult||gPlaying||gLoading||gLr2ResultScene||gSettingsWindow||gIrDialogOpen||gResultFade.active())return false;
    auto& skin=gCourseResultShown?gBeatorajaCourseResultSkin:gBeatorajaResultSkin;
    if(!skin.active())return false;
    if(message==WM_MOUSEWHEEL&&!gCourseResultShown){
        const int notches=GET_WHEEL_DELTA_WPARAM(wParam)/WHEEL_DELTA;
        if(!notches||!irSkinView()->rowCount)return false;
        scrollResultRanking(static_cast<std::ptrdiff_t>(gResultRankingOffset)-notches);
        InvalidateRect(gWindow,nullptr,FALSE);
        return true;
    }
    const bool left=message==WM_LBUTTONDOWN||message==WM_LBUTTONDBLCLK,right=message==WM_RBUTTONDOWN;
    if(!left&&!right&&!(gBeatorajaResultDrag&&(message==WM_MOUSEMOVE||message==WM_LBUTTONUP)))return false;
    POINT point{static_cast<short>(LOWORD(lParam)),static_cast<short>(HIWORD(lParam))};
    if(window!=gWindow)MapWindowPoints(window,gWindow,&point,1);
    const auto x=static_cast<float>(point.x),y=static_cast<float>(point.y);
    if(gBeatorajaResultDrag&&!left&&!right){
        dragResultRanking(gBeatorajaResultDrag->sliderPosition(x,y));
        if(message==WM_LBUTTONUP){gBeatorajaResultDrag.reset();if(GetCapture()==gWindow)ReleaseCapture();}
        InvalidateRect(gWindow,nullptr,FALSE);
        return true;
    }
    const auto control=skin.beatorajaSelectControlAt(x,y);
    if(!control)return false;
    if(control->slider){
        if(!left)return false;
        SetCapture(gWindow);
        gBeatorajaResultDrag=control;
        dragResultRanking(control->sliderPosition(x,y));
    }else if(control->action){
        // Sound volumes are the only thing a skin's function may hand back, and a result has no sliders for them.
        (void)skin.activateBeatorajaSelect(control->action,control->direction(x,y,right),gSkinData.snapshot());
    }else if(!left||gCourseResultShown||gActiveChartIndex<0||gActiveChartIndex>=static_cast<int>(gCharts.size())){
        return false;
    }else switch(control->button){
        case 19:saveResultReplay(1);break;
        case 316:case 317:case 318:saveResultReplay(control->button-314);break;
        case 90:changeFavorite(gActiveChartIndex,false);break;
        case 210:openInternetRanking();break;
        default:return false;
    }
    InvalidateRect(gWindow,nullptr,FALSE);
    return true;
}
#endif

// Keeps the play the result shows in manual slot 1-4 (Ctrl+1-4 or the skin's replay buttons). The automatic
// best / last / fewest misses / longest combo replays are separate files and stay as they are.
void saveResultReplay(int slot) {
    if(gActiveChartIndex<0||gActiveChartIndex>=static_cast<int>(gCharts.size()))return;
    auto& store=replayStore();
    const auto data=gAdaptiveReplay?gAdaptiveReplay:gManualAvailable?store.load(chartRecordId(gCharts[static_cast<std::size_t>(gActiveChartIndex)]).key,bms::ReplaySlot::Last):std::nullopt;
    const bool saved=data&&store.saveManual(*data,slot);
    if(saved)gResultReplaySaved[static_cast<std::size_t>(slot-1)]=true;
    setStatus(saved?L"리플레이 저장 완료":L"저장할 리플레이가 없습니다");
}
