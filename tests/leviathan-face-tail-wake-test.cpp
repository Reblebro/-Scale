#include "../src/leviathan-face-tail-loads.hpp"
#include "../src/leviathan-flow.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&a.angularMomentum==b.angularMomentum&&
      a.orientation.x==b.orientation.x&&a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w;
}
struct Trial {
    LocalWater water{10.,{-60,-110,-60}};
    WaterFlow flow;
    DynamicTail source{Leviathan,{0,-40,0}},observer{ReefFish,{0,-40,48}};
    OceanClock clock;
    double peak{},pError{},div{},work{};
    Vec momentum()const{return water.momentum()+source.momentum()+observer.momentum();}
    bool step(double effort,bool project,int pressureLimit=64){
        auto w=water;auto f=flow;auto a=source;auto b=observer;
        const FaceMask solid{};
        auto ar=a.stepWithLoads(w,{effort,0},FaceTailLoads{solid});
        auto br=b.stepWithLoads(w,{0,0},FaceTailLoads{solid});
        if(!ar.accepted||!br.accepted)return false;
        assert(br.thrustImpulse==0&&br.thrustWork==0&&br.motorWork==0);
        assert(ar.motorWork+ar.thrustWork<=Leviathan.power*effort*Step+1e-7);
        double divergence=0;
        if(project){
            const auto q=f.advance(w,Step,.04,16,pressureLimit);
            if(!q.accepted||q.advancedSeconds!=Step)return false;
            divergence=q.after;
        }
        const Vec dp=w.momentum()+a.momentum()+b.momentum()-momentum();
        pError=std::max(pError,length(dp));
        div=std::max(div,divergence);
        peak=std::max(peak,length(b.momentum()/ReefFish.mass));
        work+=ar.motorWork+ar.thrustWork;
        water=w;flow=f;source=a;observer=b;return true;
    }
};
static Trial run(int hz,double effort,bool project){
    Trial t;
    for(int i=0;i<hz*2;++i){
        auto ns=std::int64_t(i+1)*1000000000/hz-std::int64_t(i)*1000000000/hz;
        auto r=t.clock.advance(std::chrono::nanoseconds(ns),[&](std::uint64_t,double){
            return t.step(effort,project)?OceanClock::TickDecision::Commit:OceanClock::TickDecision::Reject;
        });
        assert(!r.rejected&&r.discarded==0);
    }
    assert(t.clock.ticks()==240&&t.pError<1e-6);
    return t;
}
int main(){
    auto off=run(72,0,true),disabled=run(72,1,false),on=run(72,1,true);
    std::cout<<std::setprecision(12)<<"W8_FACE_WAKE off_mps="<<off.peak<<" disabled_mps="<<disabled.peak
        <<" on_mps="<<on.peak<<" P_step_error_Ns="<<on.pError<<" divergence_per_s="<<on.div
        <<" work_J="<<on.work<<std::endl;
    assert(off.peak<1e-12&&disabled.peak<1e-12&&on.peak>1e-8&&on.div<=1e-8);
    for(int hz:{90,120}){
        auto t=run(hz,1,true);
        assert(same(t.source.torso,on.source.torso)&&same(t.source.tail,on.source.tail));
        assert(same(t.observer.torso,on.observer.torso)&&same(t.observer.tail,on.observer.tail));
        assert(t.water.velocity==on.water.velocity&&t.work==on.work);
    }
    const auto old=on;
    auto control=on;assert(control.step(1,true)&&control.water.velocity!=old.water.velocity);
    auto r=on.clock.advance(std::chrono::nanoseconds(8333334),[&](std::uint64_t,double){
        return on.step(1,true,0)?OceanClock::TickDecision::Commit:OceanClock::TickDecision::Reject;
    });
    assert(r.rejected&&r.stepped==0&&on.clock.ticks()==old.clock.ticks());
    assert(same(on.source.torso,old.source.torso)&&same(on.source.tail,old.source.tail));
    assert(same(on.observer.torso,old.observer.torso)&&same(on.observer.tail,old.observer.tail));
    assert(on.water.velocity==old.water.velocity&&on.flow.pressureImpulse==old.flow.pressureImpulse&&
        on.source.phase==old.source.phase&&on.observer.phase==old.observer.phase&&on.work==old.work);
    std::cout<<"PASS two actual dynamic creatures in same staggered periodic water and coherent pressure rejection\n";
}
