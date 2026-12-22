#pragma once
#include "math.hpp"
#include <algorithm>
#include <cmath>

namespace goblin_foot {
struct PlantedLeg { Vec knee,ankle; };

// A ledge can place the ankle almost directly along the preferred knee
// direction. Pick a bend perpendicular to that line even in this case.
inline PlantedLeg solve(Vec hip,Vec target,double upper,double lower,bool right){
    const Vec request=target-hip;
    const double distance=std::clamp(length(request),std::abs(upper-lower)+.003,upper+lower-.003);
    Vec axis=unit(request);
    if(length(axis)<.1)axis={0,-1,0};
    const double along=(upper*upper+distance*distance-lower*lower)/(2*distance);
    const double bendHeight=std::sqrt(std::max(0.,upper*upper-along*along));
    const double sign=right?1.:-1.;
    const Vec hint{sign*.10,0,.90}, projected=hint-axis*dot(hint,axis);
    // Prefer the outward side if the normal forward projection would amplify
    // tiny terrain jitter. For vertical legs the forward hint is never degenerate.
    const Vec outward{sign,0,0};
    const Vec bend=unit(length(projected)>.025?projected:outward-axis*dot(outward,axis));
    return {hip+axis*along+bend*bendHeight,hip+axis*distance};
}
}
