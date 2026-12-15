#pragma once
#include "leviathan-swim3d.hpp"

namespace leviathan {
// A2: bounded, prescribed tail hinge with a dynamic rigid torso. The tail
// has no independent mass/inertia yet: its mass is included in the body's
// ellipsoidal inertia proxy. This is a coefficient model, not resolved lift.
struct TailIntent {double effort{},bend{};}; // bend in [-1,1], positive -> +Y torque
struct TailTick {
    double angle{},rate{},requested{},impulse{},positiveWork{};
    Vec offset{},reactionTorque{};
    bool sampled{},advanced{};
};
struct PointTail {
    Species species;
    RigidSwimBody rigid;
    double phase{},angle{};
    explicit PointTail(Species s,Vec position):species(s){
        const Swimmer validated(s,position);
        rigid.body=validated.body;
        if(s.tailLever<=0 || s.tailLever>s.length || s.amplitude>Pi/2)
            throw std::invalid_argument("point-tail geometry");
        // Uniform prolate ellipsoid of equal volume and assumed full length.
        const double a=s.length*.5,b2=3*s.volume/(4*Pi*a);
        rigid.inertia={s.mass*(a*a+b2)/5.,s.mass*(a*a+b2)/5.,2*s.mass*b2/5.};
        if(!rigid.valid())throw std::invalid_argument("point-tail inertia");
    }
    Vec localTail(double theta)const{
        return {species.tailLever*std::sin(theta),0,species.tailLever*std::cos(theta)};
    }
    Vec forward()const{return scalevr::rotate(rigid.orientation,{0,0,-1});}
    // Existing single-body advancement and pointImpulse are authoritative.
    // W09 may replace the prescribed hinge with its dynamic constraint later.
    TailTick step(LocalWater& water,TailIntent input,double dt=Step){
        TailTick report;
        if(!rigid.valid()||!std::isfinite(phase)||!std::isfinite(angle)||
           !std::isfinite(input.effort)||!std::isfinite(input.bend)||
           !std::isfinite(dt)||dt<=0||dt>Step)return report;
        const double effort=std::clamp(input.effort,0.,1.);
        const double bend=std::clamp(input.bend,-1.,1.);
        phase=std::remainder(phase+2*Pi*species.frequency*effort*dt,2*Pi);
        // Allocate angular range between periodic stroke and steering bias.
        const double bias=.65*bend;
        const double target=species.amplitude*effort*(bias+(1-std::abs(bias))*std::sin(phase));
        const double old=angle;
        angle=std::clamp(angle+std::clamp(target-angle,-species.maxJointRate*dt,
            species.maxJointRate*dt),-species.amplitude,species.amplitude);
        report.angle=angle;report.rate=(angle-old)/dt;
        report.offset=scalevr::rotate(rigid.orientation,localTail(angle));
        const Vec at=rigid.body.position+report.offset;
        const Vec axis=forward();
        // Reuse the original axial-thrust coefficient, replacing the
        // small-angle speed approximation by actual hinge chord velocity.
        // Only powered movement produces axial thrust. The sampling stencil
        // is shared with all other actors; no extrapolated edge impulses.
        const double speed=length(localTail(angle)-localTail(old))/dt;
        if(at.y<0 && effort>0 && water.sample(at)){
            report.sampled=true;
            report.requested=.5*water.density*species.tailArea*species.thrustCoefficient*
                speed*speed*rigid.body.submerged()*dt;
            const auto r=pointImpulse(rigid,water,report.offset,axis,report.requested,species.power*effort*dt);
            report.impulse=r.impulse;report.positiveWork=r.work;
            report.reactionTorque=cross(report.offset,axis*r.impulse); // angular impulse, N m s
        }
        // Same original center form drag; never also call distributedHullDrag.
        // Gravity/buoyancy remain the existing spherical proxy.
        dragImpulse(rigid.body,water,dt);
        hydrostatics(rigid.body,water,dt);
        report.advanced=rigid.advance(dt);
        return report;
    }
};
}
