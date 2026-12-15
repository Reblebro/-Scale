#include "../src/leviathan-surface-shear.hpp"
#include <cassert>
#include <iostream>
#include <limits>

using namespace leviathan;
static bool near(double a,double b,double tol=1e-9){return std::abs(a-b)<=tol*std::max({1.,std::abs(a),std::abs(b)});}
static bool near(Vec a,Vec b,double tol=1e-9){return near(a.x,b.x,tol)&&near(a.y,b.y,tol)&&near(a.z,b.z,tol);}
static Vec totalP(const RigidSwimBody& b,const LocalWater& w){return b.body.momentum()+w.momentum();}
static Vec totalL(const RigidSwimBody& b,const LocalWater& w){
    return cross(b.body.position,b.body.momentum())+b.angularMomentum+angularMomentumWater(w);
}
static double totalE(const RigidSwimBody& b,const LocalWater& w){return b.energy()+w.kineticEnergy();}
static ShearReport single(RigidSwimBody& b,LocalWater& w,ShearSurface s){
    return applySurfaceShear(b,w,std::span<const ShearSurface>(&s,1));
}
static void analytical(){
    RigidSwimBody b;LocalWater w;b.body.velocity={2.,3.,0.};
    ShearSurface s{{},{0,1,0},.8,.75,.001,.0001};
    const auto sample=w.sample(b.body.position);assert(sample);
    const double inverse=1./b.body.mass+sample->inverseMass;
    const double k=s.dynamicViscosity*s.area*s.wetFraction/s.layerThickness;
    const double j=2./inverse*(-std::expm1(-k*inverse*Step));
    const auto p=totalP(b,w),l=totalL(b,w);const double e=totalE(b,w);
    auto r=single(b,w,s);
    assert(r.accepted&&r.applied==1&&near(r.bodyImpulse,{-j,0,0}));
    assert(near(b.body.velocity.x,2.-j/b.body.mass)&&b.body.velocity.y==3.);
    assert(near(totalP(b,w),p)&&near(totalL(b,w),l));
    assert(near(e-totalE(b,w),r.dissipated)&&r.dissipated>0);
    const auto now=w.sample(b.body.position);assert(now);
    assert(near(b.body.velocity.x-now->velocity.x,2.*std::exp(-k*inverse*Step)));
}
static void viscosity(){
    // Illustrative 20 C dynamic viscosity values; same inertial system isolates
    // viscosity from density, form drag, and geometry. Not an air-flow solver.
    RigidSwimBody a,b;LocalWater wa,wb;a.body.velocity=b.body.velocity={1,0,0};
    ShearSurface s{{},{0,1,0},1.,1.,.001002,.01};
    const auto water=single(a,wa,s);s.dynamicViscosity=.0000181;
    const auto air=single(b,wb,s);
    assert(water.accepted&&air.accepted&&water.applied==1&&air.applied==1);
    const double ratio=length(water.bodyImpulse)/length(air.bodyImpulse);
    assert(ratio>55.&&ratio<56.);
    std::cout<<"same-geometry, same-inertia viscosity impulse ratio "<<ratio<<"\n";
}
static void offsetAndStiff(){
    RigidSwimBody b;LocalWater w;b.body.velocity={3.,0.,0.};
    ShearSurface s{{0,.4,0},{0,1,0},.4,1.,1e8,.0001};
    const auto p=totalP(b,w),l=totalL(b,w);const double e=totalE(b,w);
    auto r=single(b,w,s);
    assert(r.accepted&&r.applied==1&&r.bodyImpulse.x<0&&r.bodyAngularImpulse.z>0);
    assert(near(totalP(b,w),p)&&near(totalL(b,w),l));
    assert(near(e-totalE(b,w),r.dissipated)&&r.dissipated>0);
    auto sample=w.sample(b.body.position+s.offset);assert(sample);
    assert(std::abs((b.pointVelocity(s.offset)-sample->velocity).x)<1e-10);
}
static void controls(){
    RigidSwimBody b;LocalWater w;
    b.body.velocity={0,2,0};
    ShearSurface s{{},{0,1,0},1.,1.,.001,.001};
    const auto original=w.velocity;
    auto r=single(b,w,s);
    assert(r.accepted&&r.applied==0&&w.velocity==original);
    b.body.velocity={2,0,0};w.velocity.fill(b.body.velocity);
    const auto matched=w.velocity;r=single(b,w,s);
    assert(r.accepted&&r.applied==0&&w.velocity==matched);
    b.body.velocity={};r=single(b,w,s);
    assert(r.accepted&&r.applied==1&&r.bodyImpulse.x>0); // current drives body
    s.wetFraction=0;const auto dry=w.velocity;const auto bv=b.body.velocity;
    r=single(b,w,s);assert(r.accepted&&r.applied==0&&w.velocity==dry&&b.body.velocity==bv);
    s.wetFraction=1.;
    auto bad=s;bad.layerThickness=0;
    std::array<ShearSurface,2> both{s,bad};
    r=applySurfaceShear(b,w,both);assert(!r.accepted&&w.velocity==dry&&b.body.velocity==bv);
    both[1]=s;both[1].offset={1e6,0,0};
    r=applySurfaceShear(b,w,both);assert(!r.accepted&&w.velocity==dry&&b.body.velocity==bv);
}
int main(){
    analytical();viscosity();offsetAndStiff();controls();
    RigidSwimBody b;LocalWater w;b.body.velocity={2.,0.,0.};
    const auto p=totalP(b,w),l=totalL(b,w);double e=totalE(b,w),loss=0;
    std::array<ShearSurface,2> s{{{{0,.3,0},{0,1,0},.4,1.,.001,.0001},
                                  {{0,-.3,0},{0,-1,0},.4,1.,.001,.0001}}};
    for(int i=0;i<240;++i){
        const auto r=applySurfaceShear(b,w,s);assert(r.accepted);
        loss+=r.dissipated;
        assert(near(totalP(b,w),p)&&near(totalL(b,w),l));
        assert(near(totalE(b,w)+loss,e));
    }
    assert(b.body.velocity.x<2.&&loss>0);
    std::cout<<"PASS analytical slip, viscosity contrast, torque, stiff equilibrium, co-motion, current, dry and transactional rollback, 240 repeated steps\n";
}
