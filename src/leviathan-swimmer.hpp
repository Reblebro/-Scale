#pragma once
#include "leviathan-physics.hpp"

namespace leviathan {
// Body-local coordinates: +Y up, -Z forward. Joint angles radians.
// Initial engineering dimensions are not measurements of the portrait.
struct HumanDimensions {
    double stature=1.78,mass=80.,volume=80./SeaDensity;
    double shoulderWidth=.42,hipWidth=.30,upperArm=.30,forearm=.27,thigh=.43,shin=.43;
};
struct HumanJoint {double swing{},bend{};};
using HumanCommand=std::array<HumanJoint,4>; // left arm, right arm, left leg, right leg
struct Limb {Vec root,joint,end;};
inline HumanJoint constrain(HumanJoint j,bool arm){
    return {std::clamp(j.swing,arm?-1.2:-.8,arm?2.8:1.1),std::clamp(j.bend,0.,arm?2.5:2.3)};
}
inline Limb limb(const HumanDimensions& h,size_t i,HumanJoint a){
    bool arm=i<2;double side=i%2?1.:-1.;
    Vec root{side*(arm?h.shoulderWidth:h.hipWidth)*.5,arm?.42:-.08,0};
    double l1=arm?h.upperArm:h.thigh,l2=arm?h.forearm:h.shin;
    Vec joint=root+Vec{0,-std::cos(a.swing),-std::sin(a.swing)}*l1;
    double angle=a.swing+(arm?a.bend:-a.bend);
    return {root,joint,joint+Vec{0,-std::cos(angle),-std::sin(angle)}*l2};
}
inline Vec yawRotate(Vec v,double yaw){
    return {std::cos(yaw)*v.x-std::sin(yaw)*v.z,v.y,std::sin(yaw)*v.x+std::cos(yaw)*v.z};
}
// Finite planar joint model driven by measured or commanded angles; no
// arbitrary movement vector or teleport. Pitch/roll and full-body IK later.
struct HumanSwimmer {
    HumanDimensions dimensions;
    Body body{80.,80./SeaDensity,.48,.8,{0,-12,0},{}};
    HumanCommand joints{};
    double yaw=0;
    static constexpr double Power=450.,ArmRate=4.,LegRate=3.;
    std::array<Limb,4> skeleton()const{
        std::array<Limb,4> result{};
        for(size_t i=0;i<4;++i)result[i]=limb(dimensions,i,joints[i]);
        return result;
    }
    bool step(LocalWater& water,const HumanCommand& desired,double dt=Step){
        if(!body.valid()||!std::isfinite(yaw)||!std::isfinite(dt)||dt<=0||dt>Step)return false;
        for(auto j:desired)if(!std::isfinite(j.swing)||!std::isfinite(j.bend))return false;
        const auto old=skeleton();
        for(size_t i=0;i<4;++i){
            auto target=constrain(desired[i],i<2);double limit=(i<2?ArmRate:LegRate)*dt;
            joints[i].swing+=std::clamp(target.swing-joints[i].swing,-limit,limit);
            joints[i].bend+=std::clamp(target.bend-joints[i].bend,-limit,limit);
        }
        auto now=skeleton();
        // Each actively swept palm/foot exchanges a bounded impulse with
        // the sampled water. No stroke means no powered impulse.
        for(size_t i=0;i<4;++i){
            Vec sweep=yawRotate(now[i].end-old[i].end,yaw)/dt;
            if(length(sweep)<1e-7)continue;
            Vec at=body.position+yawRotate(now[i].end,yaw);
            auto sample=water.sample(at);if(!sample)continue;
            Vec relative=body.velocity+sweep-sample->velocity;
            double speed=length(relative);
            if(speed<1e-7)continue;
            double area=i<2?.018:.025;
            double force=.5*water.density*1.1*area*speed*speed*body.submerged();
            // Reduced-order paddle model; equal/opposite impulse and shared
            // muscular energy budget. No resolved hand pitch or lift yet.
            poweredImpulse(body,water,at,relative*(-1.),force*dt,Power*dt/4.);
        }
        dragImpulse(body,water,dt);hydrostatics(body,water,dt);
        body.position+=body.velocity*dt;
        return true;
    }
};
}
