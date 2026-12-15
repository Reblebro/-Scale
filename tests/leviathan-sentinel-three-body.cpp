// Independent host composition of the cumulative swimmer tick, fish and hull.
// No rendering, no runtime caller changes, no new physical integrator.
#include "../src/leviathan-quest-swim.hpp"
#include "../src/leviathan-point-tail.hpp"
#include "../src/leviathan-piloted-sub.hpp"
#include "../src/leviathan-flow.hpp"
#include <iostream>
#include <iomanip>
#include <chrono>
#include <string_view>
using namespace leviathan;
namespace {
void require(bool condition,const char* reason){if(!condition)throw std::runtime_error(reason);}
struct Result {
    Vec human{},fish{},hull{},humanV{},hullV{};
    double humanSpeed{},hullSpeed{},pResidual{},divergence{},work{},p50{},p95{},p99{};
    unsigned ticks{};
};
enum class Mode {Off,Disconnected,Shared};
Result replay(int hz,Mode mode,int seconds){
    scalevr::LabWorld world(true); WaterArea area(world);
    TrackedSwimmer human;
    human.water=LocalWater(.75,{-4.5,-5.25,-10.5});
    human.swimmer.rigid.body.position={0,-1.1,-6};
    human.wet=true;
    PointTail fish(ReefFish,{-2.5,-1.6,-6});
    PilotedSub hull;hull.rigid.body.position={2.5,-1.7,-6};
    // Disconnected field is a negative causal control only.
    LocalWater separate=human.water;WaterFlow flow,otherFlow;
    const TrackedPalms hands={
        TrackedPalm{{-.30,.25,-.25},{0,0,1},{-.30,.25,-.25}},
        TrackedPalm{{.30,.25,-.25},{0,0,1},{.30,.25,-.25}}};
    Result result; std::vector<double> times;
    auto horizontal=[](Vec p){return Vec{p.x,0,p.z};};
    auto momentum=[&](){
        Vec p=human.water.momentum()+human.swimmer.rigid.body.momentum()+fish.rigid.body.momentum()+hull.rigid.body.momentum();
        if(mode==Mode::Disconnected)p+=separate.momentum();
        return horizontal(p);
    };
    const Vec initial=momentum();
    for(int i=0;i<seconds*hz;++i){
        auto ns=std::int64_t(i+1)*1'000'000'000/hz-std::int64_t(i)*1'000'000'000/hz;
        auto timing=human.clock.advance(std::chrono::nanoseconds(ns),[&](std::uint64_t tick,double dt){
            auto begin=std::chrono::steady_clock::now();
            require(tick==result.ticks,"duplicate tick");
            // Actual tracked-swim tick kernel, still palms, no active work.
            // It already owns one passive diffusion operation every four ticks.
            human.tick(area,hands,{});
            require(human.ticks==tick+1,"tracked tick identity mismatch");
            require(human.work==0,"still palms manufactured actuator work");
            auto& sourceWater=mode==Mode::Disconnected?separate:human.water;
            auto thrust=fish.step(sourceWater,{mode==Mode::Off?0.:1.,0.},dt);
            require(thrust.positiveWork<=ReefFish.power*dt+1e-9,"fish exceeded actuator energy cap");
            result.work+=thrust.positiveWork;
            PilotReport pilot;
            require(hull.step(human.water,{},pilot,dt),"hull tick failed");
            require(pilot.positiveWork==0&&pilot.wetThrusters==0,"unpowered hull actuated");
            auto pressure=flow.advance(human.water,dt,.04);
            require(pressure.accepted&&pressure.advancedSeconds==dt,"shared pressure tick rejected");
            if(mode==Mode::Disconnected){
                auto p=otherFlow.advance(separate,dt,.04);
                require(p.accepted&&p.advancedSeconds==dt,"control pressure tick rejected");
            }
            require(human.swimmer.rigid.valid()&&fish.rigid.valid()&&hull.rigid.valid(),"invalid body state");
            require(area.inside(human.swimmer.rigid.body.position),"human left fixture footprint");
            result.divergence=std::max(result.divergence,pressure.after);
            result.pResidual=std::max(result.pResidual,length(momentum()-initial));
            result.humanSpeed=std::max(result.humanSpeed,length(horizontal(human.swimmer.rigid.body.velocity)));
            result.hullSpeed=std::max(result.hullSpeed,length(horizontal(hull.rigid.body.velocity)));
            ++result.ticks;
            times.push_back(std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count());
        });
        require(timing.discarded==0,"unexpected discarded ticks");
    }
    require(human.clock.ticks()==static_cast<unsigned>(seconds*120)&&human.ticks==static_cast<unsigned>(seconds*120)&&result.ticks==static_cast<unsigned>(seconds*120),"incorrect simulated duration");
    // Only horizontal momentum is closed: buoyancy/gravity are external vertical forces.
    require(result.pResidual<1e-7,"horizontal momentum residual exceeded 1e-7 N s");
    require(result.divergence<=1e-8,"accepted divergence exceeded 1e-8 s^-1");
    result.human=human.swimmer.rigid.body.position;
    result.fish=fish.rigid.body.position;
    result.hull=hull.rigid.body.position;
    result.humanV=human.swimmer.rigid.body.velocity;
    result.hullV=hull.rigid.body.velocity;
    auto sorted=times;std::sort(sorted.begin(),sorted.end());
    auto q=[&](double p){return sorted[static_cast<size_t>(std::ceil(p*sorted.size()))-1];};
    result.p50=q(.5);result.p95=q(.95);result.p99=q(.99);
    std::cout<<"THREE_ACTOR hz="<<hz<<" seconds="<<seconds<<" mode="<<static_cast<int>(mode)<<" ticks="<<result.ticks
             <<" human_peak_horizontal_mps="<<result.humanSpeed<<" hull_peak_horizontal_mps="<<result.hullSpeed
             <<" P_horizontal_Ns="<<result.pResidual<<" divergence_s_inv="<<result.divergence<<" fish_work_J="<<result.work
             <<" p50_ms="<<result.p50<<" p95_ms="<<result.p95<<" p99_ms="<<result.p99<<"\n";
    std::cout<<"RAW_TICK_MS";for(double t:times)std::cout<<" "<<t;std::cout<<"\n";
    return result;
}
}
int main(int argc,char** argv){
    try{
        std::cout<<std::setprecision(12);
        // Four-second original fixture is retained on demand; it detected a
        // real but subthreshold hull response. Longer observation retains all bounds.
        const int seconds=argc==2&&std::string_view(argv[1])=="--four-second"?4:8;
        auto off=replay(72,Mode::Off,seconds),disconnected=replay(72,Mode::Disconnected,seconds),on=replay(72,Mode::Shared,seconds);
        require(off.humanSpeed<1e-9&&off.hullSpeed<1e-9,"source-off control moved horizontally");
        require(disconnected.humanSpeed<1e-9&&disconnected.hullSpeed<1e-9,"disconnected control moved horizontally");
        require(on.work>0&&on.humanSpeed>1e-9&&on.hullSpeed>1e-9,"shared source failed to move both passive receivers");
        for(int hz:{90,120}){
            auto v=replay(hz,Mode::Shared,seconds);
            require(v.human==on.human&&v.fish==on.fish&&v.hull==on.hull&&v.humanV==on.humanV&&v.hullV==on.hullV,"presentation cadence altered tick state");
        }
        std::cout<<"PASS three-actor shared-water causal controls and identical physical state at 72/90/120 Hz\n";
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<"\n";return 1;}
}
