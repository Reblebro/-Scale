// Test-only cross-lane composition of exact accepted-compatible mechanisms.
// Workflow materializes W01, W07 and W11 headers from pinned sibling commits.
// No production encounter or second physics integrator is introduced.
#include "../src/leviathan-point-tail.hpp"
#include "../src/leviathan-piloted-sub.hpp"
#include "../src/leviathan-flow.hpp"
#include "../src/leviathan-clock.hpp"
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>
using namespace leviathan;
struct Result {Vec giant,sub,velocity; double speed{},residual{},divergence{};unsigned ticks{};};
static Result replay(int hz,bool active,bool solve){
    LocalWater water(10.,{-60,-110,-60});
    PointTail giant(Leviathan,{0,-40,0});
    PilotedSub sub;sub.rigid.body.position={0,-40,30};
    WaterFlow flow;OceanClock clock;
    const auto initial=water.momentum()+giant.rigid.body.momentum()+sub.rigid.body.momentum();
    Result r;
    // 2 seconds exactly; equal elapsed simulated time at all cadences.
    for(int i=0;i<2*hz;++i){
        const auto ns=(std::int64_t(i+1)*1'000'000'000/hz)-(std::int64_t(i)*1'000'000'000/hz);
        auto result=clock.advance(std::chrono::nanoseconds(ns),[&](std::uint64_t tick,double dt){
            assert(tick==r.ticks);
            auto w=water;auto g=giant;auto s=sub;auto f=flow;
            const auto thrust=g.step(w,{active?1.:0.,0.},dt);
            assert(thrust.positiveWork<=Leviathan.power*dt+1e-7);
            PilotReport pilot;
            assert(s.step(w,{},pilot,dt)&&pilot.positiveWork==0&&pilot.wetThrusters==0);
            if(solve){
                const auto report=f.advance(w,dt,.04);
                assert(report.accepted && report.advancedSeconds==dt);
                r.divergence=std::max(r.divergence,report.after);
            }
            // Failed field step aborts fixture; never publish a partial tick.
            assert(g.rigid.valid()&&s.rigid.valid());
            water=w;giant=g;sub=s;flow=f;
            ++r.ticks;
            r.residual=std::max(r.residual,length(water.momentum()+giant.rigid.body.momentum()+sub.rigid.body.momentum()-initial));
            r.speed=std::max(r.speed,length(sub.rigid.body.velocity));
        });
        assert(result.discarded==0);
    }
    assert(clock.ticks()==240 && r.ticks==240);
    r.giant=giant.rigid.body.position;r.sub=sub.rigid.body.position;r.velocity=sub.rigid.body.velocity;
    assert(r.residual<1e-5);
    return r;
}
int main(){
    const auto off=replay(72,false,true);
    const auto disconnected=replay(72,true,false);
    const auto on=replay(72,true,true);
    assert(off.speed<1e-10);
    assert(disconnected.speed<1e-10); // spatially separate sampling stencils
    assert(on.speed>1e-8 && on.divergence<=1e-8);
    std::cout<<std::setprecision(12)<<"W8_CROSS_LANE source_off_mps="<<off.speed
             <<" field_disabled_mps="<<disconnected.speed<<" source_on_mps="<<on.speed
             <<" P_residual_Ns="<<on.residual<<" divergence_per_s="<<on.divergence<<std::endl;
    for(int hz:{90,120}){
        const auto v=replay(hz,true,true);
        assert(v.giant==on.giant && v.sub==on.sub && v.velocity==on.velocity);
        std::cout<<"W8_REPLAY hz="<<hz<<" ticks="<<v.ticks<<" final_hull_mps="<<length(v.velocity)<<std::endl;
    }
    std::cout<<"PASS independent tail / projected periodic field / passive six-axis hull composition\n";
}
