#pragma once
#include "math.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

// CPU rejection is conservative: a false positive costs a draw, a false
// negative makes scenery disappear. This never changes simulation or shadows.
namespace viewvisibility {
struct Sphere { Vec center{}; double radius{}; bool valid=false; };

template<class Vertices> Sphere enclose(const Vertices& points) {
    if(points.empty())return {};
    Vec lo{std::numeric_limits<double>::infinity(),std::numeric_limits<double>::infinity(),std::numeric_limits<double>::infinity()};
    Vec hi{-lo.x,-lo.y,-lo.z};
    for(const auto& p:points){
        if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))return {};
        for(int i=0;i<3;i++){
            lo[i]=std::min(lo[i],double(i==0?p.x:i==1?p.y:p.z));
            hi[i]=std::max(hi[i],double(i==0?p.x:i==1?p.y:p.z));
        }
    }
    const Vec center=(lo+hi)*.5;
    return {center,length((hi-lo)*.5),true};
}

inline Sphere placed(Sphere local,Vec origin,double scale,double heading,double pitch,double gait=0) {
    if(!local.valid||!std::isfinite(scale)||!std::isfinite(heading)||!std::isfinite(pitch)||!std::isfinite(gait))return {};
    const double cy=std::cos(heading),sy=std::sin(heading),ct=std::cos(pitch),st=std::sin(pitch);
    // Mirrors the OpenGL field vertex shader's incline-then-yaw convention.
    const auto q=local.center;
    const Vec tilted{q.x,ct*q.y+st*q.z,-st*q.y+ct*q.z};
    const Vec rotated{cy*tilted.x+sy*tilted.z,tilted.y,-sy*tilted.x+cy*tilted.z};
    const Vec center=origin+rotated*scale;
    const double radius=(local.radius+std::abs(gait))*std::abs(scale);
    if(!std::isfinite(radius)||!std::isfinite(center.x)||!std::isfinite(center.y)||!std::isfinite(center.z))return {};
    return {center,radius,true};
}

enum class CutRelation {Intersecting,Outside,Inside};
inline CutRelation cutRelation(Sphere sphere,Vec lo,Vec hi,double inset){
    if(!sphere.valid || !std::isfinite(inset) || inset<0 ||
       !std::isfinite(sphere.radius) || sphere.radius<0)return CutRelation::Intersecting;
    const double r=sphere.radius+inset;
    bool inside=true;
    for(int i=0;i<3;++i){
        if(!std::isfinite(lo[i]) || !std::isfinite(hi[i]) ||
           !std::isfinite(sphere.center[i]) || lo[i]>=hi[i])return CutRelation::Intersecting;
        inside=inside && sphere.center[i]-r>lo[i] && sphere.center[i]+r<hi[i];
    }
    for(int i=0;i<3;++i)
        if(sphere.center[i]+r<lo[i] || sphere.center[i]-r>hi[i])return CutRelation::Outside;
    return inside?CutRelation::Inside:CutRelation::Intersecting;
}

inline bool visible(Sphere sphere,Vec eye,Vec forward,Vec right,Vec up,
                    double fov,double aspect,double zNear,double zFar,double playerScale=1) {
    if(!sphere.valid||fov<=0||aspect<=0||zFar<=zNear||!std::isfinite(fov)||!std::isfinite(aspect))return true;
    const Vec d=sphere.center-eye;
    if(!std::isfinite(d.x)||!std::isfinite(d.y)||!std::isfinite(d.z))return true;
    // Draw any geometry near the camera, including first-person tools.
    if(length(d)<=sphere.radius+2.5*std::max(0.001,playerScale))return true;
    // A small angular margin prevents edge popping in rapid camera turns.
    const double r=sphere.radius+std::max(0.02*length(d),0.05*std::max(1.0,playerScale));
    const double depth=dot(d,forward);
    if(depth+r<zNear||depth-r>zFar)return false;
    for(const Vec plane:{forward*(aspect/fov)+right,forward*(aspect/fov)-right,
                         forward/fov+up,forward/fov-up})
        if(dot(d,plane)+r*length(plane)<0)return false;
    return true;
}
}
