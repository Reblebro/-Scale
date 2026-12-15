#include "../src/leviathan-canonical-wet-domain.hpp"
#include "../src/leviathan-cut-face-geometry.hpp"
#include "../src/leviathan-face-coupling.hpp"
#include <cassert>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <optional>

using namespace scalevr;
using namespace leviathan;

static Vec cutMomentum(const LocalWater& water,const CutFaceGeometry& geometry){
    Vec momentum{};
    for(int i=0;i<LocalWater::Count;++i)
        for(int axis=0;axis<3;++axis)
            momentum[axis]+=geometry.dualMass[axis][i]*water.velocity[i][axis];
    return momentum;
}

static double cutEnergy(const LocalWater& water,const CutFaceGeometry& geometry){
    double energy=0.;
    for(int i=0;i<LocalWater::Count;++i)
        for(int axis=0;axis<3;++axis)
            energy+=.5*geometry.dualMass[axis][i]*water.velocity[i][axis]*water.velocity[i][axis];
    return energy;
}

static bool partialCell(const CutFaceGeometry& geometry,int cell,double cellVolume){
    const double volume=geometry.cellVolume[cell];
    return volume>1e-10&&volume<cellVolume-1e-10;
}

static bool sampleTouchesExcludedPartial(const FaceCoupling::Sample& sample,
        const CanonicalWetDomain::Mask& excluded,const CutFaceGeometry& geometry,double cellVolume){
    for(int axis=0;axis<3;++axis){
        for(int k=0;k<8;++k){
            if(sample.weight[axis][k]<=1e-12)continue;
            const int left=sample.id[axis][k];
            const int right=WaterFlow::neighbor(left,axis,1);
            if(left>=0&&left<LocalWater::Count&&excluded[left]&&partialCell(geometry,left,cellVolume))
                return true;
            if(right>=0&&right<LocalWater::Count&&excluded[right]&&partialCell(geometry,right,cellVolume))
                return true;
        }
    }
    return false;
}

static void setBody(RigidSwimBody& body,Vec position){
    body.body.position=position;
    body.body.velocity={.03,-.02,.01};
    body.angularMomentum={.01,.02,-.01};
}

int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    LabWorld world(true);
    world.base.fill(-4.);

    const WetFootprint wet{-3,3,-3,3,0.};
    LocalWater water(1.,{-4.,-4.5,-4.});
    const Vec offset{};
    const auto unchangedWorld=world.encode();

    const auto geometry=measureCutFaceGeometry(world,wet,water,offset);
    assert(geometry.valid&&geometry.matches(world,wet,water,offset));

    // This is the exact compatibility domain used by the current native
    // shared-water tick: wholly wet interior cells only. Partial cells remain
    // available to the reference cut-face geometry, but excluded at runtime.
    CanonicalWetDomain domain;
    const auto initialized=domain.initialize(world,wet,water,offset);
    assert(initialized.status==CanonicalWetDomain::Status::Accepted&&domain.ready());
    const auto& excluded=domain.excluded();

    const double h3=water.cellSize*water.cellSize*water.cellSize;
    unsigned partialCells=0,excludedPartialCells=0,admittedFullCells=0;
    for(int i=0;i<LocalWater::Count;++i){
        if(partialCell(geometry,i,h3)){
            ++partialCells;
            if(excluded[i])++excludedPartialCells;
        }else if(geometry.cellVolume[i]>=h3-1e-10&&!excluded[i]){
            ++admittedFullCells;
        }
    }
    assert(partialCells>0&&excludedPartialCells==partialCells&&admittedFullCells>0);

    std::optional<Vec> partialPoint,fullPoint;
    unsigned partialGeometrySamples=0,fullRuntimeSamples=0;
    for(double y=-4.25;y<.25;y+=.05){
        for(double z=-2.75;z<=2.75;z+=.25){
            for(double x=-2.75;x<=2.75;x+=.25){
                const Vec point{x,y,z};
                const auto unrestricted=FaceCoupling::sample(water,point,FaceMask{},geometry);
                if(!unrestricted)continue;
                if(!geometry.inverseMass(*unrestricted))continue;
                ++partialGeometrySamples;
                const auto runtime=FaceCoupling::sample(water,point,excluded,geometry);
                if(runtime){
                    ++fullRuntimeSamples;
                    if(!fullPoint)fullPoint=point;
                }else if(!partialPoint&&sampleTouchesExcludedPartial(*unrestricted,excluded,geometry,h3)){
                    partialPoint=point;
                }
            }
        }
    }
    assert(partialPoint&&fullPoint&&partialGeometrySamples>0&&fullRuntimeSamples>0);

    // Prove the cut geometry itself can support the partial stencil. The
    // unrestricted call is reference-only and operates on copies.
    RigidSwimBody referenceBody;
    setBody(referenceBody,*partialPoint);
    LocalWater referenceField=water;
    const auto reference=FaceCoupling::point(referenceBody,referenceField,{},Vec{1,0,0},
        .05,.1,FaceMask{},geometry);
    assert(reference.accepted);

    // The production CanonicalWetDomain mask must reject that same partial
    // stencil before either side of the impulse exchange is modified.
    RigidSwimBody blockedBody;
    setBody(blockedBody,*partialPoint);
    const auto bodyBefore=blockedBody;
    LocalWater blockedField=water;
    const auto fieldBefore=blockedField.velocity;
    const auto blocked=FaceCoupling::point(blockedBody,blockedField,{},Vec{1,0,0},
        .05,.1,excluded,geometry);
    assert(!blocked.accepted);
    assert(blockedBody.body.position==bodyBefore.body.position);
    assert(blockedBody.body.velocity==bodyBefore.body.velocity);
    assert(blockedBody.angularMomentum==bodyBefore.angularMomentum);
    assert(blockedField.velocity==fieldBefore);

    // A fully wet interior stencil remains admitted by the same runtime mask.
    RigidSwimBody fullBody;
    setBody(fullBody,*fullPoint);
    LocalWater fullField=water;
    const Vec momentumBefore=fullBody.body.momentum()+cutMomentum(fullField,geometry);
    const double energyBefore=fullBody.energy()+cutEnergy(fullField,geometry);
    const auto full=FaceCoupling::point(fullBody,fullField,{},Vec{1,0,0},
        .05,.1,excluded,geometry);
    assert(full.accepted&&full.work>0.&&full.energyResidual<1e-10);
    const Vec momentumAfter=fullBody.body.momentum()+cutMomentum(fullField,geometry);
    const double energyAfter=fullBody.energy()+cutEnergy(fullField,geometry);
    assert(length(momentumAfter-momentumBefore)<1e-10);
    assert(std::abs((energyAfter-energyBefore)-(full.work-full.dissipated))<1e-10);

    assert(geometry.matches(world,wet,water,offset));
    assert(world.encode()==unchangedWorld);

    // A relevant terrain-page edit invalidates the cached production domain.
    // The native tick must reject before publishing any staged water update.
    const auto actorPositionBeforeInvalidation=fullBody.body.position;
    const auto actorVelocityBeforeInvalidation=fullBody.body.velocity;
    const auto actorAngularMomentumBeforeInvalidation=fullBody.angularMomentum;
    const auto waterBeforeInvalidation=fullField.velocity;
    // First earn one edit unit outside the watched local pages, then raise
    // the local bed into the bottom cell so its full-wet mask becomes mixed.
    assert(world.edit({-18,-4,-18},-1,{}));
    assert(world.edit({-18,-4,-18},-1,{}));
    assert(world.edit({-18,-4,-18},-1,{}));
    assert(world.edit({0,-4,0},1,{10,0,10}));
    assert(world.edit({0,-4,0},1,{10,0,10}));
    assert(world.edit({0,-4,0},1,{10,0,10}));
    assert(!geometry.matches(world,wet,water,offset));
    const auto invalidated=domain.advance(world,fullField,.001,0.,192,192,1e-8);
    std::cout<<"LEDGER_STALE_CHECK status="<<static_cast<int>(invalidated.status)
        <<" watched_pages="<<domain.watchedPageCount()
        <<" cache_rebuilds="<<domain.cacheCounters().rebuilds<<std::endl;
    assert(invalidated.status==CanonicalWetDomain::Status::GeometryChanged);
    assert(fullBody.body.position==actorPositionBeforeInvalidation);
    assert(fullBody.body.velocity==actorVelocityBeforeInvalidation);
    assert(fullBody.angularMomentum==actorAngularMomentumBeforeInvalidation);
    assert(fullField.velocity==waterBeforeInvalidation);

    std::cout<<"LEDGER_CUT_FACE_GATE partial_cells="<<partialCells
        <<" admitted_full_cells="<<admittedFullCells
        <<" reference_partial_samples="<<partialGeometrySamples
        <<" runtime_full_samples="<<fullRuntimeSamples
        <<" partial_force_rejected=1 full_force_accepted=1"
        <<" momentum_residual="<<length(momentumAfter-momentumBefore)
        <<" energy_residual="<<(energyAfter-energyBefore-full.work+full.dissipated)
        <<" relevant_page_invalidation=1 stale_advance_rejected=1"
        <<" actor_unchanged=1 water_unchanged=1"<<std::endl;
    std::cout<<"PASS production mask keeps partial-cell forces gated until shared pressure/transport adoption"<<std::endl;
}
