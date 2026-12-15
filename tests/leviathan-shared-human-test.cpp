#include "../src/leviathan-quest-swim.hpp"
#include "../src/leviathan-flow.hpp"
#include "../src/leviathan-piloted-sub.hpp"
#include "../src/leviathan-point-tail.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;

static TrackedPalms palms(double z,Vec normal={0,0,1}){
    return {boundedPalm({{-.30,.25,z},normal,{-.30,.25,z}},{},0),
            boundedPalm({{.30,.25,z},normal,{.30,.25,z}},{},1)};
}
static Vec hydrostaticImpulse(const Body& b,const LocalWater& w){
    return {0,b.mass*Gravity*(w.density*b.volume*b.submerged()/b.mass-1.)*Step,0};
}
struct Result {
    Vec humanPosition{},humanVelocity{},hullPosition{},hullVelocity{},fishPosition{};
    double humanPeak{},hullPeak{},humanWork{},momentumError{},divergence{};
    unsigned ticks{};
};
// The same production human load phase participates in an externally owned
// tick. Neither it nor the fixture's water field owns another clock.
// A disconnected-field control has independent fields ONLY for causality.
static Result replay(const WaterArea& area,int hz,bool hullOn,bool humanOn,bool fishOn,bool disconnected){
    LocalWater water{1.5,{-9,-15,-15}},separate=water;
    RigidSwimBody human;human.body.position={2,-2,-7};
    PilotedSub hull;
    // Retain the original separated-source fixture. For the reverse
    // human-powered case, use a nearby but nonoverlapping hull: a small
    // swimmer's momentum exchange is a near-field interaction, not a
    // requirement to propel a 2200kg vessel across the pool.
    hull.rigid.body.position=humanOn?Vec{-.8,-2,-6.5}:Vec{-2.7,-2,-4.5};
    PointTail fish(ReefFish,{0,-2,-8.5});
    WaterFlow flow,isolatedFlow;OceanClock clock;
    const Vec p0=water.momentum()+human.body.momentum()+hull.rigid.body.momentum()+fish.rigid.body.momentum();
    Vec external{};
    Result result;
    for(int i=0;i<2*hz;++i){
        auto elapsed=std::chrono::nanoseconds(std::int64_t(i+1)*1'000'000'000/hz-
                                               std::int64_t(i)*1'000'000'000/hz);
        const auto report=clock.advance(elapsed,[&](std::uint64_t tick,double dt){
            assert(tick==result.ticks&&dt==Step);
            // Candidate body/field snapshots. Commit only together on success.
            auto w=water;auto other=separate;auto h=human;auto sub=hull;auto f=fish;
            auto field=flow;auto otherField=isolatedFlow;
            auto& sourceWater=disconnected?other:w;
            const double t=double(tick)*Step;
            const auto stroke=[&](double at){return -.30+(humanOn?.18*std::sin(2*Pi*2.5*at):0.);};
            const double z=stroke(t+dt),speed=(z-stroke(t))/dt;
            const auto before=h.body.position;
            const auto orientation=h.orientation;
            assert(std::abs(speed)<=3.5);
            // Broadside power stroke, edge-on recovery; synthetic tracking
            // targets within the same existing capped sweep envelope.
            const Vec normal=humanOn&&speed<0?Vec{1,0,0}:Vec{0,0,1};
            const auto loads=applyTrackedWaterLoads(h,w,area,palms(z,normal),{Vec{0,0,speed},Vec{0,0,speed}});
            assert(h.body.position==before&&h.orientation.x==orientation.x&&h.orientation.y==orientation.y&&
                   h.orientation.z==orientation.z&&h.orientation.w==orientation.w);
            assert(loads.work>=0&&loads.work<=Swim3D::Power*Step+1e-10);
            assert(loads.wetFraction>.999999);
            assert(h.advance(dt));
            const Vec applied=loads.hydrostaticImpulse+hydrostaticImpulse(sub.rigid.body,sourceWater)+
                hydrostaticImpulse(f.rigid.body,sourceWater);
            PilotReport pilot;
            PilotCommand command{};command.surge=hullOn?.8:0.;
            assert(sub.step(sourceWater,command,pilot,dt));
            auto tail=f.step(sourceWater,{fishOn?.5:0.,0.},dt);
            assert(tail.positiveWork<=ReefFish.power*dt+1e-10);
            const auto pressure=field.advance(w,dt,.04);
            assert(pressure.accepted&&pressure.advancedSeconds==dt);
            if(disconnected)assert(otherField.advance(other,dt,.04).accepted);
            assert(h.valid()&&sub.rigid.valid()&&f.rigid.valid());
            water=w;separate=other;human=h;hull=sub;fish=f;flow=field;isolatedFlow=otherField;
            external+=applied;
            result.humanWork+=loads.work;
            result.humanPeak=std::max(result.humanPeak,length(human.body.velocity));
            result.hullPeak=std::max(result.hullPeak,length(hull.rigid.body.velocity));
            result.divergence=std::max(result.divergence,pressure.after);
            const Vec p=water.momentum()+(disconnected?separate.momentum():Vec{})+
                human.body.momentum()+hull.rigid.body.momentum()+fish.rigid.body.momentum();
            result.momentumError=std::max(result.momentumError,length(p-p0-external));
            ++result.ticks;
        });
        assert(report.discarded==0);
    }
    assert(clock.ticks()==240&&result.ticks==240);
    assert(result.momentumError<1e-6&&result.divergence<=1e-8);
    result.humanPosition=human.body.position;result.humanVelocity=human.body.velocity;
    result.hullPosition=hull.rigid.body.position;result.hullVelocity=hull.rigid.body.velocity;
    result.fishPosition=fish.rigid.body.position;
    return result;
}
static void phaseAndRollback(const WaterArea& area){
    // The legacy actual tick calls the extracted load phase; the shared
    // scheduler can use it with externally owned storage, exactly once.
    TrackedSwimmer legacy;
    legacy.swimmer.rigid.body.position={0,-2,-6};
    auto b=legacy.swimmer.rigid;auto water=legacy.water;
    auto hands=palms(-.30);std::array<Vec,2> sweep{Vec{0,0,.7},Vec{0,0,.7}};
    auto loads=applyTrackedWaterLoads(b,water,area,hands,sweep);
    assert(b.advance(Step));legacy.tick(area,hands,sweep);
    assert(legacy.swimmer.rigid.body.position==b.body.position&&legacy.swimmer.rigid.body.velocity==b.body.velocity);
    assert(legacy.swimmer.rigid.angularMomentum==b.angularMomentum&&legacy.water.velocity==water.velocity);
    assert(legacy.work==loads.work&&legacy.wetFraction==loads.wetFraction);
    // Rejected field trial must not publish a candidate body's impulse.
    water.velocity[LocalWater::index(5,5,5)]={1,.3,-.4};
    auto acceptedBody=b;auto acceptedWater=water;
    WaterFlow flow;auto trial=flow;auto candidate=b;auto candidateWater=water;
    applyTrackedWaterLoads(candidate,candidateWater,area,hands,sweep);
    assert(candidate.body.velocity!=b.body.velocity);
    const auto rejected=trial.advance(candidateWater,Step,.04,16,1,1e-12);
    assert(!rejected.accepted);
    assert(b.body.position==acceptedBody.body.position&&b.body.velocity==acceptedBody.body.velocity);
    assert(water.velocity==acceptedWater.velocity);
    std::cout<<"PASS same legacy load phase and rejected shared-field trial retained accepted state\n";
}
int main(){
    scalevr::LabWorld world(true);WaterArea area(world);phaseAndRollback(area);
    const auto off=replay(area,72,false,false,false,false);
    const auto disconnected=replay(area,72,true,false,true,true);
    const auto on=replay(area,72,true,false,true,false);
    const auto swimmer=replay(area,72,false,true,false,false);
    const auto swimmerDisconnected=replay(area,72,false,true,false,true);
    std::cout<<std::setprecision(12)<<"W6_SHARED off_human_mps="<<off.humanPeak
             <<" disconnected_human_mps="<<disconnected.humanPeak
             <<" source_on_human_mps="<<on.humanPeak<<" swimmer_to_hull_mps="<<swimmer.hullPeak
             <<" swimmer_disconnected_hull_mps="<<swimmerDisconnected.hullPeak
             <<" work_J="<<swimmer.humanWork<<" P_residual_Ns="<<std::max(on.momentumError,swimmer.momentumError)
             <<" divergence_per_s="<<std::max(on.divergence,swimmer.divergence)<<std::endl;
    assert(off.humanPeak<1e-9&&disconnected.humanPeak<1e-9);
    assert(on.humanPeak>1e-8&&on.humanWork==0);
    assert(swimmer.humanWork>0&&swimmer.hullPeak>1e-10);
    assert(swimmerDisconnected.hullPeak<1e-12);
    for(int hz:{90,120}){
        auto v=replay(area,hz,true,false,true,false);
        assert(v.humanPosition==on.humanPosition&&v.humanVelocity==on.humanVelocity&&
            v.hullPosition==on.hullPosition&&v.hullVelocity==on.hullVelocity&&v.fishPosition==on.fishPosition);
        std::cout<<"W6_SHARED_REPLAY hz="<<hz<<" ticks="<<v.ticks<<std::endl;
    }
    std::cout<<"PASS human / fish / hull shared field; causal controls, momentum accounting, fixed tick replay\n";
}
