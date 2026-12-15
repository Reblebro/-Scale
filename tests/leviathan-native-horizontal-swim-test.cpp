#include "../src/leviathan-native-section-stencil-audit.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
static TrackedPalms swimPalms(){
    return {TrackedPalm{{-.35,0,0},{0,0,1},{-.35,0,0}},
            TrackedPalm{{.35,0,0},{0,0,1},{.35,0,0}}};
}
static Orientation horizontalOrientation(){
    const double q=std::sqrt(.5);
    return {q,0,0,q}; // body Y axis -> water-local +Z
}
int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    LabWorld world(true);WaterArea area(world);
    TrackedSwimmer actual,control;
    assert(actual.enableSharedTerrainWater(world,area));
    assert(control.enableSharedTerrainWater(world,area));
    const Vec start{0.,-.6,-6.};
    const auto orientation=horizontalOrientation();
    actual.swimmer.rigid.body.position=start;
    control.swimmer.rigid.body.position=start;
    actual.swimmer.rigid.orientation=orientation;
    control.swimmer.rigid.orientation=orientation;
    const auto hands=swimPalms();
    const std::array<Vec,2> stroke{Vec{0,0,-2.},Vec{0,0,-2.}};
    const std::array<Vec,2> rest{};
    const auto support=inspectNativeHumanSectionStencils(
        actual.swimmer.rigid,actual.water,area,world,actual.sharedDomain.excluded());
    assert(support.wetSections==5&&support.supportedSections==5&&support.unsupportedSections==0);
    for(size_t i=0;i<2;++i)
        assert(FaceCoupling::sample(actual.water,start+hands[i]->offset,actual.sharedDomain.excluded()));
    unsigned ticks=0,firstUnsupportedTick=0;
    double supportedTravelAt60=0.,controlTravelAt60=0.;
    for(int i=0;i<120;++i){
        const auto unsupportedBefore=actual.sharedUnsupportedBodySamples;
        assert(actual.tick(area,hands,stroke,&world));
        assert(control.tick(area,hands,rest,&world));
        ++ticks;
        if(!firstUnsupportedTick&&actual.sharedUnsupportedBodySamples>unsupportedBefore)
            firstUnsupportedTick=ticks;
        if(ticks==60){
            supportedTravelAt60=actual.swimmer.rigid.body.position.z-start.z;
            controlTravelAt60=control.swimmer.rigid.body.position.z-start.z;
            assert(actual.sharedUnsupportedBodySamples==0&&actual.sharedUnsupportedPalmSamples==0);
            assert(supportedTravelAt60>controlTravelAt60+1e-5);
        }
    }
    const Vec actualTravel=actual.swimmer.rigid.body.position-start;
    const Vec controlTravel=control.swimmer.rigid.body.position-start;
    assert(ticks==120&&actual.sharedDomainTicks==120&&control.sharedDomainTicks==120);
    assert(firstUnsupportedTick>60&&actual.sharedUnsupportedBodySamples>0);
    assert(actual.sharedUnsupportedPalmSamples==0);
    assert(actual.sharedTotalWork>0&&actual.sharedDissipation>0);
    assert(actual.sharedMomentumResidual<1e-8&&actual.sharedLedgerResidual<1e-8);
    assert(actualTravel.z>controlTravel.z+1e-5);
    assert(actualTravel.z>0.);
    std::cout<<"HORIZONTAL_DRIFT first_unsupported_tick="<<firstUnsupportedTick
        <<" body_unsupported_samples="<<actual.sharedUnsupportedBodySamples
        <<" palm_unsupported_samples="<<actual.sharedUnsupportedPalmSamples
        <<" actual_orientation="<<actual.swimmer.rigid.orientation.x<<","
        <<actual.swimmer.rigid.orientation.y<<","<<actual.swimmer.rigid.orientation.z
        <<","<<actual.swimmer.rigid.orientation.w
        <<" control_orientation="<<control.swimmer.rigid.orientation.x<<","
        <<control.swimmer.rigid.orientation.y<<","<<control.swimmer.rigid.orientation.z
        <<","<<control.swimmer.rigid.orientation.w
        <<" actual_z_m="<<actualTravel.z<<" control_z_m="<<controlTravel.z
        <<" supported_z_at60_m="<<supportedTravelAt60
        <<" control_z_at60_m="<<controlTravelAt60
        <<" work_J="<<actual.sharedTotalWork
        <<" dissipation_J="<<actual.sharedDissipation
        <<" momentum_residual_Ns="<<actual.sharedMomentumResidual
        <<" ledger_residual_Ns="<<actual.sharedLedgerResidual<<'\n';
    std::cout<<"PASS horizontal swimmer has a 60-tick supported propulsion window; drift witness records later section-support loss without hiding accepted partial ticks\n";
    std::cout<<"HORIZONTAL_HUMAN wet_sections="<<support.wetSections
        <<" supported_sections="<<support.supportedSections
        <<" ticks="<<ticks
        <<" body_z_travel_m="<<actualTravel.z
        <<" zero_stroke_control_z_m="<<controlTravel.z
        <<" work_J="<<actual.sharedTotalWork
        <<" dissipation_J="<<actual.sharedDissipation
        <<" unsupported_body="<<actual.sharedUnsupportedBodySamples
        <<" unsupported_palms="<<actual.sharedUnsupportedPalmSamples
        <<" momentum_residual_Ns="<<actual.sharedMomentumResidual
        <<" ledger_residual_Ns="<<actual.sharedLedgerResidual<<'\n';
    std::cout<<"PASS horizontal fully submerged tracked swimmer; all five wet body sections and both palms remain face-supported through 120 native ticks\n";
}
