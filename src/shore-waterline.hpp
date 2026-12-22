#pragma once
#include "math.hpp"

namespace shore_waterline {
inline constexpr int WaterCell=23; // seeded sea plane y=24
inline constexpr float WaterTag=-128.f; // reserved v range [WaterTag,WaterTag+1] on top faces only
// Shared vertex signal: bed proximity, not a transparency or collision claim.
// A conservative column query supplies 0 for unknown/edited geometry.
template<class Proximity> float bedCorner(int x,int z,const Proximity& column){
    float total=0.f;
    for(int dz=-1;dz<=0;++dz)for(int dx=-1;dx<=0;++dx)
        total+=column(Cell{x+dx,WaterCell,z+dz});
    return total*.25f;
}

// Four neighbouring columns own the same knot regardless of which water
// tile is building it. Ignore air (including player-dug dry holes).
template<class Bank> bool touchesBank(int x,int z,const Bank& bank){
    for(int dz=-1;dz<=0;++dz)for(int dx=-1;dx<=0;++dx)
        if(bank(Cell{x+dx,WaterCell,z+dz}))return true;
    return false;
}

inline constexpr std::array<Cell,4> Corners{{{0,0,0},{0,0,1},{1,0,1},{1,0,0}}};
}
