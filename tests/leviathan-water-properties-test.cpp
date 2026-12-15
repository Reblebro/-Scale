#include "../src/leviathan-water-properties.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace leviathan;
int main(){
    // MIT property tables (Dec 2023), printed pages 2 and 21,
    // at atmospheric pressure. Density from newer library correlation;
    // allow 0.2% cross-correlation disagreement. Viscosity rounding 0.001 mPa s.
    const double temp[]={0,10,20,25,30,40};
    const double salt[]={0,10,35,50};
    const double mu[6][4]={{1.791,1.820,1.906,1.965},{1.306,1.330,1.397,1.443},
        {1.002,1.021,1.077,1.114},{.890,.908,.959,.993},
        {.797,.814,.861,.891},{.653,.667,.707,.734}};
    const double rho[6][4]={{999.9,1007.9,1028.0,1040.0},{999.5,1007.4,1027.0,1038.7},
        {998.,1005.7,1024.9,1036.5},{996.9,1004.5,1023.6,1035.},
        {995.6,1003.1,1022.,1033.4},{992.2,999.7,1018.3,1029.5}};
    double maxMu=0,maxRho=0;
    for(int i=0;i<6;++i)for(int j=0;j<4;++j){
        auto p=nearSurfaceWater(temp[i],salt[j]);assert(p);
        maxMu=std::max(maxMu,std::abs(p->dynamicViscosity*1000.-mu[i][j]));
        maxRho=std::max(maxRho,std::abs(p->density-rho[i][j])/rho[i][j]);
        assert(std::abs(p->dynamicViscosity*1000.-mu[i][j])<.0006);
        assert(std::abs(p->density-rho[i][j])/rho[i][j]<.002);
        assert(p->kinematicViscosity==p->dynamicViscosity/p->density);
    }
    assert(!nearSurfaceWater(-1,35)&&!nearSurfaceWater(41,35)&&!nearSurfaceWater(20,51));
    assert(!nearSurfaceWater(20,std::numeric_limits<double>::quiet_NaN()));
    auto fresh=makeNearSurfaceWater(2.,{-12,-24,-12},20,0);
    auto sea=makeNearSurfaceWater(2.,{-12,-24,-12},20,35);
    assert(fresh&&sea&&sea->density>fresh->density&&sea->cellMass>fresh->cellMass);
    RigidSwimBody a,b;a.body.velocity=b.body.velocity={2,0,0};
    ShearSurface s{{},{0,1,0},1.,1.,999.,.001}; // overridden by shared property
    const auto g=std::span<const ShearSurface>(&s,1);
    auto ra=applyProfiledSurfaceShear(a,*fresh,20,0,g);
    auto rb=applyProfiledSurfaceShear(b,*sea,20,35,g);
    assert(ra.accepted&&rb.accepted&&length(rb.bodyImpulse)>length(ra.bodyImpulse));
    const auto old=sea->velocity;const auto v=b.body.velocity;
    assert(!applyProfiledSurfaceShear(b,*sea,20,0,g).accepted&&sea->velocity==old&&b.body.velocity==v);
    auto f=molecularDiffusionFraction(20,35,2.,Step);
    assert(f&&*f>2e-9&&*f<3e-9);
    assert(!molecularDiffusionFraction(20,35,1e-9,Step));
    std::cout<<"PASS 24 published states; max viscosity absolute error "<<maxMu
        <<" mPa s; max density relative error "<<maxRho
        <<"; calibrated shear ratio "<<length(rb.bodyImpulse)/length(ra.bodyImpulse)
        <<"; molecular diffusion fraction "<<*f<<"\n";
}
