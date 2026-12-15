#include "../src/leviathan-solid-water.hpp"
#include "../src/leviathan-terrain-water-mask.hpp"
#include "../src/leviathan-quest-swim.hpp"
#include "../src/leviathan-quest-swim.hpp"
#define SolidWater BaselineSolidWater
#include "baseline-solid-water.hpp"
#undef SolidWater
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
using Clock=std::chrono::steady_clock;
struct Fixture {
    LocalWater water;
    FaceMask mask;
};
static Fixture fixture(bool seeded){
    LabWorld world(true);
    if(seeded){
        // Benchmark the exact native Quest h=.30m field and admitted mask.
        // No alternate resolution or hand-built favorable obstacle geometry.
        TrackedSwimmer native;
        const WaterArea area(world);
        assert(native.enableSharedTerrainWater(world,area));
        assert(native.sharedAdmittedCells>0);
        return {native.water,native.sharedDomain.excluded()};
    }
    world.base.fill(-2.75);
    const WetFootprint wet{-3,3,-3,3,0};
    LocalWater w(.5,{-3,-3,-3});
    const auto m=terrainWaterMask(world,wet,w,{});
    assert(m&&m->fluid>0);
    return {w,m->solid};
}
static LocalWater input(const Fixture& f,int seed){
    auto w=f.water;
    // Fixed seed and equal free-face forcing; exact same input for both.
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(MaskedTransport::freeFace(f.mask,i,a))
            w.velocity[i][a]=.001*(((i*13+a*37+seed*19)%101)-50);
    return w;
}
template<class P> static double timed(const P& pressure,const Fixture& f,int count,double& checksum){
    const auto start=Clock::now();
    for(int i=0;i<count;++i){
        auto w=input(f,i);
        const auto r=pressure.projectStationary(w);
        assert(r.accepted);
        checksum+=r.projection.after+r.energyAfter+r.anchorImpulse.x;
    }
    return std::chrono::duration<double,std::milli>(Clock::now()-start).count()/count;
}
int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    unsigned exact=0,rejected=0;double maxDiv=0;
    for(bool seeded:{false,true}){
        const auto f=fixture(seeded);
        SolidWater next;BaselineSolidWater previous;
        assert(next.setStationaryMask(f.mask)&&previous.setStationaryMask(f.mask));
        for(int seed=0;seed<12;++seed)for(int limit:{1,64,256}){
            auto a=input(f,seed),b=a;
            const auto x=previous.projectStationary(a,limit);const auto y=next.projectStationary(b,limit);
            assert(x.accepted==y.accepted&&a.velocity==b.velocity);
            assert(x.anchorImpulse==y.anchorImpulse&&x.energyBefore==y.energyBefore&&x.energyAfter==y.energyAfter);
            assert(x.projection.before==y.projection.before&&x.projection.after==y.projection.after&&
                   x.projection.iterations==y.projection.iterations&&x.projection.wallError==y.projection.wallError);
            ++exact;if(!x.accepted)++rejected;else maxDiv=std::max(maxDiv,x.projection.after);
        }
        // Include the complete moving-field transport sequence rather
        // than benchmarking a projection with an empty or fixed-zero RHS.
        auto a=input(f,17),b=a;
        for(int tick=0;tick<24;++tick){
            auto x=previous.projectStationary(a);auto y=next.projectStationary(b);
            assert(x.accepted&&y.accepted&&a.velocity==b.velocity&&x.anchorImpulse==y.anchorImpulse);
            auto at=MaskedTransport::advance(a,f.mask,{},Step,1e-6);
            auto bt=MaskedTransport::advance(b,f.mask,{},Step,1e-6);
            assert(at.accepted&&bt.accepted&&a.velocity==b.velocity);
            x=previous.projectStationary(a);y=next.projectStationary(b);
            assert(x.accepted&&y.accepted&&a.velocity==b.velocity&&x.anchorImpulse==y.anchorImpulse);
        }
        // Alternating same-runner trials; count and workload are unchanged.
        std::array<double,3> old{},now{};
        for(int trial=0;trial<3;++trial){
            double c0=0,c1=0;
            if(trial%2==0){old[trial]=timed(previous,f,48,c0);now[trial]=timed(next,f,48,c1);}
            else{now[trial]=timed(next,f,48,c1);old[trial]=timed(previous,f,48,c0);}
            assert(c0==c1);
            std::cout<<"STATIC_TRIAL seeded="<<seeded<<" trial="<<trial<<" base_ms="<<old[trial]<<" candidate_ms="<<now[trial]<<"\n";
        }
        std::sort(old.begin(),old.end());std::sort(now.begin(),now.end());
        std::cout<<"STATIC_MEDIAN seeded="<<seeded<<" base_ms="<<old[1]<<" candidate_ms="<<now[1]
            <<" reduction_percent="<<100*(1-now[1]/old[1])<<"\n";
    }
    std::cout<<"PASS stationary pressure exact state and report equivalence cases="<<exact<<" rejected="<<rejected
        <<" max_divergence_per_s="<<maxDiv<<" transport_ticks=48\n";
}
