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
static Outcome replay(int hz,unsigned substeps,unsigned expectedRejection=0){
    Outcome result;auto& hull=result.hull;auto& person=result.person;auto& field=result.field;
    PassengerPoint seat{{.3,.2,-.4}};
    person.body.position=hull.rigid.body.position+seat.hullLocal;
    OceanClock clock;
    bool failed=false;
    for(int i=1;i<=hz&&!failed;++i){
        const auto ns=1000000000LL*i/hz-1000000000LL*(i-1)/hz;
        const auto frame=clock.advance(std::chrono::nanoseconds(ns),[&](auto tick,double dt){
            auto h=hull;auto p=person;auto w=field;PilotReport load;
            assert(h.applyForces(w,{.5,.1,0,0,.05,0},load,dt));
            const auto r=advancePassengerReference(h,p,seat,substeps,dt);
            if(!r.accepted){
                std::cerr.precision(15);
                std::cerr<<"REJECT tick "<<tick<<" substeps "<<substeps<<" completed "<<r.completedSubsteps
                    <<" prior max gap "<<result.gap<<" prior max residual "<<result.residual<<"\n";
                failed=true;
                return OceanClock::TickDecision::Reject;
            }
            result.pError=std::max(result.pError,r.maxPError);
            result.lError=std::max(result.lError,r.maxLError);
            result.reaction+=r.passengerImpulse;
            result.residual=std::max(result.residual,r.maxVelocityResidual);
            result.gap=std::max(result.gap,r.maxGap);result.work+=load.positiveWork;
            hull=h;person=p;field=w;
            return OceanClock::TickDecision::Commit;
        });
        if(!failed)assert(frame.discarded==0);
    }
    if(expectedRejection){
        assert(failed&&clock.ticks()==expectedRejection);
        std::cout<<"PASS prior "<<substeps<<"-substep rejection retained at tick "<<clock.ticks()<<"\n";
    }else assert(!failed&&clock.ticks()==120&&result.reaction>0&&result.work>0);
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
    replay(120,1,30);
    replay(72,128,114);
    const auto a=replay(72,256),b=replay(90,256),c=replay(120,256);
    for(const auto* o:{&b,&c})assert(same(o->hull.rigid,a.hull.rigid)&&same(o->person,a.person)&&o->field.velocity==a.field.velocity);
    assert(a.pError<1e-8&&a.lError<1e-7&&a.residual<=1e-8);
    std::cout<<"PASS reciprocal passenger reaction, analytic loaded velocity, impulse/gap rejection, powered off-center restraint, exact 72/90/120 schedules\n";
    std::cout<<"loaded velocity m/s "<<expected<<"; maximum gap m "<<a.gap<<"; relative velocity residual m/s "<<a.residual
        <<"; accumulated passenger reaction N*s "<<a.reaction<<"; P residual "<<a.pError<<"; L residual "<<a.lError<<"; actuator work J "<<a.work<<"\n";
}
