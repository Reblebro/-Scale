#include "../src/leviathan-tail-intent.hpp"
#include <iostream>
#include <iomanip>
#include <limits>
#include <stdexcept>
using namespace leviathan;
using namespace leviathan::behavior;
static void check(bool pass,const char* why){if(!pass)throw std::runtime_error(why);}
static bool same(const Memory&a,const Memory&b){
    return a.remainingJoules==b.remainingJoules&&a.desiredYaw==b.desiredYaw&&a.effort==b.effort&&
        a.lastTick==b.lastTick&&a.nextDecision==b.nextDecision&&a.turnSide==b.turnSide&&a.mode==b.mode&&
        a.initialized==b.initialized&&a.decisions==b.decisions&&a.limitedTicks==b.limitedTicks&&a.missingSensors==b.missingSensors;
}
int main(){
    unsigned calls=0;
    auto clear=[&](Vec,Vec,double range,double)->std::optional<double>{++calls;return range;};
    auto unknown=[&](Vec,Vec,double,double)->std::optional<double>{++calls;return {};};
    auto blocked=[&](Vec,Vec,double,double)->std::optional<double>{++calls;return 0.;};
    const Vec goal{0,-12,-20};
    Observation o{0,{0,-12,0},{0,0,-.5},{},0.,true};
    Memory m{48.};
    auto initial=decide(m,Reef,ReefFish,o,goal,clear);
    check(initial.accepted&&initial.command.effort>0.&&m.nextDecision>1,"initial active route absent");
    const auto before=m; ++o.tick;
    auto stopped=decide(m,Reef,ReefFish,o,goal,unknown);
    check(stopped.accepted&&stopped.command.effort==0.&&stopped.reservedWork==0.&&
          m.remainingJoules==before.remainingJoules,"stale thrust after unknown clearance");
    // Reacquire when the next decision is due. No fabricated missed work.
    o.tick=m.nextDecision;
    auto resumed=decide(m,Reef,ReefFish,o,goal,clear);
    check(resumed.accepted&&resumed.command.effort>0.,"fresh clear route not recovered");
    const auto saved=m; ++o.tick;
    auto closed=decide(m,Reef,ReefFish,o,goal,blocked);
    check(closed.accepted&&closed.command.effort==0.&&m.remainingJoules==saved.remainingJoules,
          "new obstruction did not cancel held effort");
    const auto stable=m;
    ++o.tick;
    const double huge=std::numeric_limits<double>::max();
    auto bad=decide(m,Reef,ReefFish,o,{huge,-12,huge},clear);
    check(!bad.accepted&&same(m,stable),"overflowed goal mutated memory");
    auto fast=o;fast.velocity={huge,0,huge};
    bad=decide(m,Reef,ReefFish,fast,goal,clear);
    check(!bad.accepted&&same(m,stable),"overflowed velocity mutated memory");
    auto invalid=m;invalid.turnSide=0;
    check(!decide(invalid,Reef,ReefFish,o,goal,clear).accepted&&invalid.turnSide==0,"invalid side accepted");
    o.tick=m.nextDecision;
    try{
        decide(m,Reef,ReefFish,o,goal,[](Vec,Vec,double,double)->std::optional<double>{throw std::runtime_error("sensor failure");});
        throw std::logic_error("sensor exception was swallowed");
    }catch(const std::runtime_error&){}
    check(same(m,stable),"throwing sensor partially committed memory");

    // Real tail and fluid: a blocked route loses active thrust immediately,
    // but still receives passive drag and continues moving through water.
    LocalWater water(3.,{-18,-30,-18});water.velocity.fill({.3,0,0});
    PointTail fish(ReefFish,{0,-12,0});fish.rigid.body.velocity={0,0,-1.};
    Memory live{48.};
    auto q=decideTail(live,Reef,ReefRequestRate,fish,water,0,goal,clear);
    check(q.behavior.accepted&&q.actuator.effort>0.,"live control did not actuate");
    check(fish.step(water,q.actuator).advanced,"first actual step");
    const auto old=fish.rigid.body.position;const auto energy=live.remainingJoules;
    const auto p0=water.momentum()+fish.rigid.body.momentum();
    q=decideTail(live,Reef,ReefRequestRate,fish,water,1,goal,unknown);
    check(q.behavior.accepted&&q.actuator.effort==0.&&live.remainingJoules==energy,"live stale request");
    const auto idle=fish.step(water,q.actuator);
    check(idle.advanced&&idle.impulse==0.&&idle.positiveWork==0.&&fish.rigid.body.position!=old,
          "safety gate disabled passive physical movement");
    const auto residual=length(water.momentum()+fish.rigid.body.momentum()-p0);
    check(residual<1e-7,"passive momentum");
    std::cout<<std::setprecision(12)<<"W04_PERCEPTION sensor_queries="<<calls
        <<" stale_actuator_work_J="<<idle.positiveWork<<" passive_travel_m="<<length(fish.rigid.body.position-old)
        <<" P_residual_Ns="<<residual<<"\n";
    std::cout<<"PASS fresh clearance, atomic observation rejection, live passive continuation\n";
}
