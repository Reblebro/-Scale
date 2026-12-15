#include "../src/leviathan-channel.hpp"
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using C=WaterChannel;
static LocalWater manufactured(double dx,double u){
    LocalWater w(dx);
    C::Scalar p{};
    for(int i=0;i<C::N;++i){
        const int x=i%12,y=i/12%12,z=i/144;
        p[i]=.3*std::cos(Pi*(x+.5)/12)+.2*std::sin(2*Pi*y/12)+.1*std::cos(4*Pi*z/12);
    }
    for(int i=0;i<C::N;++i){
        w.velocity[i]={u,.13,-.07};
        for(int a=0;a<3;++a)if(C::freeFace(i,a)){
            const int j=a==0?i+1:WaterFlow::neighbor(i,a,1);
            w.velocity[i][a]+=p[j]-p[i];
        }
    }
    return w;
}
int main(){
    std::cout<<std::setprecision(12);
    double maxError=0,maxDiv=0,maxP=0,maxResidual=0;
    for(double dx:{.25,1.5,8.})for(double u:{-2.,0.,3.}){
        C channel;auto w=manufactured(dx,u);
        const auto old=w.velocity;channel.pressureImpulse.fill(.125);const auto p=channel.pressureImpulse;
        auto bad=channel.project(w,u,1);
        assert(!bad.accepted&&bad.after>1e-8&&w.velocity==old&&channel.pressureImpulse==p);
        const auto ok=channel.project(w,u);
        assert(ok.accepted&&ok.after<=1e-8&&ok.residual<=1e-8);
        assert(ok.volumeInRate==ok.volumeOutRate&&ok.volumeInRate==std::abs(u)*144*dx*dx);
        assert(ok.energyAfter<ok.energyBefore&&std::abs(ok.boundaryImpulse.x)>0);
        for(auto v:w.velocity)maxError=std::max(maxError,length(v-Vec{u,.13,-.07}));
        maxDiv=std::max(maxDiv,ok.after);maxResidual=std::max(maxResidual,ok.residual);
        maxP=std::max(maxP,length(ok.momentumResidual));
        double mean=0;for(double v:channel.pressureImpulse)mean+=v/C::N;
        assert(std::abs(mean)<1e-12);
    }
    assert(maxError<1e-8&&maxP<1e-5);
    // Uniform current: exact preservation and no spurious boundary reaction.
    C channel;LocalWater uniform;
    uniform.velocity.fill({2,.1,-.2});const auto old=uniform.velocity;
    auto eq=channel.project(uniform,2);
    assert(eq.accepted&&eq.iterations==0&&eq.boundaryImpulse==Vec{}&&uniform.velocity==old);
    // Bad outlet velocity rejects, not silently overwrites a boundary.
    uniform.velocity[11].x=1;const auto wrong=uniform.velocity;
    assert(!channel.project(uniform,2).accepted&&uniform.velocity==wrong);
    // An outgoing transverse momentum pulse must leave, never wrap around.
    LocalWater pulse(.25);for(int i=0;i<C::N;++i)pulse.velocity[i]={3,i%12==11?1.:0.,0};
    const auto before=pulse.velocity;
    auto tr=C::advanceShear(pulse,3,{});
    assert(tr.accepted&&tr.substeps==1&&tr.advancedSeconds==Step);
    assert(std::abs(tr.maxCfl-.1)<1e-12);
    for(int i=0;i<C::N;++i)assert(std::abs(pulse.velocity[i].y-(i%12==11?.9:0))<1e-12);
    assert(tr.momentumOut.y>0&&tr.momentumIn==Vec{}&&tr.dissipated>0);
    auto projected=channel.project(pulse,3);
    assert(projected.accepted&&projected.iterations==0&&projected.after==0);
    // Reverse flow, inlet at high x; and zero-flow diffusion has no wrap.
    LocalWater rev(.25);for(int i=0;i<C::N;++i)rev.velocity[i]={-3,i%12==0?1.:0.,0};
    auto rt=C::advanceShear(rev,-3,{0,0,.5});
    assert(rt.accepted&&std::abs(rev.velocity[0].y-.9)<1e-12&&std::abs(rev.velocity[11].z-.05)<1e-12);
    LocalWater still(.25);for(int i=0;i<C::N;++i)still.velocity[i].y=i%12==0?1.:0.;
    auto diff=C::advanceShear(still,0,{},Step,.5);
    assert(diff.accepted&&diff.massIn==0&&diff.massOut==0&&diff.dissipated>0);
    const double beta=.5*Step/(.25*.25);
    assert(std::abs(still.velocity[0].y-(1-beta))<1e-12&&
           std::abs(still.velocity[1].y-beta)<1e-12&&still.velocity[11].y==0);
    LocalWater fast(.1);fast.velocity.fill({30,.2,.1});const auto fastBefore=fast.velocity;
    auto capped=C::advanceShear(fast,30,{0,.2,.1},Step,0,1);
    assert(!capped.accepted&&capped.advancedSeconds==0&&fast.velocity==fastBefore);
    auto high=C::advanceShear(fast,30,{0,.2,.1});
    assert(high.accepted&&high.substeps==4&&high.maxCfl<=.8&&fast.velocity==fastBefore);
    // Refuse a general 3D field in the shear-only transport API.
    fast.velocity[12].z+=.01;const auto unsupported=fast.velocity;
    assert(!C::advanceShear(fast,30,{}).accepted&&fast.velocity==unsupported);
    // Compare periodic and open reference: prescribed downstream pulse
    // exits instead of reappearing upstream in the nonperiodic channel.
    auto periodic=LocalWater(.25);periodic.velocity=before;
    WaterFlow f;assert(f.advance(periodic,Step,0).accepted);
    assert(periodic.velocity[0].y>0&&pulse.velocity[0].y==0);
    // Repeated throughflow with distinct incoming momentum. Keep the complete
    // external ledger, and ensure physical divergence remains zero.
    LocalWater driven(.25);driven.velocity.fill({3,0,0});
    const auto start=C::account(driven,3);
    Vec flux{};double energyFlux=0,loss=0;std::array<double,120> times{};
    for(int i=0;i<120;++i){
        const auto begin=std::chrono::steady_clock::now();
        const auto t=C::advanceShear(driven,3,{0,.4,-.2},Step,.04);
        assert(t.accepted&&channel.project(driven,3).accepted);
        times[i]=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        flux+=t.momentumIn-t.momentumOut;energyFlux+=t.energyIn-t.energyOut;loss+=t.dissipated;
    }
    const auto end=C::account(driven,3);
    const double ledger=length(end.momentum-start.momentum-flux);
    const double energyError=std::abs(end.energy-start.energy-energyFlux+loss);
    assert(ledger<1e-7&&energyError<1e-7);
    std::sort(times.begin(),times.end());
    std::cout<<"manufactured_cases=9 max_velocity_error_mps="<<maxError<<" divergence_per_s="<<maxDiv
             <<" pressure_residual_per_s="<<maxResidual<<" boundary_momentum_residual_Ns="<<maxP<<"\n"
             <<"outlet_pulse_upstream=0 periodic_upstream="<<periodic.velocity[0].y
             <<" mass_out_kg="<<tr.massOut<<" momentum_out_Ns="<<tr.momentumOut.y<<" high_CFL_substeps="<<high.substeps<<"\n"
             <<"driven_ticks=120 momentum_residual_Ns="<<ledger<<" energy_residual_J="<<energyError
             <<" dissipated_J="<<loss<<" p50_ms="<<times[59]<<" p99_ms="<<times[118]<<"\n"
             <<"PASS prescribed open-channel pressure, nonwrapping transport, external flux ledger, rollback and periodic compatibility\n";
}
