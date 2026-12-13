#pragma once
#include "vr-stereo.hpp"
#include <array>
#include <optional>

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
    double scale=1;
    bool turnArmed=false;
    Quaternion orientation()const{return {0,std::sin(yaw*.5),0,std::cos(yaw*.5)};}
    Pose toWorld(Pose tracked)const{
        return {origin+rotate(orientation(),tracked.position)*scale,compose(orientation(),tracked.orientation)};
    }
    bool rescale(double next,Vec head,double floor){
        if(!finite(head)||!std::isfinite(floor)||!std::isfinite(next)||next<.125||next>1||next==scale)return false;
        Vec pivot=toWorld({head,{}}).position;
        const double eyeHeight=std::clamp((pivot.y-floor)/scale,.65,2.2);
        scale=next;pivot.y=floor+eyeHeight*scale;
        origin=pivot-rotate(orientation(),head)*scale;return true;
    }
    bool teleport(Vec surface,Vec head,double currentFloor){
        if(!finite(surface)||!finite(head)||!std::isfinite(currentFloor))return false;
        const double clearance=std::clamp((toWorld({head,{}}).position.y-currentFloor)/scale,.65,2.2);
        origin=surface+Vec{0,clearance*scale,0}-rotate(orientation(),head)*scale;return true;
    }
    // A stick must return to neutral before each turn, including after loss
    // of tracking/focus. Both eyes and hands use the same rigid transform.
    bool snap(double x,Vec head,bool valid){
        if(!valid||!std::isfinite(x)||!finite(head)){turnArmed=false;return false;}
        if(std::abs(x)<.25){turnArmed=true;return false;}
        if(std::abs(x)<.75||!turnArmed)return false;
        turnArmed=false;
        const Vec pivot=origin+rotate(orientation(),head)*scale;
        yaw=std::remainder(yaw-(x>0?1:-1)*Pi/6,2*Pi);
        origin=pivot-rotate(orientation(),head)*scale;
        return true;
    }

    using Hands=std::array<std::optional<Pose>,2>;
    Hands turnAndLocateHands(double stick,Vec head,bool stickActive,Hands tracked){
        // Aim tracking and stick input are independent. A last-known pose
        // must not arm a turn; require a new neutral sample after loss.
        snap(stick,head,stickActive&&tracked[1].has_value());
        // Transform both hands after the turn so aim and rendering agree.
        for(auto& hand:tracked)if(hand)hand=toWorld(*hand);
        return tracked;
    }
};
inline Matrix model(Pose p){
    const Vec r=rotate(p.orientation,{1,0,0}),u=rotate(p.orientation,{0,1,0}),b=rotate(p.orientation,{0,0,1});
    return {float(r.x),float(r.y),float(r.z),0,float(u.x),float(u.y),float(u.z),0,
            float(b.x),float(b.y),float(b.z),0,float(p.position.x),float(p.position.y),float(p.position.z),1};
}
}
