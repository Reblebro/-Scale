#include "../src/leviathan-debris-masked-water.hpp"
#include "../src/leviathan-swim-terrain.hpp"
#include <iostream>
#include <iomanip>

using namespace scalevr;
using namespace leviathan;
using namespace leviathan::structure;

static void require(bool ok,const char* why){
    if(!ok)throw std::runtime_error(why);
}
static void near(double actual,double expected,double tolerance,const char* why){
    require(std::isfinite(actual)&&std::abs(actual-expected)<=tolerance,why);
}
static Fragment makeFragment(int material){
    World world([](Cell){return Air;});
    require(world.apply({0,{0,10,0},material,{},true})==FullVolume,
            "author one full-volume source cell");
    std::vector<Fragment> fragments;
    require(detachOne(world,{{-1,9,-1},{2,12,2}},{},
                      [](Cell){return true;},fragments),
            "detach actual source material");
    require(fragments.size()==1&&world.sample(0,{0,10,0}).amount==0,
            "source ownership transferred exactly once");
    return fragments.front();
}
static Vec maskedMomentum(const LocalWater& water,const CanonicalWetDomain::Mask& solid){
    Vec result{};
    for(int i=0;i<LocalWater::Count;++i)
        for(int axis=0;axis<3;++axis)
            if(MaskedTransport::freeFace(solid,i,axis))
                result[axis]+=water.velocity[i][axis]*water.cellMass;
    return result;
}
static double maskedEnergy(const LocalWater& water,const CanonicalWetDomain::Mask& solid){
    double result=0.;
    for(int i=0;i<LocalWater::Count;++i)
        for(int axis=0;axis<3;++axis)
            if(MaskedTransport::freeFace(solid,i,axis)){
                const double v=water.velocity[i][axis];
                result+=.5*water.cellMass*v*v;
            }
    return result;
}
int main(){
    LabWorld world(true);
    world.base.fill(-2.);
    const WetFootprint wet{-3,3,-3,3,0.};

    // The COM is centered in a fully admitted water cell, while the rotated
    // one-metre fragment crosses the horizontal free surface.
    LocalWater water(.2,{-1.7,-2.01,-2.2});
    CanonicalWetDomain domain;
    const auto initialized=domain.initialize(world,wet,water);
    require(initialized.status==CanonicalWetDomain::Status::Accepted,
            "initialize one canonical terrain-water domain");
    const auto& solid=domain.excluded();

    Fragment fragment=makeFragment(Stone);
    fragment.rigid.body.position={0.,-.31,-.5};
    fragment.rigid.orientation={std::sin(Pi/8.)/std::sqrt(14.),
        2.*std::sin(Pi/8.)/std::sqrt(14.),
        3.*std::sin(Pi/8.)/std::sqrt(14.),std::cos(Pi/8.)};
    const auto support=FaceCoupling::sample(water,fragment.rigid.body.position,solid);
    require(support.has_value(),"partial-wet fragment COM has a complete admitted face stencil");

    unsigned freeFaces=0;
    for(int i=0;i<LocalWater::Count;++i)
        for(int axis=0;axis<3;++axis)
            if(MaskedTransport::freeFace(solid,i,axis)){
                ++freeFaces;
                water.velocity[i][axis]=(axis==0?.1:0.);
            }
    require(freeFaces>0,"canonical domain has admitted fluid faces");
    const auto flowing=FaceCoupling::sample(water,fragment.rigid.body.position,solid);
    require(flowing&&flowing->velocity.x>.09,"COM samples the shared passive current");

    const Vec bodyPosition=fragment.rigid.body.position;
    const Orientation bodyOrientation=fragment.rigid.orientation;
    const Vec momentumBefore=fragment.rigid.body.momentum()+maskedMomentum(water,solid);
    const Vec angularMomentumBefore=fragment.rigid.angularMomentum;
    const double energyBefore=fragment.rigid.energy()+maskedEnergy(water,solid);

    const auto report=applyMaskedDebrisWaterLoads(fragment,water,domain,world,wet);
    require(report.accepted,"partial-wet terrain-masked debris load accepted");
    require(report.wetVolume>0.&&report.wetVolume<.9,"fragment is genuinely partially immersed");
    require(report.projectedArea>0.&&report.wettedSolidArea>0.&&report.waterplaneArea>0.,
            "exact clipped wet geometry reports projection, solid area and free-surface cap");
    require(report.dragImpulse.x>0.,"passive current accelerates the fragment downstream");
    require(length(report.hydro.angularImpulse)>1e-8,
            "tilted partial-wet fragment receives a nonzero hydrostatic torque impulse");
    near(length(fragment.rigid.angularMomentum-angularMomentumBefore-report.hydro.angularImpulse),
         0.,1e-10,"body angular momentum changes by the measured external hydrostatic torque");
    require(report.passiveKineticChange<=1e-10,"passive exchange does not create kinetic energy");
    require(fragment.rigid.body.position==bodyPosition&&
            fragment.rigid.orientation.x==bodyOrientation.x&&
            fragment.rigid.orientation.y==bodyOrientation.y&&
            fragment.rigid.orientation.z==bodyOrientation.z&&
            fragment.rigid.orientation.w==bodyOrientation.w,
            "force-only adapter never advances pose");

    const Vec momentumAfter=fragment.rigid.body.momentum()+maskedMomentum(water,solid);
    near(length(momentumAfter-momentumBefore-report.hydro.impulse),0.,1e-8,
         "body plus shared-field momentum closes after external hydrostatics");
    const double energyAfter=fragment.rigid.energy()+maskedEnergy(water,solid);
    near(energyAfter-energyBefore-report.hydroKickWork-report.passiveKineticChange,0.,1e-8,
         "shared-field passive energy and external hydrostatic work close");

    // The outer owner, not this force adapter, advances the shared domain.
    // A successful pressure/transport acceptance is required before publish.
    auto acceptedField=water;
    const auto acceptedTick=domain.advance(world,acceptedField,Step,0.,192,192,1e-8);
    require(acceptedTick.status==CanonicalWetDomain::Status::Accepted&&
            acceptedTick.advancedSeconds==Step,
            "same canonical field accepts the staged debris exchange");

    // Translating the local water frame must not change world-space terrain
    // clearance, immersion, or the paired exchange.
    const Vec translatedOffset{0.,5.,0.};
    LocalWater translatedWater(.2,{-1.7,-7.01,-2.2});
    CanonicalWetDomain translatedDomain;
    const auto translatedInit=translatedDomain.initialize(world,wet,translatedWater,translatedOffset);
    require(translatedInit.status==CanonicalWetDomain::Status::Accepted,
            "initialize translated local water frame");
    Fragment translated=makeFragment(Stone);
    translated.rigid.body.position={0.,-5.31,-.5};
    translated.rigid.orientation=bodyOrientation;
    const auto& translatedMask=translatedDomain.excluded();
    for(int i=0;i<LocalWater::Count;++i)
        for(int axis=0;axis<3;++axis)
            if(MaskedTransport::freeFace(translatedMask,i,axis))
                translatedWater.velocity[i][axis]=(axis==0?.1:0.);
    const auto translatedReport=applyMaskedDebrisWaterLoads(
        translated,translatedWater,translatedDomain,world,wet,translatedOffset);
    require(translatedReport.accepted,"translated water frame accepts the same debris load");
    near(translatedReport.wetVolume,report.wetVolume,1e-12,
         "partial-wet volume is invariant under local-to-world translation");
    near(length(translatedReport.dragImpulse-report.dragImpulse),0.,1e-12,
         "paired drag impulse is invariant under local-to-world translation");

    // A rotated fragment's full world-space AABB, not its unrotated
    // half-metre vertical extent, controls terrain clearance.
    Fragment rotatedBed=makeFragment(Stone);
    rotatedBed.rigid.body.position={0.,-1.4,-.5};
    rotatedBed.rigid.orientation=bodyOrientation;
    const auto rotatedLocalBounds=fragmentBounds(rotatedBed);
    require(rotatedLocalBounds.has_value(),"compute rotated fragment bounds");
    const Box rotatedWorldBounds{rotatedLocalBounds->lo,rotatedLocalBounds->hi};
    const auto rotatedClearance=wetClearance(world,wet,rotatedWorldBounds);
    Fragment alignedBed=rotatedBed;
    alignedBed.rigid.orientation={0.,0.,0.,1.};
    const auto alignedLocalBounds=fragmentBounds(alignedBed);
    require(alignedLocalBounds.has_value(),"compute unrotated control bounds");
    const auto alignedClearance=wetClearance(
        world,wet,Box{alignedLocalBounds->lo,alignedLocalBounds->hi});
    require(rotatedClearance.valid&&!rotatedClearance.aboveBed&&
            alignedClearance.valid&&alignedClearance.aboveBed,
            "45-degree tilt crosses the bed while the unrotated control clears it");
    auto rotatedWater=water;
    const auto rotatedWaterBefore=rotatedWater.velocity;
    const auto rotatedPositionBefore=rotatedBed.rigid.body.position;
    const auto rotatedReject=applyMaskedDebrisWaterLoads(
        rotatedBed,rotatedWater,domain,world,wet);
    require(!rotatedReject.accepted&&rotatedWater.velocity==rotatedWaterBefore&&
            rotatedBed.rigid.body.position==rotatedPositionBefore,
            "rotated bed intersection rejects the complete debris stage without mutation");

    // A partially supported COM stencil is not admitted by the conservative
    // full-cell mask, even though the body itself is allowed to cross the
    // free surface. Search the actual canonical mask rather than hard-coding
    // a particular interpolation cell.
    Fragment unsupported=fragment;
    bool foundUnsupported=false;
    for(int step=-30;step<=30&&!foundUnsupported;++step){
        unsupported.rigid.body.position.y=double(step)*.01;
        const auto candidateBounds=fragmentBounds(unsupported);
        if(!candidateBounds)continue;
        const auto candidateClearance=wetClearance(
            world,wet,Box{candidateBounds->lo,candidateBounds->hi});
        if(!candidateClearance.valid||!candidateClearance.insideFootprint||
           !candidateClearance.aboveBed||!candidateClearance.clearConstruction)continue;
        if(FaceCoupling::sample(water,unsupported.rigid.body.position,solid))continue;
        foundUnsupported=true;
    }
    require(foundUnsupported,"find a clear partial-wet fragment with a rejected full-cell COM stencil");
    auto unsupportedWater=water;
    const auto unsupportedFieldBefore=unsupportedWater.velocity;
    const auto unsupportedPositionBefore=unsupported.rigid.body.position;
    const auto unsupportedVelocityBefore=unsupported.rigid.body.velocity;
    const auto unsupportedAngularBefore=unsupported.rigid.angularMomentum;
    const auto unsupportedReject=applyMaskedDebrisWaterLoads(
        unsupported,unsupportedWater,domain,world,wet);
    require(!unsupportedReject.accepted&&unsupportedWater.velocity==unsupportedFieldBefore&&
            unsupported.rigid.body.position==unsupportedPositionBefore&&
            unsupported.rigid.body.velocity==unsupportedVelocityBefore&&
            unsupported.rigid.angularMomentum==unsupportedAngularBefore,
            "unsupported partial-cell stencil rejects without mutating body or water");

    // Bed penetration is conservatively refused without changing either input.
    auto buried=fragment;
    buried.rigid.body.position.y=-1.8;
    auto buriedWater=water;
    const auto buriedBefore=buriedWater.velocity;
    const auto buriedPosition=buried.rigid.body.position;
    const auto rejectedBed=applyMaskedDebrisWaterLoads(buried,buriedWater,domain,world,wet);
    require(!rejectedBed.accepted&&buriedWater.velocity==buriedBefore&&
            buried.rigid.body.position==buriedPosition,
            "terrain-intersecting debris rejects without mutation");

    // Dry fragments are not given fictitious hydrostatic or drag loads.
    auto dry=fragment;
    dry.rigid.body.position.y=1.;
    auto dryWater=water;
    const auto dryBefore=dryWater.velocity;
    const auto dryPosition=dry.rigid.body.position;
    const auto rejectedDry=applyMaskedDebrisWaterLoads(dry,dryWater,domain,world,wet);
    require(!rejectedDry.accepted&&dryWater.velocity==dryBefore&&
            dry.rigid.body.position==dryPosition,
            "dry debris rejects without mutation");

    // A later terrain-generation change rejects the outer transaction. The
    // staged copies are discarded; the previously accepted state is untouched.
    auto stagedFragment=fragment;
    auto stagedWater=water;
    require(applyMaskedDebrisWaterLoads(stagedFragment,stagedWater,domain,world,wet).accepted,
            "stage debris before terrain invalidation");
    const auto acceptedFragment=fragment;
    const auto acceptedWater=water;
    const auto beforeMask=terrainWaterMask(world,wet,water,Vec{});
    require(beforeMask.has_value(),"capture the accepted terrain-water mask");
    bool editFound=false;
    for(int z=-3;z<=3&&!editFound;++z)
        for(int x=-3;x<=3&&!editFound;++x){
            if(std::hypot(double(x)-fragment.rigid.body.position.x,
                          double(z)-fragment.rigid.body.position.z)<1.5)continue;
            LabWorld probe=world;
            probe.resources=100;
            bool applied=true;
            for(int i=0;i<4;++i)
                applied=probe.edit({double(x),0.,double(z)},1,{18,0,18})&&applied;
            if(!applied)continue;
            const auto changed=terrainWaterMask(probe,wet,water,Vec{});
            if(!changed || terrainMaskUnchanged(*beforeMask,*changed))continue;
            world=std::move(probe);
            editFound=true;
        }
    require(editFound,"find a terrain edit that changes this water footprint");
    const auto staleTick=domain.advance(world,stagedWater,Step,0.,192,192,1e-8);
    require(staleTick.status==CanonicalWetDomain::Status::GeometryChanged,
            "stale terrain geometry rejects the outer water transaction");
    require(fragment.rigid.body.position==acceptedFragment.rigid.body.position&&
            fragment.rigid.body.velocity==acceptedFragment.rigid.body.velocity&&
            water.velocity==acceptedWater.velocity,
            "rejected outer transaction never publishes staged debris or water");

    std::cout<<std::setprecision(12)
        <<"PASS terrain-masked partial-wet debris force stage\n"
        <<"wet_volume_m3="<<report.wetVolume
        <<" projected_area_m2="<<report.projectedArea
        <<" wetted_solid_area_m2="<<report.wettedSolidArea
        <<" waterplane_area_m2="<<report.waterplaneArea
        <<" drag_impulse_Ns=("<<report.dragImpulse.x<<","<<report.dragImpulse.y<<","<<report.dragImpulse.z<<")"
        <<" passive_delta_J="<<report.passiveKineticChange
        <<" hydro_work_J="<<report.hydroKickWork
        <<" hydro_torque_impulse_Nms=("<<report.hydro.angularImpulse.x<<","<<report.hydro.angularImpulse.y<<","<<report.hydro.angularImpulse.z<<")"
        <<" energy_residual_J="<<report.energyResidual
        <<" rotated_bed_clearance_m="<<rotatedClearance.bedClearance
        <<" aligned_bed_clearance_m="<<alignedClearance.bedClearance
        <<" unsupported_stencil_com_y_m="<<unsupported.rigid.body.position.y
        <<" admitted_faces="<<freeFaces<<"\n";
}
