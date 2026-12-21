#pragma once

struct LaneLayout {
    // Native size of the NoteGroup sheet cells at the fixed 36px note height: white key 60,
    // blue key 48 (= 4/5 of the key width), scratch 108.
    static constexpr int defaultKeyWidth = 60;
    static constexpr int defaultScratchWidth = 108;
    static constexpr int evenKeyWidth(int keyWidth) {return keyWidth*4/5;}
    int fieldX{}, keyWidth = defaultKeyWidth, scratchWidth = defaultScratchWidth;
    int keys = 7, players = 1;
    bool popn{};
    // 24K: two octaves of keys (lanes 0..23, C to B) with the wheel's two lanes (24, 25) on their left.
    bool keyboard{};
    // 4K, 6K and 8K: lanes 0..keys-1 are all keys, mirrored around the middle.
    bool scratchless{};
    // Their black keys, as BMZ groups them: 2 3 of 4K, 2 5 of 6K, 1 3 6 8 of 8K.
    static constexpr bool smallBlackKey(int keys,int lane) {return (lane<keys/2?lane:keys-1-lane)%2==(keys==8?0:1);}
    bool smallBlackKey(int lane) const {return smallBlackKey(keys,lane);}
    static constexpr int maxLanes = 26; // bms::maxLanes
    static constexpr bool blackKey(int lane) {const int note=lane%12;return note==1||note==3||note==6||note==8||note==10;}
    int laneCount() const {return keyboard?26:popn?9:scratchless?keys:players==2?16:keys+1;}
    // Lane numbers are logical (parser/judgement); position is the left-to-right screen order.
    // DP draws the second player's scratch on the right edge: SC 1-7 | 1-7 SC.
    int laneAt(int position) const {
        if(keyboard)return position<0||position>=26?position:position<2?24+position:position-2;
        if(popn||players!=2||position<8||position>15)return position;
        return position==15?8:position+1;
    }
    int position(int lane) const {
        if(keyboard)return lane<0||lane>=26?lane:lane>=24?lane-24:lane+2;
        if(popn||players!=2||lane<8||lane>15)return lane;
        return lane==8?15:lane-1;
    }
    int width(int lane) const {
        if(keyboard)return lane<0||lane>=26?0:lane>=24?scratchWidth:blackKey(lane)?evenKeyWidth(keyWidth):keyWidth;
        if(popn)return keyWidth;
        if(scratchless)return lane<0||lane>=keys?0:smallBlackKey(lane)?evenKeyWidth(keyWidth):keyWidth;
        const int key=lane%8;
        if(key>keys)return 0;
        return key==0?scratchWidth:key%2==1?keyWidth:evenKeyWidth(keyWidth);
    }
    int left(int lane) const {int x=fieldX;for(int prior=0,end=position(lane);prior<end;++prior)x+=width(laneAt(prior));return x;}
    int right(int lane) const {return left(lane)+width(lane);}
    int totalWidth() const {int total=0;for(int lane=0;lane<laneCount();++lane)total+=width(lane);return total;}
    // Index (0..6) of the user-configurable separator drawn on the left edge of this lane,
    // or -1 if there is none (leftmost lane, or a lane that is not shown).
    int separatorIndex(int lane) const {
        if(width(lane)<=0||position(lane)<=0)return -1;
        if(keyboard)return lane==0||lane==12?0:-1; // the wheel's edge and the octave
        if(popn)return position(lane)-1<6?position(lane)-1:6;
        if(players==2&&lane>=8)return lane==8?0:lane-9;
        return lane-1;
    }
    // Slot (0 = scratch color, 1..7 = key colors) used to color a lane.
    // PMS has no scratch: its nine buttons mirror around the center button.
    int colorSlot(int lane) const {
        if(popn){static constexpr int slots[9]{1,2,3,4,0,4,3,2,1};return lane>=0&&lane<9?slots[lane]:1;}
        if(keyboard)return lane>=24?0:blackKey(lane)?2:1;
        if(scratchless)return smallBlackKey(lane)?2:1;
        return lane%8;
    }
};
