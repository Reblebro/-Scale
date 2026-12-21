#pragma once

#include "math.hpp"
#include <algorithm>
#include <cmath>

namespace goblinperception {
// Horizontal field of view: 52 degrees to either side of the tracked head.
// Test the cheap cone before raycasting so targets behind a guard cost no ray.
inline bool canSeeDirection(Vec sight,double yaw,double headTurn){
    constexpr double HalfFovCos=.6156614753256583; // cos(52 degrees)
    const double horizontalSquared=sight.x*sight.x+sight.z*sight.z;
    if(!(horizontalSquared>0.))return false;
    const double gazeyaw=yaw+headTurn;
    const double forward=sight.x*std::sin(gazeyaw)+sight.z*std::cos(gazeyaw);
    return forward>0. && forward*forward>=horizontalSquared*HalfFovCos*HalfFovCos;
}

template<class Occluded>
bool sees(Vec eyes,Vec target,double yaw,double headTurn,double scale,Occluded&& occluded){
    const Vec ray=target-eyes;
    if(!canSeeDirection(ray,yaw,headTurn))return false;
    // Level-headed guards cannot see a visitor almost straight above or
    // below just because their horizontal projection falls within the cone.
    constexpr double VerticalTan=1.4281480067421144; // tan(55 degrees)
    const double horizontal=std::hypot(ray.x,ray.z);
    if(std::abs(ray.y)>horizontal*VerticalTan)return false;
    const double distance=std::hypot(horizontal,ray.y);
    if(!(scale>0.)||!std::isfinite(scale)||!std::isfinite(distance)||!(distance>.01*scale))return false;
    // Avoid ending inside the target's render geometry, but still cast most
    // of the actual eye ray when the target is right beside the guard.
    const double padding=std::min(.16*scale,distance*.10);
    return !occluded(eyes,ray/distance,distance-padding);
}
// Optional visitor attention: one short look, not aggro or a chase. Position
// changes only when a ray actually sees the visitor. No save format changes.
struct VisitorNotice {
    static constexpr double Near=10.5,Far=16.;
    static constexpr double PauseCooldown=1.25;
    double sampleAt{},rememberUntil{},pauseUntil{},pauseReadyAt{};
    Vec lastSeen{};
    bool watching(double clock) const{return clock<rememberUntil;}
    bool pausing(double clock) const{return clock<pauseUntil;}
    template<class Visible>
    void update(double clock,int role,bool available,Vec target,Visible&& visible){
        if(!available){
            // Forget the visitor when out of range, but don't let oscillation
            // across a range edge freeze the sentinel's patrol every frame.
            sampleAt=rememberUntil=pauseUntil=0.;lastSeen={};
            return;
        }
        if(clock<sampleAt)return;
        role=std::clamp(role,0,2);
        sampleAt=clock+.12+.04*role;
        if(!visible())return;
        const bool acquired=!watching(clock);
        lastSeen=target;
        constexpr double patience[]={.60,1.05,.35}; // sentinel, forager, merchant
        rememberUntil=clock+patience[role];
        // Only a fresh sighting makes the sentinel pause. Repeated visible
        // samples can maintain attention but cannot freeze its patrol.
        if(role==0 && acquired && clock>=pauseReadyAt){
            pauseUntil=clock+.28;
            pauseReadyAt=clock+PauseCooldown;
        }
    }
};
// Visually prepare for a threat only while the guard can see it. This is
// an animation envelope, never a damage reduction or aggression decision.
inline double braceStep(double current,double dt,bool visibleDefense){
    const double target=visibleDefense?1.:0.;
    return target+(current-target)*std::exp(-(visibleDefense?12.:8.)*std::max(0.,dt));
}
}
