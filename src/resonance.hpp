#pragma once
#include "world.hpp"
#include <cmath>
#include <cstdint>
#include <algorithm>
namespace resonance {
enum class Surface {Earth,Grass,Leaves,Rock,Wood,Metal,Sand,Water,Count};
inline Surface surface(int id){
    switch(id){
        case ::Grass:return Surface::Grass;
        case ::Leaves:return Surface::Leaves;
        case Stone:case Quartz:case Bedrock:case CampTile:case RoofTile:case SlopedTile:
        case CopperOre:case IronOre:case Coal:case Lodestone:return Surface::Rock;
        case Timber:case Plank:case SlopedPlank:case Door:case OpenDoor:case Seat:return Surface::Wood;
        case Steel:case Iron:case Copper:case Generator:case Fabricator:return Surface::Metal;
        case ::Sand:return Surface::Sand;
        case ::Water:return Surface::Water;
        default:return Surface::Earth;
    }
}
inline double attenuation(double distance,double range){
    if(!std::isfinite(distance)||range<=0||distance>=range)return 0;
    const double t=std::clamp(1.-distance/range,0.,1.);
    return t*t*(3.-2.*t);
}
struct CueClock {
    double remaining;
    std::uint32_t state;
    CueClock(double initial,std::uint32_t seed):remaining(initial),state(seed){}
    bool tick(double dt,bool eligible,double minimum,double maximum){
        if(!eligible || !std::isfinite(dt) || dt<=0)return false;
        remaining-=std::min(dt,.25);
        if(remaining>0)return false;
        state=1664525u*state+1013904223u;
        remaining=minimum+(maximum-minimum)*double(state>>8)/16777216.;
        return true;
    }
};
struct Gait {
    double distance{},lastScale{},cooldown{};
    void reset(){distance=0;lastScale=0;cooldown=0;}
    bool advance(double travel,double scale,double dt,bool supported,bool crouch,bool brisk){
        if(!supported || !std::isfinite(travel) || !std::isfinite(scale) || scale<=0 ||
           !std::isfinite(dt) || dt<=0){reset();return false;}
        if(lastScale>0 && (scale/lastScale>1.2 || scale/lastScale<.8))reset();
        lastScale=scale;cooldown=std::max(0.,cooldown-dt);
        // Reject teleports and numerical movement smaller than a millionth of body width.
        if(travel>scale*4){distance=0;return false;}
        if(travel<=scale*1e-6)return false;
        const double stride=scale*(crouch?.95:brisk?.58:.74);
        distance=std::min(distance+travel,stride*2);
        if(distance<stride || cooldown>0)return false;
        distance=std::fmod(distance,stride);
        cooldown=crouch?.23:brisk?.12:.17;
        return true;
    }
};
// Check water around the ankle before solid supporting material; never call
// a player standing in shallow water dry merely because water is nonsolid.
template<class SampleAt> int contactMaterial(Vec feet,double scale,const SampleAt& sample){
    const double epsilon=std::max(1e-8,scale*.025);
    if(sample(feet+Vec{0,epsilon,0}).id==::Water)return ::Water;
    for(double offset:{.025,.10,.25,.50}){
        const auto m=sample(feet-Vec{0,std::max(epsilon,scale*offset),0});
        if(m.id==::Water || m.solid())return m.id;
    }
    return Air;
}
}
