#include "../src/leviathan-skin-friction.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace leviathan;
static bool near(double a,double b,double tol=1e-9){return std::abs(a-b)<=tol*std::max({1.,std::abs(a),std::abs(b)});}
int main(){
    const auto p=nearSurfaceWater(20,35);assert(p);
    using R=FrictionRegime;
    for(double re:{1e4,1e5,4e5}){
        const double u=re*p->kinematicViscosity;
        auto r=skinFriction(20,35,u,1.,2.,R::LaminarFlatPlate);
        assert(r&&near(r->reynolds,re)&&near(r->coefficient,1.328/std::sqrt(re)));
    }
    // ITTC table values at exact powers of ten, independently simplified.
    const double re[]={2e6,1e7,1e8,5e8};
    const double cf[]={.004054273, .003, .002083333333333333, .001671355};
    for(int i=1;i<=2;++i){
        auto r=skinFriction(20,35,re[i]*p->kinematicViscosity,1.,2.,R::ITTC1957);
        assert(r&&near(r->reynolds,re[i])&&near(r->coefficient,cf[i]));
    }
    auto lo=skinFriction(20,35,.2,1.,2.,R::LaminarFlatPlate);
    auto hi=skinFriction(20,35,.4,1.,2.,R::LaminarFlatPlate);
    assert(lo&&hi&&near(hi->force/lo->force,std::sqrt(8.)));
    auto warm=skinFriction(40,35,.2,1.,2.,R::LaminarFlatPlate);
    assert(warm&&warm->force<lo->force);
    auto hull=skinFriction(20,35,5.,10.,30.,R::ITTC1957);
    assert(hull&&near(hull->power,5.*hull->force));
    assert(!skinFriction(20,35,.001,1.,2.,R::LaminarFlatPlate));
    assert(!skinFriction(20,35,.1,1.,2.,R::ITTC1957));
    assert(!skinFriction(20,35,-1,1.,2.,R::ITTC1957));
    assert(!skinFriction(20,35,5.,0.,2.,R::ITTC1957));
    assert(!skinFriction(20,35,5.,10.,2.,static_cast<R>(9)));
    auto water=makeNearSurfaceWater(2.,{-12,-24,-12},20,35);assert(water);
    RigidSwimBody b;b.body.velocity={5.,0,0};
    const Vec momentum=b.body.momentum()+water->momentum();
    const double e=b.energy()+water->kineticEnergy();
    const auto sample=water->sample(b.body.position);assert(sample);
    const double inverse=1./b.body.mass+sample->inverseMass;
    const double expected=5./inverse*(-std::expm1(-hull->force/5.*inverse*Step));
    auto r=applyCorrelatedSkinFriction(b,*water,20,35,{},{0,1,0},10.,30.,R::ITTC1957);
    assert(r.accepted&&r.applied==1&&near(r.bodyImpulse.x,-expected));
    assert(length(b.body.momentum()+water->momentum()-momentum)<1e-9);
    assert(near(e-b.energy()-water->kineticEnergy(),r.dissipated));
    auto old=water->velocity;auto v=b.body.velocity;
    assert(!applyCorrelatedSkinFriction(b,*water,20,0,{},{0,1,0},10.,30.,R::ITTC1957).accepted);
    assert(old==water->velocity&&v==b.body.velocity);
    water->velocity.fill(v);
    r=applyCorrelatedSkinFriction(b,*water,20,35,{},{0,1,0},10.,30.,R::ITTC1957);
    assert(r.accepted&&r.applied==0&&b.body.velocity==v);
    std::cout<<"PASS published correlation values, laminar scaling, temperature, power, validity and conservative body-water reaction; illustrative 10m 30m2 surface at 5m/s: "<<hull->force<<" N, "<<hull->power<<" W\n";
}
