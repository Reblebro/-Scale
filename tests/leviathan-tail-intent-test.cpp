#include "../src/leviathan-tail-intent.hpp"
#include <iostream>
#include <stdexcept>
using namespace leviathan;
using namespace leviathan::behavior;
static void check(bool pass,const char* reason){if(!pass)throw std::runtime_error(reason);}
static auto clear=[](Vec,Vec,double range,double)->std::optional<double>{return range;};
static Vec p(const PointTail& a){return a.rigid.body.momentum();}
static Vec l(const PointTail& a){return cross(a.rigid.body.position,p(a))+a.rigid.angularMomentum;}
int main(){
    LocalWater water(10.,{-60,-110,-60});
    PointTail fish(ReefFish,{-24,-40,0}),giant(Leviathan,{24,-40,0});
    Memory fm{48.},gm{360000.};
    const Vec initialP=water.momentum()+p(fish)+p(giant);
    const Vec initialL=angularMomentumWater(water)+l(fish)+l(giant);
    const double initialE=water.kineticEnergy()+fish.rigid.energy()+giant.rigid.energy();
    double fwork=0.,gwork=0.,freserve=0.,greserve=0.,fimp=0.,gimp=0.,maxP=0.,maxL=0.;
    const Vec fgoal=fish.rigid.body.position+Vec{20,0,0};
    const Vec ggoal=giant.rigid.body.position+Vec{-20,0,0};
    for(std::uint64_t tick=0;tick<240;++tick){
        const auto fpos=fish.rigid.body.position,gpos=giant.rigid.body.position;
        const auto fspin=fish.rigid.angularMomentum,gspin=giant.rigid.angularMomentum;
        const auto a=decideTail(fm,Reef,ReefRequestRate,fish,water,tick,fgoal,clear);
        const auto b=decideTail(gm,Giant,GiantRequestRate,giant,water,tick,ggoal,clear);
        check(a.behavior.accepted&&b.behavior.accepted,"valid physical observation rejected");
        check(fish.rigid.body.position==fpos&&giant.rigid.body.position==gpos&&
              fish.rigid.angularMomentum==fspin&&giant.rigid.angularMomentum==gspin,
              "behavior directly changed pose or angular momentum");
        if(tick==0)check(a.actuator.bend<0.&&b.actuator.bend>0.,"legacy yaw converted to wrong right-handed torque");
        const auto ar=fish.step(water,a.actuator),br=giant.step(water,b.actuator);
        check(ar.positiveWork<=a.behavior.reservedWork+1e-8 &&
              br.positiveWork<=b.behavior.reservedWork+1e-7,"actual work exceeds behavior budget");
        check(std::abs(ar.rate)<=ReefFish.maxJointRate+1e-9&&
              std::abs(br.rate)<=Leviathan.maxJointRate+1e-9,"tail joint rate limit");
        fwork+=ar.positiveWork;gwork+=br.positiveWork;
        freserve+=a.behavior.reservedWork;greserve+=b.behavior.reservedWork;
        fimp+=ar.impulse;gimp+=br.impulse;
        maxP=std::max(maxP,length(water.momentum()+p(fish)+p(giant)-initialP));
        maxL=std::max(maxL,length(angularMomentumWater(water)+l(fish)+l(giant)-initialL));
        check(fish.rigid.valid()&&giant.rigid.valid(),"invalid coupled body state");
    }
    const double fy=headingOf(horizontal(fish.forward())),gy=headingOf(horizontal(giant.forward()));
    check(fy>.001&&gy<-.00001,"actual opposite-direction physical turns absent");
    check(std::abs(fy)>std::abs(gy),"species angular responses indistinguishable");
    check(fimp>0.&&gimp>0.,"actual tail propulsion absent");
    check(maxP<1e-7*std::max(1.,fimp+gimp),"linear momentum residual");
    check(maxL<1e-7*std::max(1.,fimp*ReefFish.tailLever+gimp*Leviathan.tailLever),"angular momentum residual");
    const double deltaE=water.kineticEnergy()+fish.rigid.energy()+giant.rigid.energy()-initialE;
    check(deltaE<=fwork+gwork+1e-6*std::max(1.,fwork+gwork),"energy gain exceeds actual positive actuator work");
    check(freserve<=48.+1e-8&&greserve<=360000.+1e-7,"persistent allowance exceeded");
    // Current feedback reaches the actual tail interface; no direct body
    // push is applied by the decision code. Existing passive drag remains.
    LocalWater current(10.,{-60,-110,-60});current.velocity.fill({.3,0,0});
    PointTail swimmer(ReefFish,{0,-40,0});Memory control{24.};
    const auto sensed=decideTail(control,Reef,ReefRequestRate,swimmer,current,0,{0,-40,-20},clear);
    check(sensed.behavior.command.desiredYaw<0.&&sensed.actuator.bend>0.,"current correction missing at physical tail interface");
    const auto duplicate=decideTail(control,Reef,ReefRequestRate,swimmer,current,0,{0,-40,-20},clear);
    check(!duplicate.behavior.accepted&&duplicate.actuator.effort==0.,"duplicate tick actuator request");
    Memory empty{0.};
    const auto idle=decideTail(empty,Reef,ReefRequestRate,swimmer,current,1,{0,-40,-20},clear);
    check(idle.behavior.accepted&&idle.actuator.effort==0.&&idle.actuator.bend==0.,"depleted agent still actuated");
    check(swimmer.step(current,idle.actuator).impulse==0.&&swimmer.rigid.body.velocity.x>0.,
          "depleted agent did not preserve passive current response");
    std::cout<<"PASS W04/W08 physical tail intent, opposite torque turns, shared-water P/L, current response and energy budget\n";
    std::cout<<"240 ticks: actual yaw fish "<<fy<<" giant "<<gy<<" rad; impulse "
        <<fimp<<" / "<<gimp<<" N s; actual positive work "<<fwork<<" / "<<gwork
        <<" J; reserved "<<freserve<<" / "<<greserve<<" J; energy gain "<<deltaE
        <<" J; max P residual "<<maxP<<" N s, max L residual "<<maxL<<" N m s\n";
}
