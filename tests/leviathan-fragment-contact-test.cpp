#include "../src/leviathan-fragment-contact.hpp"
#include "../src/leviathan-clock.hpp"
#include <iostream>
#include <iomanip>
#include <chrono>
using namespace leviathan;
using namespace leviathan::structure;
static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static void near(double x,double y,double tolerance,const char* why){
    require(std::isfinite(x)&&std::abs(x-y)<=tolerance,why);
}
struct Replay {
    std::array<Vec,4> positions{},velocities{};
    Vec externalImpulse{},anchorImpulse{};
    double maxMomentumResidual{},maxEnergyResidual{},maxFloorError{},impactLoss{},restSplitLoss{};
    unsigned contacts{},ticks{};
};
static Replay replay(int hz){
    World w([](Cell p){return p.y==5 || (p==Cell{0,10,0}) || (p==Cell{3,10,0})?Stone:Air;});
    const Bounds region{{-2,7,-2},{6,15,3}};
    const std::set<Cell> anchors{{0,10,0},{3,10,0}};
    const auto ready=[](Cell){return true;}; // analytic fixture fully resident
    const auto collisionReady=[](Box){return true;};
    for(int x=0;x<4;++x)require(w.apply({0,{x,11,0},Timber,{},true})==FullVolume,"construct beam");
    require(w.apply({0,{0,10,0},Air})==-FullVolume,"remove support A");
    require(w.apply({0,{3,10,0},Air})==-FullVolume,"remove support B");
    std::vector<Fragment> active;
    for(int x=0;x<4;++x)require(detachOne(w,region,anchors,ready,active),"release cube");
    require(!detachOne(w,region,anchors,ready,active),"no duplicate fragments");
    {
        auto f=active.front();const auto before=f.rigid.body;
        require(!advanceVerticalFragment(f,w,Step,[](Box){return false;}).accepted &&
                f.rigid.body.position==before.position&&f.rigid.body.velocity==before.velocity,"unready state unchanged");
        f.rigid.body.velocity.x=1;
        require(!advanceVerticalFragment(f,w,Step,collisionReady).accepted &&
                f.rigid.body.velocity.x==1,"out of envelope state unchanged");
    }
    const auto initialRevision=w.revision();
    Replay out;OceanClock clock;std::array<bool,4> contacted{};
    std::uint64_t last=0;
    for(int frame=1;frame<=3*hz;++frame){
        const std::uint64_t now=std::uint64_t(frame)*1000000000ULL/std::uint64_t(hz);
        clock.advance(std::chrono::nanoseconds(now-last),[&](std::uint64_t index,double dt){
            require(index==out.ticks,"exactly one callback per accepted tick");++out.ticks;
            for(std::size_t i=0;i<active.size();++i){
                auto& f=active[i];
                const auto p0=f.rigid.body.momentum();
                const auto e0=f.rigid.energy();
                const auto r=advanceVerticalFragment(f,w,dt,collisionReady);
                require(r.accepted,"accepted shared contact tick");
                near(r.motionSeconds+r.restSeconds,dt,1e-12,"full tick time accounted");
                const auto p1=f.rigid.body.momentum();
                const auto residual=p1-p0-r.gravityImpulse+r.anchorReaction;
                out.maxMomentumResidual=std::max(out.maxMomentumResidual,length(residual));
                out.maxEnergyResidual=std::max(out.maxEnergyResidual,
                    std::abs(f.rigid.energy()-e0-r.gravityKickWork+r.contactKineticLoss));
                require(r.contactKineticLoss>=-1e-10,"contact does not create kinetic energy");
                out.externalImpulse+=r.gravityImpulse;
                out.anchorImpulse+=r.anchorReaction;
                if(r.contact){
                    ++out.contacts;
                    if(!contacted[i]){out.impactLoss+=r.contactKineticLoss;contacted[i]=true;}
                    else out.restSplitLoss+=r.contactKineticLoss; // kick/constraint splitting, not physical work
                }
                require(f.matter==FullVolume&&f.rigid.body.mass==550,"dynamic ownership conserved");
            }
            require(w.revision()==initialRevision,"physics tick does not rewrite terrain");
        });
        last=now;
    }
    require(clock.ticks()==360&&clock.discardedTicks()==0&&clock.fractionUnits()==0&&out.ticks==360,"exact time accounting");
    require(out.contacts>0,"actual W05 solver invoked");
    Vec finalP{};
    for(std::size_t i=0;i<active.size();++i){
        const auto& f=active[i];
        out.positions[i]=f.rigid.body.position;out.velocities[i]=f.rigid.body.velocity;
        near(length(f.rigid.body.velocity),0,1e-9,"resting contact velocity");
        out.maxFloorError=std::max(out.maxFloorError,std::abs(f.rigid.body.position.y-6.5));
        near(f.rigid.body.position.y,6.5,2e-7,"floor clearance");
        require(w.sample(0,f.source).amount==0&&w.playerOwned(0,f.source),"source remains explicitly removed");
        finalP+=f.rigid.body.momentum();
    }
    near(length(finalP-out.externalImpulse+out.anchorImpulse),0,1e-7,"whole-scene external impulse balance");
    near(out.externalImpulse.y,-2200*Gravity*3,1e-7,"gravity impulse applied once per body tick");
    near(out.maxMomentumResidual,0,1e-8,"per-contact momentum residual");
    near(out.maxEnergyResidual,0,1e-8,"kick/contact energy ledger");
    // No persistence schema for active bodies: exercise existing static replay
    // only after the test explicitly settles every fragment into vacant cells.
    for(auto& f:active){
        const Cell at{f.source.x,6,f.source.z};
        require(w.sample(0,at).amount==0&&w.apply({0,at,f.material,{},true})==f.matter,"settled ownership transfer");
        f.matter=0;
    }
    World restored([](Cell p){return p.y==5 || (p==Cell{0,10,0}) || (p==Cell{3,10,0})?Stone:Air;});
    for(const auto& [tile,edits]:w.saveChunks())for(const auto& e:edits)restored.restoreEdit(e);
    MatterVolume staticMatter=0;
    for(int x=0;x<4;++x){
        auto s=restored.sample(0,{x,6,0});require(s.id==Timber,"settled timber replay");
        staticMatter+=s.amount;require(restored.sample(0,{x,11,0}).amount==0,"no regenerated source");
    }
    require(staticMatter==4*FullVolume,"exact static material after replay");
    return out;
}
int main(){
    const auto a=replay(72),b=replay(90),c=replay(120);
    for(const auto* r:{&b,&c})require(a.positions==r->positions&&a.velocities==r->velocities&&
        a.externalImpulse==r->externalImpulse&&a.anchorImpulse==r->anchorImpulse&&a.contacts==r->contacts,
        "identical physical results under presentation schedules");
    std::cout<<std::setprecision(12)<<"PASS cumulative World, W01 clock and rigid advance, W05 anchored contact, W03 material ownership\n"
        <<"ticks_per_replay="<<a.ticks<<" contact_calls="<<a.contacts<<" max_floor_error_m="<<a.maxFloorError
        <<" max_tick_momentum_residual_Ns="<<a.maxMomentumResidual<<" max_energy_ledger_residual_J="<<a.maxEnergyResidual
        <<" gravity_impulse_y_Ns="<<a.externalImpulse.y<<" floor_reaction_y_Ns="<<a.anchorImpulse.y
        <<" first_impact_loss_J="<<a.impactLoss<<" rest_kick_split_loss_J="<<a.restSplitLoss<<"\n";
}
