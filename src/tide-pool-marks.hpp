#pragma once
#include "natural-world.hpp"
#include "shore-waterline.hpp"
#include <istream>
#include <optional>
#include <ostream>
#include <string_view>

namespace tide_pool_marks {
inline constexpr std::array<std::string_view,3> Names{"Saltglass Seep","Copper Lace","Tidekeeper Rubbing"};
inline constexpr int Count=int(Names.size());
inline constexpr double Sea=shore_waterline::WaterCell+1., Height=Sea-.55;
inline constexpr double Reach=.64, Radius=.20;
using Sites=std::array<std::optional<Vec>,Count>;

inline Sites layout(Vec shore,std::uint64_t seed){
    Sites sites{};
    if(!std::isfinite(shore.x)||!std::isfinite(shore.z)||
       std::abs(shore.x)>2047.||std::abs(shore.z)>2047.)return sites;
    const Cell origin=floorCell({shore.x,0.,shore.z});
    const auto roof=[&](int x,int z){
        double low=100.,high=0.;
        for(int j=0;j<=1;++j)for(int i=0;i<=1;++i){
            const auto h=natural::surfaceHeight(x+i,z+j,seed);
            low=std::min(low,h);high=std::max(high,h);
        }
        return std::pair{low,high};
    };
    const auto coastOffset=[&](int i,int ring){
        switch(i/(ring*2)){
        case 0:return Cell{-ring+i,0,-ring};
        case 1:return Cell{ring,0,-ring+i-ring*2};
        case 2:return Cell{ring-i+ring*4,0,ring};
        default:return Cell{-ring,0,ring-i+ring*6};
        }
    };
    int count=0;
    for(int ring=3;ring<=64;++ring){
        const int circumference=ring*8;
        const int first=int(natural::hash(origin.x,origin.z,seed,0xa904u+ring)%unsigned(circumference));
        for(int walk=0;walk<circumference;++walk){
            const Cell c=origin+coastOffset((first+walk)%circumference,ring);
            const Vec point{c.x+.5,Height,c.z+.5};
            if(std::abs(point.x)>2046.||std::abs(point.z)>2046.)continue;
            bool separate=true;
            for(const auto& other:sites)
                if(other&&length(*other-point)<6.){separate=false;break;}
            if(!separate)continue;
            const auto [low,high]=roof(c.x,c.z);
            if(low<Sea-2.1||high>Sea-1.02)continue;
            // The complete top water voxel can host a clear observation
            // volume. A solid bank must also occur within six world metres.
            bool bank=false;
            for(int span:{2,4,6})for(const Cell d:{Cell{span,0,0},Cell{-span,0,0},Cell{0,0,span},Cell{0,0,-span}})
                bank=bank||roof(c.x+d.x,c.z+d.z).second>=Sea+.02;
            if(!bank)continue;
            sites[count++]=point;
            if(count==Count)return sites;
        }
    }
    return sites;
}
class Log {
    unsigned mask{};
public:
    bool seen(int i) const{return i>=0&&i<Count&&(mask&(1u<<unsigned(i)));}
    bool see(int i){
        if(i<0||i>=Count||seen(i))return false;
        mask|=1u<<unsigned(i);
        return true;
    }
    void write(std::ostream& out) const{if(mask)out<<"tide_pool_marks 1 "<<mask<<'\n';}
    bool read(std::istream& in){
        int version{};
        unsigned value{};
        if(!(in>>version>>value)||version!=1||value==0||value>=(1u<<Count))return false;
        in>>std::ws;
        if(!in.eof()||in.bad())return false;
        mask=value;return true;
    }
};
}
