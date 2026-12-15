#include "../src/leviathan-living-water.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
using namespace std::chrono_literals;
static LivingWaterInputs controls(std::uint64_t){
    LivingWaterInputs in;in.animal={.6,0};in.pilot.surge=.3;return in;
}
static LivingWaterScene fixture(const scalevr::LabWorld& world){
    WaterArea area(world);LivingWaterScene scene(area);
    scene.hull.rigid.body.position={0,-.699,-4};
    scene.hull.rigid.body.velocity={0,-1,0};
    scene.terrainContact=LivingWaterTerrainContact{&world,{0,0,512,64}};
    return scene;
}
static void same(const LivingWaterScene& a,const LivingWaterScene& b){
    for(const auto& pair:std::array<std::pair<const RigidSwimBody*,const RigidSwimBody*>,3>{{
        {&a.human.rigid,&b.human.rigid},{&a.animal.rigid,&b.animal.rigid},{&a.hull.rigid,&b.hull.rigid}}}){
        assert(pair.first->body.position==pair.second->body.position&&pair.first->body.velocity==pair.second->body.velocity);
        assert(pair.first->angularMomentum==pair.second->angularMomentum);
        const auto x=pair.first->orientation,y=pair.second->orientation;
        assert(x.x==y.x&&x.y==y.y&&x.z==y.z&&x.w==y.w);
    }
    assert(a.water.velocity==b.water.velocity&&a.flow.pressureImpulse==b.flow.pressureImpulse);
    assert(a.ledger.committed==b.ledger.committed&&a.ledger.anchorImpulse==b.ledger.anchorImpulse);
    assert(a.ledger.contactImpulses==b.ledger.contactImpulses&&a.ledger.pilotWork==b.ledger.pilotWork);
}
int main(){
    scalevr::LabWorld world(true);world.base.fill(-2.);
    const auto save=world.encode();
    auto scene=fixture(world),manual=scene;
    // Existing manually specified plane is an independent equivalence
    // witness. All actual scene force, pressure, and clock paths are shared.
    manual.terrainContact.reset();
    manual.hullContact=LivingWaterHullContact{{{0,-1,0},1.35},{0,0,512,64}};
    auto tick=scene.advance(8333334ns,controls);
    auto mt=manual.advance(8333334ns,controls);
    assert(!tick.rejected&&tick.stepped==1&&!mt.rejected&&mt.stepped==1);
    assert(scene.last.terrainContact.status==CanonicalHullStatus::Accepted);
    assert(scene.last.terrainContact.certifiedCells>4&&scene.ledger.contactImpulses>0);
    assert(scene.ledger.peakHullPenetration<=scene.last.hullContact.skin*.25);
    assert(length(scene.ledger.anchorImpulse-manual.ledger.anchorImpulse)<1e-7);
    assert(length(scene.hull.rigid.body.position-manual.hull.rigid.body.position)<1e-9);
    assert(length(scene.hull.rigid.body.velocity-manual.hull.rigid.body.velocity)<1e-8);
    assert(world.encode()==save&&world.terrain.empty());
    std::cout<<"CONTACT cells="<<scene.last.terrainContact.certifiedCells<<" impulses="<<scene.ledger.contactImpulses
        <<" plane_error_m="<<scene.last.terrainContact.planeError<<" penetration_m="<<scene.ledger.peakHullPenetration<<std::endl;
    // A real terrain edit in the conservative path envelope, outside the
    // immediate support face, must invalidate the coplanar proof.
    auto changed=fixture(world);
    world.resources=4;assert(world.edit({2,0,-4},1,{10,100,10}));
    const auto old=changed;
    auto failure=changed.advance(8333334ns,controls);
    assert(failure.rejected&&failure.stepped==0&&changed.clock.ticks()==0);
    assert(changed.lastReject==LivingWaterReject::HullContact);same(changed,old);
    assert(world.edit({2,0,-4},-1,{10,100,10}));
    auto retry=changed.advance(8333334ns,controls);
    assert(!retry.rejected&&retry.stepped==1&&changed.ledger.contactImpulses>0);
    // Pressure failure after valid canonical collision rejects the whole
    // transaction, including the mechanically staged anchor reaction.
    auto pressure=fixture(world);
    for(int z=0;z<LocalWater::Side;++z)for(int y=0;y<LocalWater::Side;++y)for(int x=0;x<LocalWater::Side;++x)
        pressure.water.velocity[LocalWater::index(x,y,z)]={std::sin(2*Pi*x/12)+.4*std::sin(6*Pi*x/12),0,0};
    const auto prior=pressure;
    auto fail=pressure.advance(8333334ns,controls,1);
    assert(fail.rejected&&fail.stepped==0&&pressure.lastReject==LivingWaterReject::Field);same(pressure,prior);
    // Real seeded default overlap stays rejected; no teleport or terrain
    // flattening of the production world. Synthetic flat fixture above is
    // deliberately only a supported mechanical integration reference.
    scalevr::LabWorld seeded(true);LivingWaterScene actual{WaterArea(seeded)};
    actual.terrainContact=LivingWaterTerrainContact{&seeded,{}};
    const auto initial=actual;
    auto rejected=actual.advance(8333334ns,controls);
    assert(rejected.rejected&&rejected.stepped==0&&actual.lastReject==LivingWaterReject::HullContact);same(actual,initial);
    std::cout<<"PASS shared canonical multi-cell hull contact, actual edit rejection/retry, pressure rollback and seeded overlap refusal\n";
}
