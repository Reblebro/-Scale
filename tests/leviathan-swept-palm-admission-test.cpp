#include "../src/leviathan-swept-palm-admission.hpp"
#include "../src/leviathan-swim-terrain.hpp"
#include <iostream>
#include <iomanip>
using namespace leviathan;
using namespace scalevr;
static void need(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
int main(){try{
    LabWorld world(true);world.base.fill(-2.75);
    const WetFootprint wet{-3,3,-3,3,0};
    LocalWater water(.5,{-3,-3,-3});
    const auto mask=terrainWaterMask(world,wet,water,{});
    need(bool(mask)&&mask->fluid==400,"canonical closed wet mask");
    const Vec center{0,-1.1,0};
    const auto initial=water.velocity;
    const auto saved=world.encode();

    // A real measured tick path: the whole 5cm palm proxy remains submerged,
    // above the bed, inside the pool, and supported by all staggered fields.
    const auto good=admitSweptPalm(world,wet,water,*mask,
        center-Vec{.01,0,0},center+Vec{.01,0,0});
    need(good.accepted()&&good.samples==2&&good.distance>0&&good.maximumSegment<=.025,
         "clear swept palm must have continuous field support");

    // W06's endpoint terrain guard deliberately allows this palm because it
    // is above the bed and not in a block. W03 must still reject its masked
    // fluid stencil: the hand is geometrically submerged but touches the
    // unresolved surface layer.
    const SwimTerrainContact mechanical{world};
    const Vec nearSurface{0,-.25,0};
    need(mechanical.admitPalm(nearSurface),"endpoint mechanical admission control");
    const auto dryStencil=admitSweptPalm(world,wet,water,*mask,nearSurface,nearSurface);
    need(dryStencil.status==SweptPalmAdmission::Status::FaceSupport,
         "dry neighboring cells must reject unsupported staggered sample");

    const auto bed=admitSweptPalm(world,wet,water,*mask,{0,-2.72,0},{0,-2.72,0});
    need(bed.status==SweptPalmAdmission::Status::Geometry,"bed-overlapping palm");
    const auto surface=admitSweptPalm(world,wet,water,*mask,{0,-.02,0},{0,-.02,0});
    need(surface.status==SweptPalmAdmission::Status::Geometry,"surface-crossing palm");
    const auto outside=admitSweptPalm(world,wet,water,*mask,{3,-1.1,0},{3,-1.1,0});
    need(outside.status==SweptPalmAdmission::Status::Geometry,"outside pool palm");
    const auto tooFar=admitSweptPalm(world,wet,water,*mask,center,center+Vec{.1,0,0});
    need(tooFar.status==SweptPalmAdmission::Status::SpeedLimit,"over-cap measured sweep");
    auto shifted=water;shifted.origin.x+=.001;
    const auto stale=admitSweptPalm(world,wet,shifted,*mask,center,center);
    need(stale.status==SweptPalmAdmission::Status::FieldMismatch,"stale lattice identity");

    // A canonical authored block rejects the entire swept palm volume even
    // when the point-load center itself would otherwise have a field stencil.
    LabWorld built(true);built.base.fill(-2.75);
    built.blocks[(TerrainRadius)*GridSide+TerrainRadius]=1;
    const auto builtMask=terrainWaterMask(built,wet,water,{});
    need(bool(builtMask),"construction mask");
    const auto block=admitSweptPalm(built,wet,water,*builtMask,
        {.5,-2.3,.5},{.51,-2.3,.5});
    need(block.status==SweptPalmAdmission::Status::Geometry,"authored block intersects palm capsule");

    // Admission is read-only. The actual accepted W10/W07 point exchange
    // then uses exactly the same mask and conserves body + free-face momentum.
    auto exchanged=water;RigidSwimBody body;
    body.body.position=center;body.body.velocity={1,0,0};
    const Vec p0=MaskedTransport::account(exchanged,mask->solid,{}).momentum+body.body.momentum();
    const auto impulse=FaceCoupling::point(body,exchanged,{}, {-1,0,0},.01,0.,mask->solid);
    need(impulse.accepted&&impulse.dissipated>0,"accepted masked passive face impulse");
    const Vec p1=MaskedTransport::account(exchanged,mask->solid,{}).momentum+body.body.momentum();
    const double residual=length(p1-p0);
    need(residual<1e-8,"paired body/free-face momentum");
    need(water.velocity==initial&&world.encode()==saved,"admission mutated source state");

    std::cout<<std::setprecision(12)
        <<"PALM_STENCIL wet_cells="<<mask->fluid
        <<" good_samples="<<good.samples
        <<" good_path_m="<<good.distance
        <<" max_segment_m="<<good.maximumSegment
        <<" blocked_surface_samples="<<dryStencil.samples
        <<" paired_momentum_residual_Ns="<<residual<<"\n"
        <<"PASS measured swept palm, endpoint-vs-fluid distinction, terrain/block clearance, field identity, speed bound and read-only admission\n";
}catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}}
