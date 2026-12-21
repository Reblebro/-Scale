#pragma once
#include "campaign-current.hpp"
#include <array>
#include <iomanip>
#include <istream>
#include <limits>
#include <ostream>

// Session-local scout sub using the campaign's actual water and solid
// queries. This adapter is kinematic; it does not run the Leviathan lab tank.
namespace campaign_sub {
inline constexpr double HullRadius=1.78, HullHalfHeight=.66, HatchReach=3.2;
inline constexpr double HatchHeight=.60;
inline Vec hatch(Vec center){return center+Vec{0,HatchHeight,0};}
// Guidance is relative to the actual hatch, not the submerged hull center.
struct ReturnFix { double range{},horizontal{},elevation{}; };
inline ReturnFix returnFix(Vec feet,Vec center){
    const Vec d=hatch(center)-(feet+Vec{0,1.05,0});
    return {length(d),std::hypot(d.x,d.z),d.y};
}
inline Vec nose(double yaw){return {std::sin(yaw),0,-std::cos(yaw)};}
inline Vec starboard(double yaw){return {std::cos(yaw),0,std::sin(yaw)};}
struct State {
    std::optional<Vec> position;
    Vec boardingFeet{},velocity{};
    double yaw{},searchCooldown{};
    bool piloting{},awaitingWaterCheck{};
    void leave(){piloting=false;velocity={};}
    void reset(){*this={};}
};
inline Box hull(Vec p){
    constexpr Vec pad{HullRadius,HullHalfHeight,HullRadius};
    return {p-pad,p+pad};
}
// FRONTIER 7 readers ignore unknown optional lines. Serialize position and
// heading only: the new session starts with a stopped, unoccupied craft.
inline bool validRecord(Vec p,double heading){
    if(!campaign_water::finite(p)||!std::isfinite(heading))return false;
    const Box b=hull(p);
    // Match World::overlaps exactly, including legal tangency at each wall.
    return b.lo.x>=-2048&&b.hi.x<=2048&&b.lo.z>=-2048&&b.hi.z<=2048&&
        b.lo.y>=0.&&b.hi.y<=96.;
}
inline void write(std::ostream& out,const State& s){
    if(s.position && validRecord(*s.position,s.yaw)){
        // Low caller precision could round the scout inside a wall and cause
        // the berth to be rejected on reload. Restore the caller's format.
        const auto precision=out.precision();
        const auto flags=out.flags();
        out<<std::defaultfloat<<std::setprecision(std::numeric_limits<double>::max_digits10)
           <<"scout1 "<<s.position->x<<" "<<s.position->y<<" "<<s.position->z<<" "<<s.yaw<<"\n";
        out.precision(precision);out.flags(flags);
    }
}
inline bool read(std::istream& in,State& s){
    Vec p;double heading;
    if(!(in>>p.x>>p.y>>p.z>>heading) || !validRecord(p,heading))return false;
    in>>std::ws;
    if(!in.eof() || s.position)return false;
    s={};
    s.position=p;s.yaw=std::remainder(heading,2*Pi);s.awaitingWaterCheck=true;
    return true;
}

template<class Wet,class Clear>
bool navigable(Vec at,const Wet& wet,const Clear& clear){
    return validRecord(at,0.)&&wet(at)&&wet(at-Vec{0,.45,0})&&clear(hull(at));
}
template<class Wet,class Clear,class Path>
bool moor(State& s,Vec swimmer,double heading,const Wet& wet,const Clear& clear,const Path& path){
    if(s.position)return true;
    if(!campaign_water::finite(swimmer)||!std::isfinite(heading))return false;
    heading=std::remainder(heading,2*Pi);
    const Vec forward=nose(heading),right=starboard(heading),start=swimmer+Vec{0,.83,0};
    // Bounded local search, never carve terrain or move a previously placed craft.
    const auto search=[&](const auto& angles,const auto& offsets){
        for(double distance:{4.,6.,8.,11.}){
            for(double angle:angles){
                const Vec dir=forward*std::cos(angle)+right*std::sin(angle);
                for(double dy:offsets){
                    const Vec p=start+dir*distance+Vec{0,dy,0};
                    if(navigable(p,wet,clear)&&path(start,hatch(p))){
                        s.position=p;s.yaw=heading;return true;
                    }
                }
            }
        }
        return false;
    };
    // Keep the usual near-surface berth. Only look deeper when no shallow
    // candidate works, such as under a shallow overhang.
    const auto headings=std::array{0.,.70,-.70,1.35,-1.35,Pi};
    const auto shallow=std::array{.12,-.44,-1.0};
    const auto deep=std::array{-1.60,-2.30};
    const auto rearQuarter=std::array{2.24,-2.24};
    return search(headings,shallow)||search(rearQuarter,shallow)||
        search(headings,deep)||search(rearQuarter,deep);
}
template<class Path>
bool canBoard(const State& s,Vec swimmer,const Path& path){
    if(!s.position || s.piloting || s.awaitingWaterCheck ||
       !campaign_water::finite(swimmer)||!validRecord(*s.position,s.yaw))return false;
    const Vec eye=swimmer+Vec{0,1.05,0};
    const Vec grip=hatch(*s.position);
    return returnFix(swimmer,*s.position).range<=HatchReach&&path(eye,grip);
}
template<class Valid,class Path>
std::optional<Vec> exitPoint(const State& s,const Valid& valid,const Path& path){
    if(!s.position || !s.piloting || s.awaitingWaterCheck ||
       !validRecord(*s.position,s.yaw)||!campaign_water::finite(s.velocity)||
       length(s.velocity)>.72)return {};
    const auto p=*s.position;
    const Vec right=starboard(s.yaw),ahead=nose(s.yaw);
    const auto findExit=[&](Vec dir,double distance)->std::optional<Vec>{
        for(double y:{-1.15,-.78,-.32,.20}){
            const Vec at=p+dir*distance+Vec{0,y,0};
            if(valid(at)&&path(hatch(p),at+Vec{0,.75,0}))return at;
        }
        return {};
    };
    // Full-sized swimmers have a .24 m horizontal half-width. Radius
    // along this ray varies with yaw because the conservative hull is AABB.
    const auto distance=[](Vec dir,double preferred){
        const double face=std::max(std::abs(dir.x),std::abs(dir.z));
        return std::max(preferred,(HullRadius+.24+.04)/face);
    };
    for(Vec dir:{right,right*-1.,ahead,ahead*-1.})
        if(auto at=findExit(dir,distance(dir,2.25)))return at;
    // Prioritize the normal hatch side before the alternate exits.
    for(Vec diagonal:{right+ahead,right-ahead,right*-1.+ahead,right*-1.-ahead}){
        const Vec dir=unit(diagonal);
        if(auto at=findExit(dir,distance(dir,3.15)))return at;
    }
    return {};
}
template<class Wet,class Clear,class Flow=campaign_water::Still>
void advance(State& s,double dt,double surge,double sway,double rise,double lookYaw,const Wet& wet,const Clear& clear,const Flow& flow={},double propellerPower=1.){
    if(!s.piloting || !s.position || s.awaitingWaterCheck || !std::isfinite(dt) || dt<=0)return;
    // Losing one input sample should not stop a moving craft and its current.
    if(!std::isfinite(surge))surge=0.;
    if(!std::isfinite(sway))sway=0.;
    if(!std::isfinite(rise))rise=0.;
    if(!std::isfinite(lookYaw))lookYaw=s.yaw;
    dt=std::min(dt,1./30.);
    if(!validRecord(*s.position,s.yaw)||!navigable(*s.position,wet,clear)){
        s.velocity={};return;
    }
    constexpr double Thrust=4.6, MaxPower=1.20, RiseSpeed=1.75, CurrentCoupling=.65;
    if(!campaign_water::finite(s.velocity))s.velocity={};
    // A bad finite cached velocity must not jump across terrain between
    // endpoint collision probes.
    const double vertical=std::clamp(s.velocity.y,-RiseSpeed,RiseSpeed);
    s.velocity=campaign_water::boundedHorizontal(s.velocity,Thrust*MaxPower+CurrentCoupling*campaign_water::MaxSpeed);
    s.velocity.y=vertical;
    if(!std::isfinite(propellerPower))propellerPower=1.;
    s.yaw=std::remainder(s.yaw,2*Pi);
    const double turn=std::remainder(std::remainder(lookYaw,2*Pi)-s.yaw,2*Pi);
    const double yawStep=std::clamp(turn,-1.45*dt,1.45*dt);
    const double thrustYaw=s.yaw+yawStep*.5;
    s.yaw=std::remainder(s.yaw+yawStep,2*Pi);
    Vec planar=nose(thrustYaw)*std::clamp(surge,-1.,1.)+starboard(thrustYaw)*std::clamp(sway,-1.,1.);
    if(length(planar)>1.)planar=unit(planar);
    const Vec desired=planar*(Thrust*std::clamp(propellerPower,1.,MaxPower))+Vec{0,RiseSpeed*std::clamp(rise,-1.,1.),0}+
        campaign_water::bounded(flow(*s.position))*CurrentCoupling;
    constexpr double response=3.8;
    const double blend=-std::expm1(-response*dt);
    const Vec delta=desired*dt+(s.velocity-desired)*(blend/response);
    s.velocity+=(desired-s.velocity)*blend;
    for(int axis:{0,2,1}){
        if(std::abs(delta[axis])<1e-7)continue;
        const Vec from=*s.position;
        const auto path=campaign_water::waterPrefix(from,axis,delta[axis],[&](Vec p){
            return wet(p)&&wet(p-Vec{0,.45,0});
        });
        const double amount=path.wetDistance;
        if(std::abs(amount)<1e-7){
            s.velocity[axis]=0;
            continue;
        }
        Vec next=from;
        next[axis]+=amount;
        if(navigable(next,wet,clear)){
            *s.position=next;
            if(!path.complete)s.velocity[axis]=0;
            continue;
        }
        // Apply the safe part of a blocked stroke rather than hovering a
        // whole frame step off the obstruction. Fast-reject resting contact.
        const double near=std::min(std::abs(amount),.0001);
        next[axis]=from[axis]+std::copysign(near,amount);
        if(navigable(next,wet,clear)){
            double lo=near/std::abs(amount),hi=1.;
            for(int i=0;i<10;++i){
                const double t=(lo+hi)*.5;
                next[axis]=from[axis]+amount*t;
                if(navigable(next,wet,clear))lo=t;
                else hi=t;
            }
            (*s.position)[axis]=from[axis]+amount*lo;
        }
        s.velocity[axis]=0;
    }
}
}
