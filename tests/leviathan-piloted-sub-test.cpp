#include "../src/leviathan-piloted-sub.hpp"
#include "../src/leviathan-flow.hpp"
#include <chrono>
#include <cassert>
#include <iostream>
#include <limits>

using namespace leviathan;
static Vec totalP(const PilotedSub& s,const LocalWater& w){
    return s.rigid.body.momentum()+w.momentum();
}
static Vec totalL(const PilotedSub& s,const LocalWater& w){
    return cross(s.rigid.body.position,s.rigid.body.momentum())+s.rigid.angularMomentum+angularMomentumWater(w);
}
static double totalE(const PilotedSub& s,const LocalWater& w){
    return s.rigid.energy()+w.kineticEnergy();
}
static double wake(bool moving){
    LocalWater water(3.,{-18,-30,-18});
    Swimmer giant(Leviathan,{0,-12,0});
    PilotedSub sub;
    sub.rigid.body.position={2.,-13.25,9.};
    double speed=0.;
    for(int i=0;i<180;++i){
        giant.step(water,{moving?1.:0.,0.},Step);
        PilotReport r;
        assert(sub.step(water,{},r));
        assert(r.positiveWork==0.&&r.wetThrusters==0);
        water.diffuse(.035);
        speed=std::max(speed,length(sub.rigid.body.velocity));
    }
    return speed;
}
// P3 reference: use the existing Lab10 pressure/transport/diffusion step,
// not a private grid or a scripted impulse. The field is periodic.
static double projectedWake(bool moving){
    LocalWater water(3.,{-18,-30,-18});
    WaterFlow flow;
    Swimmer giant(Leviathan,{0,-12,0});
    PilotedSub sub;
    sub.rigid.body.position={2.,-13.25,9.};
    double speed=0.;
    for(int i=0;i<90;++i){
        giant.step(water,{moving?1.:0.,0.},Step);
        PilotReport r;
        assert(sub.step(water,{},r)&&r.positiveWork==0.);
        assert(flow.step(water,Step));
        speed=std::max(speed,length(sub.rigid.body.velocity));
    }
    return speed;
}
static double crossCurrent(bool pilot,double& work){
    LocalWater water;
    for(auto& v:water.velocity)v={.5,0,0};
    WaterFlow flow;
    PilotedSub sub;
    work=0.;
    for(int i=0;i<120;++i){
        PilotCommand c;
        // Fixed effort chosen from initial quadratic drag estimate:
        // 328 N cross-current drag vs 4500 N total lateral motor rating.
        c.sway=pilot?-.07:0.;
        PilotReport r;
        assert(sub.step(water,c,r));
        assert(flow.step(water,Step));
        work+=r.positiveWork;
    }
    return sub.rigid.body.position.x;
}
int main(){
    LocalWater water;
    PilotedSub sub;
    PilotReport r;
    for(int i=0;i<120;++i)assert(sub.step(water,{},r));
    assert(length(sub.rigid.body.velocity)<1e-9&&length(sub.rigid.angularMomentum)<1e-9);
    double maxP=0.,maxL=0.,maxWorkError=0.;
    // One independent command per axis, at rest, in identical water.
    // At the configured motor cap, each impulse is 18.75 N s. Independent
    // analytic moments about COM are the corresponding force times lever.
    for(int axis=0;axis<6;++axis){
        PilotedSub s;
        LocalWater w;
        PilotCommand c;
        switch(axis){
            case 0:c.surge=1.;break;case 1:c.sway=1.;break;
            case 2:c.heave=1.;break;case 3:c.pitch=1.;break;
            case 4:c.yaw=1.;break;default:c.roll=1.;break;
        }
        const auto p=totalP(s,w),l=totalL(s,w);const auto e=totalE(s,w);
        auto out=s.actuate(w,c);
        maxP=std::max(maxP,length(totalP(s,w)-p));
        maxL=std::max(maxL,length(totalL(s,w)-l));
        maxWorkError=std::max(maxWorkError,std::abs(totalE(s,w)-e-out.positiveWork));
        const double j=2250./120.;
        const Vec expectedP[]={ {0,0,-2*j},{2*j,0,0},{0,4*j,0},{},{},{} };
        const Vec expectedL[]={ {},{},{},{4*j*1.8,0,0},{0,2*j*(1.25+1.8),0},{0,0,4*j*1.25} };
        assert(length(out.impulse-expectedP[axis])<1e-8);
        assert(length(out.torqueImpulse-expectedL[axis])<1e-8);
        assert(length(s.rigid.angularMomentum-expectedL[axis])<1e-8);
        assert(out.positiveWork<=18000.*Step+1e-8);
    }
    assert(maxP<1e-7&&maxL<1e-6&&maxWorkError<1e-7);
    PilotedSub reverse;
    LocalWater reverseWater;
    assert(reverse.actuate(reverseWater,{-1}).impulse.z>0);
    PilotedSub capped;
    LocalWater fastWater;
    capped.rigid.body.velocity={0,0,-100};
    const auto cap=capped.actuate(fastWater,{1,1,1,1,1,1});
    assert(cap.positiveWork<=18000.*Step+1e-8);
    // Passive distributed drag must not increase total kinetic energy.
    PilotedSub drifting;
    LocalWater current;
    for(auto& v:current.velocity)v={1.,.3,-.8};
    drifting.rigid.angularMomentum={10,20,30};
    auto p=totalP(drifting,current),l=totalL(drifting,current);
    auto e=totalE(drifting,current);
    drifting.passiveDrag(current,Step);
    assert(totalE(drifting,current)<=e+1e-8);
    assert(length(totalP(drifting,current)-p)<1e-7);
    assert(length(totalL(drifting,current)-l)<1e-6);
    assert(drifting.rigid.body.velocity.x>0);
    PilotedSub tilted;
    LocalWater still;
    tilted.rigid.orientation={0,0,std::sin(.1),std::cos(.1)};
    for(int i=0;i<24;++i)assert(tilted.step(still,{},r));
    assert(tilted.rigid.angularMomentum.z<0);
    assert(tilted.rigid.orientation.z>0&&tilted.rigid.orientation.z<std::sin(.1));
    PilotedSub dry;
    dry.rigid.body.position.y=5;
    assert(dry.actuate(still,{1,1,1,1,1,1}).wetThrusters==0);
    const auto original=dry.rigid.body.position;
    PilotCommand invalid;invalid.surge=std::numeric_limits<double>::quiet_NaN();
    assert(!dry.step(still,invalid,r)&&dry.rigid.body.position==original);
    assert(!dry.step(still,{},r,2*Step)&&dry.rigid.body.position==original);
    const auto quiet=wake(false),active=wake(true);
    assert(active>quiet+1e-8);
    std::cout<<"PASS six-axis analytic motor force/torque, neutral drift, reverse, work cap, passive drag, righting, invalid inputs and unpowered wake\n";
    std::cout<<"point exchange residual: linear N*s="<<maxP<<" angular N*m*s="<<maxL<<" work J="<<maxWorkError<<"\n";
    std::cout<<"wake speed m/s source-off="<<quiet<<" source-on="<<active<<"\n";
    const auto start=std::chrono::steady_clock::now();
    const auto projectedQuiet=projectedWake(false),projectedActive=projectedWake(true);
    assert(projectedActive>projectedQuiet+1e-8);
    double passiveWork,pilotWork;
    const auto passiveX=crossCurrent(false,passiveWork),pilotX=crossCurrent(true,pilotWork);
    assert(passiveWork==0.&&pilotWork>0.);
    assert(passiveX>0.&&std::abs(pilotX)<passiveX);
    const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    std::cout<<"PASS existing periodic solver wake and pilot counter-current response\n";
    std::cout<<"projected wake m/s source-off="<<projectedQuiet<<" source-on="<<projectedActive<<"\n";
    std::cout<<"cross-current drift m passive="<<passiveX<<" piloted="<<pilotX<<" positive work J="<<pilotWork<<"\n";
    std::cout<<"420 coupled ticks total host ms="<<ms<<"\n";

}
