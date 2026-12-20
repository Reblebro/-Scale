#pragma once
#include "campaign-current.hpp"
#include <istream>
#include <ostream>

// Session-local scout sub using the campaign's actual water and solid
// queries. This adapter is kinematic; it does not run the Leviathan lab tank.
namespace campaign_sub {
inline constexpr double HullRadius=1.78, HullHalfHeight=.66, HatchReach=3.2;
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
    return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&std::isfinite(heading)&&
        std::abs(p.x)<2048-HullRadius&&std::abs(p.z)<2048-HullRadius&&
        p.y>=HullHalfHeight&&p.y<=96-HullHalfHeight;
}
inline void write(std::ostream& out,const State& s){
    if(s.position && validRecord(*s.position,s.yaw))
        out<<"scout1 "<<s.position->x<<" "<<s.position->y<<" "<<s.position->z<<" "<<s.yaw<<"\n";
}
inline bool read(std::istream& in,State& s){
    Vec p;double heading;
    if(!(in>>p.x>>p.y>>p.z>>heading) || !validRecord(p,heading))return false;
    in>>std::ws;
    if(!in.eof() || s.position)return false;
    s.position=p;s.yaw=std::remainder(heading,2*Pi);s.leave();s.awaitingWaterCheck=true;
    return true;
}

template<class Wet,class Clear>
bool navigable(Vec at,const Wet& wet,const Clear& clear){
    return wet(at)&&clear(hull(at));
}
template<class Wet,class Clear,class Path>
bool moor(State& s,Vec swimmer,double heading,const Wet& wet,const Clear& clear,const Path& path){
    if(s.position)return true;
    const Vec forward=nose(heading),right=starboard(heading),start=swimmer+Vec{0,.83,0};
    // Bounded local search, never carve terrain or move a previously placed craft.
    for(double distance:{4.,6.,8.,11.}){
        for(double angle:{0.,.70,-.70,1.35,-1.35,Pi}){
            const Vec dir=forward*std::cos(angle)+right*std::sin(angle);
            for(double dy:{.12,-.44,-1.0}){
                const Vec p=start+dir*distance+Vec{0,dy,0};
                if(navigable(p,wet,clear)&&wet(p+Vec{0,-.45,0})&&path(start,p)){
                    s.position=p;s.yaw=heading;return true;
                }
            }
        }
    }
    return false;
}
template<class Path>
bool canBoard(const State& s,Vec swimmer,const Path& path){
    if(!s.position || s.piloting || s.awaitingWaterCheck)return false;
    const Vec eye=swimmer+Vec{0,1.05,0};
    return length(*s.position-eye)<=HatchReach&&path(eye,*s.position);
}
template<class Valid,class Path>
std::optional<Vec> exitPoint(const State& s,const Valid& valid,const Path& path){
    if(!s.position || !s.piloting || length(s.velocity)>.72)return {};
    const auto p=*s.position;
    for(Vec dir:{starboard(s.yaw),starboard(s.yaw)*-1.,nose(s.yaw),nose(s.yaw)*-1.})
        for(double y:{-1.15,-.78,-.32,.20}){
            const Vec at=p+dir*2.25+Vec{0,y,0};
            if(valid(at)&&path(p,at+Vec{0,.75,0}))return at;
        }
    return {};
}
template<class Wet,class Clear,class Flow=campaign_water::Still>
void advance(State& s,double dt,double surge,double sway,double rise,double lookYaw,const Wet& wet,const Clear& clear,const Flow& flow={},double propellerPower=1.){
    if(!s.piloting || !s.position || !std::isfinite(dt) || dt<=0 || !std::isfinite(surge) ||
       !std::isfinite(sway) || !std::isfinite(rise) || !std::isfinite(lookYaw))return;
    dt=std::min(dt,1./30.);
    const double turn=std::remainder(lookYaw-s.yaw,2*Pi);
    s.yaw=std::remainder(s.yaw+std::clamp(turn,-1.45*dt,1.45*dt),2*Pi);
    Vec planar=nose(s.yaw)*std::clamp(surge,-1.,1.)+starboard(s.yaw)*std::clamp(sway,-1.,1.);
    if(length(planar)>1.)planar=unit(planar);
    if(!navigable(*s.position,wet,clear)){s.velocity={};return;}
    const Vec desired=planar*(4.6*std::clamp(propellerPower,1.,1.20))+Vec{0,1.75*std::clamp(rise,-1.,1.),0}+
        campaign_water::bounded(flow(*s.position))*.65;
    constexpr double response=3.8;
    const double blend=-std::expm1(-response*dt);
    const Vec delta=desired*dt+(s.velocity-desired)*(blend/response);
    s.velocity+=(desired-s.velocity)*blend;
    for(int axis:{0,2,1}){
        if(std::abs(delta[axis])<1e-7)continue;
        auto next=*s.position;
        next[axis]+=delta[axis];
        if(navigable(next,wet,clear))*s.position=next;
        else s.velocity[axis]=0;
    }
}
}
