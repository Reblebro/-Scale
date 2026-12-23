#pragma once
#include "vr-fractal-bridge.hpp"
#include <cmath>
namespace scalevr {
// Distinct controller and tracked-hand inputs share the same scale transaction.
struct PinchHand {Vec thumb,index;Pose wrist;};
struct ScaleGesture {
    bool latched{},stickLatched{},pinchNeutral{},stickNeutral{};
    double span{};
    void clear(){latched=stickLatched=pinchNeutral=stickNeutral=false;span=0.;}
    int hands(const std::array<std::optional<PinchHand>,2>& h){
        if(!h[0]||!h[1]||!finite(h[0]->thumb)||!finite(h[0]->index)||
           !finite(h[1]->thumb)||!finite(h[1]->index)){
            latched=pinchNeutral=false;span=0.;return 0;
        }
        const double l=length(h[0]->thumb-h[0]->index),r=length(h[1]->thumb-h[1]->index);
        // Neutral release after reacquisition prevents an unsolicited zoom.
        if(l>.043||r>.043){latched=false;pinchNeutral=true;span=0.;return 0;}
        if(!pinchNeutral)return 0;
        const Vec left=(h[0]->thumb+h[0]->index)*.5,right=(h[1]->thumb+h[1]->index)*.5;
        const double now=length(left-right);
        if(now<.09||now>1.6){latched=false;return 0;}
        if(!latched){
            if(l<.025&&r<.025){latched=true;span=now;}
            return 0;
        }
        // Hold both pinches and pull apart to expand, together to shrink.
        // A single intentional crossing per gesture; repeat after release.
        if(now>span*1.28){latched=false;pinchNeutral=false;return 1;}
        if(now<span*.78){latched=false;pinchNeutral=false;return -1;}
        return 0;
    }
    int thumbstick(double x,double y,bool tracked){
        if(!tracked||!std::isfinite(x)||!std::isfinite(y)){stickLatched=stickNeutral=false;return 0;}
        if(std::hypot(x,y)<.23){stickLatched=false;stickNeutral=true;return 0;}
        if(!stickNeutral||stickLatched||std::abs(x)>.32||std::abs(y)<.78)return 0;
        stickLatched=true;return y>0?1:-1;
    }
};
struct ComfortScale {
    double start=1.,target=1.,elapsed{},duration=.5;
    float vignette{};
    bool active{},blocked{};
    void clear(){active=blocked=false;elapsed=0;vignette=0;}
    static Vec stance(const TrackingRig& rig,Vec head,double floor){
        const Vec p=rig.toWorld({head,{}}).position;return {p.x,floor,p.z};
    }
    bool request(const TrackingRig& rig,const FractalResidence& world,Vec head,double floor,int direction){
        if(active||direction==0||!finite(head)||!std::isfinite(floor))return false;
        const double minimum=world.minimum(stance(rig,head,floor));
        const double wanted=direction<0?minimum:rig.scale<fractal::RevealSize?fractal::RevealSize:1.;
        if((direction<0&&wanted>=rig.scale)||(direction>0&&wanted<=rig.scale))return false;
        start=rig.scale;target=wanted;elapsed=0;
        duration=std::clamp(.28+.085*std::abs(std::log2(target/start)),.35,.95);
        active=true;blocked=false;vignette=0.;return true;
    }
    bool advance(TrackingRig& rig,FractalResidence& room,Vec head,double floor,double dt,bool tracked){
        if(!tracked||!finite(head)||!std::isfinite(floor)||!std::isfinite(dt)){clear();return false;}
        if(!active||dt<=0.)return false;
        const Vec foot=stance(rig,head,floor);
        if(target<room.minimum(foot)-1e-12){clear();blocked=true;return false;}
        elapsed=std::min(duration,elapsed+std::min(dt,.05));
        const double t=elapsed/duration,ease=t*t*(3.-2.*t);
        const double desired=t>=1.?target:std::exp2(std::lerp(std::log2(start),std::log2(target),ease));
        // Sweep scale in bounded geometric increments; every admitted step
        // checks restoring architecture and keeps the same tracked foot pivot.
        const int steps=std::max(1,int(std::ceil(std::abs(std::log2(desired/rig.scale))/.12)));
        double from=rig.scale;bool moved=false;
        for(int i=1;i<=steps;++i){
            const double next=i==steps?desired:std::exp2(std::lerp(std::log2(from),std::log2(desired),double(i)/steps));
            if(next==rig.scale)continue;
            if(room.collision(foot,next,next>rig.scale)){
                clear();blocked=true;return moved;
            }
            if(!rig.rescaleBounded(next,head,floor,fractal::NestedSize,1.)){
                clear();blocked=true;return moved;
            }
            room.refresh(foot,rig.scale);moved=true;
        }
        vignette=float(.64*std::sin(Pi*t));
        if(t>=1.){active=false;vignette=0.;}
        return moved;
    }
};
inline double vignetteAlpha(double radius,double strength){
    if(!std::isfinite(radius)||!std::isfinite(strength))return 0.;
    const double t=std::clamp((radius-.36)/.64,0.,1.);
    return t*t*(3.-2.*t)*std::clamp(strength,0.,.64);
}
// Wrist-mounted three-tier dial: physical meter, centimeter, millimeter.
// The north needle is a world-direction hint, not a hidden quest pointer.
inline std::vector<TerrainVertex> wristScaleGauge(Pose wrist,double size,double yaw){
    std::vector<TerrainVertex> out;
    if(!finite(wrist.position)||!std::isfinite(size)||size<=0||!std::isfinite(yaw))return out;
    const auto emit=[&](Vec a,Vec b,Vec c,Vec color){
        for(Vec p:{a,b,c}){
            p=wrist.position+rotate(wrist.orientation,p*size);
            out.push_back({float(p.x),float(p.y),float(p.z),float(color.x),float(color.y),float(color.z)});
        }
    };
    const auto quad=[&](double x,double z,double w,double h,double y,Vec tint){
        const Vec a{x,y,z},b{x+w,y,z},c{x+w,y,z+h},d{x,y,z+h};
        emit(a,b,c,tint);emit(a,c,d,tint);
    };
    quad(-.068,-.095,.136,.105,.027,{.035,.09,.12});
    const int tier=size<=fractal::NestedSize*1.001?2:size<=fractal::RevealSize*1.001?1:0;
    for(int i=0;i<3;++i)quad(-.057+i*.040,-.083,.033,.025,.028,
        i==tier?Vec{.25,.96,.8}:Vec{.12,.29,.31});
    // Rotate an arrow on the wrist face using the controller/wrist orientation.
    const auto north=rotate({-wrist.orientation.x,-wrist.orientation.y,-wrist.orientation.z,wrist.orientation.w},{0,0,-1});
    const double dir=std::atan2(north.x,-north.z);
    const Vec center{0,.029,-.028},tip=center+Vec{std::sin(dir)*.027,0,-std::cos(dir)*.027};
    const Vec side{std::cos(dir)*.010,0,std::sin(dir)*.010};
    emit(tip,center+side,center-side,{.91,.78,.36});
    return out;
}
}
