#pragma once
#include "SongPreview.h"
// UI-owner orchestration; uses the existing decoder/mixer and never touches chart timing.
class SelectionAudio {
 SongPreview music_;AudioEngine decision_;std::filesystem::path musicPath_;bool musicSelected_{},decisionReady_{},decisionActive_{};
public:
 static int musicVolume(int configured,bool preview)noexcept{return preview?std::min(std::clamp(configured,0,100),5):std::clamp(configured,0,100);}
 void initialize(const std::filesystem::path& assets){
  std::error_code ec;auto file=assets/L"select.mp3";if(std::filesystem::is_regular_file(file,ec))musicPath_=file;
  file=assets/L"decide.mp3";ec.clear();if(std::filesystem::is_regular_file(file,ec)){bms::Chart chart;chart.path=file;chart.samples[L"decide"]=file;chart.bgm.push_back({0,L"decide"});std::wstring error;decisionReady_=decision_.prepare(chart,error);}
 }
 void tickMusic(int master,int configured,bool preview,int buffer){
  if(musicPath_.empty())return;
  if(!musicSelected_){bms::Chart chart;chart.path=musicPath_;chart.previewAudio=musicPath_;music_.select(chart);musicSelected_=true;}
  music_.tick(master,musicVolume(configured,preview),buffer);
 }
 void stopMusic(){if(musicSelected_){music_.reset();musicSelected_=false;}}
 void decide(int master,int effects,int buffer){
  stopMusic();if(!decisionReady_)return;decision_.stop();decision_.setVolumes(master,effects,0,0);decision_.setBufferFrames(buffer);std::wstring error;decisionActive_=decision_.startAt(0,error);
 }
 void stopDecision(){if(decisionActive_){decision_.stop();decisionActive_=false;}}
 void tickDecision(){if(decisionActive_&&(!decision_.isRunning()||decision_.positionSeconds()>=decision_.durationSeconds())){decision_.stop();decisionActive_=false;}}
 void shutdown(){music_.shutdown();decision_.stop();decisionActive_=false;}
};
