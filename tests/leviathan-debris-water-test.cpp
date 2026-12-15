#include "../src/leviathan-debris-water.hpp"
#include "../src/leviathan-point-tail.hpp"
#include "../src/leviathan-clock.hpp"
#include <iostream>
#include <iomanip>
using namespace leviathan;
using namespace leviathan::structure;
static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static void near(double x,double y,double tol,const char* why){
    require(std::isfinite(x)&&std::abs(x-y)<=tol,why);
}
static Fragment makeFragment(int id){
    World w([](Cell){return Air;});
    require(w.apply({0,{0,10,0},id,{},true})==FullVolume,"actual static construction");
    std::vector<Fragment> f;
    require(detachOne(w,{{-1,9,-1},{2,12,2}},{},[](Cell){return true;},f),"actual ownership transfer");
    require(w.sample(0,{0,10,0}).amount==0&&w.playerOwned(0,{0,10,0}),"explicit source air");
    return f.front();
}
struct Result{
    Vec position{},velocity{},fishPosition{};
    double maxResidual{},maxPassiveGain{},maxDivergence{};
    std::uint64_t ticks{};
};
static Result run(int hz,bool powered,bool separate){
    auto debris=makeFragment(Stone);
    // Headless initial scene transform from the authored local cell datum.
    debris.rigid.body.position={0,-5,0};
    debris.rigid.orientation={0,0,std::sin(Pi/8),std::cos(Pi/8)};
    PointTail fish(ReefFish,{0,-5,-1.});
    LocalWater water(1.5,{-9,-15,-9}),privateWater=water;
    WaterFlow flow,privateFlow;
    OceanClock clock;Result out;std::uint64_t last=0;
    for(int frame=1;frame<=hz;++frame){
        const std::uint64_t now=std::uint64_t(frame)*1000000000ULL/hz;
        const auto step=clock.advance(std::chrono::nanoseconds(now-last),[&](std::uint64_t tick,double dt){
            require(tick==out.ticks,"one tick owner");
            auto f=debris;auto a=fish;auto w=water;auto p=privateWater;auto fl=flow;auto pf=privateFlow;
            const auto before=w.momentum()+f.rigid.body.momentum()+a.rigid.body.momentum()+(separate?p.momentum():Vec{});
            const auto tail=a.step(separate?p:w,{powered?1.:0.,0.},dt);
            require(tail.advanced,"actual fish propulsion");
            const auto load=applyDebrisWaterLoads(f,w,0,dt);
            require(load.accepted&&f.rigid.advance(dt),"accepted cube force and single pose advance");
            const auto field=fl.advance(w,dt,.04,16,64);
            require(field.accepted&&field.advancedSeconds==dt,"accepted shared field");
            if(separate)require(pf.advance(p,dt,.04,16,64).accepted,"accepted separate control field");
            const auto after=w.momentum()+f.rigid.body.momentum()+a.rigid.body.momentum()+(separate?p.momentum():Vec{});
            // Fish is neutrally buoyant and fully immersed in this witness.
            near(length(after-before-load.hydro.impulse),0,1e-7,"external-accounted momentum");
            out.maxResidual=std::max(out.maxResidual,length(after-before-load.hydro.impulse));
            out.maxPassiveGain=std::max(out.maxPassiveGain,load.passiveKineticChange);
            out.maxDivergence=std::max(out.maxDivergence,field.after);
            require(w.sample(f.rigid.body.position).has_value(),"fragment stays in supported domain");
            require(f.matter==FullVolume&&f.rigid.body.mass==2600,"material identity retained");
            debris=f;fish=a;water=w;privateWater=p;flow=fl;privateFlow=pf;++out.ticks;
            return OceanClock::TickDecision::Commit;
        });
        require(!step.rejected,"accepted clock tick");
        last=now;
    }
    require(clock.ticks()==120&&clock.discardedTicks()==0&&clock.fractionUnits()==0,"exact schedule");
    out.position=debris.rigid.body.position;out.velocity=debris.rigid.body.velocity;
    out.fishPosition=fish.rigid.body.position;return out;
}
int main(){
    const auto tilt=Orientation{0,0,std::sin(Pi/8),std::cos(Pi/8)};
    near(*cubeProjectedArea({},Vec{1,0,0}),1,1e-14,"axis face area");
    near(*cubeProjectedArea(tilt,Vec{1,0,0}),std::sqrt(2.),1e-14,"rotated projected area");
    near(*cubeProjectedArea({},Vec{1,1,1}),std::sqrt(3.),1e-14,"diagonal projected area");
    auto wood=makeFragment(Timber);wood.rigid.body.position={0,-5,0};
    auto stone=makeFragment(Stone);stone.rigid.body.position={0,-5,0};
    const auto wh=cubeHydrostatic(wood,0,SeaDensity,Step),sh=cubeHydrostatic(stone,0,SeaDensity,Step);
    require(wh&&sh&&wh->impulse.y>0&&sh->impulse.y<0,"wood rises stone sinks");
    near(wh->impulse.y,(1025.-550.)*Gravity*Step,1e-12,"Archimedes wood");
    near(sh->impulse.y,(1025.-2600.)*Gravity*Step,1e-12,"Archimedes stone");
    auto partial=wood;partial.rigid.body.position.y=0;
    partial.rigid.orientation={0,0,std::sin(Pi/12),std::cos(Pi/12)};
    const auto ph=cubeHydrostatic(partial,0,SeaDensity,Step);
    require(ph.has_value(),"partial hydrostatic geometry");
    near(ph->wetVolume,.5,2e-14,"central cut volume");
    require(std::abs(ph->angularImpulse.z)>1e-4,"off-centre hydrostatic moment");
    auto mirror=partial;mirror.rigid.orientation.z*=-1;
    const auto mh=cubeHydrostatic(mirror,0,SeaDensity,Step);
    require(mh.has_value(),"mirrored hydrostatic geometry");
    near(ph->angularImpulse.z,-mh->angularImpulse.z,1e-12,"mirrored hydrostatic torque");
    LocalWater water(1.5,{-9,-15,-9});water.velocity.fill({1,0,0});
    const auto beforeField=water.velocity;
    const auto rejected=applyDebrisWaterLoads(partial,water,0);
    require(!rejected.accepted&&water.velocity==beforeField&&partial.rigid.body.velocity==Vec{},"partial force stage rejects without mutation");
    {
        auto invalid=water;
        invalid.origin.x=std::numeric_limits<double>::quiet_NaN();
        const auto v=wood.rigid.body.velocity,p=wood.rigid.body.position;
        require(!applyDebrisWaterLoads(wood,invalid,0).accepted&&
            invalid.velocity==beforeField&&wood.rigid.body.position==p&&wood.rigid.body.velocity==v,
            "nonfinite water origin rejected before sampling");
        invalid=water;invalid.cellMass*=2.;
        require(!applyDebrisWaterLoads(wood,invalid,0).accepted&&
            invalid.velocity==beforeField&&wood.rigid.body.position==p&&wood.rigid.body.velocity==v,
            "inconsistent uniform-density cell mass rejected");
    }
    const auto initialP=water.momentum()+wood.rigid.body.momentum();
    const auto initialE=water.kineticEnergy()+wood.rigid.energy();
    const auto load=applyDebrisWaterLoads(wood,water,0);
    require(load.accepted&&load.dragImpulse.x>0&&load.passiveKineticChange<0,"passive current transfers impulse");
    near(load.dragImpulse.x,.5*SeaDensity*.8*Step,1e-12,"analytical form impulse");
    near(length(water.momentum()+wood.rigid.body.momentum()-initialP-load.hydro.impulse),0,1e-7,"paired momentum");
    near(water.kineticEnergy()+wood.rigid.energy()-initialE-load.hydroKickWork-load.passiveKineticChange,0,1e-7,"paired kinetic ledger");
    // A rejected field step must not publish any of the staged debris state.
    auto trial=wood;auto staged=water;WaterFlow flow;
    const auto old=wood.rigid.body;
    const auto oldField=water.velocity;
    require(applyDebrisWaterLoads(trial,staged,0).accepted&&trial.rigid.advance(Step),"trial changes");
    require(!flow.advance(staged,Step,.04,16,1).accepted,"forced projection rejection");
    require(wood.rigid.body.position==old.position&&wood.rigid.body.velocity==old.velocity&&water.velocity==oldField,"original state unchanged");
    const auto off=run(72,false,false),on=run(72,true,false);
    const auto isolatedOff=run(72,false,true),disconnected=run(72,true,true);
    const auto b=run(90,true,false),c=run(120,true,false);
    // An unpowered fish can still passively react to the debris's field.
    // Hold the connectivity topology fixed when changing source effort.
    std::cout<<std::setprecision(12)<<"controls shared_off="<<off.velocity.z
        <<" shared_on="<<on.velocity.z<<" isolated_off="<<isolatedOff.velocity.z
        <<" isolated_on="<<disconnected.velocity.z<<std::endl;
    require(disconnected.position==isolatedOff.position&&
        disconnected.velocity==isolatedOff.velocity,"disconnected source has exactly no effect");
    const double effect=std::abs(on.velocity.z-off.velocity.z);
    require(effect>1e-12,"actual fish influences debris through shared field");
    for(const auto* other:{&b,&c})
        require(other->position==on.position&&other->velocity==on.velocity&&other->fishPosition==on.fishPosition,"presentation-independent coupled state");
    std::cout<<std::setprecision(12)<<"PASS actual detached cubic debris, hydrostatic geometry, paired passive form drag, shared fish field and rollback\n"
        <<"source_off_z_mps="<<off.velocity.z<<" disconnected_z_mps="<<disconnected.velocity.z
        <<" source_on_z_mps="<<on.velocity.z<<" causal_delta_mps="<<effect
        <<" max_momentum_residual_Ns="<<on.maxResidual<<" max_passive_gain_J="<<on.maxPassiveGain
        <<" divergence="<<on.maxDivergence<<" ticks="<<on.ticks
        <<" hydrostatic_partial_torque_impulse_Nms="<<ph->angularImpulse.z<<" current_impulse_Ns="<<load.dragImpulse.x<<"\n";
}
