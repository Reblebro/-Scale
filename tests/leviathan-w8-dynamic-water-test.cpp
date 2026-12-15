// Test-only shared-water composition with the new dynamic animal.
// Existing OceanClock, DynamicTail, WaterFlow and PilotedSub own physics.
#include "../src/leviathan-dynamic-tail.hpp"
#include "../src/leviathan-piloted-sub.hpp"
#include "../src/leviathan-flow.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
struct Trial {
    LocalWater water{10.,{-60,-110,-60}};
    WaterFlow flow;
    DynamicTail animal{Leviathan,{0,-40,0}};
    PilotedSub hull;
    OceanClock clock;
    double peak{},maxP{},maxDiv{},work{};
    Trial(){hull.rigid.body.position={0,-40,45};}
    Vec p()const{return water.momentum()+animal.momentum()+hull.rigid.body.momentum();}
    bool step(double effort,bool project,int pressureLimit=64){
        auto w=water;auto f=flow;auto a=animal;auto h=hull;
        const auto r=a.step(w,{effort,0});
        PilotReport pilot;
        if(!r.accepted||!h.applyForces(w,{},pilot,Step)||!h.rigid.advance(Step)||!h.valid())return false;
        assert(pilot.positiveWork==0&&pilot.wetThrusters==0);
        assert(r.motorWork+r.thrustWork<=Leviathan.power*effort*Step+1e-7);
        double div=0;
        if(project){
            auto q=f.advance(w,Step,.04,16,pressureLimit);
            if(!q.accepted||q.advancedSeconds!=Step)return false;
            div=q.after;
        }
        for(Vec pos:{a.torso.body.position,a.tail.body.position,h.rigid.body.position})
            if(!w.sample(pos))return false;
        // Horizontal total momentum is closed; hydrostatic force/torque
        // are external to the vertical and angular balances in this fixture.
        Vec dp=w.momentum()+a.momentum()+h.rigid.body.momentum()-p();
        maxP=std::max(maxP,std::hypot(dp.x,dp.z));
        maxDiv=std::max(maxDiv,div);
        peak=std::max(peak,std::hypot(h.rigid.body.velocity.x,h.rigid.body.velocity.z));
        work+=r.motorWork+r.thrustWork;
        water=w;flow=f;animal=a;hull=h;return true;
    }
};
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&
        a.angularMomentum==b.angularMomentum&&a.orientation.x==b.orientation.x&&
        a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w;
}
static Trial run(int hz,double effort,bool project){
    Trial t;
    for(int i=0;i<hz*2;++i){
        const auto ns=(std::int64_t(i+1)*1000000000/hz)-(std::int64_t(i)*1000000000/hz);
        auto r=t.clock.advance(std::chrono::nanoseconds(ns),[&](std::uint64_t,double){
            return t.step(effort,project)?OceanClock::TickDecision::Commit:OceanClock::TickDecision::Reject;
        });
        assert(!r.rejected&&r.discarded==0);
    }
    assert(t.clock.ticks()==240&&t.maxP<1e-6);
    return t;
}
int main(){
    auto off=run(72,0,true),disconnected=run(72,1,false),on=run(72,1,true);
    std::cout<<std::setprecision(12)<<"W8_DYNAMIC_WATER off_mps="<<off.peak<<" disabled_mps="<<disconnected.peak
        <<" on_mps="<<on.peak<<" P_step_error_Ns="<<on.maxP<<" divergence_per_s="<<on.maxDiv
        <<" work_J="<<on.work<<std::endl;
    assert(off.peak<1e-12&&disconnected.peak<1e-12&&on.peak>1e-8);
    assert(on.maxDiv<=1e-8&&on.work>0);
    for(int hz:{90,120}){
        auto t=run(hz,1,true);
        assert(same(t.animal.torso,on.animal.torso)&&same(t.animal.tail,on.animal.tail)&&same(t.hull.rigid,on.hull.rigid));
        assert(t.water.velocity==on.water.velocity&&t.animal.phase==on.animal.phase&&t.work==on.work);
    }
    const auto old=on;
    // Make a nontrivial force-stage control, then reject the same input at
    // the pressure acceptance boundary. Nothing authoritative may change.
    auto control=on;assert(control.step(1,true)&&control.water.velocity!=old.water.velocity);
    const auto result=on.clock.advance(std::chrono::nanoseconds(8333334),[&](std::uint64_t,double){
        return on.step(1,true,0)?OceanClock::TickDecision::Commit:OceanClock::TickDecision::Reject;
    });
    assert(result.rejected&&result.stepped==0&&on.clock.ticks()==old.clock.ticks());
    assert(same(on.animal.torso,old.animal.torso)&&same(on.animal.tail,old.animal.tail)&&same(on.hull.rigid,old.hull.rigid));
    assert(on.water.velocity==old.water.velocity&&on.animal.phase==old.animal.phase&&on.work==old.work);
    std::cout<<"PASS dynamic anatomy / passive hull shared water, exact cadence and pressure rollback\n";
}
