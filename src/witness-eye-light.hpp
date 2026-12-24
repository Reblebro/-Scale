#pragma once
#include <algorithm>
#include <cmath>
namespace witnesseye {
inline double smooth(double a,double b,double v){
    const double x=std::clamp((v-a)/(b-a),0.0,1.0);
    return x*x*(3.0-2.0*x);
}
// A compact crimson point is locked to the real rotating globe. Outside
// the narrow frontal cap the response is exactly zero, including the iris
// and rear hemisphere; neither the sockets nor the whole eyeballs glow.
inline float crimsonPin(double theta,bool left){
    return float((left?.96:.82)*(1.-smooth(left?.065:.055,left?.20:.18,theta)));
}
inline float emissive(bool /* left */){return .22f;}
}
