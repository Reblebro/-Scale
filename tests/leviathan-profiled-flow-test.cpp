#include "../src/leviathan-flow.hpp"
#include "leviathan-water-properties.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
int main(){
    std::cout<<std::setprecision(12);
    // Dipper's calibrated fixed-density fluid profile, not a second property
    // table. Compare exact discrete diffusion mode at physical viscosity.
    double maximum=0,minimumNu=1,maximumNu=0,minimumLoss=1,maximumLoss=0;
    int count=0;
    for(double t:{0.,20.,40.})for(double salt:{0.,35.,50.}){
        constexpr double dx=.001;
        auto profile=nearSurfaceWater(t,salt);
        auto w=makeNearSurfaceWater(dx,{},t,salt);
        assert(profile&&w&&w->validGeometry());
        assert(w->density==profile->density);
        assert(profile->kinematicViscosity==profile->dynamicViscosity/profile->density);
        // u_x(y), zero normal y velocity, so the transport term vanishes.
        for(int i=0;i<LocalWater::Count;++i)
            w->velocity[i]={.001*std::sin(2*Pi*(i/12%12)/12),0,0};
        const auto old=w->velocity;
        const double energy=w->kineticEnergy();
        WaterFlow flow;
        auto f=molecularDiffusionFraction(t,salt,dx,Step);
        auto a=flow.advance(*w,Step,profile->kinematicViscosity);
        assert(f&&a.accepted&&a.substeps==1&&a.after<=1e-8);
        assert(std::abs(a.maxDiffusion-*f)<1e-15);
        const double factor=1-4*(*f)*std::pow(std::sin(Pi/12),2);
        for(int i=0;i<LocalWater::Count;++i)
            maximum=std::max(maximum,std::abs(w->velocity[i].x-old[i].x*factor));
        assert(w->kineticEnergy()<energy&&length(a.momentumResidual)<1e-14);
        const double loss=1-w->kineticEnergy()/energy;
        minimumLoss=std::min(minimumLoss,loss);maximumLoss=std::max(maximumLoss,loss);
        minimumNu=std::min(minimumNu,profile->kinematicViscosity);
        maximumNu=std::max(maximumNu,profile->kinematicViscosity);
        ++count;
        if(t==20&&salt==35)std::cout<<"20C_35gkg rho="<<profile->density<<" mu="<<profile->dynamicViscosity
            <<" nu="<<profile->kinematicViscosity<<" stencil_1mm="<<*f
            <<" stencil_2m="<<*molecularDiffusionFraction(t,salt,2,Step)<<"\n";
    }
    assert(maximum<1e-15&&minimumNu<maximumNu);
    std::cout<<"PASS profiled molecular diffusion cases="<<count<<" nu_min="<<minimumNu<<" nu_max="<<maximumNu
        <<" max_analytic_error_mps="<<maximum<<" energy_loss_fraction_min="<<minimumLoss
        <<" max="<<maximumLoss<<"\n";
}
