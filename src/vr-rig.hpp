#pragma once
#include "vr-stereo.hpp"

namespace scalevr {
inline Quaternion compose(Quaternion a,Quaternion b){
    a=normalized(a);b=normalized(b);
    Vec u{a.x,a.y,a.z},v{b.x,b.y,b.z};
    Vec n=v*a.w+u*b.w+cross(u,v);
    return normalized({n.x,n.y,n.z,a.w*b.w-dot(u,v)});
}
struct TrackingRig {
    Vec origin{};
    double yaw{};
    bool turnArmed=false;
    Quaternion orientation()const{return {0,std::sin(yaw*.5),0,std::cos(yaw*.5)};}
    Pose toWorld(Pose tracked)const{
        return {origin+rotate(orientation(),tracked.position),compose(orientation(),tracked.orientation)};
    }
    // A stick must return to neutral before each turn, including after loss
    // of tracking/focus. Both eyes and hands use the same rigid transform.
    bool snap(double x,Vec head,bool valid){
        if(!valid||!std::isfinite(x)||!finite(head)){turnArmed=false;return false;}
        if(std::abs(x)<.25){turnArmed=true;return false;}
        if(std::abs(x)<.75||!turnArmed)return false;
        turnArmed=false;
        const Vec pivot=origin+rotate(orientation(),head);
        yaw=std::remainder(yaw-(x>0?1:-1)*Pi/6,2*Pi);
        origin=pivot-rotate(orientation(),head);
        return true;
    }
};
inline Matrix model(Pose p){
    const Vec r=rotate(p.orientation,{1,0,0}),u=rotate(p.orientation,{0,1,0}),b=rotate(p.orientation,{0,0,1});
    return {float(r.x),float(r.y),float(r.z),0,float(u.x),float(u.y),float(u.z),0,
            float(b.x),float(b.y),float(b.z),0,float(p.position.x),float(p.position.y),float(p.position.z),1};
}
}
