#include "../src/leviathan-debris-water.hpp"
#include "../src/leviathan-rotating-plane.hpp"
#include "../src/leviathan-clock.hpp"
#include <iostream>
#include <iomanip>
using namespace leviathan;
using namespace leviathan::structure;
static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Result{
    Vec position{},velocity{},angularMomentum{},anchor{};
    Orientation orientation{};
    unsigned ticks{},impulses{},substeps{};
    double maxP{},maxPen{},maxDivergence{},maxContactGain{};
};
static Result run(int hz){
    // Actual World occupancy: uniform anchored floor, and an authored stone
    // above it. Only this uniform floor is represented by the infinite plane.
    World w([](Cell p){return p.y==5?Stone:Air;});
    const Cell source{0,7,0};
    require(w.apply({0,source,Stone,{},true})==FullVolume,"place actual structure");
    std::vector<Fragment> fragments;
    require(detachOne(w,{{-2,6,-2},{3,10,3}},{},[](Cell){return true;},fragments),"unsupported structural release");
    require(w.sample(0,source).amount==0&&w.playerOwned(0,source),"persistent removed source");
    auto f=fragments.front();
    f.rigid.orientation={0,0,std::sin(Pi/18),std::cos(Pi/18)};
    f.rigid.angularMomentum={0,0,f.rigid.inertia.z*.2}; // explicit initial-condition spin
    LocalWater water(1.5,{-9,0,-9});water.velocity.fill({.25,0,0});
    WaterFlow flow;OceanClock clock;Result out;
    const StaticPlane floor{{0,-1,0},-6};
    const Vec half{.5,.5,.5};
    const auto law=*materialLaw(Stone);
    const auto revision=w.revision();
    const auto pInitial=water.momentum()+f.rigid.body.momentum();
    Vec external{};
    std::uint64_t last=0;
    for(int frame=1;frame<=3*hz&&!out.impulses;++frame){
        const auto now=std::uint64_t(frame)*1000000000ULL/hz;
        const auto step=clock.advance(std::chrono::nanoseconds(now-last),[&](std::uint64_t tick,double dt){
            require(tick==out.ticks,"single clock owner");
            auto candidate=f;auto field=water;auto solver=flow;
            const Vec p0=field.momentum()+candidate.rigid.body.momentum();
            const auto loads=applyDebrisWaterLoads(candidate,field,20,dt);
            require(loads.accepted,"submerged shape-specific force stage");
            // Use W05 actual rotating contact, not another World sweep or
            // another pose advance. Existing material coefficient assumptions.
            const auto hit=advanceRotatingBoxPlane(candidate.rigid,half,floor,dt,{law.friction,0.,256,32});
            if(hit.status!=RotatingPlaneStatus::Accepted)
                std::cerr<<"contact rejection tick="<<tick<<" status="<<int(hit.status)<<" substeps="<<hit.substeps<<" sweeps="<<hit.contactSweeps<<std::endl;
            require(hit.status==RotatingPlaneStatus::Accepted&&hit.advanced==dt,"rotating contact accepts whole tick");
            const auto report=solver.advance(field,dt,.04,16,64);
            require(report.accepted&&report.advancedSeconds==dt,"field accepts whole tick");
            const Vec p1=field.momentum()+candidate.rigid.body.momentum();
            out.maxP=std::max(out.maxP,length(p1-p0-loads.hydro.impulse+hit.anchorReaction));
            out.maxPen=std::max(out.maxPen,hit.maxPenetration);
            out.maxDivergence=std::max(out.maxDivergence,report.after);
            out.maxContactGain=std::max(out.maxContactGain,hit.contactEnergyChange);
            out.anchor+=hit.anchorReaction;external+=loads.hydro.impulse;
            out.impulses+=hit.impulses;out.substeps+=hit.substeps;++out.ticks;
            require(hit.maxPenetration<=hit.skin*.25+1e-14,"bounded penetration");
            require(candidate.matter==FullVolume&&candidate.rigid.body.mass==2600&&w.revision()==revision,"single material owner");
            require(field.sample(candidate.rigid.body.position).has_value(),"resident field");
            f=candidate;water=field;flow=solver;
            return hit.impulses?OceanClock::TickDecision::CommitStop:OceanClock::TickDecision::Commit;
        });
        require(!step.rejected,"accepted clock");
        last=now;
    }
    require(out.impulses>0&&out.ticks==clock.ticks(),"actual impact reached");
    require(out.maxP<1e-7&&out.maxContactGain<1e-8,"external-accounted momentum and passive contact");
    require(length(water.momentum()+f.rigid.body.momentum()-pInitial-external+out.anchor)<1e-6,"whole replay momentum ledger");
    require(length(out.anchor)>0,"nonzero floor reaction");
    // Independent failed outer transaction: the candidate is an overlap
    // after a real water load; original committed water/body remain intact.
    auto candidate=f;auto field=water;
    candidate.rigid.body.position.y=6;
    const auto old=f.rigid.body;const auto oldWater=water.velocity;
    require(applyDebrisWaterLoads(candidate,field,20).accepted,"trial fluid load before contact rejection");
    require(advanceRotatingBoxPlane(candidate.rigid,half,floor).status==RotatingPlaneStatus::InitialOverlap,"invalid initial overlap rejected");
    require(f.rigid.body.position==old.position&&f.rigid.body.velocity==old.velocity&&water.velocity==oldWater,"outer transaction preserves previous state");
    out.position=f.rigid.body.position;out.velocity=f.rigid.body.velocity;out.angularMomentum=f.rigid.angularMomentum;out.orientation=f.rigid.orientation;
    return out;
}
int main(){
    const auto a=run(72),b=run(90),c=run(120);
    for(const auto* x:{&b,&c}){
        require(a.position==x->position&&a.velocity==x->velocity&&a.angularMomentum==x->angularMomentum&&a.anchor==x->anchor&&a.ticks==x->ticks&&a.impulses==x->impulses,"exact schedule state at first impact");
        require(a.orientation.x==x->orientation.x&&a.orientation.y==x->orientation.y&&a.orientation.z==x->orientation.z&&a.orientation.w==x->orientation.w,"exact orientation");
    }
    std::cout<<std::setprecision(12)<<"PASS actual submerged structural debris, W05 rotating floor impact and paired shared field\n"
        <<"ticks="<<a.ticks<<" contact_impulses="<<a.impulses<<" pose_substeps="<<a.substeps
        <<" max_momentum_residual_Ns="<<a.maxP<<" max_penetration_m="<<a.maxPen
        <<" max_divergence_per_s="<<a.maxDivergence<<" max_positive_contact_energy_J="<<a.maxContactGain
        <<" floor_reaction_Ns="<<length(a.anchor)<<"\n";
}
