#pragma once
#include "leviathan-swim3d.hpp"

namespace leviathan {
// Reduced-order six-axis vehicle adapter over Lab 10's existing rigid body
// and paired fluid impulse. SI units, +Y up, forward -Z. No separate clock.
// Hull displacement remains the inherited spherical proxy. No ballast or
// structural pressure failure model is claimed.
struct PilotCommand {
    double surge{},sway{},heave{},pitch{},yaw{},roll{};
};
struct PilotReport {
    Vec impulse{},torqueImpulse{};
    double positiveWork{};
    unsigned wetThrusters{};
};
struct PilotedSub {
    RigidSwimBody rigid;
    double thrustPerMotor=2250.,power=18000.;
    Vec buoyancyOffset{0,.28,0};
    Vec halfExtent{1.25,.65,1.8};
    PilotedSub(){
        rigid.body=Vehicle{}.body;
        // Engineering proxy principal moments, not a measured vessel.
        rigid.inertia={2600.,3400.,1400.};
    }
    bool valid() const {
        return rigid.valid()&&finite(halfExtent)&&halfExtent.x>0&&halfExtent.y>0&&halfExtent.z>0&&
            finite(buoyancyOffset)&&std::isfinite(thrustPerMotor)&&thrustPerMotor>=0&&
            std::isfinite(power)&&power>=0;
    }
    static bool validInput(PilotCommand c) {
        return std::isfinite(c.surge)&&std::isfinite(c.sway)&&std::isfinite(c.heave)&&
            std::isfinite(c.pitch)&&std::isfinite(c.yaw)&&std::isfinite(c.roll);
    }
    PilotReport actuate(LocalWater& water,PilotCommand c,double dt=Step) {
        PilotReport report;
        if(!valid()||!validInput(c)||!std::isfinite(dt)||dt<=0||dt>Step||power<=0||thrustPerMotor<=0)return report;
        auto clamp=[](double a){return std::clamp(a,-1.,1.);};
        c={clamp(c.surge),clamp(c.sway),clamp(c.heave),clamp(c.pitch),clamp(c.yaw),clamp(c.roll)};
        const double wet=rigid.body.submerged();
        // Each motor has a fixed independent effort/power allocation. Mixing
        // cannot exceed motor limits, and unused power is not reassigned.
        auto motor=[&](Vec local,Vec axis,double effort){
            effort=clamp(effort);
            if(std::abs(effort)<1e-12||wet<=0)return;
            const Vec offset=scalevr::rotate(rigid.orientation,local);
            if(rigid.body.position.y+offset.y>0||!water.sample(rigid.body.position+offset))return;
            const Vec direction=scalevr::rotate(rigid.orientation,axis)*(effort<0?-1.:1.);
            const auto result=pointImpulse(rigid,water,offset,direction,
                thrustPerMotor*std::abs(effort)*wet*dt,power*std::abs(effort)*dt/8.);
            const Vec impulse=direction*result.impulse;
            report.impulse+=impulse;
            report.torqueImpulse+=cross(offset,impulse);
            report.positiveWork+=result.work;
            ++report.wetThrusters;
        };
        // Two fore/aft motors, two lateral motors, four vertical motors.
        // Right hand rule: positive yaw rotates +X toward -Z.
        for(int side:{-1,1})motor({side*halfExtent.x,0,0},{0,0,-1},c.surge+side*c.yaw);
        for(int end:{-1,1})motor({0,0,end*halfExtent.z},{1,0,0},c.sway+end*c.yaw);
        for(int side:{-1,1})for(int end:{-1,1})
            motor({side*halfExtent.x,0,end*halfExtent.z},{0,1,0},c.heave-end*c.pitch+side*c.roll);
        return report;
    }
    void passiveDrag(LocalWater& water,double dt) {
        if(!valid()||!std::isfinite(dt)||dt<=0||dt>Step)return;
        const double wet=rigid.body.submerged();
        // Split the existing total form-drag area into six stations; never
        // apply the inherited center drag a second time.
        for(int axis=0;axis<3;++axis)for(int sign:{-1,1}){
            Vec local{};local[axis]=sign*halfExtent[axis];
            const Vec offset=scalevr::rotate(rigid.orientation,local);
            if(wet<=0||rigid.body.position.y+offset.y>0)continue;
            auto sample=water.sample(rigid.body.position+offset);if(!sample)continue;
            Vec relative=rigid.pointVelocity(offset)-sample->velocity;
            double speed=length(relative);
            if(!std::isfinite(speed)||speed<1e-10)continue;
            const double requested=.5*water.density*rigid.body.drag*rigid.body.area/6.*wet*speed*speed*dt;
            pointImpulse(rigid,water,offset,relative*(-1./speed),requested,0.);
        }
    }
    static bool validWater(const LocalWater& water) {
        if(!std::isfinite(water.cellSize)||water.cellSize<=0||!std::isfinite(water.density)||water.density<=0||
           !std::isfinite(water.cellMass)||water.cellMass<=0||!finite(water.origin))return false;
        for(Vec v:water.velocity)if(!finite(v))return false;
        return true;
    }
    // Force stage for the shared contact/tick owner. Does not advance pose.
    // Caller must stage changes and commit only after accepting the whole step.
    bool applyForces(LocalWater& water,PilotCommand command,PilotReport& report,double dt=Step) {
        report={};
        if(!valid()||!validInput(command)||!std::isfinite(dt)||dt<=0||dt>Step||!validWater(water))return false;
        report=actuate(water,command,dt);
        passiveDrag(water,dt);
        const Vec buoyant{0,water.density*rigid.body.volume*Gravity*rigid.body.submerged(),0};
        // Hydrostatic force is external to the closed impulse-exchange ledger.
        rigid.angularMomentum+=cross(scalevr::rotate(rigid.orientation,buoyancyOffset),buoyant)*dt;
        hydrostatics(rigid.body,water,dt);
        return valid()&&validWater(water)&&finite(report.impulse)&&finite(report.torqueImpulse)&&std::isfinite(report.positiveWork);
    }
    bool step(LocalWater& water,PilotCommand command,PilotReport& report,double dt=Step) {
        report={};
        auto next=*this;auto field=water;PilotReport trial;
        if(!next.applyForces(field,command,trial,dt)||!next.rigid.advance(dt)||!next.valid())return false;
        *this=next;water=field;report=trial;
        return true;
    }
};
}
