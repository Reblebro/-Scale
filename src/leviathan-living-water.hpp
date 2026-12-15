#pragma once
#include "leviathan-quest-swim.hpp"
#include "leviathan-point-tail.hpp"
#include "leviathan-piloted-sub.hpp"
#include "leviathan-flow.hpp"

namespace leviathan {
// Bounded renderer-independent integration runway. All three actors use
// the same field and actual production kernels. Not a free surface or a
// collision/streaming world. The clock is the sole accepted tick owner.
struct LivingWaterInputs {
    TrackedPalms hands{};
    std::array<Vec,2> sweep{};
    TailIntent animal{};
    PilotCommand pilot{};
};
struct LivingWaterReport {
    double humanWork{},animalWork{},pilotWork{},divergence{};
};
class LivingWaterScene {
public:
    WaterArea area;
    LocalWater water{1.5,{-9,-15,-15}};
    WaterFlow flow;
    Swim3D human;
    PointTail animal{ReefFish,{0,-1.3,-6.6}};
    PilotedSub hull;
    OceanClock clock;
    LivingWaterReport last{};
    unsigned rejected{};
    explicit LivingWaterScene(const WaterArea& a):area(a){
        human.rigid.body.position={-2.5,-1.1,-5};
        // Receiver behind the tail, not ahead of the direction of deposited momentum.
        hull.rigid.body.position={0,-1.4,-4};
    }
    Vec momentum()const{
        return water.momentum()+human.rigid.body.momentum()+animal.rigid.body.momentum()+hull.rigid.body.momentum();
    }
private:
    // All trial states, including pressure and actuator state, publish
    // together. Failed field acceptance must not advance any actor or tick.
    bool step(const LivingWaterInputs& input,int pressureLimit=64){
        if(!std::isfinite(input.animal.effort)||!std::isfinite(input.animal.bend))return false;
        auto w=water;auto f=flow;auto h=human;auto a=animal;auto s=hull;
        LivingWaterReport report;
        double wet{};
        if(!trackedPhysicalTick(h,w,area,input.hands,input.sweep,report.humanWork,wet))return false;
        const auto tail=a.step(w,input.animal,Step);
        PilotReport pilot;
        if(!tail.advanced||!s.applyForces(w,input.pilot,pilot,Step)||!s.rigid.advance(Step)||!s.valid())return false;
        report.animalWork=tail.positiveWork;report.pilotWork=pilot.positiveWork;
        const auto field=f.advance(w,Step,.04,16,pressureLimit);
        if(!field.accepted||field.advancedSeconds!=Step||!h.rigid.valid()||
           !a.rigid.valid()||!s.valid())return false;
        // This small reference domain has no cross-boundary handoff. Refuse
        // unsupported positions rather than silently sampling absent water.
        for(Vec p:{h.rigid.body.position,a.rigid.body.position,s.rigid.body.position})
            if(!area.inside(p)||!w.sample(p))return false;
        report.divergence=field.after;
        water=w;flow=f;human=h;animal=a;hull=s;last=report;
        return true;
    }
public:
    template<class Input>
    OceanClock::Result advance(std::chrono::nanoseconds elapsed,Input&& input,int pressureLimit=64){
        return clock.advance(elapsed,[&](std::uint64_t tick,double){
            if(!step(input(tick),pressureLimit)){++rejected;return OceanClock::TickDecision::Reject;}
            return OceanClock::TickDecision::Commit;
        });
    }
};
}
