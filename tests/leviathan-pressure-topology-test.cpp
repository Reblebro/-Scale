// Compile with -I pointing at a directory containing the exact #98 header
// named aegis-baseline.hpp; -Isrc resolves its shared flow dependency.
#include "../src/leviathan-solid-water.hpp"
#define SolidWater ReferenceSolidWater
#include "aegis-baseline.hpp"
#undef SolidWater
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static void same(auto a,auto b){
    assert(a.before==b.before&&a.after==b.after&&a.energyBefore==b.energyBefore&&
        a.energyAfter==b.energyAfter&&a.momentumResidual==b.momentumResidual&&
        a.bodyImpulse==b.bodyImpulse&&a.iterations==b.iterations&&a.accepted==b.accepted);
}
static LocalWater initial(int n){
    LocalWater w;for(int i=0;i<LocalWater::Count;++i){
        const double x=((i*17+n*19)%113-56)*.009;
        w.velocity[i]={x,-.4*x,.6*x};
    }return w;
}
static Body body(int n){Body b;b.mass=std::array<double,3>{100.,20000.,1e6}[n%3];b.velocity={.21,-.18,.07};return b;}
static void bounds(int n,std::array<int,3>& lo,std::array<int,3>& hi){lo={2+n%3,3,4};hi={6+n%3,7,8};}
static void equivalence(){
    for(int n=0;n<36;++n){
        SolidWater a;ReferenceSolidWater b;std::array<int,3> lo,hi;bounds(n,lo,hi);
        assert(a.setBox(lo,hi,{})&&b.setBox(lo,hi,{}));
        auto x=initial(n),y=x;auto u=body(n),v=u;
        const int budget=n%4==0?1:256;
        auto ar=a.projectCoupled(x,u,budget);auto br=b.projectCoupled(y,v,budget);same(ar,br);
        assert(ar.accepted==(budget!=1));assert(x.velocity==y.velocity&&u.velocity==v.velocity&&a.solidMask()==b.solidMask());
        if(ar.accepted){for(int k=0;k<4;++k){
            const auto at=a.translateAndProject(x,u,n%3,k%2?-1:1);const auto bt=b.translateAndProject(y,v,n%3,k%2?-1:1);
            assert(at.accepted&&bt.accepted&&at.covered==bt.covered&&at.uncovered==bt.uncovered&&at.volume==bt.volume&&at.transferred==bt.transferred&&at.remapMomentumResidual==bt.remapMomentumResidual&&at.remapEnergyResidual==bt.remapEnergyResidual);
            same(at.pressure,bt.pressure);assert(x.velocity==y.velocity&&u.velocity==v.velocity&&a.solidMask()==b.solidMask());
        }}
    }
}
template<class Solver> static double trial(){
    using clock=std::chrono::steady_clock;double total=0.,checksum=0.;
    for(int n=0;n<36;++n){
        Solver s;std::array<int,3> lo,hi;bounds(n,lo,hi);assert(s.setBox(lo,hi,{}));
        auto w=initial(n);auto b=body(n);auto start=clock::now();auto r=s.projectCoupled(w,b);auto stop=clock::now();
        assert(r.accepted);checksum+=b.velocity.x;total+=std::chrono::duration<double,std::milli>(stop-start).count();
    }
    assert(std::isfinite(checksum));return total/36.;
}
int main(){
    equivalence();std::cout<<"PASS exact equivalence: 36 projections (9 rejected), 108 accepted remaps\n";
    std::array<double,5> ref{},opt{};trial<ReferenceSolidWater>();trial<SolidWater>();
    for(int i=0;i<5;++i){if(i%2){opt[i]=trial<SolidWater>();ref[i]=trial<ReferenceSolidWater>();}else{ref[i]=trial<ReferenceSolidWater>();opt[i]=trial<SolidWater>();}
        std::cout<<std::setprecision(9)<<"pair="<<i<<" baseline_ms="<<ref[i]<<" optimized_ms="<<opt[i]<<"\n";}
    std::sort(ref.begin(),ref.end());std::sort(opt.begin(),opt.end());
    std::cout<<"median_baseline_ms="<<ref[2]<<" median_optimized_ms="<<opt[2]<<" reduction_pct="<<100.*(1.-opt[2]/ref[2])<<"\n";
}
