#include "../src/leviathan-world-step.hpp"
#include "../src/leviathan-flow.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace leviathan;
using namespace std::chrono_literals;
static OceanInputs wake(std::uint64_t tick){
    return {{1.,0.},{tick<120?.4:0.,0.},{0,0,-1},0.};
}
static void runFrames(OceanEncounter& model,int hz){
    std::uint64_t last=0;
    for(int k=1;k<=hz*3;++k){
        const auto next=std::uint64_t(k)*1'000'000'000ull/hz;
        const auto r=model.advance(std::chrono::nanoseconds(next-last),wake);
        assert(r.discarded==0&&r.alpha>=0.&&r.alpha<1.);
        const auto between=model.renderPose(r.alpha);
        assert(finite(between.giant)&&finite(between.reef)&&finite(between.sub));
        last=next;
    }
    assert(model.ticks()==360);
}
int main(){
    OceanEncounter at72,at90,at120,idle;
    runFrames(at72,72);runFrames(at90,90);runFrames(at120,120);
    for(int k=0;k<360;++k)idle.advance(k%3==2?8333334ns:8333333ns,[](auto){return OceanInputs{};});
    assert(idle.ticks()==360);
    assert(length(idle.sub.body.position-Vec{0,-12,9.})<1e-9);
    assert(at120.giant.body.position.z<0);
    // The sub has no thrust in this encounter. Flow from the passing giant
    // alone transfers momentum to it through the shared water grid.
    assert(at120.sub.body.velocity.z>0&&at120.sub.body.position.z>9.);
    assert(length(at120.momentum())<1e-6);
    for(auto other:{&at72,&at90}){
        assert(length(other->giant.body.position-at120.giant.body.position)==0);
        assert(length(other->reef.body.velocity-at120.reef.body.velocity)==0);
        assert(length(other->sub.body.position-at120.sub.body.position)==0);
        for(std::size_t i=0;i<other->water.velocity.size();++i)
            assert(length(other->water.velocity[i]-at120.water.velocity[i])==0);
    }
    auto before=at72.ticks();
    const auto stalled=at72.advance(2s,wake);
    assert(stalled.stepped==6&&stalled.discarded==234&&at72.ticks()==before+6);
    assert(at72.advance(0ns,wake).stepped==0&&at72.advance(-10ms,wake).stepped==0);
    assert(at72.advance(1ms,wake).stepped==0);
    const auto resumed=at72.advance(8ms,wake);
    assert(resumed.stepped==1&&resumed.discarded==0);
    const auto lo=at72.renderPose(0),hi=at72.renderPose(1),mid=at72.renderPose(.5);
    assert(length(mid.sub-(lo.sub+hi.sub)*.5)<1e-12);
    at72.syncPoses();
    assert(length(at72.renderPose(0).sub-at72.sub.body.position)==0);
    OceanEncounter projected;
    WaterFlow solver;
    for(int i=0;i<60;++i){
        projected.advance(i%3==2?8333334ns:8333333ns,wake,[&](LocalWater& w,double dt){
            assert(solver.step(w,dt));
        });
    }
    assert(projected.ticks()==60&&length(projected.momentum())<1e-6);
    assert(projected.sub.body.velocity.z>0);
    assert(WaterFlow::rms(WaterFlow::divergence(projected.water.velocity))/projected.water.cellSize<1.1e-8);
    OceanClock clock;
    const auto enormous=clock.advance(std::chrono::nanoseconds::max(),[](auto,double){});
    assert(enormous.stepped==6&&enormous.discarded>1000000&&enormous.alpha>=0&&enormous.alpha<1);
    std::cout<<"PASS identical 72/90/120 Hz replays, bounded catch-up, interpolated poses, coupled wake and pressure solver handoff\n";
    std::cout<<"Unpowered sub moved "<<at120.sub.body.position.z-9.<<" m in the local wake fixture (not a tuned gameplay speed)\n";
}
