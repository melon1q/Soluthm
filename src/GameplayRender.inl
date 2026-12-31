void drawGameScreen(HDC dc, const soluthm::skin::lr2::FrameScale* upscale) {
    gCompositionPresenter.setFrameIntro(nullptr);
    HUD_SCOPE(GamePaint);
    BMS_TRACE_ZONE("Game render CPU and GPU submission");
    RECT client{}; GetClientRect(gWindow, &client);
    const int canvasWidth=upscale?upscale->width:gWindowWidth;
    const int canvasHeight=upscale?upscale->height:gWindowHeight;
    const double renderScale=upscale?bms::ui::viewport(canvasWidth,canvasHeight).scale:gUiScale;
    const auto ui=[renderScale](int pixels) { return bms::ui::scaled(pixels,renderScale); };
    const int defaultNoteHeight=upscale?ui(kFixedNoteHeight):gNoteHeight;
    if(upscale)client={0,0,canvasWidth,canvasHeight};
    ++gFpsFrameCount;
    const auto fpsNow = std::chrono::steady_clock::now();
    const double fpsElapsed = std::chrono::duration<double>(fpsNow - gFpsEpoch).count();
    if (fpsElapsed >= 1.0) {
        gMeasuredFps = static_cast<unsigned>(std::lround(gFpsFrameCount / fpsElapsed));
        gFpsFrameCount = 0;
        gFpsEpoch = fpsNow;
    }
    const int selected = gActiveChartIndex;
    if (selected < 0 || selected >= static_cast<int>(gCharts.size())) {
        fillRect(dc, client, RGB(10, 14, 21));
        return;
    }
    const auto& chart = gCharts[static_cast<size_t>(selected)];
    const int laneWidth=bms::chartDeckWidths(chart,renderScale).key;
    const int scratchWidth=bms::chartDeckWidths(chart,renderScale).scratch;
    const auto gearLayout=bms::chartLayout(chart,0,laneWidth,scratchWidth);
    const int gearWidth = gearLayout.totalWidth();
    const int edgeInset = std::min(ui(64), std::max(0, (canvasWidth - gearWidth) / 2));
    const int available = std::max(0, canvasWidth - gearWidth);
    int fieldX = gGearPosition == 0 ? edgeInset : gGearPosition == 2 ? std::max(edgeInset, available - edgeInset) : available / 2;
    struct RenderLayout : LaneLayout {
        std::array<std::pair<int,int>,bms::maxLanes> edges{};
        bool authored{};
        int extent{};
        int left(int lane) const {return authored&&lane>=0&&lane<bms::maxLanes?edges[lane].first:LaneLayout::left(lane);}
        int right(int lane) const {return authored&&lane>=0&&lane<bms::maxLanes?edges[lane].second:LaneLayout::right(lane);}
        int width(int lane) const {return right(lane)-left(lane);}
        int totalWidth() const {return authored?extent:LaneLayout::totalWidth();}
    } layout{bms::chartLayout(chart,fieldX,laneWidth,scratchWidth)};
    bool lr2Play=false;
    bool beatorajaPlay=false;
    int top=PLAYFIELD_TOP;
    std::array<int,bms::maxLanes> beatorajaNoteHeight{};
    int normalJudgeY=judgementLineY(canvasHeight);
    [[maybe_unused]] int beatorajaBaseJudgeY=normalJudgeY; // the skin's own judge line before LIFT
#ifdef BMS_ENABLE_SKIN_BINDINGS
    const auto lr2Lanes=gGpuFrame&&gLr2PlayScene&&!gLr2GpuFailed?
        gLr2PlayScene->playLanes(canvasWidth,canvasHeight):std::nullopt;
    if(lr2Lanes) {
        lr2Play=layout.authored=true;
        fieldX=canvasWidth;
        int right=0;
        normalJudgeY=(*lr2Lanes)[0].noteBottom;
        for(std::size_t lane=0;lane<lr2Lanes->size();++lane) {
            const auto& edge=(*lr2Lanes)[lane];
            layout.edges[lane]={edge.left,edge.right};
            fieldX=std::min(fieldX,edge.left);
            right=std::max(right,edge.right);
        }
        layout.extent=right-fieldX;
        if(upscale)gCompositionPresenter.drawPlayLayersAtOutput([](ID2D1RenderTarget* target,int width,int height) {
            if(gLr2PlayScene)gLr2PlayScene->draw(static_cast<ID2D1DeviceContext*>(target),gLr2Play.frame.playAge+gLr2Play.sceneLead,
                width,height,&gLr2Play.frame,soluthm::skin::lr2::DrawPass::OutputBeforeNotes,nullptr,{},nullptr,true);
        });
        gCompositionPresenter.setFrameOverlay([](ID2D1RenderTarget* target,int width,int height) {
            if(gLr2PlayScene)gLr2PlayScene->draw(static_cast<ID2D1DeviceContext*>(target),gLr2Play.frame.playAge+gLr2Play.sceneLead,
                width,height,&gLr2Play.frame,gCompositionPresenter.drawsPlayLayersAtOutput()
                    ?soluthm::skin::lr2::DrawPass::NativeBeforeNotes:soluthm::skin::lr2::DrawPass::BeforeNotes);
        });
        gCompositionPresenter.setFrameForeground([](ID2D1RenderTarget* target,int width,int height) {
            if(gLr2PlayScene)gLr2PlayScene->draw(static_cast<ID2D1DeviceContext*>(target),gLr2Play.frame.playAge+gLr2Play.sceneLead,
                width,height,&gLr2Play.frame,soluthm::skin::lr2::DrawPass::AfterNotes,nullptr,{},nullptr,
                gCompositionPresenter.drawsPlayLayersAtOutput());
        });
    }
    else {
        const auto* screen=gSkinApplication.screenLayout(soluthm::skin::ScreenKind::Play);
        if(screen&&screen->playfield&&screen->playfield->keyMode==beatorajaKeyMode(chart.mode)){
            const auto& playfield=*screen->playfield;
            const auto view=bms::ui::viewport(canvasWidth,canvasHeight,screen->resolution.width,screen->resolution.height);
            double left=screen->resolution.width,right=0;
            for(const auto& lane:playfield.lanes){
                if(lane.width<=0)continue;
                left=std::min(left,lane.x);
                right=std::max(right,lane.x+lane.width);
            }
            auto anchor=bms::ui::inferAxis(left,right-left,screen->resolution.width);
            if(anchor==bms::ui::Anchor::Stretch)anchor=bms::ui::Anchor::Center;
            const double offsetX=bms::ui::anchorOffset(anchor,view.extraX),offsetY=view.extraY/2;
            const auto x=[&](double value){return static_cast<int>(std::lround(offsetX+value*view.scale));};
            const auto y=[&](double value){return static_cast<int>(std::lround(offsetY+value*view.scale));};
            layout.authored=beatorajaPlay=true;
            fieldX=x(left);
            layout.extent=std::max(1,x(right)-fieldX);
            beatorajaBaseJudgeY=std::clamp(y(playfield.judgeY),1,std::max(1,canvasHeight));
            top=std::clamp(y(playfield.top),0,beatorajaBaseJudgeY-1);
            // LIFT: a negative judge-line offset raises the judge line in skin pixels, as the skin's lift offset does.
            normalJudgeY=std::clamp(y(playfield.judgeY+std::min(0,gJudgeLineOffset)),top+1,beatorajaBaseJudgeY);
            for(std::size_t i=0;i<playfield.lanes.size();++i){
                const auto& lane=playfield.lanes[i];
                if(lane.width<=0){layout.edges[i]={fieldX,fieldX};beatorajaNoteHeight[i]=defaultNoteHeight;continue;}
                const int start=x(lane.x);
                layout.edges[i]={start,std::max(start+1,x(lane.x+lane.width))};
                beatorajaNoteHeight[i]=lane.noteHeight>0?std::max(1,static_cast<int>(std::lround(lane.noteHeight*view.scale))):defaultNoteHeight;
            }
        }
    }
#endif
    const int lr2Lift = lr2Play ? ui(std::min(0,gJudgeLineOffset)) : 0;
    const int judgeY=bms::optionJudgeLine(gChartOptions,gPlayhead,normalJudgeY+lr2Lift,canvasHeight);
    const bool reverse=gChartOptions.crazy.contains(L"reverse");
    const int coverSetting=std::max(gLaneCoverPercent,gChartOptions.hidden==L"m-sudden"?gAuthoredCoverPercent:0);
    const auto noteY=[&](double distance){return judgeY+(reverse?distance:-distance);};
    const int fieldBottom=reverse?canvasHeight:(beatorajaPlay?std::max(top,judgeY):judgeY+ui(38));
    const double drawNow = bms::drawSeconds(gPlayhead, gTimingOffsets, playbackTimingScale());
    double pixelsPerSecond = playScrollPixelsPerSecond(chart, canvasHeight);
    gEffectiveSpeed=gChartOptions.hiSpeed>0?gChartOptions.hiSpeed:gNoteSpeed;
    // Smooth only the user's multiplier. BPM changes still follow the chart immediately.
    const bool floating=gGreenTarget && gChartOptions.hiSpeed<=0;
    const double requested=floating?600.0/gGreenTarget:gEffectiveSpeed;
    const double ratio=gSpeedTransition.sample(requested)/requested;
    // FLOATING: hold the green number (visible time = green/600 s) over the lane left open by SUDDEN+ and
    // HIDDEN. It follows the scroll rate at this moment (current BPM and SCROLL, or 1 under CONSTANT), like
    // IIDX floating. REVERSE draws no cover, so its whole lane counts. A manual chart HI-SPEED wins.
    // A sudden drop of that rate is followed gradually, so notes on screen stay there (FloatingSpeed.h).
    if(gGreenTarget && gChartOptions.hiSpeed<=0){
        const double visible=reverse?canvasHeight-judgeY:(judgeY-top)*std::max(0,100-coverSetting-gLaneHiddenPercent)/100.0;
        const double lane=reverse?canvasHeight-judgeY:(judgeY-top)*std::max(0,100-coverSetting)/100.0;
        const double timing=playbackTimingScale();
        const double rate=speedNumberScrollRate(chart,1.0,drawNow)/timing;
        // Lanes crossed per unit of scroll position when the spacing is sized for a scroll rate of 1.
        const double laneRate=lane>0?visible*600.0/(timing*gGreenTarget*lane):0;
        if(gFloatingRateChart!=&chart||gFloatingRateFix!=gHiSpeedFix){
            gFloatingRateChart=&chart;gFloatingRateFix=gHiSpeedFix;gFloatingRate.reset();
        }
        const double speed=pixelsPerSecond*timing*gFloatingRate.next(rate,drawNow,playScrollPosition(chart,drawNow),laneRate);
        if(speed>0 && visible>0){
            const double factor=visible*600.0/(speed*gGreenTarget);
            pixelsPerSecond*=factor;
            gEffectiveSpeed*=factor;
        }
    }

    pixelsPerSecond*=ratio;
    gEffectiveSpeed*=ratio;
    // Built-in gear on the hybrid renderer. REVERSE stays on the CPU: its deck has to cover the notes.
    const bool builtInGpuNotes=gGpuNotes&&hybridRendererEnabled&&gGpuFrame&&!lr2Play&&!beatorajaPlay&&!reverse&&
        dc==gBackBufferDc&&gBackBufferPixels;
    // The gear column is kept in bands, each uploaded again only when what is painted into it changes: above the key
    // beams, the beams, the deck (every time: the turntable spins) and the gauge and text under it. Guide options add
    // moving lines, and LINEMOVE would move the bands themselves every frame.
    const bool banded=builtInGpuNotes&&!gJudgeArea&&!gPlayBpmGuide&&!gPractice.enabled&&!gPaused&&
        !gChartOptions.crazy.contains(L"linemove")&&!gChartOptions.crazy.contains(L"linemove2");
    // Beam top, just above the scratch rim, and below the deck panel.
    gGearBandCuts=banded?std::array<int,3>{judgeY-std::max(1,judgeY/2),judgeY-std::max(2,ui(4)),
        std::min(canvasHeight-1,judgeY+ui(112)+4)}:std::array<int,3>{};
    gGearStaticKey={coverSetting,gLaneHiddenPercent,judgeY};
    gGearBandStamp.reset();

    // Native right-side placement represents 2P. For imported SP skins use the authored scratch position.
    const bool viewerScratchRight=layout.authored&&gearLayout.players==1&&!gearLayout.keyboard&&!gearLayout.popn&&!gearLayout.scratchless&&
        layout.width(0)>0&&layout.width(1)>0 ? layout.left(0)>layout.left(1) : gGearPosition==2;

    if(lr2Play)fillRect(dc,client,RGB(0,0,0));
    else { BMS_PERF_SCOPE(bgaMs); HUD_SCOPE(Backdrop);drawBgaBackplate(dc, chart, client, fieldX, laneWidth, top, judgeY, scratchWidth, nullptr, layout.totalWidth(), viewerScratchRight); }
#ifdef BMS_ENABLE_SKIN_BINDINGS
    bool playSkinDcPrepared=false;
    if (lr2Play || beatorajaPlay) {
        const int baseJudgeY = lr2Play ? normalJudgeY : beatorajaBaseJudgeY;
        const int unliftedY = bms::optionJudgeLine(gChartOptions, gPlayhead, baseJudgeY, canvasHeight);
        const double fullLane = reverse ? canvasHeight - unliftedY : std::max(0, unliftedY - top);
        const double liftedLane = reverse ? canvasHeight - judgeY : std::max(0, judgeY - top);
        const double suddenPixels = reverse ? 0 : liftedLane * coverSetting / 100.0;
        const double hiddenPixels = reverse ? 0 : liftedLane * gLaneHiddenPercent / 100.0;
        const double screenSpeed = speedNumberScrollRate(chart, pixelsPerSecond, drawNow);
        const auto numbers = bms::iidxSpeedNumbers(fullLane, liftedLane, suddenPixels, hiddenPixels, screenSpeed);
        if (lr2Play) {
            auto& frame = gLr2Play.frame;
            frame.greenNumber = numbers.green;
            frame.whiteNumber = numbers.white;
            frame.liftActive = numbers.lift > 0;
        } else {
            gBeatorajaSpeedNumbers = numbers;
            const double uncovered = std::max(0.0, liftedLane - hiddenPixels);
            gBeatorajaDurationWithoutCoverMs = screenSpeed > 0 ? uncovered / screenSpeed * 1000 : 0;
            gBeatorajaDurationMs = screenSpeed > 0 ? std::max(0.0, uncovered - suddenPixels) / screenSpeed * 1000 : 0;
            if (!gGpuFrame) playSkinDcPrepared=drawAppliedSkinDc(dc,soluthm::skin::SkinDrawPass::BeforeNotes);
        }
    }
#endif
    if (!lr2Play && !beatorajaPlay && dc == gBackBufferDc && gBackBufferPixels) {
        BMS_PERF_SCOPE(beamsMs);
        GdiFlush();
        const auto beams=gKeyBeams.draw(static_cast<uint32_t*>(gBackBufferPixels), gBackBufferWidth, gBackBufferHeight, fieldX, laneWidth, judgeY, gPlayhead, scratchWidth);
        if(gGearBandStamp) {
            auto stamp=*gGearBandStamp;
            for(std::size_t lane=0;lane<beams.size();++lane)stamp[10+lane/4]|=static_cast<int64_t>(beams[lane]&0xffff)<<(lane%4*16);
            gCompositionPresenter.setRegionStamp(1,stamp);
        }
    }
    const bms::TempoEvent* tempo = chart.tempos.empty() ? nullptr : &chart.tempos.front();
    const auto nextTempo = std::upper_bound(chart.tempos.begin(), chart.tempos.end(), gPlayhead,
        [](double time, const bms::TempoEvent& event) { return time < event.timeSeconds; });
    if (nextTempo != chart.tempos.begin()) tempo = &*std::prev(nextTempo);
    {
    BMS_PERF_SCOPE(hudMs);
    // A beatoraja skin draws its own lane dividers, so the built-in setting would double them.
    for (int lane = 0; !lr2Play && !beatorajaPlay && !gChartOptions.crazy.contains(L"dark") && !gChartOptions.crazy.contains(L"dark2") && lane < layout.laneCount(); ++lane) {
        const int index = layout.separatorIndex(lane);
        if (index < 0 || !gLaneSeparators[static_cast<size_t>(index)]) continue;
        const int x = layout.left(lane);
        const RECT separator{ x, 0, x + 1, canvasHeight };
        drawLaneSeparator(dc,separator,judgeY);
    }
    RECT judge{ fieldX, judgeY, fieldX + layout.totalWidth(), judgeY + 3 };
    if(!lr2Play){
        fillRect(dc, judge, RGB(248, 250, 252));
        if(beatorajaPlay&&gGpuFrame)
            gCompositionPresenter.rectangle(float(judge.left),float(judge.top),float(judge.right),float(judge.bottom),RGB(248,250,252));
    }
    }

    const double scrollPosition = playScrollPosition(chart, drawNow);
    const double visibleBehind = 42.0 * renderScale / std::max(0.001,std::abs(pixelsPerSecond));
    const int tallestNote=beatorajaPlay?*std::max_element(beatorajaNoteHeight.begin(),beatorajaNoteHeight.end()):defaultNoteHeight;
    const double visibleAhead = (std::max(judgeY-top,fieldBottom-judgeY) + tallestNote) / std::max(0.001,std::abs(pixelsPerSecond));
    const double firstVisiblePosition = scrollPosition - visibleBehind - 0.01;
    const double lastVisiblePosition = scrollPosition + visibleAhead;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(lr2Play) {
        auto& state=gLr2Play;
        auto& frame=state.frame;
        const auto age=[](double since){return since<0?-1.:std::max(0.,(gPlayhead-since)*1000);};
        frame.elapsed=std::max(0.,gPlayhead-state.start);
        frame.remaining=std::max(0.,chart.durationSeconds-gPlayhead);
        frame.playAge=frame.elapsed*1000;
        frame.readyAge=frame.playAge+state.readyLead;
        frame.loaded=true;frame.loadProgress=1.f;
        const bool hideJudge=gChartOptions.crazy.contains(L"hidjudge");
        frame.judge=hideJudge?-1:state.judge;
        frame.judgementAge=frame.judge<0?-1:age(state.judgeAt);
        frame.judge2P=hideJudge?-1:state.judge2P;
        frame.judgementAge2P=frame.judge2P<0?-1:age(state.judgeAt2P);
        for(std::size_t lane=0;lane<state.keyOn.size();++lane) {
            const int mapped=soluthm::skin::lr2::lr2Lane(state.type,static_cast<int>(lane));
            if(mapped<0)continue;
            const auto skin=static_cast<std::size_t>(mapped);
            frame.keyOn[skin]=gPressed[lane]?age(state.keyOn[lane]):-1;
            frame.keyOff[skin]=gPressed[lane]?-1:age(state.keyOff[lane]);
            frame.bomb[skin]=age(state.bomb[lane]);
            frame.hold[skin]=gHolds[lane].active()?std::max(0.,(laneJudgePlayhead(static_cast<int>(lane))-gHolds[lane].startSeconds())*1000):-1;
        }
        // A ghost battle: the 2P lanes, judge letters and gauge play back what the ghost did.
        const bool ghost=gGhost&&!gGhostTimeline.empty()&&soluthm::skin::lr2::isBattleScreen(state.type);
        if(ghost) {
            gGhostTimeline.seek(gPlayhead);
            for(std::size_t lane=0;lane<bms::ghostLaneCount;++lane) {
                const int mapped=soluthm::skin::lr2::lr2Lane(state.type,static_cast<int>(lane+8));
                if(mapped<0)continue;
                const auto skin=static_cast<std::size_t>(mapped);
                const auto& played=gGhostTimeline.lane(lane);
                frame.keyOn[skin]=played.pressed?age(played.keyOn):-1;
                frame.keyOff[skin]=played.pressed?-1:age(played.keyOff);
                frame.bomb[skin]=age(played.bomb);
                frame.hold[skin]=played.hold.active()?std::max(0.,(judgePlayhead()-played.hold.startSeconds())*1000):-1;
            }
            const auto& now=gGhostTimeline.state();
            frame.judge2P=hideJudge?-1:now.judge;
            frame.judgementAge2P=frame.judge2P<0?-1:age(now.judgeAt);
        }
        frame.combo=static_cast<int>(gFeedback.combo());
        frame.maxCombo=static_cast<int>(gFeedback.maxCombo());
        for(std::size_t grade=0;grade<frame.judgementCounts.size();++grade)
            frame.judgementCounts[grade]=state.counts[grade]/2;
        frame.emptyPoors=gResultScore.emptyPoorCount();
        frame.noteCount=state.noteCount;
        frame.exScore=gResultScore.exScore();
        frame.judgedNotes=0;
        for(const int units:state.counts)frame.judgedNotes+=units/2;
        frame.bestExScore=state.bestExScore;
        frame.targetExScore=currentTargetExScore(state.bestExScore,state.noteCount);
        frame.scoreGraph=state.scoreGraph;
        frame.bgaExtended=state.bgaExtended; // options 30/31
        frame.autoplay=gAutoplay; // Options 32/33 and the skin's SRC_AUTO_* notes.
        frame.autoScratch=gPlayAutoScratch1P;frame.autoScratch2P=gPlayAutoScratch2P;
        gLr2PlayScene->setAutoplay(frame.autoplay);
        // Turntables turn steadily, a turn every two seconds, and three times as fast while scratched.
        if(state.turntableAt>=0&&gPlayhead>state.turntableAt)
            for(std::size_t side=0;side<state.turntableAngle.size();++side) {
                const bool scratched=frame.keyOn[side*10]>=0;
                state.turntableAngle[side]=static_cast<float>(std::fmod(state.turntableAngle[side]+
                    (gPlayhead-state.turntableAt)*180.*(scratched?3:1),360.));
            }
        state.turntableAt=gPlayhead;
        frame.turntableAngle=state.turntableAngle;
        if(state.fullComboAt<0&&frame.noteCount>0&&frame.judgedNotes>=frame.noteCount&&
           frame.judgementCounts[3]+frame.judgementCounts[4]==0)state.fullComboAt=gPlayhead;
        frame.fullComboAge=age(state.fullComboAt);
        frame.failedAge=frame.fadeoutAge=-1;
        if(state.endingClockPending) {state.endingAt=std::chrono::steady_clock::now();state.endingClockPending=false;}
        if(state.endingAt!=std::chrono::steady_clock::time_point{})
            (state.endingFailed?frame.failedAge:frame.fadeoutAge)=
                std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-state.endingAt).count();
        frame.points=gResultScore.value()/5;
        frame.bpm=tempo?tempo->bpm:chart.initialBpm;
        // The beat phase follows the current tempo only; it is not re-anchored at tempo changes.
        const double beat=frame.bpm>0?60000./frame.bpm:0;
        frame.rhythmAge=beat>0?std::fmod(frame.playAge,beat):-1;
        frame.minBpm=state.minBpm;
        frame.maxBpm=state.maxBpm;
        frame.hiSpeed=gEffectiveSpeed;
        frame.laneCover=coverSetting;
        if(state.allJudgedAt<0&&frame.noteCount>0&&frame.judgedNotes>=frame.noteCount&&
           std::none_of(std::begin(gHolds),std::end(gHolds),[](const auto& hold){return hold.active();}))
            state.allJudgedAt=gPlayhead;
        frame.laneCoverShare=lr2LaneCoverShare(frame.laneCover);
        frame.gauge=gGrooveGauge.value();
        if(state.previousGauge>=0&&frame.gauge>state.previousGauge)state.gaugeUpAt=gPlayhead;
        if(frame.gauge>=100&&state.previousGauge<100)state.gaugeFullAt=gPlayhead;
        if(frame.gauge<100)state.gaugeFullAt=-1;
        state.previousGauge=frame.gauge;
        frame.gaugeIncreaseAge=age(state.gaugeUpAt);
        frame.gaugeMaxAge=age(state.gaugeFullAt);
        frame.hardGauge=survivalGauge(shownGaugeMode());
        frame.judgeTiming=gTimingOffsets.judgeMs; // Realtime auto judge moves it during the play.
        frame.finishAge=age(state.allJudgedAt);
        frame.poorBga=gPlayhead<gMissBgaUntil;
        frame.fastSlow=state.fastSlow;
        frame.fastCount=state.fastCount;frame.slowCount=state.slowCount;
        frame.hiddenCover=gLaneHiddenPercent>0;
        frame.adjustingCover=gControls.modifierHeld()&&!gPaused;
        frame.replay=replaying();
        frame.judgeLineOffset=float(judgeY-normalJudgeY);
        frame.hasLongNotes=state.hasLongNotes;
        frame.difficulty=chart.difficulty;
        frame.keys=soluthm::skin::lr2::playKeys(state.type);
        frame.battle=soluthm::skin::lr2::isBattleScreen(state.type);
        frame.ghost=ghost;
        // The two panels: the copies of a BATTLE chart, or in a ghost battle the player and the ghost.
        const BattleTally::Side mine{gResultScore,static_cast<int>(gFeedback.combo()),static_cast<int>(gFeedback.maxCombo())};
        if(frame.battle)
            for(int index=0;index<2;++index) {
                const auto& tally=!ghost?gBattleTally.side(index):index==0?mine:gGhostTimeline.state().side;
                auto& side=frame.sides[static_cast<std::size_t>(index)];
                auto& fullComboAt=state.sideFullComboAt[static_cast<std::size_t>(index)];
                if(fullComboAt<0&&tally.fullCombo())fullComboAt=gPlayhead;
                side.judgementCounts=tally.score.judgementCounts();
                side.emptyPoors=tally.score.emptyPoorCount();
                side.combo=tally.combo;side.maxCombo=tally.maxCombo;
                side.points=tally.score.value()/5;
                side.exScore=tally.score.exScore();
                side.noteCount=tally.score.noteCount();
                side.judgedNotes=tally.judgedNotes();
                side.fullComboAge=age(fullComboAt);
            }
        if(ghost) {
            const auto& now=gGhostTimeline.state();
            auto& side=frame.sides[1];
            side.gauge=now.gauge;side.hardGauge=now.hardGauge;
            side.gaugeIncreaseAge=age(now.gaugeUpAt);side.gaugeMaxAge=age(now.gaugeFullAt);
            frame.fastSlow[1]=now.fastSlow;
        }
        const auto bgaOutput=playBgaOutput();
        frame.hasBga=bgaOutput.hasContent(!chart.bga.empty()||!chart.fallbackVideo.empty());
        frame.bgaEnabled=bgaOutput.visible(bgaShownBrightness())&&!gLr2PlayScene->disablesBga();
        frame.bgaButton=gBgaBrightness<=0?0:gBgaAutoOnly?2:1;
        frame.bga=nullptr;
        if(frame.hasBga&&frame.bgaEnabled&&gLr2PlayScene->hasBga()) {
            const auto canvas=playBgaCanvas(canvasWidth,canvasHeight,upscale);
            std::uint64_t revision=0;
            drawBgaBackplate(dc,chart,canvas,fieldX,laneWidth,top,judgeY,scratchWidth,&revision,layout.totalWidth(),viewerScratchRight);
            if(revision)frame.bga=gLr2PlayScene->updateBga(static_cast<const uint32_t*>(gBgaBackplatePixels),
                canvas.right,canvas.bottom,revision);
        }
        state.visibleMeasures.clear();
        const auto& positions=state.measurePositions;
        for(auto bar=std::lower_bound(positions.begin(),positions.end(),firstVisiblePosition);
            bar!=positions.end()&&*bar<=lastVisiblePosition;++bar) {
            const double offset=noteY((*bar-scrollPosition)*pixelsPerSecond)-judgeY;
            if(judgeY+offset>=top&&judgeY+offset<=(reverse?fieldBottom:judgeY))
                state.visibleMeasures.push_back(static_cast<float>(offset));
        }
        frame.measureOffsets=state.visibleMeasures;
    }
#endif
    const bool fullScan=chart.nonMonotonicScroll || pixelsPerSecond<=0 || gChartOptions.speedEffect!=L"off";
    const auto firstNote = fullScan?chart.notes.begin():std::lower_bound(chart.notes.begin(), chart.notes.end(), firstVisiblePosition,
        [&](const bms::Note& note, double position) { return playScrollPosition(chart, note.timeSeconds) < position; });
    // Non-7K modes: when the skin provides the gear, its 7K button textures are the deck; the plain engine deck would cover them.
    bool skinGearDeck=false, externalGearDeck=false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    skinGearDeck=skinGearForMode(bms::gearModeIndex(chart.mode));
    externalGearDeck=skinGearDeck&&gSkinApplication.hasExternalGear();
#endif
    const bool plainDeck=beatorajaPlay||((chart.mode!=bms::ChartMode::SevenKey && chart.mode!=bms::ChartMode::Unknown)&&!skinGearDeck);
    // GPU notes are drawn over the CPU pixels, so they stop where the deck was painted over them before.
    const bool cpuDeck=!externalGearDeck&&!gChartOptions.crazy.contains(L"dark2")&&
        (plainDeck||chart.mode==bms::ChartMode::SevenKey||chart.mode==bms::ChartMode::Unknown);
    const int noteDeckTop=judgeY+(plainDeck?ui(4):std::max(1,static_cast<int>(std::lround(4*gUiScale))));
    const RECT noteBounds{ fieldX, top, fieldX + layout.totalWidth(), builtInGpuNotes&&cpuDeck?std::min(fieldBottom,noteDeckTop):fieldBottom };
    const bool directRaster = dc == gBackBufferDc && gBackBufferPixels;
    gGpuNotePass = gGpuFrame && directRaster && (!hybridRendererEnabled || lr2Play || beatorajaPlay);
    int noteClip = 0;
    if (directRaster) { BMS_PERF_SCOPE(syncMs);HUD_SCOPE(GdiSync); GdiFlush(); }
    else {
        noteClip = SaveDC(dc);
        IntersectClipRect(dc, noteBounds.left, noteBounds.top, noteBounds.right, noteBounds.bottom);
    }
    // Visits the entries of a time-ordered list that fall inside the visible scroll range.
    const auto walk=[&](const auto& list,const auto& time,const auto& visit) {
        const bool ordered=!chart.nonMonotonicScroll&&pixelsPerSecond>0;
        auto it=ordered?std::lower_bound(list.begin(),list.end(),firstVisiblePosition,
            [&](const auto& item,double position){return playScrollPosition(chart,time(item))<position;}):list.begin();
        for(;it!=list.end();++it){
            if(ordered&&playScrollPosition(chart,time(*it))>lastVisiblePosition)break;
            visit(it);
        }
    };
    const auto eventTime=[](const auto& item){return item.timeSeconds;};
    // A BPM change is a tempo entry whose value differs from the one before it.
    const auto walkBpmChanges=[&](const auto& visit) {
        walk(chart.tempos,eventTime,[&](auto it){
            if(it!=chart.tempos.begin()&&std::prev(it)->bpm!=it->bpm&&it->timeSeconds>drawNow)visit(*it);
        });
    };
    const auto walkStops=[&](const auto& visit) {
        walk(chart.stops,eventTime,[&](auto it){if(it->timeSeconds>drawNow)visit(*it);});
    };
    bool skinBpmLine=false,skinStopLine=false; // the beatoraja skin draws that guide line itself
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(beatorajaPlay){
        const auto* screen=gSkinApplication.screenLayout(soluthm::skin::ScreenKind::Play);
        const auto& field=*screen->playfield;
        const auto scale=bms::ui::viewport(canvasWidth,canvasHeight,screen->resolution.width,screen->resolution.height).scale;
        double left=screen->resolution.width;
        for(const auto& lane:field.lanes)if(lane.width>0)left=std::min(left,lane.x);
        const auto drawMarkers=[&](std::size_t kind,double seconds) {
            const double position=playScrollPosition(chart,seconds);
            const auto y=noteY((position-scrollPosition)*pixelsPerSecond);
            if(y<top||y>fieldBottom)return;
            for(std::size_t i=0;i<field.markers[kind].size();++i){
                const auto& marker=field.markers[kind][i];
                const auto& dst=marker.destination;
                const auto x=static_cast<int>(std::lround(fieldX+(dst.x-left)*scale));
                const auto right=x+std::max(1,static_cast<int>(std::lround(dst.width*scale)));
                const auto markerY=y+dst.y*scale;
                drawNoteImage(dc,gNoteImages.marker(kind,i),x,markerY,right,markerY+dst.height*scale,noteBounds,marker.opacity);
            }
        };
        if(!field.markers[0].empty())walk(chart.measureTimes,[](double time){return time;},
            [&](auto it){drawMarkers(0,*it);});
        // As in beatoraja: measure lines always, BPM / STOP lines with the guide or in practice, time lines in practice.
        skinBpmLine=!field.markers[1].empty();
        skinStopLine=!field.markers[2].empty();
        if(gPlayBpmGuide&&skinBpmLine)walkBpmChanges([&](const auto& event){drawMarkers(1,event.timeSeconds);});
        if(gPlayBpmGuide&&skinStopLine)walkStops([&](const auto& event){drawMarkers(2,event.timeSeconds);});
        if(gPractice.enabled&&!field.markers[3].empty()){
            const auto start=std::max(0.,std::floor(gPlayhead)-2);
            const auto end=std::min(chart.durationSeconds,start+std::min(120.,visibleAhead+4.));
            for(double second=start;second<=end;++second)drawMarkers(3,second);
        }
    }
#endif
    if(gJudgeArea) {
        // JUDGE AREA (beatoraja): on every lane, from the judge line toward the coming notes, see-through bands
        // for the early PGREAT, GREAT, GOOD, BAD and empty POOR windows. A band ends where a note that close in
        // time is drawn now, so it follows hi-speed, BPM and SCROLL. Under the notes and the lane cover.
        static constexpr std::array<COLORREF,5> colors{RGB(0,0,255),RGB(0,255,0),RGB(255,255,0),RGB(255,128,0),RGB(255,0,0)};
        const double scale=playbackTimingScale();
        for(int lane=0;lane<layout.laneCount();++lane) {
            if(layout.width(lane)<=0)continue;
            const auto windows=judgeAreaWindows(chart,lane);
            double inner=judgeY;
            for(std::size_t band=0;band<windows.size();++band) {
                const double outer=noteY((playScrollPosition(chart,drawNow+windows[band]/1000*scale)-scrollPosition)*pixelsPerSecond);
                const auto low=static_cast<LONG>(std::lround(std::min(inner,outer))),high=static_cast<LONG>(std::lround(std::max(inner,outer)));
                const RECT area{std::max<LONG>(layout.left(lane),noteBounds.left),std::max<LONG>(low,top),
                    std::min<LONG>(layout.right(lane),noteBounds.right),std::min<LONG>(high,fieldBottom)};
                if(area.top<area.bottom)fillGameRectBlend(dc,area,colors[band],32/255.0,noteBounds);
                inner=outer;
            }
        }
    }
    if(gPlayBpmGuide) {
        // The coming BPM changes (green, label on the left half) and STOPs (yellow, right half), in beatoraja's colours.
        const HFONT font=!upscale&&gPracticeHudFont?gPracticeHudFont:gSmallFont;
        const int middle=fieldX+layout.totalWidth()/2;
        const int labelHeight=std::max(18,ui(22));
        const auto guide=[&](double seconds,const std::wstring& label,COLORREF color,bool skinLine,bool rightHalf) {
            const double y=noteY((playScrollPosition(chart,seconds)-scrollPosition)*pixelsPerSecond);
            if(y<top||y>fieldBottom)return;
            const int lineY=static_cast<int>(std::lround(y));
            if(!skinLine)fillGameRect(dc,{fieldX,lineY,fieldX+layout.totalWidth(),lineY+std::max(1,ui(2))},color,noteBounds);
            if(lineY-labelHeight<top)return;
            const int left=rightHalf?middle:fieldX;
            const RECT bounds{left+ui(4),lineY-labelHeight,left+layout.totalWidth()/2,lineY};
            if(directRaster) {
                GdiFlush();
                if(gTextRaster.draw(gGpuFrame?nullptr:static_cast<uint32_t*>(gBackBufferPixels),gBackBufferWidth,gBackBufferHeight,
                    label,bounds,font,color,1.0,drawLeftTextBody,false,
                    gGpuFrame?TextRasterCache::GpuDraw(queueGpuTextOverSkin):TextRasterCache::GpuDraw{},true))return;
            }
            drawLeftTextBody(dc,label,bounds,font,color);
        };
        walkBpmChanges([&](const auto& event) {
            guide(event.timeSeconds,L"BPM"+std::to_wstring(static_cast<int>(event.bpm)),RGB(0,192,0),skinBpmLine,false);
        });
        walkStops([&](const auto& event) {
            guide(event.timeSeconds,L"STOP "+std::to_wstring(std::lround(event.value*1000))+L"ms",RGB(192,192,0),skinStopLine,true);
        });
    }
    {
    BMS_PERF_SCOPE(notesMs);
    size_t visibleNotes = 0;
    const bool useNoteImages = !gNoteImages.empty();
    const std::size_t noteCommands=gCompositionPresenter.commandCount();
    if(builtInGpuNotes) {
        gNoteImages.prepareGpu(gCompositionPresenter.renderTarget());
        gGpuNotePass=gNearestNotes=true;
    }
    // beatoraja note sprites loop on wall time (divx x divy frames per `cycle`).
    gNoteImages.setAnimationTime(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count());
    std::uint32_t hiddenLanes = 0; // lane auto play's lanes, when their notes are not to be drawn
    {
        // BMZ note.auto images apply to the lanes AUTO SCRATCH plays (not to full autoplay).
        std::uint32_t autoLanes = 0;
        if (gPlayAutoScratch && !gAutoplay)
            for (int lane = 0; lane < bms::maxLanes; ++lane) if (autoPlayedLane(lane)) autoLanes |= 1u << lane;
        gNoteImages.setAutoLanes(autoLanes);
        if (gHideAutoLanes) hiddenLanes = autoLanes;
        if (gGhost && bms::hasScratch(chart.mode)) hiddenLanes &= 0xffu; // lanes 8-15 show the ghost's notes
    }
    const auto laneHidden = [&](int lane) { return lane >= 0 && lane < bms::maxLanes && (hiddenLanes >> lane & 1); };
    const bool star = gChartOptions.crazy.contains(L"star");
    const bool dark = gChartOptions.crazy.contains(L"dark2");
#ifdef BMS_ENABLE_SKIN_BINDINGS
    using soluthm::skin::lr2::PlayNotePart;
    const auto lr2Note=[&](int lane,PlayNotePart part,int x,double y,int right,double bottom,
                           const RECT& bounds,float opacity,double heldMs=-1) {
        if(!lr2Play||star||right<=x||bottom<=y)return false;
        const auto sprite=gLr2PlayScene->noteSprite(lane,std::max(0.,gPlayhead*1000),part,heldMs);
        return sprite.bitmap&&gCompositionPresenter.bitmapSprite(sprite.bitmap,
            D2D1::RectF(float(x),float(y),float(right),float(bottom)),opacity,&bounds,
            D2D1::RectF(sprite.x,sprite.y,sprite.x+sprite.width,sprite.y+sprite.height));
    };
#endif
    const auto drawLongNote = [&](int lane,int x, int right, double headY, double tailY, int height,
        double fallbackTop, double fallbackBottom, COLORREF color, bool textured, bool scratch, int colorIndex,
        float opacity, const LongNoteHold* hold = nullptr,bool hcn=false) {
        if(laneHidden(lane))return;
        const bool held=hold!=nullptr;
        const bool shapedLane=beatorajaPlay&&lane>=0&&(lane<8||chart.mode==bms::ChartMode::Keyboard24);
        RECT clip=noteBounds;
        if(shapedLane){
            if(!reverse){headY-=height;tailY-=height;fallbackTop-=height;fallbackBottom-=height;}
        }
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if(lr2Lanes&&lane>=0&&lane<16) {
            const auto& geometry=(*lr2Lanes)[lane];
            height=geometry.noteHeight;
            const auto shift=geometry.noteBottom-normalJudgeY-height;
            headY+=shift;tailY+=shift;fallbackTop+=shift;fallbackBottom+=shift;
            if(!reverse)clip.bottom=std::min(clip.bottom,static_cast<LONG>(judgeY+geometry.noteBottom-normalJudgeY));
        }
#else
        (void)lane;
#endif
        // While held, the long note uses its held images (they fall back to the normal ones).
        const auto bodyTick = static_cast<long long>(std::floor(gPlayhead * gNoteImages.bodyFps(held)));
        const auto image = [&](NotePart part) {
            if(textured&&hcn&&shapedLane){
                const auto hcnPart=part==NotePart::LongStart?NotePart::HcnStart:part==NotePart::LongEnd?NotePart::HcnEnd:
                    !held?NotePart::HcnBody:gPressed[lane]?NotePart::HcnActive:NotePart::HcnDamage;
                if(const auto* selected=gNoteImages.find(hcnPart,scratch,colorIndex,bodyTick,lane))return selected;
            }
            if (held) part = part == NotePart::LongBody ? NotePart::HeldBody : part == NotePart::LongEnd ? NotePart::HeldEnd : NotePart::HeldStart;
            return textured ? gNoteImages.find(part, scratch, colorIndex, bodyTick, beatorajaPlay?lane:-1) : nullptr;
        };
        const auto drawPart=[&](NotePart part,double y,double bottom) {
#ifdef BMS_ENABLE_SKIN_BINDINGS
            const auto lr2Part=part==NotePart::LongBody?(held?PlayNotePart::HeldBody:PlayNotePart::Body):
                part==NotePart::LongEnd?PlayNotePart::End:PlayNotePart::Start;
            const double heldMs=held?std::max(0.,(laneJudgePlayhead(lane)-hold->startSeconds())*1000):-1;
            if(lr2Note(lane,lr2Part,x,y,right,bottom,clip,opacity,heldMs))return true;
#endif
            return drawNoteImage(dc,image(part),x,y,right,bottom,clip,opacity);
        };
        if (!drawPart(NotePart::LongBody,std::min(headY,tailY),std::max(headY,tailY))) {
            fillGameRectSubpixel(dc, x, fallbackTop, right, fallbackBottom,
                RGB(GetRValue(color) / 2, GetGValue(color) / 2, GetBValue(color) / 2), clip);
        }
        if ((textured||lr2Play) && tailY != headY) {
            const double tailTop = tailY < headY ? tailY : std::max(headY, tailY - height);
            drawPart(NotePart::LongEnd,tailTop,tailTop+height);
        }
        if (drawPart(NotePart::LongStart,headY,headY+height))return;
        if (held) fillGameRect(dc, {x, static_cast<LONG>(headY), right, static_cast<LONG>(headY) + height}, color, clip);
        else fillGameRectSubpixel(dc, x, headY, right, headY + height, color, clip);
    };
    // part is Tap for a playable note, or Processed / Hidden for the optional marks of judged and invisible notes.
    auto drawNote = [&](const bms::Note& note, NotePart part = NotePart::Tap) {
        const bool mark = part != NotePart::Tap;
        const double notePosition = playScrollPosition(chart, note.timeSeconds);
        double distance=(notePosition-scrollPosition)*pixelsPerSecond;
        distance*=bms::optionVisualSpeed(gChartOptions,note,gPlayhead,gFeedback.combo(),distance);
        const auto visual=bms::optionNoteVisual(gChartOptions,note,gPlayhead,distance);distance=visual.distance;
        const double visibility=bms::optionVisibility(gChartOptions,distance,gPlayhead);
        int x=layout.left(note.lane),right=layout.right(note.lane);
        const int shift=static_cast<int>(visual.shift*layout.width(note.lane));x+=shift;right+=shift;
        const int inset=static_cast<int>((right-x)*(1-visual.scale)/2);x+=inset;right-=inset;
        int baseNoteHeight=defaultNoteHeight;
        double headY=noteY(distance);
        RECT tapBounds=noteBounds;
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if(lr2Lanes&&!note.longNote()&&note.lane>=0&&note.lane<16) {
            const auto& lane=(*lr2Lanes)[note.lane];
            baseNoteHeight=lane.noteHeight;
            headY+=lane.noteBottom-normalJudgeY-lane.noteHeight;
            if(!reverse)tapBounds.bottom=std::min(tapBounds.bottom,
                static_cast<LONG>(judgeY+lane.noteBottom-normalJudgeY));
        }
#endif
        if(beatorajaPlay&&note.lane>=0&&note.lane<bms::maxLanes)baseNoteHeight=beatorajaNoteHeight[note.lane];
        const int noteHeight=std::max(1,static_cast<int>(baseNoteHeight*visual.scale));
        if(beatorajaPlay&&!reverse&&!note.longNote())headY-=noteHeight;
        double tailY=headY;
        if(note.longNote())tailY=noteY((playScrollPosition(chart,note.timeSeconds+note.lengthSeconds)-scrollPosition)*pixelsPerSecond);
        const double drawTop=note.longNote()?std::min(headY,tailY):headY;
        const double drawBottom=note.longNote()?std::max(headY+noteHeight,tailY):headY+noteHeight;
        if(drawBottom<top || drawTop>fieldBottom)return false;
        if(visibility<=0||laneHidden(note.lane))return true;
        const int colorIndex = gLaneColors[static_cast<size_t>(layout.colorSlot(note.lane))];
        COLORREF color = gPalette[colorIndex].color;
        if(star)color=RGB(static_cast<int>((std::sin(gPlayhead*12)+1)*127),static_cast<int>((std::sin(gPlayhead*12+2)+1)*127),static_cast<int>((std::sin(gPlayhead*12+4)+1)*127));
        if(!mark && (gChartOptions.crazy.contains(L"clone") || gChartOptions.crazy.contains(L"clone2") || gChartOptions.crazy.contains(L"s-clone"))) {
            const auto shadow=RGB(GetRValue(color)/3,GetGValue(color)/3,GetBValue(color)/3);
            const int copies=gChartOptions.crazy.contains(L"s-clone")?6:gChartOptions.crazy.contains(L"clone2")?3:1;
            for(int copy=0;copy<copies;++copy){const int dx=copy==0?0:(copy%2?1:-1)*(right-x)/2;const double y=headY-(reverse?-1:1)*(24+copy*12)*renderScale;fillGameRectSubpixel(dc,x+dx,y,right+dx,y+noteHeight,shadow,noteBounds);}
        }
        const double intensity = visibility * (dark ? 0.5 : 1.0);
        if(dark || visibility<1)color=RGB(GetRValue(color)*intensity,GetGValue(color)*intensity,GetBValue(color)*intensity);
        const bool textured = useNoteImages && !star;
        const bool scratch = textured && bms::isScratchLane(chart, note.lane);
        float opacity = static_cast<float>(std::clamp(intensity, 0.0, 1.0));
        // A mark uses the skin's own image when it has one, otherwise a faint copy of the tap note.
        if(mark) {
            if(textured && drawNoteImage(dc, gNoteImages.find(part, scratch, colorIndex, 0, beatorajaPlay?note.lane:-1),
                x, headY, right, headY + noteHeight, tapBounds, opacity))return true;
            opacity*=0.4f;
            color=RGB(GetRValue(color)*2/5,GetGValue(color)*2/5,GetBValue(color)*2/5);
        }
        const bool spin = !mark && gChartOptions.crazy.contains(L"spin");
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if(!note.longNote()&&!spin&&
            lr2Note(note.lane,PlayNotePart::Tap,x,headY,right,headY+noteHeight,tapBounds,opacity))return true;
#endif
        if(note.longNote()) {
            drawLongNote(note.lane,x,right,headY,tailY,noteHeight,drawTop,drawBottom,color,textured,scratch,colorIndex,
                opacity,nullptr,note.mode==bms::LongNoteMode::HCN);
        } else if(spin) {
            const auto& rotated=noteEffects::rotated(right-x,noteHeight,gPlayhead,color);
            const int left=x+(right-x-rotated.size)/2,topY=static_cast<int>(std::lround(headY))+(noteHeight-rotated.size)/2;
            if(gGpuFrame)gCompositionPresenter.sprite(rotated.pixels.data(),rotated.size,rotated.size,left,topY,rotated.size,rotated.size,rotated.id,1,true,&noteBounds);
            else if(directRaster)noteEffects::draw(static_cast<uint32_t*>(gBackBufferPixels),gBackBufferWidth,gBackBufferHeight,rotated,left,topY,noteBounds);
        } else if (!textured || !drawNoteImage(dc, gNoteImages.find(NotePart::Tap, scratch, colorIndex, 0, beatorajaPlay?note.lane:-1),
            x, headY, right, headY + noteHeight, tapBounds, opacity)) {
            fillGameRectSubpixel(dc,x,headY,right,headY+noteHeight,color,tapBounds);
        }
        return true;
    };
    // Invisible (key sound only) notes, drawn under the playable ones until they reach the judge line.
    if (gShowHiddenNotes) {
        for (auto it = std::upper_bound(chart.invisible.begin(), chart.invisible.end(), drawNow,
                 [](double time, const bms::HiddenNote& hidden) { return time < hidden.timeSeconds; });
             it != chart.invisible.end(); ++it) {
            if (!fullScan && playScrollPosition(chart, it->timeSeconds) > lastVisiblePosition) break;
            if (it->lane < 0 || it->lane >= bms::maxLanes || layout.width(it->lane) <= 0) continue;
            drawNote(bms::Note{it->lane, it->timeSeconds}, NotePart::Hidden);
        }
    }
    for (auto it = firstNote; it != chart.notes.end(); ++it) {
        const double notePosition = playScrollPosition(chart, it->timeSeconds);
        if (!fullScan && notePosition > lastVisiblePosition) break;
        const size_t i = static_cast<size_t>(it - chart.notes.begin());
        if (gHit[i]) {
            // An already judged tap note stays visible until it reaches the judge line.
            if (gMarkProcessedNotes && !it->longNote() && it->timeSeconds > drawNow) drawNote(*it, NotePart::Processed);
            continue;
        }
        ++visibleNotes;
        drawNote(*it);
    }
    if (!fullScan) {
        if (gLongNoteIndex.data != chart.notes.data() || gLongNoteIndex.size != chart.notes.size()) {
            gLongNoteIndex = {chart.notes.data(), chart.notes.size(), {}};
            double latestTail = -std::numeric_limits<double>::infinity();
            for (size_t i = 0; i < chart.notes.size(); ++i) {
                const auto& note = chart.notes[i];
                if (!note.longNote()) continue;
                latestTail = std::max(latestTail, note.timeSeconds + note.lengthSeconds);
                gLongNoteIndex.entries.push_back({i, latestTail});
            }
        }
        const size_t firstIndex = static_cast<size_t>(firstNote - chart.notes.begin());
        const auto& entries = gLongNoteIndex.entries;
        auto entry = std::lower_bound(entries.begin(), entries.end(), firstVisiblePosition,
            [&](const auto& item, double position) { return playScrollPosition(chart, item.latestTail) < position; });
        for (; entry != entries.end(); ++entry) {
            const size_t i = entry->index;
            if (i >= firstIndex) break;
            if (gHit[i]) continue;
            const auto& note = chart.notes[i];
            if (playScrollPosition(chart, note.timeSeconds + note.lengthSeconds) < firstVisiblePosition) continue;
            ++visibleNotes;
            drawNote(note);
        }
    }
    // Missed or released long notes remain visible until their body has scrolled
    // out of the playfield; their judgement and score are already finalized.
    for(auto it=gLingeringLongNotes.begin();it!=gLingeringLongNotes.end();) {
        if(*it>=chart.notes.size() || !drawNote(chart.notes[*it]))it=gLingeringLongNotes.erase(it);
        else {++visibleNotes;++it;}
    }
    // A ghost battle draws the chart again on the 2P lanes, as far as the ghost has not played it.
    bool ghostNotes=false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    ghostNotes=lr2Lanes&&gGhost&&!gGhostTimeline.empty();
#endif
    if(ghostNotes) {
        gGhostTimeline.seek(gPlayhead);
        const auto drawGhost=[&](std::size_t i) {
            if(chart.notes[i].lane>=8||!gGhostTimeline.noteShown(i))return;
            auto copy=chart.notes[i];copy.lane+=8;
            drawNote(copy);
        };
        for (auto it = firstNote; it != chart.notes.end(); ++it) {
            if (!fullScan && playScrollPosition(chart, it->timeSeconds) > lastVisiblePosition) break;
            drawGhost(static_cast<size_t>(it - chart.notes.begin()));
        }
        if (!fullScan) // long notes whose head has passed, as above
            for (auto entry = std::lower_bound(gLongNoteIndex.entries.begin(), gLongNoteIndex.entries.end(), firstVisiblePosition,
                     [&](const auto& item, double position) { return playScrollPosition(chart, item.latestTail) < position; });
                 entry != gLongNoteIndex.entries.end() && entry->index < static_cast<size_t>(firstNote - chart.notes.begin()); ++entry) {
                const auto& note = chart.notes[entry->index];
                if (playScrollPosition(chart, note.timeSeconds + note.lengthSeconds) >= firstVisiblePosition) drawGhost(entry->index);
            }
    }
    auto firstMine = chart.mines.begin(), lastMine = chart.mines.end();
    if (!fullScan && firstMine != lastMine) {
        double margin = tallestNote;
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if (lr2Lanes) for (const auto& lane : *lr2Lanes)
            margin = std::max(margin, double(std::abs(lane.noteBottom - normalJudgeY) + lane.noteHeight));
#endif
        const double reach = (std::max(std::abs(fieldBottom - judgeY), std::abs(top - judgeY)) + margin) / pixelsPerSecond;
        firstMine = std::lower_bound(firstMine, lastMine, scrollPosition - reach,
            [&](const auto& mine, double position) { return playScrollPosition(chart, mine.timeSeconds) < position; });
        lastMine = std::upper_bound(firstMine, lastMine, scrollPosition + reach,
            [&](double position, const auto& mine) { return position < playScrollPosition(chart, mine.timeSeconds); });
    }
    const auto drawMine=[&](const bms::MineNote& mine) {
        if(laneHidden(mine.lane))return;
        double y=noteY((playScrollPosition(chart,mine.timeSeconds)-scrollPosition)*pixelsPerSecond);
        int height=defaultNoteHeight;
        if(beatorajaPlay&&mine.lane>=0&&mine.lane<bms::maxLanes){
            height=beatorajaNoteHeight[mine.lane];
            if(!reverse)y-=height;
        }
        RECT clip=noteBounds;
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if(lr2Lanes&&mine.lane>=0&&mine.lane<16) {
            const auto& geometry=(*lr2Lanes)[mine.lane];
            height=geometry.noteHeight;
            y+=geometry.noteBottom-normalJudgeY-height;
            if(!reverse)clip.bottom=std::min(clip.bottom,static_cast<LONG>(judgeY+geometry.noteBottom-normalJudgeY));
        }
#endif
        if(y+height<top || y>fieldBottom)return;
        const int left=layout.left(mine.lane),right=layout.right(mine.lane);
#ifdef BMS_ENABLE_SKIN_BINDINGS
        if(lr2Note(mine.lane,PlayNotePart::Mine,left,y,right,y+height,clip,1))return;
#endif
        if (!useNoteImages || !drawNoteImage(dc, gNoteImages.find(NotePart::Mine, false, -1, 0, beatorajaPlay?mine.lane:-1),
            left,y,right,y+height,clip)) {
            fillGameRectSubpixel(dc,left,y,right,y+height,RGB(255,48,96),clip);
        }
    };
    for (auto it = firstMine; it != lastMine; ++it) {
        const size_t i = static_cast<size_t>(it - chart.mines.begin());
        if (i >= gMineHit.size() || !gMineHit[i]) drawMine(*it);
        // The ghost's copy goes once the song has passed it.
        if (ghostNotes && it->lane < 8 && it->timeSeconds > judgePlayhead()) { auto copy=*it; copy.lane+=8; drawMine(copy); }
    }
    // Held notes must be drawn independently of the start-time visibility range:
    // their head can be many seconds in the past while the tail is still above us.
    const auto drawHeld=[&](const bms::Note& note,const LongNoteHold& hold) {
        const int x = layout.left(note.lane);
        const int right = layout.right(note.lane);
        const double tailY=noteY((playScrollPosition(chart,note.timeSeconds+note.lengthSeconds)-scrollPosition)*pixelsPerSecond);
        const double clippedTail=std::clamp(tailY,static_cast<double>(reverse?judgeY:top),static_cast<double>(reverse?fieldBottom:judgeY));
        const int colorIndex = gLaneColors[static_cast<size_t>(layout.colorSlot(note.lane))];
        const COLORREF color = gPalette[colorIndex].color;
        const double imageTail = reverse ? std::max(tailY, double(judgeY)) : std::min(tailY, double(judgeY));
        const int height=beatorajaPlay&&note.lane>=0&&note.lane<bms::maxLanes?beatorajaNoteHeight[note.lane]:defaultNoteHeight;
        drawLongNote(note.lane,x, right, judgeY, imageTail, height, std::min(clippedTail, double(judgeY)),
            std::max(clippedTail,double(judgeY)),color,useNoteImages,useNoteImages&&bms::isScratchLane(chart,note.lane),
            colorIndex,1.0f,&hold,note.mode==bms::LongNoteMode::HCN);
    };
    for (const auto& hold : gHolds)
        if (hold.active()) drawHeld(chart.notes[hold.noteIndex()],hold);
    if (ghostNotes)
        for (size_t lane = 0; lane < bms::ghostLaneCount; ++lane) {
            const auto& hold = gGhostTimeline.lane(lane).hold;
            if (!hold.active()) continue;
            auto copy=chart.notes[hold.noteIndex()];copy.lane+=8;
            drawHeld(copy,hold);
        }
    // A cleanly released long note keeps its remaining body, inactive, until the tail reaches the line.
    for(auto it=gReleasedLongNotes.begin();it!=gReleasedLongNotes.end();) {
        if(*it>=chart.notes.size()){it=gReleasedLongNotes.erase(it);continue;}
        const auto& note=chart.notes[*it];
        const double tailY=noteY((playScrollPosition(chart,note.timeSeconds+note.lengthSeconds)-scrollPosition)*pixelsPerSecond);
        if(reverse?tailY<=judgeY:tailY>=judgeY){it=gReleasedLongNotes.erase(it);continue;}
        const int colorIndex=gLaneColors[static_cast<size_t>(layout.colorSlot(note.lane))];
        const double clippedTail=std::clamp(tailY,static_cast<double>(reverse?judgeY:top),static_cast<double>(reverse?fieldBottom:judgeY));
        const int height=beatorajaPlay&&note.lane>=0&&note.lane<bms::maxLanes?beatorajaNoteHeight[note.lane]:defaultNoteHeight;
        drawLongNote(note.lane,layout.left(note.lane),layout.right(note.lane),judgeY,tailY,height,std::min(clippedTail,double(judgeY)),std::max(clippedTail,double(judgeY)),
            gPalette[colorIndex].color,useNoteImages,useNoteImages&&bms::isScratchLane(chart,note.lane),colorIndex,1.0f);
        ++it;
    }
    if (noteClip) RestoreDC(dc, noteClip);
    gGpuNotePass = false;
    if(builtInGpuNotes) {
        gNearestNotes=false;
        gCompositionPresenter.drawBelowOverlay(noteCommands); // a gear skin stays on top, as over CPU notes
    }
    BMS_PERF_SET(visibleNotes, visibleNotes);
    }
    {
    BMS_PERF_SCOPE(judgementMs);
    double coverShare=coverSetting/100.;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    // An LR2 skin with its own cover slider draws it; otherwise the cover also closes during the LR2 ending.
    if(gLr2PlayScene&&!gLr2GpuFailed)coverShare=gLr2PlayScene->hasLaneCover()?0.:lr2LaneCoverShare(coverSetting);
    if(beatorajaPlay&&gSkinApplication.hasBeatorajaLaneCover())coverShare=0; // the skin's cover slider draws it
#endif
    if (coverShare > 0) {
        const int coverTop=beatorajaPlay?top:0;
        const int coverBottom=coverTop+static_cast<int>(std::max(0,judgeY-coverTop)*coverShare);
        const RECT coverRect{ fieldX, coverTop, fieldX + layout.totalWidth(), coverBottom };
        fillGameRect(dc, coverRect, RGB(12, 12, 12), client);
        if (gGpuFrame) gCompositionPresenter.rectangle(static_cast<float>(coverRect.left), static_cast<float>(coverRect.top),
            static_cast<float>(coverRect.right), static_cast<float>(coverRect.bottom), RGB(12, 12, 12));
    }
    // LR2 HIDDEN: covers the lanes from the judge line upward, so notes vanish before they are judged.
    if (gLaneHiddenPercent > 0 && judgeY > 0
#ifdef BMS_ENABLE_SKIN_BINDINGS
        && !(beatorajaPlay&&gSkinApplication.hasBeatorajaHiddenCover())
#endif
       ) {
        const int hiddenTop = judgeY - std::max(0,judgeY-(beatorajaPlay?top:0)) * gLaneHiddenPercent / 100;
        const RECT hiddenRect{ fieldX, hiddenTop, fieldX + layout.totalWidth(), judgeY };
        fillGameRect(dc, hiddenRect, RGB(12, 12, 12), client);
        if (gGpuFrame) gCompositionPresenter.rectangle(static_cast<float>(hiddenRect.left), static_cast<float>(hiddenRect.top),
            static_cast<float>(hiddenRect.right), static_cast<float>(hiddenRect.bottom), RGB(12, 12, 12));
    }
    gScratchDisc.update(gPlayhead, gPressed[0] && bms::hasScratch(chart.mode));
    // A beatoraja play skin draws its own key area (keyBg/keyflash), like an LR2 skin.
    if (!lr2Play && !beatorajaPlay && directRaster && !externalGearDeck && !gChartOptions.crazy.contains(L"dark2")) {
        BMS_PERF_SCOPE(deckMs);HUD_SCOPE(LegacyDeck);
        if(plainDeck) {
            for(int lane=0;lane<layout.laneCount();++lane) {
                if(layout.width(lane)<=0)continue;
                RECT key{layout.left(lane)+ui(2),judgeY+ui(8),layout.right(lane)-ui(2),std::min(gWindowHeight,judgeY+ui(75))};
                // Buttons take the lane's note color (dim when idle, bright when pressed) so scratch,
                // white/black keys and PMS buttons stay distinguishable without the 7K skin deck.
                const COLORREF base=gPalette[gLaneColors[static_cast<size_t>(layout.colorSlot(lane))]].color;
                const auto scale=[&](int percent){return RGB(std::min(255,GetRValue(base)*percent/100),std::min(255,GetGValue(base)*percent/100),std::min(255,GetBValue(base)*percent/100));};
                fillRect(dc,key,gPressed[static_cast<size_t>(lane)]?scale(135):scale(45));
            }
        } else if (chart.mode!=bms::ChartMode::SevenKey && chart.mode!=bms::ChartMode::Unknown) {
            // skin gear draws the buttons
        } else if (std::abs(gUiScale - 1.0) > 1e-6) {
            const auto design=bms::chartDeckWidths(chart);
            KeyDeck::drawScaled(static_cast<uint32_t*>(gBackBufferPixels), gBackBufferWidth, gBackBufferHeight, fieldX, laneWidth, judgeY, primaryPressed(), gScratchDisc.angle(), scratchWidth, design.key, design.scratch, gUiScale, nullptr, nullptr, nullptr);
        } else if (hybridRendererEnabled && gGpuFrame)
            KeyDeck::drawCached(static_cast<uint32_t*>(gBackBufferPixels), gBackBufferWidth, gBackBufferHeight, fieldX, laneWidth, judgeY, primaryPressed(), gScratchDisc.angle(), scratchWidth, nullptr, nullptr, nullptr);
        else KeyDeck::draw(static_cast<uint32_t*>(gBackBufferPixels), gBackBufferWidth, gBackBufferHeight, fieldX, laneWidth, judgeY, primaryPressed(), gScratchDisc.angle(), scratchWidth);
    }
    {
    BMS_PERF_SCOPE(feedbackMs);
    if (gGpuFrame && !lr2Play) {
        const int left = std::max(0, fieldX), deckTop = std::clamp(judgeY + ui(4), 0, gWindowHeight);
        GdiFlush();
        if (!externalGearDeck && !beatorajaPlay && (!hybridRendererEnabled || plainDeck)) gCompositionPresenter.deck(static_cast<const uint32_t*>(gBackBufferPixels) + static_cast<size_t>(deckTop) * gBackBufferWidth + left,
            std::max(0, std::min(gWindowWidth, fieldX + layout.totalWidth()) - left), std::min(ui(108), gWindowHeight - deckTop), gBackBufferWidth, left, deckTop);
        if(!beatorajaPlay)gFeedback.drawSprites(fieldX, laneWidth, judgeY, gPlayhead, scratchWidth,
            [](const uint32_t* pixels, int width, int height, int left, int top, int dw, int dh, uint64_t id, float opacity) {
                gCompositionPresenter.sprite(pixels, width, height, left, top, dw, dh, id, opacity, false);
            });
    } else if (!lr2Play && !beatorajaPlay && directRaster) gFeedback.draw(static_cast<uint32_t*>(gBackBufferPixels), gBackBufferWidth, gBackBufferHeight, fieldX, laneWidth, judgeY, gPlayhead, scratchWidth);
    }
    if(!lr2Play) {
    bool skinGuides=false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    skinGuides=skinDrawsKeyGuides(bms::gearModeIndex(chart.mode));
#endif
    if (!skinGuides && keyGuideVisible((gPlayhead - (gPractice.enabled ? gPractice.playFromSeconds() : 0)) / playbackTimingScale())) {
        for (int lane = 0; lane < layout.laneCount(); ++lane) {
            if(layout.width(lane)==0)continue;
            const std::wstring label = keyName(laneKey(lane));
            RECT keyLabel{ layout.left(lane) + ui(3), judgeY - ui(30), layout.right(lane) - ui(3), judgeY - ui(6) };
            if (gGpuFrame) {
                gTextRaster.draw(nullptr, gBackBufferWidth, gBackBufferHeight,
                    label, keyLabel, gPlaySmallFont, RGB(235, 235, 235), 1.0, drawTextBody, false, queueGpuText);
                continue;
            }
            SetTextColor(dc, RGB(235, 235, 235)); SetBkMode(dc, TRANSPARENT);
            HGDIOBJ oldFont = SelectObject(dc, gPlaySmallFont);
            DrawTextW(dc, label.c_str(), static_cast<int>(label.size()), &keyLabel, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            SelectObject(dc, oldFont);
        }
    }
    // Text and values painted under the deck, folded into the stamp of that band.
    std::uint64_t infoHash=14695981039346656037ull;
    const auto mixInfo=[&](std::wstring_view text){infoHash=(infoHash^std::hash<std::wstring_view>{}(text))*1099511628211ull;};
    const int gaugeX = fieldX + ui(2);
    const int gaugeY = normalJudgeY + ui(121);
    const int gaugeWidth = std::max(1, layout.totalWidth() - ui(4));
    const int gaugeHeight = ui(28), gaugeBorder = ui(2);
    const RECT gaugeBackground{ gaugeX, gaugeY, gaugeX + gaugeWidth, gaugeY + gaugeHeight };
    fillRect(dc, gaugeBackground, RGB(25, 32, 42));
    const RECT gaugeInterior{ gaugeX + gaugeBorder, gaugeY + gaugeBorder, gaugeX + gaugeWidth - gaugeBorder, gaugeY + gaugeHeight - gaugeBorder };
    fillRect(dc, gaugeInterior, RGB(43, 54, 65));
    const int gaugeFillWidth = static_cast<int>(std::lround((gaugeWidth - gaugeBorder * 2) * gGrooveGauge.value() / 100.0));
    if (gaugeFillWidth > 0) {
        const RECT gaugeFill{ gaugeInterior.left, gaugeInterior.top, gaugeInterior.left + gaugeFillWidth, gaugeInterior.bottom };
        fillRect(dc, gaugeFill, RGB(255, 255, 255));
    }
    frameRect(dc, gaugeBackground, RGB(157, 178, 193));

    const int iconSize = ui(52), iconGap = ui(7);
    constexpr int iconCount = 4;
    const int iconRowWidth = iconSize * iconCount + iconGap * (iconCount - 1);
    const int iconLeft = fieldX + (layout.totalWidth() - iconRowWidth) / 2;
    const int iconTop = gaugeY + gaugeHeight + ui(8);
    bool drawLegacySlots=true;
#ifdef BMS_ENABLE_SKIN_BINDINGS
    drawLegacySlots=!skinCoversLegacySlots(iconLeft,iconTop,iconLeft+iconRowWidth,iconTop+iconSize);
#endif
#ifdef BMS_HUD_FRAME_PROBE
    if(hudprobe::recorder.forceLegacyIcons)drawLegacySlots=true;
#endif
    if(drawLegacySlots){ HUD_SCOPE(LegacyIcons);
    for (int slot = 0; slot < iconCount; ++slot) {
        const int x = iconLeft + slot * (iconSize + iconGap);
        const RECT iconRect{ x, iconTop, x + iconSize, iconTop + iconSize };
        fillRect(dc, iconRect, RGB(48, 52, 58));
        frameRect(dc, iconRect, RGB(139, 148, 160));
        if (slot <= 1) {
            const std::wstring speed = slot==0?number(gNoteSpeed,2)+L"x":activeGaugeModeText();
            mixInfo(speed);
            RECT valueRect{ x + ui(2), iconTop + ui(12), x + iconSize - ui(2), iconTop + iconSize - ui(2) };
            SetTextColor(dc, RGB(24, 28, 33));
            SetBkMode(dc, TRANSPARENT);
            HGDIOBJ oldValueFont = SelectObject(dc, slot==1&&gGaugeModeFont?gGaugeModeFont:gHudBoldFont?gHudBoldFont:gFont);
            DrawTextW(dc, speed.c_str(), static_cast<int>(speed.size()), &valueRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            SelectObject(dc, oldValueFont);
        }
    }
    }
    {
    BMS_PERF_SCOPE(textMs);
    if (
#ifdef BMS_ENABLE_SKIN_BINDINGS
        !skinOwnsJudgement() &&
#endif
        !gChartOptions.crazy.contains(L"hidjudge") && !gJudgementText.empty() && std::chrono::steady_clock::now() < gJudgementUntil) {
        RECT judgement{fieldX, top + ui(120 + gJudgementTextYOffset), fieldX + layout.totalWidth() - ui(2), top + ui(220 + gJudgementTextYOffset)};
        drawAnimatedCenteredText(dc, combinedJudgementText(gJudgementText, gFeedback.combo()), judgement,
            gJudgementFont ? gJudgementFont : gFont, gJudgementColor, gJudgementPop.scale(), gJudgementRainbow);
    }
    }
    const int infoLine = ui(16), infoX = ui(26);
    const int infoTop = std::max(judgeY + ui(116), canvasHeight - ui(64));
    const COLORREF infoColor = RGB(255, 255, 255);
    const auto chartText=bms::textAt(chart,gPlayhead);
    if(!chartText.empty()){drawText(dc,chartText,infoX,infoTop-ui(32),RGB(255,255,255),gPlayFont);mixInfo(chartText);}
    if (gShowResourceUsage) {
#ifdef BMS_FRAME_DIAGNOSTICS
    static std::wstring diagnosticFps;
    static auto diagnosticTextTime=fpsNow-std::chrono::seconds(1);
    if(diagnosticFps.empty() || fpsNow-diagnosticTextTime>=std::chrono::milliseconds(250)) {
        diagnosticFps=L"FPS NOW "+number(gFrameStatistics.current(),0)+L"  AVG "+number(gFrameStatistics.average(),0)+
            L"  1% LOW "+number(gFrameStatistics.lowOnePercent(),0)+
            (gGpuFrame?L"  OUTPUT "+std::to_wstring(gCompositionPresenter.presentationFps()):std::wstring{});
        diagnosticTextTime=fpsNow;
    }
    drawText(dc,diagnosticFps,infoX,infoTop,infoColor,gPlaySmallFont);
    mixInfo(diagnosticFps);
#else
    const auto fpsText = hybridRendererEnabled && gGpuFrame ? L"FPS  " + std::to_wstring(gMeasuredFps) + L" / OUTPUT  " + std::to_wstring(gCompositionPresenter.presentationFps()) :
        L"FPS  " + std::to_wstring(gMeasuredFps) + L" / " + (gTargetFps == vsyncFps ? std::wstring(L"VSYNC") :
            gTargetFps == 0 ? std::wstring(L"UNLIMITED (MAX 1500)") : gTargetFps == uncappedFps ? std::wstring(L"UNCAPPED (TEST)") : std::to_wstring(gTargetFps)) +
        (gGpuUnavailable || !gCompositionEnabled ? std::wstring(L"  [GDI]") : std::wstring{}) +
        (gNoInputBenchmark ? std::wstring(L"  [BENCH]") : std::wstring{});
    drawText(dc, fpsText, infoX, infoTop, infoColor, gPlaySmallFont);
    mixInfo(fpsText);
#endif
    const auto bpmText=L"BPM  " + number(tempo ? tempo->bpm : chart.initialBpm, 1);
    const auto speedText=L"NOTE SPEED  " + number(gNoteSpeed, 2) + L"x";
    drawText(dc, bpmText, infoX, infoTop + infoLine, infoColor, gPlaySmallFont);
    drawText(dc, speedText, infoX, infoTop + infoLine * 2, infoColor, gPlaySmallFont);
    mixInfo(bpmText); mixInfo(speedText);
    }
    if(gGearBandStamp) { // the gauge, icons and info lines under the deck
        auto stamp=*gGearBandStamp;
        bool hudHidden=false;
#ifdef BMS_ENABLE_SKIN_BINDINGS
        hudHidden=skinOwnsHud(); // drawText paints nothing then
#endif
        stamp[10]=gaugeFillWidth; stamp[11]=(drawLegacySlots?1:0)|(hudHidden?2:0);
        stamp[12]=static_cast<std::int64_t>(infoHash); stamp[13]=normalJudgeY;
        gCompositionPresenter.setRegionStamp(3,stamp);
    }
    }
    }
    drawPracticeHud(dc,canvasWidth);
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(!lr2Play){
        if(!beatorajaPlay)drawAppliedSkinDc(dc);
        else if(!playSkinDcPrepared||!gSkinApplication.drawPreparedPlayDc(dc,gWindowWidth,gWindowHeight))
            drawAppliedSkinDc(dc,soluthm::skin::SkinDrawPass::AfterNotes);
    }
#endif
    if (!(gAutoplay && lr2Play)) drawBenchmarkBadge(dc);
    if(!gGpuFrame&&!gPaused&&gTimingHint&&std::chrono::steady_clock::now()<gJudgementUntil){const auto& hint=gTimingHint<0?gFastHintImage:gSlowHintImage;if(hint.loaded()&&gBackBufferPixels){GdiFlush();hint.draw(static_cast<uint32_t*>(gBackBufferPixels),gBackBufferWidth,gBackBufferHeight,int(gTimingHintX),int(gTimingHintY),0, int(90*gTimingHintScale));}}
    if(lr2Play||beatorajaPlay)gCompositionPresenter.markFrameForegroundBoundary();
    if(upscale)gCompositionPresenter.markOutputOverlayBoundary();
#ifdef BMS_ENABLE_SKIN_BINDINGS
    if(gPractice.enabled&&beatorajaPlayfieldActive()){ // setup and runs alike, as beatoraja
        RECT area=practicePanelViewport();
        if(area.right-area.left>=gWindowWidth&&area.bottom-area.top>=gWindowHeight)
            area=practiceBesideLanes(gWindowWidth,gWindowHeight,fieldX,layout.totalWidth());
        drawPracticeOverlay(dc,area);
    }
#endif
    if (gPaused) drawPauseOverlay(dc);
}

void drawGameScreen(HDC dc) { drawGameScreen(dc,nullptr); }
