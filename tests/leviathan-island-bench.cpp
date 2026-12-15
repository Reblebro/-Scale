#include "../src/leviathan-mixed-island.hpp"
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>
using namespace leviathan;
int main(){
    auto body=[](double x){RigidSwimBody b;b.body.mass=1;b.body.position={x,0,0};b.body.velocity={2,0,0};b.inertia={1,1,1};return b;};
    const std::array<RigidSwimBody,4> initial{body(-3.5),body(-2.5),body(-1.5),body(-.5)};
    HingeSolve h;h.anchor.localA={.5,0,0};h.anchor.localB={-.5,0,0};h.maxSweeps=64;h.linearTolerance=1e-7;h.angularTolerance=1e-7;
    const std::array<IslandHinge,3> hinges{{{0,1,h},{1,2,h},{2,3,h}}};
    const std::array<IslandContact,1> contacts{{{3,4,ContactPoint{{0,0,0},{1,0,0},0,0,0},100}}};
    MixedIslandLimits limits;limits.maxPasses=128;limits.maxHingeSweeps=8192;limits.contactTolerance=1e-7;
    double checksum=0,peakResidual=0;unsigned total=0;
    const auto start=std::chrono::steady_clock::now();
    for(int i=0;i<200;++i){
        auto b=initial;auto r=solveMixedIsland(b,hinges,contacts,limits);
        assert(r.accepted());total+=r.hingeSweeps;checksum+=r.anchorReaction.x;
        assert(std::abs(r.anchorReaction.x-8)<1e-5&&std::abs(r.kineticChange+8)<1e-9);
        for(auto& x:b)peakResidual=std::max(peakResidual,length(x.body.velocity));
        assert(peakResidual<1e-6);
    }
    double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/200;
    std::cout<<std::setprecision(12)<<"BENCH us="<<us<<" sweeps="<<total/200.<<" residual="<<peakResidual<<" checksum="<<checksum<<'\n';
}
