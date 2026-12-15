#include "../src/leviathan-behavior.hpp"
#include <iostream>
#include <chrono>
#include <stdexcept>
using namespace leviathan;
using namespace leviathan::behavior;
static void check(bool b,const char* s){if(!b)throw std::runtime_error(s);}
static auto clear=[](Vec,Vec,double range,double)->std::optional<double>{return range;};
static auto unknown=[](Vec,Vec,double,double)->std::optional<double>{return {};};
static auto obstacle(Box box){
    return [box](Vec p,Vec dir,double range,double radius)->std::optional<double>{
        const Vec e{radius,radius,radius};
        return std::min(range,rayBox(p,dir,box.lo-e,box.hi+e,range));
    };
}
int main(){
    // Prior reference: both species receive the same externally supplied
    // heading and effort; their existing Swimmer limits must remain intact.
    LocalWater water(10.,{-60,-100,-60});
    Swimmer fish(ReefFish,{-24,-25,10}),giant(Leviathan,{24,-25,10});
    Memory fm{120.},gm{900000.};
    water.velocity.fill({.3,0,0});
    const Vec initialMomentum=water.momentum()+fish.body.momentum()+giant.body.momentum();
    const double initialEnergy=water.kineticEnergy();
    double fspent=0.,gspent=0.,fimp=0.,gimp=0.;
    double fishYaw=0.,giantYaw=0.,fishCross=0.,giantCross=0.;
    const Vec fgoal=fish.body.position+Vec{0,0,-30},ggoal=giant.body.position+Vec{0,0,-30};
    const auto start=std::chrono::steady_clock::now();
    for(std::uint64_t tick=0;tick<480;++tick){
        const auto fo=observe(fish,water,tick),go=observe(giant,water,tick);
        const auto fp=fish.body.position,gp=giant.body.position;
        const auto a=decide(fm,Reef,ReefFish,fo,fgoal,clear);
        const auto b=decide(gm,Giant,Leviathan,go,ggoal,clear);
        check(a.accepted&&b.accepted,"valid shared-domain observations rejected");
        check(fish.body.position==fp&&giant.body.position==gp,"behavior committed physical pose");
        if(tick==0){
            fishCross=a.command.desiredYaw;giantCross=b.command.desiredYaw;
            check(fishCross<0.&&giantCross<0.,"cross-current was not countered");
            check(std::abs(fishCross)>std::abs(giantCross),"species did not differ in through-water course");
        }
        const double fy=fish.yaw,gy=giant.yaw;
        fimp+=fish.step(water,a.command);gimp+=giant.step(water,b.command);
        fspent+=a.reservedWork;gspent+=b.reservedWork;
        check(std::abs(std::remainder(fish.yaw-fy,2*Pi))<=ReefFish.maxYawRate*Step+1e-12,"fish turn bound");
        check(std::abs(std::remainder(giant.yaw-gy,2*Pi))<=Leviathan.maxYawRate*Step+1e-12,"giant turn bound");
        fishYaw=std::max(fishYaw,std::abs(fish.yaw));giantYaw=std::max(giantYaw,std::abs(giant.yaw));
        water.diffuse(.035);
    }
    const auto elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    const double momentumError=length(water.momentum()+fish.body.momentum()+giant.body.momentum()-initialMomentum);
    const double energyChange=water.kineticEnergy()+fish.body.energy()+giant.body.energy()-initialEnergy;
    check(momentumError<.01,"shared domain momentum residual exceeds .01 N s");
    check(energyChange<=fspent+gspent+.01,"combined kinetic energy exceeded reserved work");
    check(fimp>0.&&gimp>0.&&fish.body.position.z<10.&&giant.body.position.z<10.,"real actuator movement absent");
    check(fspent<=120.+1e-8&&gspent<=900000.+1e-7,"actuator allowance exceeded");
    check(fm.decisions>gm.decisions&&gm.decisions>=10,"species decision cadence mismatch");

    // Independent swept-sphere query with a narrow obstacle ahead. Both
    // animals receive the same obstacle placement and world-space goal.
    // The giant may choose to coast; it cannot promise collision avoidance.
    const auto wall=obstacle({{-.15,-40,-26.},{.15,-1,-25.}});
    Observation o{0,{0,-20,0},{0,0,-3.},{},0.,true};
    Memory small{24.},large{180000.};
    const auto sa=decide(small,Reef,ReefFish,o,{0,-20,-50},wall);
    const auto la=decide(large,Giant,Leviathan,o,{0,-20,-50},wall);
    check(sa.mode==Mode::Cruise&&la.mode==Mode::Avoid,"body extent did not alter sensed decision");
    check(std::abs(la.command.desiredYaw)<=2.*Leviathan.maxYawRate+1e-12,"unattainable giant maneuver");
    Memory blind{100.};
    const auto noSense=decide(blind,Reef,ReefFish,o,{0,-20,-50},unknown);
    check(noSense.mode==Mode::Avoid&&noSense.command.effort==0.,"unknown obstacle data treated as clear");

    // Actual small swimmer avoids a sensed obstruction in a bounded fixture
    // using existing propulsion/heading, not direct position correction.
    LocalWater pond(2.,{-12,-24,-12});Swimmer avoider(ReefFish,{0,-12,0});
    avoider.body.velocity={0,0,-1.};
    const Box block{{-.25,-13,-2.8},{.25,-11,-2.6}};
    const Vec pad{Reef.envelopeRadius,Reef.envelopeRadius,Reef.envelopeRadius};
    Memory evasive{240.};bool avoided=false;double minDistance=100.;
    for(std::uint64_t tick=0;tick<360;++tick){
        const auto a=decide(evasive,Reef,ReefFish,observe(avoider,pond,tick),{0,-12,-7},obstacle(block));
        avoided|=a.mode==Mode::Avoid;
        avoider.step(pond,a.command);
        const auto p=avoider.body.position;
        const Vec lo=block.lo-pad,hi=block.hi+pad;
        check(!(p.x>lo.x&&p.x<hi.x&&p.y>lo.y&&p.y<hi.y&&p.z>lo.z&&p.z<hi.z),
              "fish entered expanded obstacle in reference maneuver");
        const Vec q{std::clamp(p.x,block.lo.x,block.hi.x),std::clamp(p.y,block.lo.y,block.hi.y),std::clamp(p.z,block.lo.z,block.hi.z)};
        minDistance=std::min(minDistance,length(p-q));
    }
    check(avoided&&std::abs(avoider.body.position.x)>.1,"actual avoidance maneuver absent");

    // Budget exhaustion and a coarse/offscreen handoff use the same memory,
    // no synthetic catch-up energy and no duplicate tick application.
    Memory limited{.05};o.velocity={};o.tick=100;
    auto a=decide(limited,Reef,ReefFish,o,{0,-20,-50},clear);
    check(a.accepted&&a.limited&&a.reservedWork<=.05,"small remaining budget not enforced");
    const auto duplicate=decide(limited,Reef,ReefFish,o,{0,-20,-50},clear);
    check(!duplicate.accepted,"duplicate observation accepted");
    auto transferred=limited;o.tick=10000;
    a=decide(transferred,Reef,ReefFish,o,{0,-20,-50},clear);
    check(a.accepted&&a.command.effort==0.&&a.reservedWork==0.,"offscreen transfer invented actuator budget");
    o.tick++;o.waterValid=false;
    a=decide(transferred,Reef,ReefFish,o,{0,-20,-50},clear);
    check(a.accepted&&a.mode==Mode::Unobserved&&a.command.effort==0.,"unobserved field propelled animal");
    std::cout<<"PASS: actual species actuators, shared water, current feedback, swept obstacle witness, bounded work and state transfer\n";
    std::cout<<"shared 480 ticks: fish impulse "<<fimp<<" N s, giant impulse "<<gimp
        <<" N s, max yaw "<<fishYaw<<" / "<<giantYaw<<" rad, initial current correction "
        <<fishCross<<" / "<<giantCross<<" rad\n";
    std::cout<<"momentum residual "<<momentumError<<" N s; kinetic change "<<energyChange
        <<" J; reserved actuator allowance "<<fspent+gspent<<" J; fish obstacle min clearance "
        <<minDistance<<" m; decisions "<<fm.decisions<<" / "<<gm.decisions
        <<"; combined host time "<<elapsed<<" ms (includes water diffusion, not a frame benchmark)\n";
}
