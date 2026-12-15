#include "../src/leviathan-physics.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;
static bool close(double a,double b,double tol=1e-8){return std::abs(a-b)<tol;}
static void sameMomentum(Vec a,Vec b){assert(length(a-b)<1e-6*std::max(1.,length(a)));}
int main(){
    assert(close(pressure(0),101325.));assert(close(pressure(100)-pressure(0),SeaDensity*Gravity*100,1e-6));
    LocalWater water;
    auto s=water.sample({0,-12,0});assert(s&&s->inverseMass>0);
    double weights=0;for(double w:s->weight)weights+=w;assert(close(weights,1));
    assert(!water.sample({0,10,0}));
    Body b;assert(close(b.submerged(),1));b.position.y=0;assert(close(b.submerged(),.5));
    b.position.y=b.radius();assert(close(b.submerged(),0));b.position.y=-12;
    hydrostatics(b,water,Step);assert(close(b.velocity.y,0));
    b.mass*=1.1;hydrostatics(b,water,Step);assert(b.velocity.y<0);
    b.mass=900.;b.velocity={};hydrostatics(b,water,Step);assert(b.velocity.y>0);
    b.mass=1025.;b.velocity={3,0,0};
    auto p=b.momentum()+water.momentum();double e=b.energy()+water.kineticEnergy();
    assert(length(dragImpulse(b,water,Step))>0);sameMomentum(p,b.momentum()+water.momentum());
    assert(b.energy()+water.kineticEnergy()<e);
    p=b.momentum()+water.momentum();e=b.energy()+water.kineticEnergy();
    assert(poweredImpulse(b,water,b.position,{1,0,0},1e6,2.)>0);
    sameMomentum(p,b.momentum()+water.momentum());assert(b.energy()+water.kineticEnergy()<=e+2.+1e-8);
    p=water.momentum();e=water.kineticEnergy();water.diffuse(.15);sameMomentum(p,water.momentum());
    assert(water.kineticEnergy()<=e+1e-8);
    LocalWater current;current.velocity.fill({1,0,0});Body drifting;
    dragImpulse(drifting,current,Step);assert(drifting.velocity.x>0);
    LocalWater pool;Swimmer idle(ReefFish),fish(ReefFish);
    for(int i=0;i<120;++i)idle.step(pool,{0,0});
    assert(length(idle.body.velocity)<1e-8);
    double total=0;
    for(int i=0;i<240;++i){total+=fish.step(pool,{1,0});assert(std::abs(fish.tailAngle)<=ReefFish.amplitude+1e-9);assert(std::abs(fish.lastTailRate)<=ReefFish.maxJointRate+1e-9);}
    assert(total>0&&fish.body.position.z<0&&fish.body.velocity.z<0);sameMomentum({},fish.body.momentum()+pool.momentum());
    LocalWater giantPool(10.,{-60,-100,-60});Swimmer giant(Leviathan,{0,-40,0});
    for(int i=0;i<120;++i)giant.step(giantPool,{1,Pi/2});
    assert(giant.yaw>0&&giant.yaw<=Leviathan.maxYawRate+1e-9);
    assert(std::abs(giant.lastTailRate)<=Leviathan.maxJointRate+1e-9);
    sameMomentum({},giant.body.momentum()+giantPool.momentum());
    LocalWater vehiclePool;Vehicle sub;
    for(int i=0;i<120;++i)sub.step(vehiclePool,{0,0,-1},1);
    assert(sub.body.position.z<0&&sub.body.velocity.z<0);sameMomentum({},sub.body.momentum()+vehiclePool.momentum());
    std::cout<<"PASS hydrostatic pressure, displacement, buoyancy, current drag, conserved momentum, bounded work, diffusion, species fin limits and vehicle propulsion\n";
    std::cout<<"reef speed="<<length(fish.body.velocity)<<" m/s; leviathan speed="<<length(giant.body.velocity)<<" m/s; sub speed="<<length(sub.body.velocity)<<" m/s (model only)\n";
}
