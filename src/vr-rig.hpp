#pragma once
#include "vr-stereo.hpp"
#include <array>
#include <chrono>
#include <optional>

namespace scalevr {
inline Quaternion compose(Quaternion a,Quaternion b){
    a=normalized(a);b=normalized(b);
    Vec u{a.x,a.y,a.z},v{b.x,b.y,b.z};
    Vec n=v*a.w+u*b.w+cross(u,v);
    return normalized({n.x,n.y,n.z,a.w*b.w-dot(u,v)});
}
// A drifted center can rearm, but a brief spike cannot turn the view.
struct SnapTurnInput {
    using Clock=std::chrono::steady_clock;
    using Time=Clock::time_point;
    static constexpr double Neutral=.45, Engage=.80, HorizontalBias=1.20;
    static constexpr auto CenterTime=std::chrono::milliseconds(100);
    static constexpr auto HoldTime=std::chrono::milliseconds(55);
    static constexpr auto MaxSampleGap=std::chrono::milliseconds(100);
    bool armed=false;
    int direction=0;
    std::optional<Time> centerSince, deflectionSince, last;

    void clear(){*this=SnapTurnInput{};}
    int update(double x,double y,bool valid,Time now){
        if(!valid||!std::isfinite(x)||!std::isfinite(y)){clear();return 0;}
        if(last&&(now<*last||now-*last>MaxSampleGap))clear();
        last=now;
        if(std::hypot(x,y)<=Neutral){
            if(!centerSince)centerSince=now;
            if(now-*centerSince>=CenterTime)armed=true;
        }else centerSince.reset();

        const int requested=std::abs(x)>=Engage&&std::abs(x)>=HorizontalBias*std::abs(y)?(x>0?1:-1):0;
        if(!armed||!requested){direction=0;deflectionSince.reset();return 0;}
        if(requested!=direction){direction=requested;deflectionSince=now;return 0;}
        if(now-*deflectionSince<HoldTime)return 0;
        armed=false;direction=0;deflectionSince.reset();
        return requested;
    }
};
struct TrackingRig {
    Vec origin{};
    double yaw{};
    double scale=1;
    SnapTurnInput turnInput;
    Quaternion orientation()const{return {0,std::sin(yaw*.5),0,std::cos(yaw*.5)};}
    Pose toWorld(Pose tracked)const{
        return {origin+rotate(orientation(),tracked.position)*scale,compose(orientation(),tracked.orientation)};
    }
    bool rescale(double next,Vec head,double floor){return rescaleBounded(next,head,floor,.125,4.);}
    bool rescaleBounded(double next,Vec head,double floor,double minimum,double maximum){
        if(!finite(head)||!std::isfinite(floor)||!std::isfinite(next)||!std::isfinite(minimum)||
           !std::isfinite(maximum)||minimum<=0||maximum<minimum||next<minimum||next>maximum||next==scale)return false;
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
    bool smoothTurn(double x,Vec head,bool valid,double dt){
        if(!valid||!finite(head)||!std::isfinite(x)||!std::isfinite(dt)||dt<=0||std::abs(x)<=.18)return false;
        const auto pivot=toWorld({head,{}}).position;
        yaw=std::remainder(yaw-std::clamp(x,-1.,1.)*Pi*.65*std::min(dt,.05),2*Pi);
        origin=pivot-rotate(orientation(),head)*scale;return true;
    }
    // Keep the physical head pivot fixed when applying a confirmed turn.
    bool snap(double x,double y,Vec head,bool valid,SnapTurnInput::Time now){
        const int turn=turnInput.update(x,y,valid&&finite(head),now);
        if(!turn)return false;
        const Vec pivot=origin+rotate(orientation(),head)*scale;
        yaw=std::remainder(yaw-turn*Pi/6,2*Pi);
        origin=pivot-rotate(orientation(),head)*scale;
        return true;
    }

    using Hands=std::array<std::optional<Pose>,2>;
    Hands turnAndLocateHands(double x,double y,Vec head,bool stickActive,Hands tracked,SnapTurnInput::Time now){
        // Aim tracking and stick input are independent. A last-known pose
        // must not arm a turn; require a stable neutral interval after loss.
        snap(x,y,head,stickActive&&tracked[1].has_value(),now);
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
