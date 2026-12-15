#include "../src/leviathan-human-resistance.hpp"
#include "../src/leviathan-water-properties.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
// Cortesi, Gatta, Carmigniani & Zamparo (2024), Results, doi:
// 10.52082/jssm.2024.17. Five measured towing group means and SDs.
// These are TOTAL drag, not a pressure-only calibration.
struct Tow {double speed,mean,sd;};
constexpr std::array<Tow,5> tow{{{1.,30.1,7.3},{1.3,42.4,5.8},{1.6,60.,7.4},{1.9,85.9,10.},{2.2,121.9,11.1}}};
static double force(double v,bool directional){
    RigidSwimBody b;
    b.body.position={0,-4,0};b.body.velocity={0,0,v};
    b.orientation={std::sqrt(.5),0,0,std::sqrt(.5)};
    // Explicit reference environment assumption, not the study's measured
    // water temperature. Fresh water at 20 C; one fixed-property patch.
    auto water=makeNearSurfaceWater(1.5,{-9,-15,-9},20,0);
    assert(water);
    const auto profile=HumanResistanceProfile::from(HumanDimensions{},b.body);
    assert(profile);
    const Vec before=b.body.momentum()+water->momentum();
    const auto impulse=directional?applyHumanFormResistance(b,*water,*profile,1).impulse:
        dragImpulse(b.body,*water,Step);
    assert(length(before-b.body.momentum()-water->momentum())<1e-9);
    return length(impulse)/Step;
}
int main(){
    const auto properties=nearSurfaceWater(20,0);assert(properties);
    std::cout<<std::setprecision(12)<<"REFERENCE density_kg_m3="<<properties->density
             <<" mu_Pas="<<properties->dynamicViscosity<<" nu_m2s="<<properties->kinematicViscosity<<'\n';
    double oldSquared=0,newSquared=0;
    unsigned withinSD=0;
    for(auto t:tow){
        const double original=force(t.speed,false),directional=force(t.speed,true);
        oldSquared+=std::pow(original-t.mean,2);newSquared+=std::pow(directional-t.mean,2);
        if(std::abs(directional-t.mean)<=t.sd)++withinSD;
        std::cout<<"TOW v="<<t.speed<<" total_N="<<t.mean<<" SD_N="<<t.sd
                 <<" original_N="<<original<<" directional_N="<<directional<<'\n';
    }
    // Diagnostic regression, not a statistical or clinical validation:
    // no fitted parameter; compare unchanged #108 with five group means.
    assert(withinSD==5 && newSquared<oldSquared);
    // Separate protocol: Barbosa et al. (2018), 0.75 m-depth CFD,
    // doi:10.1080/02640414.2017.1321774. Reported total endpoint
    // forces and study-wide friction share 15.97--18.82%.
    // Apply the full range at each endpoint, NOT an invented exact share.
    for(auto t:std::array<Tow,2>{{{1.3,45.44,0},{2.5,144.06,0}}}){
        constexpr double frictionLo=.1597,frictionHi=.1882;
        const double pressureLo=t.mean*(1-frictionHi),pressureHi=t.mean*(1-frictionLo);
        const double existing=force(t.speed,true);
        std::cout<<"CFD v="<<t.speed<<" total_N="<<t.mean
                 <<" pressure_range_N="<<pressureLo<<","<<pressureHi
                 <<" current_form_N="<<existing
                 <<" naive_added_shear_min_N="<<existing+t.mean*frictionLo<<'\n';
        // Detect that the existing form-only candidate exceeds the
        // published pressure interval; not authority to activate it.
        assert(existing>pressureHi);
    }
    std::cout<<"TOW_SUMMARY old_RMSE_N="<<std::sqrt(oldSquared/tow.size())
             <<" directional_RMSE_N="<<std::sqrt(newSquared/tow.size())
             <<" within_one_group_SD="<<withinSD<<"/"<<tow.size()<<'\n';
    std::cout<<"PASS reference comparison; pressure-only calibration remains OPEN; no additive skin shear\n";
}
