#include "../src/leviathan-native-section-stencil-audit.hpp"
#include "../src/leviathan-cut-face-geometry-w06-reference.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
static TrackedPalms swimPalms(){
    return {TrackedPalm{{-.35,0,0},{0,0,1},{-.35,0,0}},
            TrackedPalm{{.35,0,0},{0,0,1},{.35,0,0}}};
}
static unsigned cutUnsupportedSections(const RigidSwimBody& body,const LocalWater& water,
    const WaterArea& area,const scalevr::LabWorld& world,const CutFaceGeometry& cut,
    const FaceMask& mask,unsigned& wet,unsigned& supported,int* firstSection=nullptr,
    Vec* firstPoint=nullptr,bool* sampleAvailable=nullptr,unsigned* closedFaceNodes=nullptr,
    NativeFaceStencil* firstStencil=nullptr){
    wet=0;supported=0;unsigned unsupported=0;
    for(size_t k=0;k<HumanVolume.size();++k){
        const auto section=HumanVolume[k];
        const Vec p=body.body.position+scalevr::rotate(body.orientation,{0,section.y,0});
        if(!area.inside(p))continue;
        const double displaced=section.fraction*
            canonicalSectionWet(world,area.world(p),section.radius,area.surface);
        if(displaced<=1e-8)continue;
        ++wet;
        const auto stencil=inspectNativeFaceStencil(water,mask,p);
        const auto sample=sampleFaces(water,mask,p);
        const auto inverse=sample?cut.inverseMass(*sample):std::optional<Vec>{};
        if(sample&&inverse){++supported;continue;}
        ++unsupported;
        if(firstSection&&*firstSection<0){
            *firstSection=static_cast<int>(k);
            if(firstPoint)*firstPoint=p;
            if(sampleAvailable)*sampleAvailable=bool(sample);
            if(firstStencil)*firstStencil=stencil;
            if(closedFaceNodes&&sample){
                unsigned closed=0;
                for(int a=0;a<3;++a)for(int n=0;n<8;++n)
                    if(sample->weight[a][n]!=0.&&!cut.faceOpen(a,sample->id[a][n]))++closed;
                *closedFaceNodes=closed;
            }
        }
    }
    return unsupported;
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
    const WetFootprint footprint{area.MinX,area.MaxX,area.MinZ,area.MaxZ,area.surface};
    const auto cut=measureCutFaceGeometry(world,footprint,actual.water,{0,area.surface,0});
    assert(cut.valid&&cut.matches(world,footprint,actual.water,{0,area.surface,0}));
    const auto cutMask=cut.zeroVolumeCells();
    LocalWater shiftedWater(actual.water.cellSize,actual.water.origin+Vec{0,.3,0},actual.water.density);
    CanonicalWetDomain shiftedDomain;
    const auto shiftedAdmission=shiftedDomain.initialize(world,footprint,shiftedWater,{0,area.surface,0});
    assert(shiftedAdmission.status==CanonicalWetDomain::Status::Accepted);
    const auto shiftedCut=measureCutFaceGeometry(world,footprint,shiftedWater,{0,area.surface,0});
    assert(shiftedCut.valid&&shiftedCut.matches(world,footprint,shiftedWater,{0,area.surface,0}));
    const auto shiftedCutMask=shiftedCut.zeroVolumeCells();
    assert(support.wetSections==5&&support.supportedSections==5&&support.unsupportedSections==0);
    for(size_t i=0;i<2;++i)
        assert(FaceCoupling::sample(actual.water,start+hands[i]->offset,actual.sharedDomain.excluded()));
    unsigned ticks=0,firstUnsupportedTick=0,firstControlUnsupportedTick=0;
    unsigned cutUnsupportedSamples=0,cutFirstUnsupportedTick=0;
    int cutFirstMissingSection=-1;Vec cutFirstMissingPoint{};
    bool cutFirstSampleAvailable=false;unsigned cutFirstClosedFaces=0;
    NativeFaceStencil cutFirstStencil{};
    unsigned shiftedFullUnsupportedSamples=0,shiftedFullFirstUnsupportedTick=0;
    unsigned shiftedCutUnsupportedSamples=0,shiftedCutFirstUnsupportedTick=0;
    double supportedTravelAt60=0.,controlTravelAt60=0.;
    for(int i=0;i<120;++i){
        const auto unsupportedBefore=actual.sharedUnsupportedBodySamples;
        const auto controlUnsupportedBefore=control.sharedUnsupportedBodySamples;
        assert(actual.tick(area,hands,stroke,&world));
        assert(control.tick(area,hands,rest,&world));
        ++ticks;
        if(!firstUnsupportedTick&&actual.sharedUnsupportedBodySamples>unsupportedBefore)
            firstUnsupportedTick=ticks;
        if(!firstControlUnsupportedTick&&control.sharedUnsupportedBodySamples>controlUnsupportedBefore)
            firstControlUnsupportedTick=ticks;
        unsigned wetSections=0,supportedSections=0;
        int missingSection=-1;Vec missingPoint{};bool sampleAvailable=false;
        unsigned closedFaces=0;NativeFaceStencil missingStencil{};
        const unsigned cutMissing=cutUnsupportedSections(actual.swimmer.rigid,actual.water,area,world,
            cut,cutMask,wetSections,supportedSections,&missingSection,&missingPoint,
            &sampleAvailable,&closedFaces,&missingStencil);
        cutUnsupportedSamples+=cutMissing;
        if(!cutFirstUnsupportedTick&&cutMissing){
            cutFirstUnsupportedTick=ticks;cutFirstMissingSection=missingSection;
            cutFirstMissingPoint=missingPoint;cutFirstSampleAvailable=sampleAvailable;
            cutFirstClosedFaces=closedFaces;cutFirstStencil=missingStencil;
        }
        const auto shiftedFull=inspectNativeHumanSectionStencils(
            actual.swimmer.rigid,shiftedWater,area,world,shiftedDomain.excluded());
        shiftedFullUnsupportedSamples+=shiftedFull.unsupportedSections;
        if(!shiftedFullFirstUnsupportedTick&&shiftedFull.unsupportedSections)
            shiftedFullFirstUnsupportedTick=ticks;
        unsigned shiftedWet=0,shiftedSupported=0;
        const unsigned shiftedCutMissing=cutUnsupportedSections(actual.swimmer.rigid,shiftedWater,
            area,world,shiftedCut,shiftedCutMask,shiftedWet,shiftedSupported);
        shiftedCutUnsupportedSamples+=shiftedCutMissing;
        if(!shiftedCutFirstUnsupportedTick&&shiftedCutMissing)
            shiftedCutFirstUnsupportedTick=ticks;
        if(ticks==60){
            supportedTravelAt60=actual.swimmer.rigid.body.position.z-start.z;
            controlTravelAt60=control.swimmer.rigid.body.position.z-start.z;
            assert(actual.sharedUnsupportedBodySamples==0&&actual.sharedUnsupportedPalmSamples==0);
            assert(supportedTravelAt60>controlTravelAt60+1e-5);
        }
    }
    const Vec actualTravel=actual.swimmer.rigid.body.position-start;
    const Vec controlTravel=control.swimmer.rigid.body.position-start;
    double volumeWeight=0.,buoyancyCenter=0.;
    for(const auto section:HumanVolume){volumeWeight+=section.fraction;buoyancyCenter+=section.y*section.fraction;}
    buoyancyCenter/=volumeWeight;
    const double passiveRightingTorque=std::abs(buoyancyCenter)*actual.swimmer.rigid.body.mass*Gravity;
    assert(std::abs(buoyancyCenter-.0496)<1e-12);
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
        <<" control_first_unsupported_tick="<<firstControlUnsupportedTick
        <<" control_unsupported_samples="<<control.sharedUnsupportedBodySamples
        <<" cut_first_unsupported_tick="<<cutFirstUnsupportedTick
        <<" cut_unsupported_section_samples="<<cutUnsupportedSamples
        <<" cut_first_missing_section="<<cutFirstMissingSection
        <<" cut_first_missing_point="<<cutFirstMissingPoint.x<<","<<cutFirstMissingPoint.y<<","<<cutFirstMissingPoint.z
        <<" cut_first_sample_available="<<cutFirstSampleAvailable
        <<" cut_first_closed_faces="<<cutFirstClosedFaces
        <<" cut_first_axis_failures="<<int(cutFirstStencil.axis[0].failure)<<","<<int(cutFirstStencil.axis[1].failure)<<","<<int(cutFirstStencil.axis[2].failure)
        <<" shifted_admitted_cells="<<shiftedAdmission.admitted
        <<" shifted_full_first_unsupported_tick="<<shiftedFullFirstUnsupportedTick
        <<" shifted_full_unsupported_samples="<<shiftedFullUnsupportedSamples
        <<" shifted_cut_first_unsupported_tick="<<shiftedCutFirstUnsupportedTick
        <<" shifted_cut_unsupported_samples="<<shiftedCutUnsupportedSamples
        <<" actual_orientation="<<actual.swimmer.rigid.orientation.x<<","
        <<actual.swimmer.rigid.orientation.y<<","<<actual.swimmer.rigid.orientation.z
        <<","<<actual.swimmer.rigid.orientation.w
        <<" control_orientation="<<control.swimmer.rigid.orientation.x<<","
        <<control.swimmer.rigid.orientation.y<<","<<control.swimmer.rigid.orientation.z
        <<","<<control.swimmer.rigid.orientation.w
        <<" buoyancy_center_m="<<buoyancyCenter
        <<" passive_righting_torque_Nm="<<passiveRightingTorque
        <<" actual_z_m="<<actualTravel.z<<" control_z_m="<<controlTravel.z
        <<" supported_z_at60_m="<<supportedTravelAt60
        <<" control_z_at60_m="<<controlTravelAt60
        <<" work_J="<<actual.sharedTotalWork
        <<" dissipation_J="<<actual.sharedDissipation
        <<" momentum_residual_Ns="<<actual.sharedMomentumResidual
        <<" ledger_residual_Ns="<<actual.sharedLedgerResidual<<'\n';
    std::cout<<"PASS horizontal swimmer has a 60-tick supported propulsion window; drift witness records later section-support loss without hiding accepted partial ticks\n";
}
