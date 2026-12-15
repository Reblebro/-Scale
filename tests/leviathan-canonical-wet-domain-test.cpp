#include "../src/leviathan-canonical-wet-domain.hpp"
#include "../src/leviathan-face-tail-loads.hpp"
#include "../src/leviathan-living-water.hpp"
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>
using namespace leviathan;
using namespace scalevr;
using D=CanonicalWetDomain;
struct Scene {
    LabWorld world{true};
    WetFootprint footprint{-3,3,-3,3,0};
    LocalWater water{.5,{-3,-3,-3}};
    D domain;
    DynamicTail fish{ReefFish,{0,-1.1,0}};
    RigidSwimBody receiver;
    OceanClock clock;
    double peak{},work{},maxDiv{},maxP{},wallLoss{},wallMomentum{},ms{};
    Scene(){
        world.base.fill(-2.75);
        receiver.body.position={0,-1.1,1.25};receiver.body.mass=10.;
        const auto g=domain.initialize(world,footprint,water);
        assert(g.status==D::Status::Accepted&&g.wet==720&&g.admitted==400&&g.shellWet==220&&g.interiorWetExcluded==100);
        assert(g.freeFaces[0]==360&&g.freeFaces[1]==300&&g.freeFaces[2]==360);
    }
    Vec p()const{return domain.account(water).momentum+fish.momentum()+receiver.body.momentum();}
    bool step(double effort,int pressureLimit=192){
        auto w=water;auto f=fish;auto b=receiver;
        const auto p0=p();
        const double beforeVertical=fish.momentum().y;
        const auto a=f.stepWithLoads(w,{effort,0},FaceTailLoads{domain.excluded()});
        if(!a.accepted){std::cerr<<"actor reject tick="<<clock.ticks()<<"\n";return false;}
        const auto s=FaceCoupling::sample(w,b.body.position,domain.excluded());
        if(!s)return false;
        const Vec relative=b.body.velocity-s->velocity;
        const double speed=length(relative);
        if(speed>1e-14){
            const auto r=FaceCoupling::point(b,w,{},relative*(-1./speed),.5*w.density*.15*speed*speed*Step,0.,domain.excluded());
            if(!r.accepted)return false;
        }
        if(!b.advance(Step))return false;
        // Body extent/contact remains a distinct prerequisite. This
        // fixture stays wholly wet, away from the bed and side walls.
        for(Vec pos:{f.torso.body.position,f.tail.body.position,b.body.position})
            if(!FaceCoupling::sample(w,pos,domain.excluded()))return false;
        const auto begin=std::chrono::steady_clock::now();
        const auto r=domain.advance(world,w,Step,.000001,pressureLimit);
        if(r.status!=D::Status::Accepted){
            std::cerr<<"field reject tick="<<clock.ticks()<<" status="<<int(r.status)<<" before="<<r.before.after<<" after="<<r.after.after<<"\n";return false;
        }
        const auto d=domain.account(w).momentum+f.momentum()+b.body.momentum()-p0-r.wallImpulse;
        // Hydrostatics is an external vertical force in the existing
        // animal implementation, not part of the horizontal exchange.
        (void)beforeVertical;
        const double error=std::hypot(d.x,d.z);
        assert(error<1e-7);
        maxP=std::max(maxP,error);maxDiv=std::max(maxDiv,r.after.after);
        work+=a.motorWork+a.thrustWork;wallLoss+=r.pressureLoss;
        wallMomentum+=length(r.wallImpulse);peak=std::max(peak,length(b.body.velocity));
        ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        water=w;fish=f;receiver=b;return true;
    }
};
static Scene run(double effort,int hz){
    Scene s;
    const auto saved=s.world.encode();
    for(int i=0;i<hz;++i){
        const auto n=std::int64_t(i+1)*1000000000/hz-std::int64_t(i)*1000000000/hz;
        const auto r=s.clock.advance(std::chrono::nanoseconds(n),[&](std::uint64_t,double){
            return s.step(effort)?OceanClock::TickDecision::Commit:OceanClock::TickDecision::Reject;
        });
        assert(!r.rejected&&r.discarded==0);
    }
    assert(s.clock.ticks()==120&&s.world.encode()==saved);return s;
}
int main(){
    std::cout<<std::setprecision(12)<<std::unitbuf;
    // The real seeded runtime grid is NOT a valid resolved wet domain.
    LabWorld seeded(true);WaterArea area(seeded);LivingWaterScene existing(area);
    D invalid;
    const auto original=seeded.encode();
    const auto coarse=invalid.initialize(seeded,{WaterArea::MinX,WaterArea::MaxX,WaterArea::MinZ,WaterArea::MaxZ,area.surface},
        existing.water,{0,area.surface,0});
    assert(coarse.status==D::Status::NoWetSupport&&!invalid.ready()&&coarse.wet==0);
    assert(seeded.encode()==original);
    // Canonical flat basin: closed wet-cell pressure with no periodic
    // leak and exact pressure impulse on the stationary boundary.
    Scene s;
    const auto start=s.water;
    const Vec at{0,-1.1,0};
    auto f=s.fish;
    const auto impulse=FaceCoupling::point(f.torso,s.water,at-f.torso.body.position,{1,0,0},.1,1.,s.domain.excluded());
    assert(impulse.accepted&&length(impulse.impulse)>0);
    const auto forced=s.water;
    const auto reject=s.domain.advance(s.world,s.water,Step,0.,1);
    assert(reject.status==D::Status::Pressure&&s.water.velocity==forced.velocity);
    const auto ok=s.domain.advance(s.world,s.water,Step,1e-6);
    assert(ok.status==D::Status::Accepted&&length(ok.wallImpulse)>0&&ok.after.after<=1e-8);
    for(int i=0;i<D::N;++i)for(int a=0;a<3;++a)
        if(!MaskedTransport::freeFace(s.domain.excluded(),i,a))assert(s.water.velocity[i][a]==0);
    // An authored excavation invalidates the accepted geometry. No
    // automatic reinitialization, lost water or mutation of world data.
    LabWorld dug(true);dug.base.fill(-2.);
    LocalWater digWater(.5,{-3,-3,-3});D dig;
    assert(dig.initialize(dug,s.footprint,digWater).status==D::Status::Accepted);
    for(int x:{-1,0})for(int z:{-1,0})assert(dug.edit({double(x),0,double(z)},-1,{20,0,20}));
    const auto edited=dug.encode();const auto field=digWater;
    assert(dig.advance(dug,digWater).status==D::Status::GeometryChanged);
    assert(digWater.velocity==field.velocity&&dug.encode()==edited);
    // A real construction edit in a fresh fixture is also rejected.
    Scene built;
    for(int i=0;i<4;++i)assert(built.world.edit({-18,0,-18},-1,{}));
    const int block=(TerrainRadius+1)*GridSide+TerrainRadius+1;
    assert(built.world.build(block,1,{20,0,20}));
    assert(built.domain.advance(built.world,built.water).status==D::Status::GeometryChanged);
    assert(built.water.velocity==start.velocity);
    // Rejected initial admission with an already populated field must
    // not discard its momentum.
    D noReset;assert(noReset.initialize(s.world,s.footprint,forced).status==D::Status::Invalid);
    auto off=run(0,72),on=run(1,72),other=run(1,90),third=run(1,120);
    assert(off.peak<1e-10&&on.peak>1e-8&&on.work>0&&on.maxDiv<=1e-8);
    assert(on.water.velocity==other.water.velocity&&on.fish.center()==other.fish.center()&&
           on.receiver.body.position==other.receiver.body.position&&on.work==other.work);
    assert(on.water.velocity==third.water.velocity&&on.fish.center()==third.fish.center()&&
           on.receiver.body.position==third.receiver.body.position&&on.work==third.work);
    auto control=on;assert(control.step(1));
    const auto before=on.water.velocity;const auto beforeFish=on.fish.center();const auto beforeReceiver=on.receiver.body.position;
    const auto failed=on.clock.advance(std::chrono::nanoseconds(8333334),[&](std::uint64_t,double){
        return on.step(1,1)?OceanClock::TickDecision::Commit:OceanClock::TickDecision::Reject;
    });
    assert(failed.rejected&&failed.stepped==0&&on.clock.ticks()==120&&on.water.velocity==before&&
           on.fish.center()==beforeFish&&on.receiver.body.position==beforeReceiver);
    std::cout<<"canonical_cells=400 free_faces=1020 seeded_free_wet="<<coarse.wet<<" shell_wet=220 interior_wet_excluded=100\n"
        <<"first_pressure_wall_impulse_Ns="<<length(ok.wallImpulse)<<" residual_Ns="<<length(ok.momentumResidual)<<" divergence="<<ok.after.after<<"\n"
        <<"actual_animal_ticks=120 receiver_off_mps="<<off.peak<<" receiver_on_mps="<<on.peak
        <<" max_horizontal_P_residual_Ns="<<on.maxP<<" max_divergence_per_s="<<on.maxDiv
        <<" actuator_work_J="<<on.work<<" summed_wall_impulse_magnitude_Ns="<<on.wallMomentum
        <<" pressure_loss_J="<<on.wallLoss<<" mean_domain_host_ms="<<on.ms/120<<"\n"
        <<"PASS canonical terrain classification, anchored pressure, masked transport, moving animal, edit rejection and tick rollback\n";
}
