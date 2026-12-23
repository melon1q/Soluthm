#pragma once
// One play's timing errors for the result screen: mean and standard deviation, a 5 ms histogram,
// and FAST/SLOW per lane. Fed with the signed error of each timed judgement (early negative, ms).
#include <algorithm>
#include <array>
#include <cmath>
#include "BmsParser.h"
#include <string>

namespace bms {
struct TimingStats {
    static constexpr int binMs=5, bins=41;   // -100 .. +100 ms, the outer bins collect the rest
    static constexpr int fineRangeMs=150;    // one bin per ms, presses further off are left out (beatoraja's range)
    std::array<int,bins> histogram{};
    std::array<int,fineRangeMs*2+1> fine{};
    std::array<std::array<int,2>,maxLanes> lanes{}; // [lane][0 FAST, 1 SLOW]
    double sum{}, sumSquares{}, sumAbsolute{};
    int count{};
    void reset(){*this={};}
    void add(int lane,double errorMs) {
        if(!std::isfinite(errorMs))return;
        ++count;sum+=errorMs;sumSquares+=errorMs*errorMs;sumAbsolute+=std::abs(errorMs);
        const int bin=std::clamp(int(std::lround(errorMs/binMs))+bins/2,0,bins-1);
        ++histogram[size_t(bin)];
        if(std::abs(errorMs)<fineRangeMs+.5)++fine[size_t(std::clamp(int(std::lround(errorMs)),-fineRangeMs,fineRangeMs)+fineRangeMs)];
        if(lane>=0&&lane<maxLanes&&errorMs!=0)++lanes[size_t(lane)][errorMs<0?0:1];
    }
    double mean() const { return count?sum/count:0; }
    double meanAbsolute() const { return count?sumAbsolute/count:0; }
    double deviation() const { return count?std::sqrt(std::max(0.0,sumSquares/count-mean()*mean())):0; }
    // The lane whose FAST/SLOW split leans furthest, with at least `minimum` timed notes; -1 if none.
    int mostUneven(int minimum=20) const {
        int best=-1;double lean=0;
        for(int i=0;i<maxLanes;++i){
            const int n=lanes[size_t(i)][0]+lanes[size_t(i)][1];
            if(n<minimum)continue;
            const double l=std::abs(lanes[size_t(i)][0]-lanes[size_t(i)][1])/double(n);
            if(l>lean){lean=l;best=i;}
        }
        return best;
    }
    // Eleven characters for -100..+100 ms (each covering about 20 ms), scaled to the fullest one.
    std::wstring sparkline() const {
        static constexpr wchar_t levels[]=L" ▁▂▃▄▅▆▇█";
        std::array<int,11> groups{};
        for(int i=0;i<bins;++i)groups[size_t(std::min(10,i*11/bins))]+=histogram[size_t(i)];
        int top=0;for(int g:groups)top=std::max(top,g);
        std::wstring out;
        for(int g:groups)out+=levels[top?size_t((g*8+top-1)/top):0];
        return out;
    }
};
}
