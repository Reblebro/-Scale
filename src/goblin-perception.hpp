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
    const double distance=length(ray);
    if(!(distance>.01*scale))return false;
    return !occluded(eyes,ray/distance,std::max(0.,distance-.16*scale));
}
}
