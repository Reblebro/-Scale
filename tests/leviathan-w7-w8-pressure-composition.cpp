// Independent composition of the actual W08 moving articulated animal,
// the unified W07/W10 face exchange and the existing pressure/clock.
// Passive hull receiver uses one aggregate drag station, not W11's
// distributed force or piloting path. No native runtime claim.
#include "../src/leviathan-face-tail-loads.hpp"
#include "leviathan-face-coupling.hpp"
#include "../src/leviathan-piloted-sub.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
struct Scene {
    LocalWater water{10.,{-60,-110,-60}};
    WaterFlow flow;
    DynamicTail animal{Leviathan,{0,-40,0}};
    PilotedSub hull;
    OceanClock clock;
    double peak{},maxP{},maxDiv{},work{},correction{},maxEnergyExcess{},loss{};
    Scene(){hull.rigid.body.position={0,-40,45};}
    Vec momentum()const{return water.momentum()+animal.momentum()+hull.rigid.body.momentum();}
    double energy()const{return water.kineticEnergy()+animal.energy()+hull.rigid.energy();}
    bool step(double effort,bool project,int limit=64){
        static constexpr FaceMask free{};
        auto w=water;auto f=flow;auto a=animal;auto h=hull;
        const Vec p0=momentum();const double e0=energy();
        const auto ar=a.stepWithLoads(w,{effort,0},FaceTailLoads{free});
        if(!ar.accepted)return false;
        const auto s=FaceCoupling::sample(w,h.rigid.body.position);
        if(!s)return false;
        const Vec rel=h.rigid.body.velocity-s->velocity;
        const double speed=length(rel);
        double diss=0;
        if(speed>1e-14){
            const double j=.5*w.density*h.rigid.body.drag*h.rigid.body.area*speed*speed*Step;
            const auto drag=FaceCoupling::point(h.rigid,w,{},rel*(-1./speed),j,0.);
            if(!drag.accepted)return false;
            assert(drag.work<=1e-10);diss=drag.dissipated;
        }
        if(!h.rigid.advance(Step))return false;
        double div=0;
        if(project){
            // Retain .04 m²/s from W08's comparative fixture. This is a
            // modeled diffusivity, NOT near-surface molecular viscosity.
            const auto accepted=f.advance(w,Step,.04,16,limit);
            if(!accepted.accepted||accepted.advancedSeconds!=Step)return false;
            div=accepted.after;
        }
        for(Vec pos:{a.torso.body.position,a.tail.body.position,h.rigid.body.position})
            if(!FaceCoupling::sample(w,pos))return false;
        const Vec dp=w.momentum()+a.momentum()+h.rigid.body.momentum()-p0;
        const double horizontal=std::hypot(dp.x,dp.z);
        const double added=ar.motorWork+ar.thrustWork, gain=ar.constraintGain;
        const double e1=w.kineticEnergy()+a.energy()+h.rigid.energy();
        const double excess=e1-e0-added-gain;
        assert(added<=Leviathan.power*effort*Step+1e-7);
        assert(horizontal<1e-6&&excess<1e-7*std::max(1.,e0+added+gain));
        maxP=std::max(maxP,horizontal);maxDiv=std::max(maxDiv,div);
        peak=std::max(peak,std::hypot(h.rigid.body.velocity.x,h.rigid.body.velocity.z));
        maxEnergyExcess=std::max(maxEnergyExcess,excess);work+=added;correction+=gain;loss+=diss;
        water=w;flow=f;animal=a;hull=h;return true;
    }
};
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&a.angularMomentum==b.angularMomentum&&
        a.orientation.x==b.orientation.x&&a.orientation.y==b.orientation.y&&a.orientation.z==b.orientation.z&&a.orientation.w==b.orientation.w;
}
static Scene replay(int hz,double effort,bool pressure){
    Scene s;
    for(int frame=0;frame<hz*2;++frame){
        const auto ns=std::int64_t(frame+1)*1'000'000'000/hz-std::int64_t(frame)*1'000'000'000/hz;
        const auto r=s.clock.advance(std::chrono::nanoseconds(ns),[&](std::uint64_t,double){
            return s.step(effort,pressure)?OceanClock::TickDecision::Commit:OceanClock::TickDecision::Reject;
        });
        if(r.rejected){std::cerr<<"REJECT hz="<<hz<<" effort="<<effort<<" pressure="<<pressure<<" tick="<<s.clock.ticks()<<"\n";std::abort();}
        assert(r.discarded==0);
    }
    assert(s.clock.ticks()==240);
    return s;
}
int main(){
    std::cout<<std::setprecision(12);
    auto off=replay(72,0,true),noPressure=replay(72,1,false),on=replay(72,1,true);
    std::cout<<"STAGGERED_DYNAMIC_WATER off_mps="<<off.peak<<" no_projection_mps="<<noPressure.peak<<" on_mps="<<on.peak
        <<" P_step_residual_Ns="<<on.maxP<<" max_divergence_per_s="<<on.maxDiv<<" work_J="<<on.work
        <<" receiver_dissipation_J="<<on.loss<<" max_energy_excess_J="<<on.maxEnergyExcess<<std::endl;
    assert(off.peak<1e-12&&noPressure.peak<1e-12&&on.peak>1e-8&&on.work>0&&on.maxDiv<=1e-8);
    for(int hz:{90,120}){
        const auto s=replay(hz,1,true);
        assert(same(s.animal.torso,on.animal.torso)&&same(s.animal.tail,on.animal.tail)&&same(s.hull.rigid,on.hull.rigid));
        assert(s.water.velocity==on.water.velocity&&s.flow.pressureImpulse==on.flow.pressureImpulse&&s.animal.phase==on.animal.phase&&s.work==on.work);
    }
    auto control=on;assert(control.step(1,true)&&control.water.velocity!=on.water.velocity);
    const auto old=on;
    auto rejected=on.clock.advance(std::chrono::nanoseconds(8333334),[&](std::uint64_t,double){
        return on.step(1,true,0)?OceanClock::TickDecision::Commit:OceanClock::TickDecision::Reject;
    });
    assert(rejected.rejected&&rejected.stepped==0&&on.clock.ticks()==old.clock.ticks());
    assert(same(on.animal.torso,old.animal.torso)&&same(on.animal.tail,old.animal.tail)&&same(on.hull.rigid,old.hull.rigid));
    assert(on.water.velocity==old.water.velocity&&on.flow.pressureImpulse==old.flow.pressureImpulse&&on.animal.phase==old.animal.phase&&on.work==old.work);
    std::cout<<"PASS actual moving W08 staggered animal, passive aggregate hull receiver, 72/90/120 cadence and pressure rollback\n";
}
