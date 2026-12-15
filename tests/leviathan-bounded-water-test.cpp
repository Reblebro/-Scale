#include "../src/leviathan-flow.hpp"
#include <cassert>
#include <chrono>
#include <iostream>
#include <iomanip>
using namespace leviathan;
static void shear(LocalWater& water){
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)
        for(int x=0;x<LocalWater::Side;++x)
            water.velocity[LocalWater::index(x,y,z)]={std::sin(2*Pi*y/LocalWater::Side),0,0};
}
static double amplitude(const LocalWater& water){
    return water.velocity[LocalWater::index(0,3,0)].x;
}
int main(){
    WaterFlow flow;
    LocalWater water(.25);
    // Deterministic mixed-frequency field; a single CG iteration must not
    // publish a merely improved but still divergent pressure solution.
    for(int i=0;i<LocalWater::Count;++i)
        water.velocity[i]={std::sin(i*.31),std::cos(i*.17),std::sin(i*.73)};
    const auto initial=water.velocity;
    flow.pressureImpulse.fill(.125);
    const auto pressure=flow.pressureImpulse;
    const auto insufficient=flow.project(water,1);
    assert(!insufficient.accepted && insufficient.after>1e-8);
    assert(water.velocity==initial && flow.pressureImpulse==pressure);
    const auto failed=flow.advance(water,Step,0,16,1);
    assert(!failed.accepted && failed.failure==WaterFlow::Failure::Projection);
    assert(failed.advancedSeconds==0 && water.velocity==initial && flow.pressureImpulse==pressure);
    auto projected=flow.project(water);
    assert(projected.accepted && projected.after<=1e-8 && projected.residual<=1e-8);
    double gauge=0;for(double p:flow.pressureImpulse)gauge+=p/LocalWater::Count;
    assert(std::abs(gauge)<1e-12);
    // Dipper's independent two-mode pressure oracle (issue #68), using
    // the actual C++ field and the declared 1.5m spacing. Two distinct
    // Laplacian eigenvalues cannot converge in one CG iteration.
    LocalWater twoMode(1.5);
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)
        for(int x=0;x<LocalWater::Side;++x)
            twoMode.velocity[LocalWater::index(x,y,z)]={std::sin(2*Pi*x/12)+.4*std::sin(6*Pi*x/12),0,0};
    const auto twoOriginal=twoMode.velocity;const auto twoPressure=flow.pressureImpulse;
    auto partial=flow.project(twoMode,1);
    assert(!partial.accepted && twoMode.velocity==twoOriginal && flow.pressureImpulse==twoPressure);
    assert(std::abs(partial.before-.36146282809689584)<1e-12);
    assert(std::abs(partial.after-.2575546956509638)<1e-12);
    auto complete=flow.project(twoMode);
    assert(complete.accepted && complete.iterations==2 && complete.after<=1e-8);
    for(auto u:twoMode.velocity)assert(length(u)<1e-8);
    std::cout<<"DIPPER_TWO_MODE before="<<partial.before<<" partial="<<partial.after
        <<" partial_accepted="<<partial.accepted<<" converged="<<complete.after
        <<" iterations="<<complete.iterations<<"\n";
    // Uniform current exactly preserved even when CFL requires substepping.
    LocalWater fast(.1);fast.velocity.fill({30,0,0});
    auto uniform=fast.velocity;
    auto accepted=flow.advance(fast);
    assert(accepted.accepted && accepted.substeps>=3 && accepted.maxCfl<=.8);
    assert(accepted.advancedSeconds==Step && fast.velocity==uniform);
    LocalWater extreme(.01);extreme.velocity.fill({100,0,0});
    const auto state=extreme.velocity;const auto oldPressure=flow.pressureImpulse;
    auto rejected=flow.advance(extreme,Step,0,3);
    assert(!rejected.accepted&&rejected.failure==WaterFlow::Failure::SubstepBudget);
    assert(rejected.substeps==3&&rejected.advancedSeconds==0&&extreme.velocity==state&&flow.pressureImpulse==oldPressure);
    // Periodic shear eigenmode: advection vanishes, so the discrete heat
    // equation independently predicts the amplitude after explicit diffusion.
    LocalWater coarse(.25),fine(.25);shear(coarse);shear(fine);
    constexpr double nu=.5;
    const double lambda=4*std::pow(std::sin(Pi/LocalWater::Side),2)/(.25*.25);
    const auto c=flow.advance(coarse,Step,nu);
    assert(c.accepted && c.substeps==1);
    for(int i=0;i<2;++i)assert(flow.advance(fine,Step/2,nu).accepted);
    const double expected=std::exp(-nu*lambda*Step);
    assert(std::abs(amplitude(coarse)-(1-nu*lambda*Step))<1e-12);
    assert(std::abs(amplitude(fine)-std::pow(1-nu*lambda*Step/2,2))<1e-12);
    assert(std::abs(amplitude(fine)-expected)<std::abs(amplitude(coarse)-expected));
    // Large diffusion rate must also subdivide instead of violating stability.
    LocalWater viscous(.25);shear(viscous);
    auto v=flow.advance(viscous,Step,5);
    assert(v.accepted && v.substeps>1 && v.maxDiffusion<=1./6.);
    // Wake: distinct powered source and passive receiver, shared field.
    LocalWater coupled;Body source,receiver;
    source.position={0,-12,0};receiver.position={2,-12,0};
    assert(poweredImpulse(source,coupled,source.position,{1,0,0},1000,1000)>0);
    const auto total=source.momentum()+receiver.momentum()+coupled.momentum();
    auto wake=flow.advance(coupled,Step,.04);
    assert(wake.accepted && length(wake.momentumResidual)<1e-6);
    assert(length(dragImpulse(receiver,coupled,Step))>0);
    const double combined=length(source.momentum()+receiver.momentum()+coupled.momentum()-total);
    assert(combined<1e-6);
    LocalWater control;Body passive;passive.position=receiver.position;
    assert(flow.advance(control,Step,.04).accepted && length(dragImpulse(passive,control,Step))==0);
    // Fixed representative cost; no hardware frame-rate claim.
    auto begin=std::chrono::steady_clock::now();int iterations=0;
    std::array<double,120> durations{};
    for(int i=0;i<120;++i){
        auto tickStart=std::chrono::steady_clock::now();
        auto a=flow.advance(coupled,Step,.04);assert(a.accepted);iterations+=a.iterations;
        durations[i]=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-tickStart).count();
    }
    auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    std::sort(durations.begin(),durations.end());
    std::cout<<std::setprecision(10)<<"pressure before="<<projected.before<<" after="<<projected.after<<" residual="<<projected.residual<<" iterations="<<projected.iterations<<"\n"
        <<"CFL substeps="<<accepted.substeps<<" max="<<accepted.maxCfl<<" rejected budget="<<rejected.substeps<<"\n"
        <<"shear coarse error="<<std::abs(amplitude(coarse)-expected)<<" fine error="<<std::abs(amplitude(fine)-expected)<<" wake momentum residual N*s="<<combined<<"\n"
        <<"120 periodic water ticks ms="<<ms<<" mean_ms="<<ms/120<<" p50_ms="<<durations[59]<<" p95_ms="<<durations[113]<<" p99_ms="<<durations[118]<<" worst_ms="<<durations.back()<<" iterations="<<iterations<<"\n"
        <<"PASS bounded periodic pressure, transactional rejection, CFL, physical diffusion and shared wake source-off control\n";
}
