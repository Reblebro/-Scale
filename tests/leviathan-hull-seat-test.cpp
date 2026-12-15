#include "../src/leviathan-hull-seat.hpp"
#include "../src/leviathan-clock.hpp"
#ifndef _WIN32
#include "../src/leviathan-quest-swim.hpp"
#endif
#include <cassert>
#include <iostream>
#include <limits>

using namespace leviathan;
#ifdef _WIN32
// Portable seat-contract fixture: real rigid body, not a Windows Quest world.
struct TransitionHuman {
    Swim3D swimmer;
    bool wet{};
    std::optional<std::int64_t> lastTime;
    std::array<std::optional<int>,2> previous{};
    std::array<Vec,2> pendingSweep{};
    void clearSamples(){lastTime.reset();previous={};pendingSweep={};}
};
#else
using TransitionHuman=TrackedSwimmer;
#endif
static double quaternionDifference(Orientation a,Orientation b){
    return std::abs(a.x-b.x)+std::abs(a.y-b.y)+std::abs(a.z-b.z)+std::abs(a.w-b.w);
}
static bool zero(PilotCommand c){
    return c.surge==0&&c.sway==0&&c.heave==0&&c.pitch==0&&c.yaw==0&&c.roll==0;
}
struct Outcome {Vec position,velocity,origin;Orientation hull;double work{},maxError{},maxHeadError{},exitImpulse{};};
static Outcome replay(int hz){
    PilotedSub hull; LocalWater water;
    hull.rigid.body.position={0,-5,0};
    hull.rigid.orientation={0,0,std::sin(.2),std::cos(.2)};
    hull.rigid.body.velocity={.1,0,-.2};
    hull.rigid.angularMomentum={40,50,60};
    TransitionHuman human; human.wet=true;
    scalevr::TrackingRig rig;rig.yaw=.7;rig.origin={2,3,4};
    HullSeat seat; SeatTransitionReport transition;
    const Vec port{0,0,2.0};
    Vec r=scalevr::rotate(hull.rigid.orientation,port);
    auto& b=human.swimmer.rigid;
    b.body.position=hull.rigid.body.position+r;
    b.body.velocity=hull.rigid.pointVelocity(r)+Vec{.1,0,0};
    human.lastTime=42;human.pendingSweep[0]={.02,0,0};
    const scalevr::Pose head{{.12,1.6,-.15},{std::sin(.1),0,0,std::cos(.1)}};
    const auto headBefore=rig.toWorld(head);
    const auto initial=b.body.position;
    const auto initialOrigin=rig.origin;
    assert(!seat.board(hull,human,rig,port,false,true,transition)&&!seat.seated);
    assert(!seat.board(hull,human,rig,port+Vec{0,0,1},true,true,transition));
    assert(seat.board(hull,human,rig,port,true,true,transition));
    assert(length(transition.passengerImpulse-Vec{-8.,0,0})<1e-9);
    assert(b.body.position==initial&&rig.origin==initialOrigin);
    assert(!human.lastTime&&human.pendingSweep[0]==Vec{});
    assert(zero(seat.input.update({1},true,true,true)));
    assert(zero(seat.input.update({},true,true,true)));
    OceanClock clock; Outcome outcome;
    for(int i=1;i<=hz;++i){
        const auto elapsed=(1000000000LL*i)/hz-(1000000000LL*(i-1))/hz;
        const auto result=clock.advance(std::chrono::nanoseconds(elapsed),[&](auto tick,double dt){
            PilotCommand requested{.5,.1,0,.15,.2,.25};
            const bool focused=tick!=40;
            if(tick==43)requested={};
            auto c=seat.input.update(requested,focused,true,seat.seated);
            if(tick>=40&&tick<=43)assert(zero(c));
            if(tick==44)assert(c.surge==.5);
            PilotReport p;
            assert(hull.step(water,c,p,dt));outcome.work+=p.positiveWork;
            assert(seat.carry(hull,human,rig,transition));
            Vec offset=scalevr::rotate(hull.rigid.orientation,seat.localAnchor);
            auto error=length(b.body.velocity-(hull.rigid.body.velocity+cross(hull.rigid.omega(),offset)));
            outcome.maxError=std::max(outcome.maxError,error);
            auto expected=headBefore.position+(b.body.position-initial);
            auto actual=rig.toWorld(head);
            outcome.maxHeadError=std::max(outcome.maxHeadError,length(actual.position-expected));
            assert(quaternionDifference(actual.orientation,headBefore.orientation)<1e-12);
        });
        assert(result.discarded==0);
    }
    assert(clock.ticks()==120&&outcome.work>0);
    const auto beforeExit=b.body.position,velocity=b.body.velocity,origin=rig.origin;
    assert(!seat.leave(hull,human,rig,true,true,[](Vec){return false;},transition));
    assert(seat.seated&&b.body.position==beforeExit&&rig.origin==origin);
    human.lastTime=123;human.pendingSweep[1]={.1,0,0};
#ifdef _WIN32
    human.previous[0]=1;
#else
    human.previous[0]=TrackedPalm{{0,0,0},{0,1,0},{0,0,0}};
#endif
    assert(seat.leave(hull,human,rig,true,true,[](Vec){return true;},transition));
    assert(!seat.seated&&!seat.input.armed&&!human.lastTime&&!human.previous[0]&&human.pendingSweep[1]==Vec{});
    assert(b.body.position==beforeExit&&b.body.velocity==velocity&&rig.origin==origin);
    assert(zero(seat.input.update({1},true,true,false)));
    outcome.exitImpulse=length(transition.passengerImpulse);
    outcome.position=b.body.position;outcome.velocity=b.body.velocity;outcome.origin=rig.origin;outcome.hull=hull.rigid.orientation;
    return outcome;
}
int main(){
    auto a=replay(72),b=replay(90),c=replay(120);
    for(auto o:{b,c}){
        assert(o.position==a.position&&o.velocity==a.velocity&&o.origin==a.origin);
        assert(quaternionDifference(o.hull,a.hull)==0.);
    }
    assert(a.maxError<1e-12&&a.maxHeadError<1e-12&&a.exitImpulse<1e-12);
    // Tracking-loss interlock cannot reapply a held command.
    PilotInputGate gate;
    assert(zero(gate.update({},true,true,true)));
    assert(gate.update({2},true,true,true).surge==1.);
    assert(zero(gate.update({1},true,false,true)));
    assert(zero(gate.update({1},true,true,true)));
    assert(zero(gate.update({},true,true,true)));
    assert(gate.update({-.6},true,true,true).surge==-.6);
    PilotCommand invalid;invalid.yaw=std::numeric_limits<double>::quiet_NaN();
    assert(zero(gate.update(invalid,true,true,true))&&!gate.armed);
#ifdef _WIN32
    std::cout<<"Portable seat-contract fixture (not actual Quest tracking runtime)\n";
#else
    std::cout<<"Actual TrackedSwimmer sample reset fixture\n";
#endif
    std::cout<<"PASS moving hull seat, exact 72/90/120 replay, inherited point velocity, no camera roll, clearance refusal, tracking reset, neutral interlock\n";
    std::cout<<"120 ticks per replay, point velocity residual m/s="<<a.maxError
             <<" head displacement residual m="<<a.maxHeadError
             <<" exit impulse N*s="<<a.exitImpulse<<" actuator work J="<<a.work<<"\n";
}
