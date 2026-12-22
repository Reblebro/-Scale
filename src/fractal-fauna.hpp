#pragma once
// Ephemeral animal presentation for one admitted Layer 1 court. No collision
// response is ever applied to the player and nothing here is persisted.
#include "fractal-dimensions.hpp"

namespace fractal_fauna {
enum class Species { Springtail, TideMite, Mote };
inline Species homeSpecies(fractal::Kind habitat){
    switch(habitat){
        case fractal::Kind::Coast:return Species::TideMite;
        case fractal::Kind::Root:return Species::Springtail;
        default:return Species::Mote;
    }
}
inline constexpr std::size_t Count=6;
inline constexpr int MaxTicks=3;
inline constexpr double Tick=1./30., Range=.66;
struct Animal {
    Vec feet{};
    Species kind{};
    unsigned dice{};
    double heading{}, clock{}, alarm{}, cooldown{};
    bool alive{};
};
inline double halfWidth(Species s){return s==Species::Mote?.0028:s==Species::TideMite?.0032:.00365;}
inline double height(Species s){return s==Species::Mote?.0036:s==Species::TideMite?.0038:.00555;}
inline double speed(Species s){return s==Species::Springtail?.036:s==Species::TideMite?.024:.028;}
inline double shortest(unsigned& seed){
    seed=mix(seed+0x9e3779b9u);
    return double(seed&65535u)/65535.;
}
inline Box hull(Vec p,Species kind){
    const auto r=halfWidth(kind);
    return {{p.x-r,p.y,p.z-r},{p.x+r,p.y+height(kind),p.z+r}};
}
// A conform() site has 10 rows of ten 45mm tiles and two rows of four
// entry tiles. Resolve the owner in constant time; never invent a floor.
inline std::optional<std::size_t> terrace(const fractal::Site& site,Vec point,
                                          const fractal::Deferred& deferred){
    const Vec p=point-site.anchor.base;
    const int x=int(std::floor((p.x+.225)/.045)), z=int(std::floor((p.z+.225)/.045));
    if(x<0||x>=10||z<0||z>=12||(z>=10&&(x<3||x>6)))return {};
    const auto index=std::size_t(z<10?z*10+x:100+(z-10)*4+x-3);
    if(index>=site.count||deferred.test(index))return {};
    return index;
}
inline double poseLift(const Animal& a){
    if(a.kind!=Species::Springtail)return 0.;
    const double phase=std::fmod(a.clock*(a.alarm>0?6.8:4.4),1.);
    return phase<.48?std::sin(Pi*phase/.48)*(.0016+.0017*a.alarm):0.;
}
struct Colony {
    std::optional<fractal::Identity> siteID;
    std::array<Animal,Count> animals{};
    double accumulator{};
    void reset(){siteID.reset();animals={};accumulator=0.;}
    template<class Clear>
    static std::optional<Vec> settle(const fractal::Site& site,const fractal::Deferred& deferred,
                                      bool found,Species species,Vec next,double clock,double lift,
                                      const Clear& clear){
        const auto floor=terrace(site,next,deferred);
        if(!floor)return {};
        next.y=fractal::global(site,site.parts[*floor]).hi.y+.00025;
        if(species==Species::Mote)next.y+=.018+.005*std::sin(clock*3.);
        Box bounds=hull(next,species);
        bounds.hi.y+=lift; // include the whole hop in its collision envelope
        if(fractal::overlaps(site,bounds,found,&deferred)||!clear(bounds))return {};
        return next;
    }
    template<class Clear,class Lit>
    int update(const fractal::Site* site,const fractal::Deferred& deferred,bool found,double dt,
               Vec player,bool lamp,const Clear& clear,const Lit& lit){
        if(!site||!site->near(player,Range)){reset();return 0;}
        const auto id=fractal::identity(site->anchor);
        if(siteID!=id){
            reset();siteID=id;
            for(std::size_t i=0;i<Count;++i){
                auto& a=animals[i];
                const int home=int(homeSpecies(site->anchor.kind));
                // Four native-specialist animals and two neighboring visitors.
                a.kind=static_cast<Species>(i<4?home:(home+int(i)-3)%3);
                a.dice=mix(site->anchor.key^unsigned(i+1)*0x85ebca6bu);
                a.clock=shortest(a.dice);a.heading=shortest(a.dice)*2.*Pi;
            }
        }
        accumulator+=std::clamp(dt,0.,Tick*MaxTicks);
        int ticks=0;
        while(accumulator+1e-12>=Tick&&ticks<MaxTicks){
            accumulator=std::max(0.,accumulator-Tick);++ticks;
            for(std::size_t i=0;i<Count;++i){
                auto& a=animals[i];
                a.cooldown-=Tick;
                if(!a.alive){
                    if(a.cooldown>0)continue;
                    a.cooldown=.28+shortest(a.dice)*.68;
                    // One spawn candidate per animal per retry, deterministic.
                    const auto slot=std::min(fractal::TerraceCount-1,std::size_t(shortest(a.dice)*fractal::TerraceCount));
                    if(slot>=site->count||deferred.test(slot))continue;
                    const auto tile=fractal::global(*site,site->parts[slot]);
                    const Vec center=(tile.lo+tile.hi)*.5;
                    if(length(center-player)<.040)continue;
                    const auto point=settle(*site,deferred,found,a.kind,center,a.clock,0.,clear);
                    if(point){a.feet=*point;a.alive=true;}
                    continue;
                }
                a.clock+=Tick;
                const auto center=a.feet+Vec{0,height(a.kind)*.5,0};
                const double distance=length(center-player);
                const bool seen=lamp&&distance<.30&&lit(center);
                a.alarm=std::max(a.alarm-Tick*1.45,distance<.070?1.:seen?.70:0.);
                const double lift=a.kind==Species::Springtail?.0034:0.;
                const auto current=settle(*site,deferred,found,a.kind,a.feet,a.clock,lift,clear);
                if(!current){a.alive=false;continue;}
                a.feet=*current;
                if(a.alarm>0.15&&distance>.001){
                    // Soil crawlers flee a beam/footstep. Motes drift at the
                    // beam rim instead, but also flee immediately up close.
                    Vec delta=a.feet-player;
                    if(seen&&distance>.105&&a.kind==Species::Mote)delta={-delta.z,0,delta.x};
                    const double target=std::atan2(delta.x,delta.z);
                    a.heading+=std::clamp(std::remainder(target-a.heading,2*Pi),-.42,.42);
                }else if(a.cooldown<=0){
                    a.cooldown=.32+shortest(a.dice)*.85;
                    a.heading+=(shortest(a.dice)-.50)*1.44;
                }
                const double step=speed(a.kind)*(1.+1.45*a.alarm)*Tick;
                const Vec stride{std::sin(a.heading)*step,0,std::cos(a.heading)*step};
                const auto candidate=settle(*site,deferred,found,a.kind,a.feet+stride,a.clock,lift,clear);
                const double limit=a.kind==Species::Mote?.012:.0055;
                if(candidate&&std::abs(candidate->y-a.feet.y)<=limit){
                    // Swept broad portion catches narrow props between two
                    // legal endpoints; the elevated hull avoids buried steps.
                    const double y=std::max(candidate->y,a.feet.y);
                    Box path=hull({std::min(a.feet.x,candidate->x),y,std::min(a.feet.z,candidate->z)},a.kind);
                    const auto far=hull({std::max(a.feet.x,candidate->x),y,std::max(a.feet.z,candidate->z)},a.kind);
                    path.hi={far.hi.x,far.hi.y+lift,far.hi.z};
                    if(!fractal::overlaps(*site,path,found,&deferred)&&clear(path)){a.feet=*candidate;continue;}
                }
                a.heading+=(shortest(a.dice)<.5?-1.:1.)*(1.1+shortest(a.dice)*1.4);
                a.cooldown=.18;
            }
        }
        return ticks;
    }
};
}
