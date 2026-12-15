#include "../src/leviathan-passenger-reaction.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <iostream>

using namespace leviathan;
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&a.angularMomentum==b.angularMomentum&&
        a.orientation.x==b.orientation.x&&a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w;
}
struct Outcome {PilotedSub hull;RigidSwimBody person;LocalWater field;double gap{},residual{},reaction{},pError{},lError{},work{};};
static Outcome replay(int hz){
    Outcome result;auto& hull=result.hull;auto& person=result.person;auto& field=result.field;
    PassengerPoint seat{{.3,.2,-.4}};
    person.body.position=hull.rigid.body.position+seat.hullLocal;
    OceanClock clock;
    for(int i=1;i<=hz;++i){
        const auto ns=1000000000LL*i/hz-1000000000LL*(i-1)/hz;
        const auto frame=clock.advance(std::chrono::nanoseconds(ns),[&](auto tick,double dt){
            auto h=hull;auto p=person;auto w=field;PilotReport load;
            assert(h.applyForces(w,{.5,.1,0,0,.05,0},load,dt));
            // Shielded, neutrally supported passenger reference. No cabin
            // pressure, passenger water resistance or gravity model here.
            const auto beforeP=jointMomentum(h.rigid,p),beforeL=jointAngularMomentum(h.rigid,p);
            const auto e=h.rigid.energy()+p.energy();
            auto r=solvePassengerPoint(h,p,seat,dt);
            if(!r.accepted){
                auto x=h.rigid,y=p;
                const auto gap=length(y.body.position-x.body.position-scalevr::rotate(x.orientation,seat.hullLocal));
                const auto j=solveAnchor(x,y,{seat.hullLocal,{},0.,0.,seat.maxImpulse},dt,32);
                const Vec pa=x.body.position+scalevr::rotate(x.orientation,seat.hullLocal);
                const Vec pb=y.body.position,mid=pa+(pb-pa)*.5;
                std::cerr.precision(15);
                std::cerr<<"REJECT tick "<<tick<<" gap "<<gap<<" joint accepted "<<j.accepted
                    <<" true anchor residual "<<j.velocityResidual<<" midpoint residual "
                    <<length(y.pointVelocity(mid-y.body.position)-x.pointVelocity(mid-x.body.position))
                    <<" impulse "<<j.impulseUsed<<" energy "<<j.kineticChange
                    <<" P "<<length(jointMomentum(x,y)-beforeP)<<" L "<<length(jointAngularMomentum(x,y)-beforeL)<<"\n";
            }
            assert(r.accepted);
            result.pError=std::max(result.pError,length(jointMomentum(h.rigid,p)-beforeP));
            result.lError=std::max(result.lError,length(jointAngularMomentum(h.rigid,p)-beforeL));
            assert(h.rigid.energy()+p.energy()<=e+1e-9);
            result.reaction+=length(r.passengerImpulse);
            result.residual=std::max(result.residual,r.joint.velocityResidual);
            assert(h.rigid.advance(dt)&&p.advance(dt));
            const double gap=length(p.body.position-h.rigid.body.position-scalevr::rotate(h.rigid.orientation,seat.hullLocal));
            assert(gap<=seat.maxGap);
            result.gap=std::max(result.gap,gap);result.work+=load.positiveWork;
            hull=h;person=p;field=w;
        });
        assert(frame.discarded==0);
    }
    assert(clock.ticks()==120&&result.reaction>0&&result.work>0);
    return result;
}
int main(){
    PilotedSub hull;RigidSwimBody p;
    p.body.position=hull.rigid.body.position;
    hull.rigid.body.velocity={1,0,0};
    const auto initial=jointMomentum(hull.rigid,p);
    auto r=solvePassengerPoint(hull,p,{});
    assert(r.accepted);
    const double expected=2200./2280.;
    assert(std::abs(hull.rigid.body.velocity.x-expected)<1e-12&&std::abs(p.body.velocity.x-expected)<1e-12);
    assert(length(jointMomentum(hull.rigid,p)-initial)<1e-10);
    assert(length(r.hullImpulse+r.passengerImpulse)<1e-10);
    // Insufficient impulse cannot silently report a seated state.
    hull.rigid.body.velocity={1,0,0};p.body.velocity={};
    auto before=hull.rigid,passengerBefore=p;
    PassengerPoint limited;limited.maxImpulse=.01;
    assert(!solvePassengerPoint(hull,p,limited).accepted&&same(hull.rigid,before)&&same(p,passengerBefore));
    p.body.position.x+=1.;passengerBefore=p;
    assert(!solvePassengerPoint(hull,p,{}).accepted&&same(hull.rigid,before)&&same(p,passengerBefore));
    const auto a=replay(72),b=replay(90),c=replay(120);
    for(const auto* o:{&b,&c})assert(same(o->hull.rigid,a.hull.rigid)&&same(o->person,a.person)&&o->field.velocity==a.field.velocity);
    assert(a.pError<1e-8&&a.lError<1e-7&&a.residual<=1e-8);
    std::cout<<"PASS reciprocal passenger reaction, analytic loaded velocity, impulse/gap rejection, powered off-center restraint, exact 72/90/120 schedules\n";
    std::cout<<"loaded velocity m/s "<<expected<<"; maximum gap m "<<a.gap<<"; relative velocity residual m/s "<<a.residual
        <<"; accumulated passenger reaction N*s "<<a.reaction<<"; P residual "<<a.pError<<"; L residual "<<a.lError<<"; actuator work J "<<a.work<<"\n";
}
