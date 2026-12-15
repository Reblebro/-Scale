#include "leviathan-masked-transport.hpp"
#include "leviathan-solid-water.hpp" // exact W10 sibling until integrated
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using MT=MaskedTransport;
static MT::Mask box(){
    MT::Mask m{};
    for(int z=4;z<8;++z)for(int y=4;y<8;++y)for(int x=4;x<8;++x)m[LocalWater::index(x,y,z)]=true;
    return m;
}
// Lab-only transaction: copy the actual W10 projector as well as body and
// field; no partial pressure impulse if the transport or final solve fails.
// Mask comes directly from the W10 projector; there is no duplicate owner.
static bool tick(SolidWater& wall,LocalWater& w,Body& b,
                 MT::Report& report,int graphLimit=192,int maxSubsteps=16,double* transportMs=nullptr){
    auto wc=w;auto bc=b;auto sc=wall;
    if(!sc.projectCoupled(wc,bc).accepted)return false;
    const auto begin=std::chrono::steady_clock::now();
    report=MT::advance(wc,sc.solidMask(),bc.velocity,Step,.04,maxSubsteps,graphLimit);
    if(transportMs)*transportMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    if(!report.accepted||!sc.projectCoupled(wc,bc).accepted)return false;
    w=wc;b=bc;wall=sc;return true;
}
static Vec total(const LocalWater& w,const MT::Mask& m,const Body& b){
    return MT::account(w,m,{}).momentum+b.momentum();
}
int main(){
    std::cout<<std::setprecision(12);
    SolidWater wall;assert(wall.setBox({4,4,4},{8,8,8},{}));
    const auto m=wall.solidMask();assert(m==box());
    LocalWater w;Body b;b.mass=20000;b.velocity={.75,-.2,.1};
    assert(wall.projectCoupled(w,b).accepted);
    assert(MT::wallCompatible(w,m,b.velocity));
    // Reproduce why the unmasked periodic production path is invalid here.
    auto legacy=w;WaterFlow unmasked;assert(unmasked.step(legacy));
    assert(!MT::wallCompatible(legacy,m,b.velocity));
    const auto before=w.velocity;const auto bv=b.velocity;
    MT::Report rejected;
    assert(!tick(wall,w,b,rejected,1));
    assert(w.velocity==before&&b.velocity==bv&&rejected.advancedSeconds==0);
    assert(rejected.failure==MT::Failure::GraphResidual);
    // Two disconnected chambers, with periodic wrap explicitly blocked by
    // two solid slabs. Nonzero flow and shear on only one side.
    MT::Mask slabs{};
    for(int z=0;z<12;++z)for(int y=0;y<12;++y)for(int x:{3,9})
        slabs[LocalWater::index(x,y,z)]=true;
    LocalWater separated(.25);
    for(int z=0;z<12;++z)for(int y=0;y<12;++y)for(int x=4;x<9;++x)
        separated.velocity[LocalWater::index(x,y,z)].y=std::sin(2*Pi*z/12);
    const auto isolated=separated.velocity;
    auto mode=MT::advance(separated,slabs,{},Step,.5);
    assert(mode.accepted&&mode.graphDivergence<=1e-8);
    const double factor=1-.5*Step/(.25*.25)*4*std::pow(std::sin(Pi/12),2);
    double maxShear=0,leak=0;
    for(int i=0;i<MT::N;++i){
        const int x=i%12;
        if(x>=4&&x<9)maxShear=std::max(maxShear,std::abs(separated.velocity[i].y-isolated[i].y*factor));
        else leak=std::max(leak,length(separated.velocity[i]));
    }
    assert(maxShear<1e-12&&leak==0);
    // Bounded high-speed masked flow (two disconnected chambers).
    LocalWater fast(.1);
    for(int i=0;i<MT::N;++i)if(i%12>=4&&i%12<9)fast.velocity[i].y=30;
    const auto high=fast.velocity;
    auto cap=MT::advance(fast,slabs,{},Step,0,1);
    assert(!cap.accepted&&cap.failure==MT::Failure::Budget&&cap.advancedSeconds==0&&fast.velocity==high);
    auto highReport=MT::advance(fast,slabs);
    assert(highReport.accepted&&highReport.substeps==4&&highReport.maxCfl<=.8);
    for(int i=0;i<MT::N;++i)assert(length(fast.velocity[i]-high[i])<1e-12);
    // Explicitly reject wrong boundary velocity without touching the state.
    fast.velocity[LocalWater::index(2,0,0)].x=.1;
    const auto badWall=fast.velocity;
    auto mismatch=MT::advance(fast,slabs);
    assert(!mismatch.accepted&&mismatch.failure==MT::Failure::WallMismatch&&fast.velocity==badWall);
    // Identical translating fluid and obstacle: exactly preserved.
    const Vec shift{.4,.3,-.5};
    LocalWater uniform;Body common;common.velocity=shift;uniform.velocity.fill(shift);
    SolidWater com;assert(com.setBox({4,4,4},{8,8,8},shift));
    assert(com.projectCoupled(uniform,common).accepted);
    const auto old=uniform.velocity;
    auto eq=MT::advance(uniform,m,shift,Step,.04);
    assert(eq.accepted&&uniform.velocity==old&&eq.graphIterations==0);
    // Coupled projection + transport + projection, including a common
    // translation control. Compare only free faces and body velocities.
    LocalWater shifted;Body shiftedBody;shiftedBody.mass=20000;
    shiftedBody.velocity=Vec{.75,-.2,.1}+shift;shifted.velocity.fill(shift);
    SolidWater shiftedWall;assert(shiftedWall.setBox({4,4,4},{8,8,8},{}));
    assert(shiftedWall.projectCoupled(shifted,shiftedBody).accepted);
    const auto initialMomentum=total(w,m,b);
    const auto shiftedMomentum=total(shifted,m,shiftedBody);
    double maxP=0,maxShift=0,maxGraph=0,maxCfl=0,maxSpeedChange=0;
    std::array<double,12> times{},transportTimes{};
    for(int i=0;i<12;++i){
        MT::Report a,c;const Vec previous=b.velocity;
        const auto begin=std::chrono::steady_clock::now();
        assert(tick(wall,w,b,a,192,16,&transportTimes[i]));
        times[i]=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        assert(tick(shiftedWall,shifted,shiftedBody,c));
        assert(MT::wallCompatible(w,m,b.velocity)&&MT::wallCompatible(shifted,m,shiftedBody.velocity));
        maxP=std::max({maxP,length(total(w,m,b)-initialMomentum),length(total(shifted,m,shiftedBody)-shiftedMomentum)});
        maxShift=std::max(maxShift,length(shiftedBody.velocity-b.velocity-shift));
        maxSpeedChange=std::max(maxSpeedChange,length(previous-b.velocity));
        for(int j=0;j<MT::N;++j)for(int k=0;k<3;++k)if(MT::freeFace(m,j,k))
            maxShift=std::max(maxShift,std::abs(shifted.velocity[j][k]-w.velocity[j][k]-shift[k]));
        maxGraph=std::max({maxGraph,a.graphDivergence,c.graphDivergence});
        maxCfl=std::max({maxCfl,a.maxCfl,c.maxCfl});
    }
    assert(maxP<1e-4&&maxShift<1e-7&&maxGraph<=1e-8&&maxCfl<=.8&&maxSpeedChange>0);
    // Aegis now exposes the authoritative occupancy and a discrete axial
    // remap. Compose remap + transport + final pressure on copies; publish
    // none of those components if a downstream graph solve fails. A remap
    // here is a commanded fixture event, not a claim that a body traversed
    // an entire 2m cell within one 120Hz tick.
    const auto startMask=wall.solidMask();
    const auto startField=w.velocity;
    const Vec startVelocity=b.velocity;
    {
        auto trialWall=wall;auto trialWater=w;auto trialBody=b;
        assert(trialWall.translateAndProject(trialWater,trialBody,0,1).accepted);
        assert(trialWall.solidMask()!=startMask);
        MT::Report failure;
        assert(!tick(trialWall,trialWater,trialBody,failure,1));
        assert(failure.failure==MT::Failure::GraphResidual);
        // No successful outer transaction, so all original state remains.
    }
    assert(wall.solidMask()==startMask&&w.velocity==startField&&b.velocity==startVelocity);
    double remapP=0,remapEnergyGain=0,remapGraph=0,volume=0;
    const Vec totalBefore=total(w,wall.solidMask(),b);
    for(int cycle=0;cycle<6;++cycle){
        auto trialWall=wall;auto trialWater=w;auto trialBody=b;
        const auto e0=MT::account(w,wall.solidMask(),{}).energy+b.energy();
        const int axis=cycle/2,sign=cycle%2?-1:1;
        const auto change=trialWall.translateAndProject(trialWater,trialBody,axis,sign);
        assert(change.accepted&&change.covered==16&&change.uncovered==16);
        assert(change.volume==128.);
        MT::Report a;assert(tick(trialWall,trialWater,trialBody,a));
        assert(MT::wallCompatible(trialWater,trialWall.solidMask(),trialBody.velocity));
        const auto e1=MT::account(trialWater,trialWall.solidMask(),{}).energy+trialBody.energy();
        remapEnergyGain=std::max(remapEnergyGain,e1-e0);
        remapP=std::max(remapP,length(total(trialWater,trialWall.solidMask(),trialBody)-totalBefore));
        remapGraph=std::max(remapGraph,a.graphDivergence);
        volume+=change.volume;
        wall=trialWall;w=trialWater;b=trialBody;
    }
    assert(wall.solidMask()==startMask&&remapP<1e-4&&remapEnergyGain<1e-6&&remapGraph<=1e-8);
    std::cout<<"remap_events=6 transferred_volume_m3="<<volume<<" momentum_residual_Ns="<<remapP
        <<" positive_energy_drift_J="<<remapEnergyGain<<" graph_divergence_per_s="<<remapGraph
        <<" outer_rollback=1\n";
    std::sort(times.begin(),times.end());std::sort(transportTimes.begin(),transportTimes.end());
    std::cout<<"legacy_wall_violation=1 rollback=1 disconnected_leak="<<leak<<" shear_error_mps="<<maxShear<<"\n"
        <<"coupled_ticks=12 P_residual_Ns="<<maxP<<" translation_error_mps="<<maxShift<<" max_body_speed_change_mps="<<maxSpeedChange
        <<" graph_divergence_per_s="<<maxGraph<<" max_CFL="<<maxCfl<<"\n"
        <<"coupled_host_p50_ms="<<times[5]<<" worst_ms="<<times.back()<<" transport_p50_ms="<<transportTimes[5]<<" transport_worst_ms="<<transportTimes.back()<<" high_CFL_substeps="<<highReport.substeps<<"\n"
        <<"PASS masked dual-grid transport, disconnected chambers, fixed-mask coupled transaction and common translation\n";
}
