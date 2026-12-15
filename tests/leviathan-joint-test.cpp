#include "../src/leviathan-joint.hpp"
#include <cassert>
#include <iostream>
using namespace leviathan;

RigidSwimBody segment(double mass,Vec p,Vec inertia){
    RigidSwimBody b;
    b.body.mass=mass;b.body.position=p;b.inertia=inertia;
    return b;
}
int main(){
    // Off-centre internal impulse, common world-origin angular balance.
    auto a=segment(3,{-1,0,0},{1,2,3}),b=segment(7,{1,0,0},{2,3,4});
    a.body.velocity={1,2,3};b.body.velocity={-2,1,-1};
    a.angularMomentum={.2,.3,.4};b.angularMomentum={-.3,.1,.2};
    JointAnchor j{{1,0,0},{-1,0,0},.2,.25,100};
    auto p=jointMomentum(a,b),l=jointAngularMomentum(a,b);
    auto r=solveAnchor(a,b,j);
    assert(r.accepted&&r.velocityResidual<1e-8&&r.kineticChange<=1e-9);
    assert(length(jointMomentum(a,b)-p)<1e-10);
    assert(length(jointAngularMomentum(a,b)-l)<1e-10);
    std::cout<<"off_center residual_m_s="<<r.velocityResidual<<" momentum_error="<<length(jointMomentum(a,b)-p)
             <<" angular_error="<<length(jointAngularMomentum(a,b)-l)<<" kinetic_change_J="<<r.kineticChange<<'\n';
    auto before=a;
    assert(!solveAnchor(a,b,j,0).accepted&&a.body.velocity==before.body.velocity);
    assert(!solveAnchor(a,a,j).accepted);
    auto invalid=j;invalid.localA.x=std::numeric_limits<double>::quiet_NaN();
    assert(!solveAnchor(a,b,invalid).accepted);
    // Same closed momentum accounting with deliberately separated anchors.
    b.body.position.x+=.02;p=jointMomentum(a,b);l=jointAngularMomentum(a,b);
    r=solveAnchor(a,b,j);
    assert(r.accepted&&std::abs(r.separation-.02)<1e-12);
    assert(length(jointMomentum(a,b)-p)<1e-10&&length(jointAngularMomentum(a,b)-l)<1e-10);
    // Actuator torque and positive work limits, using measured angular state.
    a=segment(1,{0,0,0},{1,1,1});b=a;l=jointAngularMomentum(a,b);
    auto m=actuateAxis(a,b,{0,0,1},100,4,12,.0001);
    assert(m.accepted&&std::abs(m.angularImpulse)<=12*Step&&m.positiveWork<=.0001+1e-12);
    assert(length(jointAngularMomentum(a,b)-l)<1e-12);
    assert(std::abs(a.energy()+b.energy()-m.kineticChange)<1e-12);
    double e=a.energy()+b.energy();
    m=actuateAxis(a,b,{0,0,1},0,4,12,0);
    assert(m.accepted&&m.positiveWork==0&&a.energy()+b.energy()<=e+1e-12);
    // Physical pendulum: 2 m uniform rod, pivot on an almost-fixed dynamic
    // support. Analytic small-angle period 2pi sqrt((I+mL^2)/(mgL)).
    // No pose snaps: gravity and the joint are impulses, then existing advance.
    auto pendulum=[](double dt){
        auto pivot=segment(1e8,{0,0,0},{1e8,1e8,1e8});
        auto rod=segment(1,{0,-1,0},{1./3.,.01,1./3.});
        rod.orientation={0,0,std::sin(.05),std::cos(.05)};
        rod.body.position=scalevr::rotate(rod.orientation,{0,-1,0});
        JointAnchor anchor{{},{0,1,0},.2,.25,100};
        double maxGap=0.,previous=rod.body.position.x,first=-1.,period=-1.;
        for(int i=0;i<int(7/dt);++i){
            rod.body.velocity.y-=Gravity*dt;
            auto z=solveAnchor(pivot,rod,anchor,dt);
            assert(z.accepted);maxGap=std::max(maxGap,z.separation);
            pivot.advance(dt);rod.advance(dt);
            double x=rod.body.position.x;
            if(previous>0&&x<=0){
                double t=(i+previous/(previous-x))*dt;
                if(first<0)first=t;else if(period<0)period=t-first;
            }
            previous=x;
        }
        double analytic=2*Pi*std::sqrt((1.+1./3.)/Gravity);
        std::cout<<"pendulum dt_s="<<dt<<" period_s="<<period<<" analytic_s="<<analytic<<" max_anchor_gap_m="<<maxGap<<'\n';
        assert(period>0&&std::abs(period-analytic)/analytic<.04&&maxGap<.005);
        return maxGap;
    };
    double coarse=pendulum(Step),fine=pendulum(Step/2);
    assert(fine<=coarse+1e-6);
    // Explicit extreme mass ratio, external impulse and bounded correction.
    a=segment(.01,{0,0,0},{.001,.001,.001});b=segment(1000,{0,0,0},{100,100,100});
    a.body.velocity={100,0,0};p=jointMomentum(a,b);
    r=solveAnchor(a,b,JointAnchor{{},{},.2,.25,2});
    assert(r.accepted&&r.impulseUsed<=2&&length(jointMomentum(a,b)-p)<1e-10);
    assert(r.velocityResidual<1e-8);
    std::cout<<"mass_ratio=100000 residual_m_s="<<r.velocityResidual<<" PASS\n";
}
