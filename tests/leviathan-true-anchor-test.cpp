#include "../src/leviathan-true-anchor.hpp"
#include <cassert>
#include <iomanip>
#include <iostream>
using namespace leviathan;
static RigidSwimBody segment(double m,Vec p){
    RigidSwimBody a;a.body.mass=m;a.body.position=p;a.inertia={m,m,m};return a;
}
static bool same(const RigidSwimBody& a,const RigidSwimBody& b){
    return a.body.position==b.body.position&&a.body.velocity==b.body.velocity&&a.angularMomentum==b.angularMomentum;
}
int main(){
    auto a=segment(2200,{0,0,0}),b=segment(80,{.300001,.2,-.4});
    a.body.velocity={.5,.1,0};a.angularMomentum={0,0,55};
    auto x=a,y=b;
    JointAnchor anchor{{.3,.2,-.4},{},0,0,100};
    const auto p=jointMomentum(a,b),l=jointAngularMomentum(a,b);
    auto old=solveAnchor(x,y,anchor,Step,32);
    auto r=solveTrueAnchor(a,b,anchor,.002,1e-10);
    assert(old.accepted&&old.velocityResidual>1e-10&&r.accepted&&r.velocityResidual<=1e-10);
    assert(length(jointMomentum(a,b)-p)<1e-10&&length(jointAngularMomentum(a,b)-l)<1e-10);
    assert(r.kineticChange<=0);
    std::cout<<std::setprecision(12)<<"old_true_residual="<<old.velocityResidual<<" new_true_residual="<<r.velocityResidual
             <<" gap="<<r.separation<<" energy_change="<<r.kineticChange<<'\n';
    x=segment(2200,{0,0,0});y=segment(80,{.3,.2,-.4});x.body.velocity={1,0,0};
    a=x;b=y;anchor.maxImpulse=.01;
    assert(!solveTrueAnchor(a,b,anchor,.002,1e-10).accepted&&same(a,x)&&same(b,y));
    anchor.maxImpulse=100;
    y.body.position.x+=.1;b=y;
    assert(!solveTrueAnchor(a,b,anchor,.002,1e-10).accepted&&same(a,x)&&same(b,y));
    // A midpoint-rest pair can have nonzero actual COM slip. Projecting
    // actual velocity to zero can add energy; reject this infeasible passive row.
    a=segment(1,{0,0,0});b=segment(1,{.001,0,0});
    a.angularMomentum={0,0,1};b.angularMomentum={0,0,1};
    a.body.velocity={0,-.0005,0};b.body.velocity={0,.0005,0};
    x=a;y=b;
    r=solveTrueAnchor(a,b,JointAnchor{{},{},0,0,100},.002,1e-10);
    assert(!r.accepted&&r.kineticChange>0&&same(a,x)&&same(b,y));
    std::cout<<"nonpassive_rejection_J="<<r.kineticChange<<" rollback=1\n";
}
