#pragma once
// !Scale's fictional pulse-rifle VFX. Every visible hit is derived from the
// existing gameplay ray and target decision. This module never damages matter,
// applies impulses, grants ammo or changes collision/weapon range.
#include "render.hpp"
#include "world.hpp" // Lamp and terrain material IDs
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace pulsefx {
enum class Impact : std::uint8_t {None, Terrain, Creature, Witness};
constexpr double Flight=0.085;
constexpr double GlowEnd=0.205;
constexpr double RingEnd=0.47;
constexpr double MarkEnd=0.70;

inline double clamp01(double value){return std::clamp(value,0.0,1.0);}
inline double travel(double age){return clamp01(age/Flight);}
inline double impactAge(double age){return std::max(0.0,age-Flight);}
inline bool impactVisible(Impact impact,double age){
    return impact!=Impact::None && age>=Flight && age<MarkEnd;
}
inline double glow(double age){
    if(age<Flight || age>=GlowEnd)return 0;
    return 1.0-(age-Flight)/(GlowEnd-Flight);
}
inline int trailSamples(int detail,int bloom){
    // Capped draw count; the GPU is never asked to trace an unbounded wake.
    return detail>=3 && bloom>=2 ? 16 : detail>=2 ? 9 : 4;
}
inline int sparkPasses(int detail,int bloom){
    return detail>=3 && bloom>=2 ? 3 : detail>=2 ? 2 : 1;
}
inline Vec outwardNormal(Vec surface,Vec shot){
    const Vec n=unit(surface);
    return length(n)>0.5?n:unit(shot*-1.0);
}
inline Color tint(Impact impact){
    switch(impact){
        case Impact::Creature:return {1.35f,.26f,.29f};
        case Impact::Witness:return {.56f,.81f,2.3f};
        case Impact::Terrain:return {.36f,1.18f,1.85f};
        default:return {.39f,1.2f,1.9f};
    }
}
inline void ring(Geometry& out,double radius,double thickness,Color shade,int steps=24){
    for(int i=0;i<steps;i++){
        const double a=2*Pi*i/steps,b=2*Pi*(i+1)/steps;
        out.tube({radius*std::cos(a),radius*std::sin(a),0},
                 {radius*std::cos(b),radius*std::sin(b),0},thickness,Lamp,shade,5);
    }
}
inline void build(Geometry& wake,Geometry& core,Geometry& shock,
                  Geometry& sparks,Geometry& ember,Geometry& scorch,Geometry& muzzle){
    const Color ion{.29f,1.15f,2.1f},white{1.6f,2.2f,2.5f},gold{2.0f,.85f,.24f};
    // The unit z-axis is the bullet's travel direction. Ring planes follow
    // the resolved surface normal at the actual raycast point.
    wake.tube({0,0,-.82},{0,0,.035},.033,Lamp,ion,8);
    wake.tube({0,0,-.37},{0,0,.065},.012,Lamp,white,8);
    core.tube({0,0,-.14},{0,0,.18},.074,Lamp,ion,12);
    core.stone({0,0,.13},.09,Lamp,white,5,12);
    for(int i=0;i<3;i++){
        const double a=i*2*Pi/3;
        core.tube({.075*std::cos(a),.075*std::sin(a),-.10},
                  {.045*std::cos(a+.3),.045*std::sin(a+.3),.13},.012,Lamp,gold,6);
    }
    ring(shock,.37,.019,ion,28);
    ring(shock,.31,.009,white,28);
    ring(ember,.17,.013,gold,20);
    ring(ember,.09,.011,white,16);
    for(int i=0;i<18;i++){
        const double a=i*2.3999632297;
        const double dist=.31+.19*(i%5)/4.0;
        const double depth=.025+.21*((i*7)%11)/10.0;
        const Vec outward{std::cos(a),std::sin(a),0};
        sparks.tube(outward*.12+Vec{0,0,.012},
                    outward*dist+Vec{0,0,depth},i%3==0?.009:.006,
                    Lamp,i%3==0?gold:ion,5);
    }
    // Inset dark fracture/discoloration stays attached to the impact plane.
    // This is transient art, NOT an edit to the terrain or the save.
    for(int i=0;i<12;i++){
        const double a=i*2*Pi/12,b=(i+1)*2*Pi/12;
        const double r=i%3==0?.18:.135;
        scorch.triangle({0,0,0},{r*std::cos(a),r*std::sin(a),0},
                        {r*std::cos(b),r*std::sin(b),0},
                        RifleGripTexture,{.18f,.22f,.24f});
    }
    ring(muzzle,.20,.019,gold,24);
    ring(muzzle,.115,.014,white,24);
    muzzle.stone({},.115,Lamp,white,5,12);
    for(int i=0;i<12;i++){
        const double a=i*2*Pi/12;
        muzzle.tube({.14*std::cos(a),.14*std::sin(a),0},
                    {(.31+(i%3)*.08)*std::cos(a),(.31+(i%3)*.08)*std::sin(a),.30},
                    .013,Lamp,i%3==0?white:gold,6);
    }
}
} // namespace pulsefx
