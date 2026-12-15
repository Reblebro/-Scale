#include "../src/leviathan-contact-impulse.hpp"
#include <cassert>
#include <iostream>
#include <random>
using namespace leviathan;
static RigidSwimBody make(double mass,Vec pos,Vec velocity,Vec inertia={4,4,4}){
    RigidSwimBody b;b.body.mass=mass;b.body.position=pos;b.body.velocity=velocity;b.inertia=inertia;return b;
}
static Vec momentum(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.momentum()+b.body.momentum();
}
static Vec angular(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.angularMomentum+b.angularMomentum+cross(a.body.position,a.body.momentum())+cross(b.body.position,b.body.momentum());
}
int main(){
    auto a=make(2,{-1,0,0},{3,0,0}),b=make(2,{1,0,0},{-1,0,0});
    ContactPoint c{{0,0,0},{1,0,0},0,0,1,0};
    auto p=momentum(a,b);double energy=a.energy()+b.energy();
    auto r=solveContact(a,&b,c);
    assert(r.accepted&&std::abs(r.normalImpulse-8)<1e-12);
    assert(length(a.body.velocity-Vec{-1,0,0})<1e-12&&length(b.body.velocity-Vec{3,0,0})<1e-12);
    assert(length(momentum(a,b)-p)<1e-12&&std::abs(a.energy()+b.energy()-energy)<1e-12);
    a=make(2,{-1,0,0},{3,0,0});b=make(2,{1,0,0},{-1,0,0});
    c.point={0,1,0};c.restitution=0;
    p=momentum(a,b);auto l=angular(a,b);
    r=solveContact(a,&b,c);
    assert(r.accepted&&std::abs(r.normalImpulse-8./3)<1e-12);
    assert(std::abs(a.angularMomentum.z-8./3)<1e-12&&std::abs(b.angularMomentum.z+8./3)<1e-12);
    assert(length(momentum(a,b)-p)<1e-12&&length(angular(a,b)-l)<1e-12);
    assert(std::abs(r.normalVelocityAfter)<1e-12&&r.kineticChange<0);
    // Anchored plane, contact through COM for an analytic sliding reference.
    auto slide=make(4,{0,0,0},{3,-2,0});
    ContactPoint floor{{},{0,-1,0},0,.5,0,0};
    auto initialP=slide.body.momentum();
    r=solveContact(slide,nullptr,floor);
    assert(r.accepted&&std::abs(r.normalImpulse-8)<1e-12&&std::abs(length(r.tangentImpulse)-4)<1e-12);
    assert(length(slide.body.velocity-Vec{2,0,0})<1e-12);
    assert(length(slide.body.momentum()-initialP+r.anchorReaction)<1e-12);
    assert(std::abs(r.kineticChange+18)<1e-12);
    auto before=slide;
    floor.separation=.001;assert(solveContact(slide,nullptr,floor).normalImpulse==0);
    floor.separation=0;floor.normal={};assert(!solveContact(slide,nullptr,floor).accepted);
    assert(slide.body.velocity==before.body.velocity&&slide.angularMomentum==before.angularMomentum);
    // Extreme mass ratio: the light body rebounds, heavy body receives the
    // same impulse, and no correction or clamp invents a momentum source.
    a=make(1e-6,{-1,0,0},{20,0,0});b=make(1e6,{1,0,0},{});
    c={{},{1,0,0},0,0,1,0};p=momentum(a,b);
    r=solveContact(a,&b,c);
    assert(r.accepted&&std::abs(a.body.velocity.x+20)<1e-8&&length(momentum(a,b)-p)<1e-15);
    // Repeated resting support under external gravity. Contact locations
    // follow the bodies; no position correction or sleeping masks drift.
    auto lower=make(2,{0,.5,0},{}),upper=make(2,{0,1.5,0},{});
    double maxResidual=0,maxDrift=0;
    for(int tick=0;tick<600;++tick){
        lower.body.velocity.y-=Gravity*Step;upper.body.velocity.y-=Gravity*Step;
        for(int pass=0;pass<24;++pass){
            ContactPoint base{{0,0,0},{0,-1,0},0,0,0,.2};
            ContactPoint pair{(lower.body.position+upper.body.position)*.5,{0,1,0},0,0,0,.2};
            assert(solveContact(lower,nullptr,base).accepted);
            assert(solveContact(lower,&upper,pair).accepted);
        }
        maxResidual=std::max({maxResidual,std::abs(lower.body.velocity.y),std::abs(upper.body.velocity.y)});
        lower.advance(Step);upper.advance(Step);
        maxDrift=std::max({maxDrift,std::abs(lower.body.position.y-.5),std::abs(upper.body.position.y-1.5)});
    }
    assert(maxResidual<1e-7&&maxDrift<1e-6);
    // Seeded asymmetric contacts, nonuniform inertia and arbitrary normals.
    std::mt19937 rng(415);std::uniform_real_distribution<double> u(-1,1);
    double maxP=0,maxL=0,maxGain=0;
    for(int i=0;i<2000;++i){
        Vec n=unit(Vec{u(rng),u(rng),u(rng)});
        if(length(n)<.5){--i;continue;}
        Vec at{u(rng),u(rng),u(rng)};
        a=make(1+4*std::abs(u(rng)),n*(-1),n*3+Vec{u(rng),u(rng),u(rng)},{2,3,4});
        b=make(1+4*std::abs(u(rng)),n,n*(-2)+Vec{u(rng),u(rng),u(rng)},{4,2,3});
        p=momentum(a,b);l=angular(a,b);
        r=solveContact(a,&b,{at,n,0,.7,.4,0});
        assert(r.accepted&&r.normalVelocityAfter>=-1e-9&&length(r.tangentImpulse)<=.7*r.normalImpulse+1e-10);
        maxP=std::max(maxP,length(momentum(a,b)-p));maxL=std::max(maxL,length(angular(a,b)-l));
        maxGain=std::max(maxGain,r.kineticChange);
    }
    assert(maxP<1e-10&&maxL<1e-10&&maxGain<1e-10);
    std::cout<<"PASS rigid contact: elastic, off-center, friction, static reaction, 1e12 mass ratio, 600 resting ticks, 2000 seeded contacts\n";
    std::cout<<"max momentum residual "<<maxP<<" N s; angular residual "<<maxL<<" kg m^2/s; positive energy error "<<maxGain<<" J; stack speed "<<maxResidual<<" m/s; drift "<<maxDrift<<" m\n";
}
