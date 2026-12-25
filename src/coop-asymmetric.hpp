#pragma once
#include "world.hpp"
#include <array>
#include <cstdint>
namespace scale::net {
enum class TeamAction:uint8_t { Latch, Leverage, Beacon, Revive };
struct TeamSite {
    bool present=false,open=false,cleared=false,beacon=false;
    Cell origin{};
    Vec latch() const {return origin.v()+Vec{1.035,.035,.53125};}
    Vec rubble() const {return origin.v()+Vec{.5,.5,2.5};}
    Vec beaconPoint() const {return origin.v()+Vec{-.4,.70,.5};}
    Vec beaconLight() const {return origin.v()+Vec{1.06,.065,.53125};}
};
struct CrewLife {
    uint32_t submergedMs=0,bleedMs=0,graceMs=0;
    bool downed=false;
};
inline constexpr uint32_t BreathMs=45000, BleedoutMs=35000, ReviveGraceMs=15000;
inline bool validLife(CrewLife l){
    return l.submergedMs<=BreathMs&&l.bleedMs<=BleedoutMs&&l.graceMs<=ReviveGraceMs&&
        (l.downed?l.graceMs==0:l.bleedMs==0);
}
inline void advanceLife(CrewLife& l,uint32_t elapsed,bool wet){
    if(l.downed){l.bleedMs=std::min(BleedoutMs,l.bleedMs+std::min(elapsed,BleedoutMs));return;}
    if(l.graceMs){l.graceMs-=std::min(l.graceMs,elapsed);return;}
    if(wet){l.submergedMs=std::min(BreathMs,l.submergedMs+std::min(elapsed,BreathMs));
        if(l.submergedMs==BreathMs){l.downed=true;l.bleedMs=0;}}
    else l.submergedMs=0;
}
inline double rescueRange(double a,double b){return std::clamp(std::max(a,b)*.9,.006,1.35);}
inline Vec lifeEye(Vec feet,double height){return feet+Vec{0,height*EyeHeight/PlayerHeight,0};}
}
