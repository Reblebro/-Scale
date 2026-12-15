#include "../src/leviathan-quest-swim.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
struct DragCase {double wet{},impulse{},loss{};unsigned unresolved{};Vec residual{};};
static DragCase run(const LabWorld& world,const WaterArea& area,const LocalWater& initial,
                    const CanonicalWetDomain& domain,double y){
    LocalWater water=initial;RigidSwimBody body;
    body.body.position={-.05,y,-6.05};body.body.velocity={1,0,0};
    const auto p0=domain.account(water).momentum+body.body.momentum();
    const auto loads=applyTrackedSharedWaterLoads(body,water,area,{}, {},world,domain.excluded());
    assert(loads.accepted);
    const auto p1=domain.account(water).momentum+body.body.momentum();
    const Vec residual=p1-p0-loads.hydrostaticImpulse;
    assert(length(residual)<1e-9);
    for(int i=0;i<LocalWater::Count;++i)for(int a=0;a<3;++a)
        if(!MaskedTransport::freeFace(domain.excluded(),i,a))assert(water.velocity[i][a]==0.);
    return {loads.wetFraction,80.*(1.-body.body.velocity.x),loads.dissipated,
            loads.unsupportedBody,residual};
}
int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    LabWorld world(true);WaterArea area(world);
    TrackedSwimmer setup;assert(setup.enableSharedTerrainWater(world,area));
    assert(setup.sharedAdmittedCells==400);
    const auto dry=run(world,area,setup.water,setup.sharedDomain,.25);
    const auto partial=run(world,area,setup.water,setup.sharedDomain,-.30);
    const auto deep=run(world,area,setup.water,setup.sharedDomain,-.70);
    assert(dry.wet<1e-12&&dry.impulse<1e-10);
    assert(partial.wet>0.05&&deep.wet>partial.wet+0.05);
    assert(partial.impulse>0&&deep.impulse>partial.impulse);
    assert(partial.loss>0&&deep.loss>partial.loss);
    std::cout<<"MASKED_TORSO_DRAG dry_fraction="<<dry.wet<<" dry_impulse_Ns="<<dry.impulse
        <<" partial_fraction="<<partial.wet<<" partial_impulse_Ns="<<partial.impulse
        <<" deep_fraction="<<deep.wet<<" deep_impulse_Ns="<<deep.impulse
        <<" partial_unresolved="<<partial.unresolved<<" deep_unresolved="<<deep.unresolved
        <<"\\nPASS torso drag scales with canonical displaced section volume, uses only admitted face stencils and conserves body/field momentum\\n";
}
