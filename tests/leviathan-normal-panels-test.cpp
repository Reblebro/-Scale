#include "../src/leviathan-normal-panels.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace leviathan;
static bool near(double a,double b){return std::abs(a-b)<=1e-9*std::max({1.,std::abs(a),std::abs(b)});}
static bool near(Vec a,Vec b){return near(a.x,b.x)&&near(a.y,b.y)&&near(a.z,b.z);}
static Vec totalP(const RigidSwimBody& b,const LocalWater& w){return b.body.momentum()+w.momentum();}
static Vec totalL(const RigidSwimBody& b,const LocalWater& w){return cross(b.body.position,b.body.momentum())+b.angularMomentum+angularMomentumWater(w);}
static double totalE(const RigidSwimBody& b,const LocalWater& w){return b.energy()+w.kineticEnergy();}
static LocalWater field(){return *makeNearSurfaceWater(2.,{-12,-24,-12},20,35);}
static NormalPanelReport load(RigidSwimBody& b,LocalWater& w,const NormalPanel& panel){
    return applyNormalPanels(b,w,20,35,std::span<const NormalPanel>(&panel,1));
}
int main(){
    // Unit coefficient is an analytic fixture, not an empirical fish value.
    RigidSwimBody b;auto w=field();b.body.velocity={2,0,0};
    const NormalPanel head{{},{1,0,0},.1,1.};
    const NormalPanel side{{},{0,1,0},.1,1.};
    const NormalPanel tail{{},{-1,0,0},.1,1.};
    auto initial=b;auto old=w;
    auto r=load(b,w,side);assert(r.accepted&&r.applied==0&&b.body.velocity==initial.body.velocity&&w.velocity==old.velocity);
    r=load(b,w,tail);assert(r.accepted&&r.applied==0&&w.velocity==old.velocity);
    const auto sample=w.sample(b.body.position);assert(sample);
    const double inv=1./b.body.mass+sample->inverseMass;
    const double k=.5*w.density*head.wettedArea;
    const double x=k*inv*2.*Step;
    const double j=2./inv*x/(1.+x);
    auto p=totalP(b,w),l=totalL(b,w);auto e=totalE(b,w);
    r=load(b,w,head);
    assert(r.accepted&&r.applied==1&&near(r.bodyImpulse,{-j,0,0}));
    assert(near(totalP(b,w),p)&&near(totalL(b,w),l)&&near(e-totalE(b,w),r.dissipated));
    const double headImpulse=length(r.bodyImpulse);
    b=initial;w=old;
    NormalPanel oblique{{},{1,1,0},.1,1.};
    r=load(b,w,oblique);
    assert(r.accepted&&r.applied==1&&near(r.bodyImpulse.x,r.bodyImpulse.y));
    assert(length(r.bodyImpulse)<headImpulse&&r.bodyImpulse.x<0);
    const double obliqueImpulse=length(r.bodyImpulse);
    // The same body-local face changes load when the body turns.
    b=initial;w=old;const double q=std::sqrt(.5);
    b.orientation={0,0,q,q};
    r=load(b,w,head);assert(r.accepted&&r.applied==0&&w.velocity==old.velocity);
    b=initial;w=old;b.body.velocity={};w.velocity.fill({-2,0,0});
    r=load(b,w,head);assert(r.accepted&&near(length(r.bodyImpulse),headImpulse));
    b=initial;w=old;w.velocity.fill(b.body.velocity);
    r=load(b,w,head);assert(r.accepted&&r.applied==0);
    b=initial;w=old;NormalPanel eccentric{{0,.4,0},{1,0,0},.1,1.};
    p=totalP(b,w);l=totalL(b,w);e=totalE(b,w);
    r=load(b,w,eccentric);
    assert(r.accepted&&r.applied==1&&r.bodyAngularImpulse.z>0);
    assert(near(totalP(b,w),p)&&near(totalL(b,w),l)&&near(e-totalE(b,w),r.dissipated));
    b=initial;w=old;
    auto bad=head;bad.normalCoefficient=-1.;
    std::array<NormalPanel,2> panels{head,bad};
    assert(!applyNormalPanels(b,w,20,35,panels).accepted&&b.body.velocity==initial.body.velocity&&w.velocity==old.velocity);
    assert(!applyNormalPanels(b,w,20,0,panels).accepted);
    // Side skin friction remains nonzero when the windward model gives zero.
    const ShearSurface shear{{},{0,1,0},.1,1.,0.,.001};
    const auto sr=applyProfiledSurfaceShear(b,w,20,35,std::span<const ShearSurface>(&shear,1));
    assert(sr.accepted&&sr.applied==1&&sr.bodyImpulse.x<0);
    std::cout<<"PASS direction, rotation, normal/tangential separation, current, momentum, torque and rollback; analytic fixture head "<<headImpulse<<" Ns, 45-degree "<<obliqueImpulse<<" Ns\n";
}
