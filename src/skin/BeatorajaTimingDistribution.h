#pragma once
// beatoraja timingdistributiongraph image (premultiplied BGRA), following SkinTimingDistributionGraph: one column
// per millisecond with early presses on the right, the judge bands behind, the mean and mean +- deviation lines,
// and one bar per millisecond. The height is the fullest column rounded up to the next ten.
#include "SkinData.h"
#include "SkinPackage.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace soluthm::skin {
inline void bakeTimingDistribution(const BeatorajaVisualizer& v,const BeatorajaTimingDistribution& d,
        std::vector<std::uint32_t>& pixels,unsigned& width,unsigned& height) {
    constexpr int center=BeatorajaTimingDistribution::center,maxHeight=1024;
    const int W=std::max(1,v.width/std::max(1,v.lineWidth)),c=W/2;
    int top=10;
    long long count=0,sum=0;
    for(int i=0;i<static_cast<int>(d.counts.size());++i){
        const int n=d.counts[static_cast<std::size_t>(i)];
        if(top<n)top=n/10*10+10;
        count+=n;sum+=static_cast<long long>(n)*(i-center);
    }
    // Only a column past the bitmap limit is scaled; beatoraja draws one pixel per press.
    const int H=std::min(top,maxHeight);
    width=static_cast<unsigned>(W);height=static_cast<unsigned>(H);
    pixels.assign(std::size_t(W)*H,0u);
    const auto fill=[&](int x,int y,int w,int h,std::uint32_t rgba){
        const std::uint32_t a=rgba&0xff,keep=255-a;
        if(!a)return;
        const auto channel=[&](std::uint32_t under,int shift,std::uint32_t value){
            return ((value*a+(under>>shift&0xff)*keep+127)/255)<<shift;
        };
        for(int yy=std::max(0,y);yy<std::min(H,y+h);++yy)for(int xx=std::max(0,x);xx<std::min(W,x+w);++xx){
            auto& p=pixels[std::size_t(yy)*W+xx];
            p=channel(p,24,255)|channel(p,16,rgba>>24)|channel(p,8,rgba>>16&0xff)|channel(p,0,rgba>>8&0xff);
        }
    };
    // Each wider band only fills what the narrower ones left.
    fill(c,0,1,H,v.colors[2]);
    int left=c,right=c+1;
    for(std::size_t band=0;band<5;++band){
        const int x1=c+std::clamp(d.area[band*2],-c,c),x2=c+std::clamp(d.area[band*2+1],-c,c)+1;
        if(x1<left){fill(x1,0,left-x1,H,v.colors[2+band]);left=x1;}
        if(x2>right){fill(right,0,x2-right,H,v.colors[2+band]);right=x2;}
    }
    for(int x=c%10;x<c*2+1;x+=10)fill(x,0,1,2,0x00000040u); // 10 ms ticks
    if(count){
        const double mean=double(sum)/count;
        double squares=0;
        for(int i=0;i<static_cast<int>(d.counts.size());++i)
            squares+=d.counts[static_cast<std::size_t>(i)]*(i-center-mean)*(i-center-mean);
        const int average=static_cast<int>(std::floor(mean+.5)),deviation=static_cast<int>(std::floor(std::sqrt(squares/count)+.5));
        if(v.drawAverage)fill(c+average,0,1,H,v.colors[1]);
        if(v.drawDeviation){fill(c+average+deviation,0,1,H,v.colors[7]);fill(c+average-deviation,0,1,H,v.colors[7]);}
    }
    for(int i=std::max(-c,1-center);i<std::min(W-c,center);++i){
        const int n=static_cast<int>(static_cast<long long>(d.counts[static_cast<std::size_t>(center+i)])*H/top);
        fill(c+i,H-n,1,n,v.colors[0]);
    }
}
}
