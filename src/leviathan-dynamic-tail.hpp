#pragma once
#include "leviathan-point-tail.hpp"
#include "leviathan-joint.hpp"

namespace leviathan {
// Two dynamic rigid segments, one physical Y-axis hinge. All lengths, mass,
// area and volume are partitioned; there is no additional whole-body proxy.
// Tail lift is still a reduced-order axial coefficient, not resolved fin flow.
struct DynamicTailReport {
    bool accepted{};
    double angle{},rate{},gap{},tilt{},thrustImpulse{},motorWork{},thrustWork{},
        constraintGain{},constraintChange{};
};
struct DynamicTail {
    Species species;
    RigidSwimBody torso,tail;
    JointAnchor pin;
    HingeAlignment alignment;
    HingeStop stop;
    double phase{},tailLength{},maxTorque{};
    static constexpr double TailFraction=.15,TailLengthFraction=.35;
    explicit DynamicTail(Species s,Vec center):species(s){
        const PointTail validated(s,center);
        if(s.maxJointRate<=0 || s.amplitude<=0 || s.frequency<=0)
            throw std::invalid_argument("dynamic tail capability");
        tailLength=s.length*TailLengthFraction;
        const double trunkLength=s.length-tailLength,separation=s.length*.5;
        auto segment=[&](RigidSwimBody& b,double f,double len,Vec at){
            b.body={s.mass*f,s.volume*f,s.area*f,s.drag,at,{}};
            const double a=len*.5,b2=3*b.body.volume/(4*Pi*a);
            b.inertia={b.body.mass*(a*a+b2)/5.,b.body.mass*(a*a+b2)/5.,2*b.body.mass*b2/5.};
            if(!jointBodyValid(b))throw std::invalid_argument("dynamic tail segment");
        };
        segment(torso,1-TailFraction,trunkLength,center-Vec{0,0,separation*TailFraction});
        segment(tail,TailFraction,tailLength,center+Vec{0,0,separation*(1-TailFraction)});
        pin={{0,0,trunkLength*.5},{0,0,-tailLength*.5},.2,.05*s.length,s.mass*s.length*s.maxJointRate};
        const double cap=s.mass*s.length*s.length*s.maxJointRate;
        alignment={{0,1,0},{0,1,0},.2,.5,cap};
        stop={{0,1,0},{0,1,0},{0,0,1},{0,0,1},-s.amplitude,s.amplitude,.5,cap};
        // Nominal torque cap, an engineering assumption derived from the
        // available power and joint speed, not measured muscle strength.
        maxTorque=2*s.power/s.maxJointRate;
        if(!std::isfinite(maxTorque)||!std::isfinite(cap))throw std::invalid_argument("dynamic tail actuator");
    }
    Vec center()const{return (torso.body.position*torso.body.mass+
        tail.body.position*tail.body.mass)/species.mass;}
    Vec axis()const{return unit(scalevr::rotate(torso.orientation,{0,1,0})+scalevr::rotate(tail.orientation,{0,1,0}));}
    double jointAngle()const{
        const Vec n=axis();
        Vec a=scalevr::rotate(torso.orientation,{0,0,1}),b=scalevr::rotate(tail.orientation,{0,0,1});
        a=unit(a-n*dot(a,n));b=unit(b-n*dot(b,n));
        return std::atan2(dot(n,cross(a,b)),dot(a,b));
    }
    double jointRate()const{return dot(tail.omega()-torso.omega(),axis());}
    double anchorGap()const{
        return length(tail.body.position+scalevr::rotate(tail.orientation,pin.localB)-
            torso.body.position-scalevr::rotate(torso.orientation,pin.localA));
    }
    Vec momentum()const{return jointMomentum(torso,tail);}
    Vec angularMomentum()const{return jointAngularMomentum(torso,tail);}
    double energy()const{return torso.energy()+tail.energy();}
    DynamicTailReport step(LocalWater& water,TailIntent intent,double dt=Step){
        DynamicTailReport r;
        if(!jointBodyValid(torso)||!jointBodyValid(tail)||!std::isfinite(phase)||
           !std::isfinite(intent.effort)||!std::isfinite(intent.bend)||
           !std::isfinite(dt)||dt<=0||dt>Step)return r;
        // Bounded transactional adapter: no accepted half-body or fluid state.
        // W01/W07/W10 own the wider field-step transaction and scheduler.
        auto a=*this;auto w=water;
        const double effort=std::clamp(intent.effort,0.,1.),bias=.65*std::clamp(intent.bend,-1.,1.);
        a.phase=std::remainder(a.phase+2*Pi*species.frequency*effort*dt,2*Pi);
        const double target=species.amplitude*effort*(bias+(1-std::abs(bias))*std::sin(a.phase));
        const double targetRate=std::clamp(4*Pi*species.frequency*(target-a.jointAngle()),
            -species.maxJointRate,species.maxJointRate);
        const double budget=species.power*effort*dt;
        const double initialRate=a.jointRate();
        // At zero effort the muscle is disengaged: do not actively drive
        // the hinge back to neutral with a nominal zero-work motor. The
        // joint, water forces and passive angular stops remain active.
        if(effort>0 && budget>0){
            const auto drive=actuateAxis(a.torso,a.tail,a.axis(),targetRate,species.maxJointRate,maxTorque,budget*.5,dt);
            if(!drive.accepted)return r;
            r.motorWork=drive.positiveWork;
        }
        // A motor-only velocity is not a feasible hinge velocity: the
        // anchor also imposes translation and the angular stop can brake.
        // Split the original six sweeps around the external loads. Measure
        // propulsion after projection onto the physical hinge, not before.
        auto account=[&](double d){r.constraintChange+=d;r.constraintGain+=std::max(0.,d);};
        auto constrain=[&](){
            for(int i=0;i<3;++i){
                const auto p=solveAnchor(a.torso,a.tail,a.pin,dt);
                const auto h=solveHingeAlignment(a.torso,a.tail,a.alignment,dt);
                const auto s=solveHingeStop(a.torso,a.tail,a.stop,dt);
                if(!p.accepted||!h.accepted||!s.accepted)return false;
                account(p.kineticChange);account(h.kineticChange);account(s.kineticChange);
            }
            return true;
        };
        if(!constrain())return r;
        // Actual relative angular velocity, not a commanded pose difference.
        // Axial thrust acts at the distal fin on the dynamic tail. Its positive
        // coupled work shares the same budget as the internal motor.
        const Vec fin=scalevr::rotate(a.tail.orientation,{0,0,tailLength*.5});
        const Vec direction=scalevr::rotate(a.torso.orientation,{0,0,-1});
        // For a linearly changing feasible hinge rate, integrate rate squared
        // over the interval instead of holding the end value for the entire tick.
        // This is a time quadrature approximation, not resolved unsteady lift.
        const double finalRate=a.jointRate();
        const double speedSquared=tailLength*tailLength*(initialRate*initialRate+
            initialRate*finalRate+finalRate*finalRate)/3.;
        if(effort>0 && a.tail.body.position.y+fin.y<0){
            const double requested=.5*w.density*species.tailArea*species.thrustCoefficient*
                speedSquared*a.tail.body.submerged()*dt;
            const auto thrust=pointImpulse(a.tail,w,fin,direction,requested,std::max(0.,budget-r.motorWork));
            r.thrustImpulse=thrust.impulse;r.thrustWork=thrust.work;
        }
        // The original form drag area is partitioned exactly once. No
        // whole-body center drag, no duplicated hydrostatic displacement.
        dragImpulse(a.torso.body,w,dt);dragImpulse(a.tail.body,w,dt);
        hydrostatics(a.torso.body,w,dt);hydrostatics(a.tail.body,w,dt);
        // W09 owns all constraint impulses. Motor and fluid impulses are
        // applied once; only the constraint rows repeat. Positive numerical
        // correction work is reported separately, never counted as muscle.
        if(!constrain())return r;
        if(!a.torso.advance(dt)||!a.tail.advance(dt))return r;
        r.angle=a.jointAngle();r.rate=a.jointRate();r.gap=a.anchorGap();
        r.tilt=std::acos(std::clamp(dot(scalevr::rotate(a.torso.orientation,{0,1,0}),
            scalevr::rotate(a.tail.orientation,{0,1,0})),-1.,1.));
        if(!std::isfinite(r.angle)||!std::isfinite(r.rate)||!std::isfinite(r.gap)||
           !std::isfinite(r.tilt)||!std::isfinite(r.constraintGain))return r;
        for(Vec v:w.velocity)if(!finite(v))return r;
        *this=a;water=w;r.accepted=true;return r;
    }
};
}
