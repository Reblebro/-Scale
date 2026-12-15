#pragma once
#include "leviathan-physics.hpp"

namespace leviathan {
// Single-axis rigid-hull model. +Z is the roll axis; port and starboard
// contacts exchange real impulses with the water, no scripted rock motion.
struct RockingSub:Vehicle {
    double roll{}, rollRate{};
    double halfBeam=1.25, rollInertia=1400., keelArm=.28;
    bool valid()const{
        return body.valid()&&std::isfinite(roll)&&std::isfinite(rollRate)&&
            std::isfinite(halfBeam)&&halfBeam>0&&std::isfinite(rollInertia)&&rollInertia>0&&
            std::isfinite(keelArm)&&keelArm>=0;
    }
    double kineticEnergy()const{return body.energy()+.5*rollInertia*rollRate*rollRate;}
    Vec station(int side)const{
        const double r=(side<0?-1.:1.)*halfBeam;
        return {r*std::cos(roll),r*std::sin(roll),0};
    }
    bool exchangeHullDrag(LocalWater& water,Vec lever,double dt){
        if(!valid()||!finite(lever)||!std::isfinite(dt)||dt<=0||dt>Step)return false;
        const double wet=body.submerged();
        if(wet<=0.||body.position.y+lever.y>0.)return false;
        auto sample=water.sample(body.position+lever);
        if(!sample)return false;
        const Vec tangent{-lever.y,lever.x,0.};
        const Vec relative=body.velocity+tangent*rollRate-sample->velocity;
        const double speed=length(relative);
        if(!std::isfinite(speed)||speed<1e-10)return false;
        const Vec direction=relative/speed;
        const double twist=dot(tangent,direction);
        const double inverse=1./body.mass+sample->inverseMass+twist*twist/rollInertia;
        const double raw=.25*water.density*body.drag*body.area*wet*speed*speed*dt;
        // Impulse limited to equilibrium: drag can transfer or dissipate
        // energy, never create it or flip slip direction in a single contact.
        const Vec force=direction*(-std::min(raw,speed/inverse));
        if(!finite(force))return false;
        exchangeImpulse(body,water,*sample,force);
        rollRate+=dot(tangent,force)/rollInertia;
        return true;
    }
    void step(LocalWater& water,Vec direction,double throttle,double dt=Step){
        if(!valid()||!finite(direction)||!std::isfinite(throttle)||!std::isfinite(dt)||dt<=0||dt>Step)return;
        auto& body=body;
        throttle=std::clamp(throttle,-1.,1.);
        const double wet=body.submerged();
        poweredImpulse(body,water,body.position,direction*(throttle<0?-1.:1.),
            maxThrust*std::abs(throttle)*dt*wet,power*std::abs(throttle)*dt);
        // Alternate first side to spread sequential-solver ordering bias.
        const int side=portFirst_?-1:1;portFirst_=!portFirst_;
        exchangeHullDrag(water,station(side),dt);
        exchangeHullDrag(water,station(-side),dt);
        hydrostatics(body,water,dt);
        // Offset center of buoyancy produces a passive righting moment.
        rollRate-=water.density*body.volume*Gravity*wet*keelArm*std::sin(roll)*dt/rollInertia;
        roll=std::remainder(roll+rollRate*dt,2*Pi);
        body.position+=body.velocity*dt;
    }
private:
    bool portFirst_=true;
};
}
