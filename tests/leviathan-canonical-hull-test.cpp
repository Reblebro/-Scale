#include "../src/leviathan-living-water.hpp"
#include "../src/vr-wet-clearance.hpp"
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
    // A lower nearby terrain patch is safe: allow it only when every
    // physical contact point still lies on the supporting canonical bed.
    auto lowered=fixture(world);
    assert(world.edit({2,0,-4},-1,{10,100,10}));
    auto acceptedLower=lowered.advance(8333334ns,controls);
    assert(!acceptedLower.rejected&&acceptedLower.stepped==1);
    assert(lowered.last.terrainContact.maxBedDrop>.24&&
           lowered.last.terrainContact.verifiedContactPoints>=lowered.ledger.contactImpulses&&
           lowered.ledger.contactImpulses>0);
    assert(world.edit({2,0,-4},1,{10,100,10}));
    // Deliberately remove real support under the corner of the hull. An
    // upper supporting plane alone is insufficient: no virtual impulse.
    auto pit=fixture(world);
    assert(world.edit({1,0,-2},-1,{10,100,10}));
    const auto beforePit=pit;
    auto rejectedPit=pit.advance(8333334ns,controls);
    assert(rejectedPit.rejected&&rejectedPit.stepped==0&&pit.lastReject==LivingWaterReject::HullContact);
    same(pit,beforePit);
    assert(world.edit({1,0,-2},1,{10,100,10}));
    std::cout<<"SUPPORT drop_m="<<lowered.last.terrainContact.maxBedDrop
        <<" real_points="<<lowered.last.terrainContact.verifiedContactPoints<<std::endl;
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
    // Real seeded pool: choose a physically clear *initial* upright
    // hull position with W02's authorized-footprint placement contract.
    // This is a fixture-only initial condition, not live auto-relocation.
    // Other actors and the collocated fluid still use the legacy reference.
    auto seededRun=LivingWaterScene(WaterArea(seeded));
    const auto dims=seededRun.hull.halfExtent;
    const scalevr::WetFootprint wet{WaterArea::MinX,WaterArea::MaxX,
        WaterArea::MinZ,WaterArea::MaxZ,seededRun.area.surface};
    double best=-1.;
    Vec placement{};
    for(double z=wet.minZ;z<=wet.maxZ;z+=.25)for(double x=wet.minX;x<=wet.maxX;x+=.25){
        const auto band=scalevr::wetPlacementBand(seeded,wet,{x,0,z},{dims*(-1.),dims},.02);
        if(band.available&&band.maxY-band.minY>best){
            best=band.maxY-band.minY;placement={x,(band.minY+band.maxY)*.5,z};
        }
    }
    assert(best>0.);
    seededRun.hull.rigid.body.position=seededRun.area.local(placement);
    seededRun.terrainContact=LivingWaterTerrainContact{&seeded,{0,0,512,64}};
    const auto canonical=seeded.encode();
    const auto start=seededRun.hull.rigid.body.position;
    unsigned ticks=0;
    for(int frame=0;frame<30;++frame){
        const auto elapsed=std::chrono::nanoseconds((std::int64_t(frame+1)*1000000000+119)/120-
            (std::int64_t(frame)*1000000000+119)/120);
        const auto accepted=seededRun.advance(elapsed,[](std::uint64_t){
            LivingWaterInputs x;x.pilot.surge=.15;return x;
        });
        assert(!accepted.rejected&&accepted.stepped==1);
        assert(seededRun.last.terrainContact.status==CanonicalHullStatus::Accepted);
        auto pose=seededRun.hull.rigid;
        pose.body.position=seededRun.area.world(pose.body.position);
        assert(sweepTerrainBed(seeded,pose,dims,0).kind==FiniteSweepKind::Clear);
        ++ticks;
    }
    const auto distance=length(seededRun.hull.rigid.body.position-start);
    assert(ticks==30&&seededRun.ledger.committed==30&&distance>0.&&seededRun.ledger.pilotWork>0.);
    assert(seeded.encode()==canonical&&seeded.terrain.empty());
    std::cout<<"SEEDED hull ticks="<<ticks<<" placement_band_m="<<best<<" travel_m="<<distance
        <<" actuator_work_J="<<seededRun.ledger.pilotWork<<std::endl;
    // One analytic inclined canonical roof spanning every swept cell.
    // Its exact normal must create horizontal as well as vertical anchor
    // reaction; no flat-plane shortcut is permitted.
    scalevr::LabWorld slope(true);
    for(int z=0;z<scalevr::GridStride;++z)for(int x=0;x<scalevr::GridStride;++x)
        slope.base[z*scalevr::GridStride+x]=-2.+.08*(x-scalevr::TerrainRadius)+
            .04*(z-scalevr::TerrainRadius);
    WaterArea slopeArea(slope);LivingWaterScene slopeScene(slopeArea);
    const Vec half=slopeScene.hull.halfExtent;
    const double zc=-6.,xc=0.;
    double highest=-std::numeric_limits<double>::infinity();
    for(double z:{zc-half.z,zc+half.z})for(double x:{xc-half.x,xc+half.x}){
        auto y=slope.height({x,0,z});assert(y);highest=std::max(highest,*y);
    }
    slopeScene.hull.rigid.body.position=slopeArea.local({xc,highest+half.y+.001,zc});
    slopeScene.hull.rigid.body.velocity={.55,-1.,.2};
    slopeScene.terrainContact=LivingWaterTerrainContact{&slope,{.35,0.,512,64}};
    auto slopeTick=slopeScene.advance(8333334ns,controls);
    assert(!slopeTick.rejected&&slopeTick.stepped==1);
    assert(slopeScene.last.terrainContact.status==CanonicalHullStatus::Accepted);
    assert(slopeScene.ledger.contactImpulses>0&&slopeScene.ledger.contactEnergyChange<=0.);
    std::cout<<"SLOPE_REACTION x="<<slopeScene.ledger.anchorImpulse.x
        <<" y="<<slopeScene.ledger.anchorImpulse.y<<" z="<<slopeScene.ledger.anchorImpulse.z
        <<" verified="<<slopeScene.last.terrainContact.verifiedContactPoints
        <<" maxDrop="<<slopeScene.last.terrainContact.maxBedDrop<<std::endl;
    // Ledger is the reaction ON the anchored terrain, so its vertical
    // component points down. The body receives the opposite impulse.
    assert(slopeScene.ledger.anchorImpulse.y<0.&&
        std::hypot(slopeScene.ledger.anchorImpulse.x,slopeScene.ledger.anchorImpulse.z)>1.);
    assert(std::abs(slopeScene.ledger.anchorImpulse.x/(-slopeScene.ledger.anchorImpulse.y)-.08)<1e-6);
    assert(std::abs(slopeScene.ledger.anchorImpulse.z/(-slopeScene.ledger.anchorImpulse.y)-.04)<1e-6);
    assert(slopeScene.last.terrainContact.verifiedContactPoints>0&&
        slopeScene.last.terrainContact.certifiedCells>4);
    assert(slopeScene.ledger.peakHullPenetration<=slopeScene.last.hullContact.skin*.25);
    std::cout<<"SLOPE cells="<<slopeScene.last.terrainContact.certifiedCells
        <<" impulses="<<slopeScene.ledger.contactImpulses<<" anchor_Ns=("
        <<slopeScene.ledger.anchorImpulse.x<<","<<slopeScene.ledger.anchorImpulse.y<<","
        <<slopeScene.ledger.anchorImpulse.z<<")"<<std::endl;
    std::cout<<"PASS shared canonical multi-cell hull contact, actual edit rejection/retry, pressure rollback and seeded overlap refusal\n";
}
